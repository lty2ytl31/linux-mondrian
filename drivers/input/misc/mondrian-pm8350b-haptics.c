// SPDX-License-Identifier: GPL-2.0-only
/*
 * Qualcomm PM8350B (HAP520) High-Voltage SPMI Haptics driver for Xiaomi Redmi K60 (mondrian).
 *
 * Binds as a child of PM8350B SPMI PMIC (compatible = "qcom,pm8350b-hv-haptics"),
 * verifies HAP520 CFG/PTN/HBOOST peripheral IDs at 0xf000/0xf100/0xf200, and exposes:
 *   1. Linux Input Force-Feedback device ("pm8350b-haptics", FF_RUMBLE / ff-memless)
 *   2. Timed sysfs trigger ("duration_ms", "amplitude", "vmax_mv", "fault_status")
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/input.h>
#include <linux/jiffies.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

#define HAP_CFG_BASE			0xf000
#define HAP_PTN_BASE			0xf100
#define HAP_HBOOST_BASE			0xf200

/* HAPTICS_CFG (0xf000) */
#define HAP_CFG_REVISION2_REG		0x01
#define HAP_CFG_PERPH_TYPE_REG		0x04
#define HAP_CFG_PERPH_SUBTYPE_REG	0x05
#define HAP_CFG_FAULT_STATUS_REG	0x0c
#define HAP_CFG_EN_CTL_REG		0x46
#define HAP_CFG_VMAX_REG		0x48
#define HAP_CFG_DRV_WF_SEL_REG		0x49
#define HAP_CFG_SPMI_PLAY_REG		0x4c
#define HAP_CFG_BRAKE_MODE_CFG_REG	0x50
#define HAP_CFG_TLRA_OL_HIGH_REG	0x5c
#define HAP_CFG_TLRA_OL_LOW_REG		0x5d
#define HAP_CFG_AUTORES_CFG_REG		0x63
#define HAP_CFG_FAULT_CLR_REG		0x66

#define HAP_PERPH_TYPE_HAPTICS		0x15
#define HAP_SUBTYPE_CFG			0x0a
#define HAP_SUBTYPE_PTN			0x0b
#define HAP_PERPH_TYPE_HBOOST		0x31
#define HAP_SUBTYPE_HBOOST		0x01
#define HAP_REV_HAP520			0x02

#define HAPTICS_EN_BIT			BIT(7)
#define PLAY_EN_BIT			BIT(7)
#define PAT_SRC_DIRECT_PLAY		0x01
#define DRV_WF_FMT_2S_COMP		BIT(4)
#define DRV_WF_SINE			0x01
#define BRAKE_MODE_OL			(0x01 << 6)
#define BRAKE_WF_SINE			0x01
#define AUTORES_EN_BIT			BIT(7)
#define FAULT_CLR_ALL			(BIT(2) | BIT(1) | BIT(0))

/* HAPTICS_PATTERN (0xf100) */
#define HAP_PTN_REVISION2_REG		0x01
#define HAP_PTN_PERPH_TYPE_REG		0x04
#define HAP_PTN_PERPH_SUBTYPE_REG	0x05
#define HAP_PTN_DIRECT_PLAY_REG		0x26
#define HAP_PTN_BRAKE_AMP_REG		0x70

/* HAPTICS_HBOOST (0xf200) */
#define HAP_HBOOST_PERPH_TYPE_REG	0x04
#define HAP_HBOOST_PERPH_SUBTYPE_REG	0x05

#define VMAX_STEP_MV			50
#define DEFAULT_VMAX_MV			1250
#define MIN_VMAX_MV			500
#define MAX_SAFE_VMAX_MV		2500
#define DEFAULT_LRA_PERIOD_US		5882
#define TLRA_STEP_US			5
#define MAX_VIBRATE_MS			10000

struct mondrian_haptics {
	struct device *dev;
	struct regmap *regmap;
	struct input_dev *input;
	struct mutex lock;
	struct work_struct play_work;
	struct delayed_work stop_work;
	u32 vmax_mv;
	u32 lra_period_us;
	u8 pending_amp;
	u8 default_amp;
	bool playing;
};

static int hap_read(struct mondrian_haptics *hap, u16 base, u8 reg, u8 *val)
{
	unsigned int v = 0;
	int ret = regmap_read(hap->regmap, base + reg, &v);

	if (!ret)
		*val = (u8)v;
	return ret;
}

static int hap_write(struct mondrian_haptics *hap, u16 base, u8 reg, u8 val)
{
	return regmap_write(hap->regmap, base + reg, val);
}

static int hap_update_bits(struct mondrian_haptics *hap, u16 base, u8 reg,
			   u8 mask, u8 val)
{
	return regmap_update_bits(hap->regmap, base + reg, mask, val);
}

static int hap_hw_stop_locked(struct mondrian_haptics *hap)
{
	int ret;

	ret = hap_write(hap, HAP_CFG_BASE, HAP_CFG_SPMI_PLAY_REG, PAT_SRC_DIRECT_PLAY);
	if (ret)
		dev_err(hap->dev, "failed to stop play: %d\n", ret);
	hap->playing = false;
	return ret;
}

static int hap_hw_start_locked(struct mondrian_haptics *hap, u8 amplitude)
{
	u8 vmax_reg, fault = 0;
	int ret;

	if (amplitude == 0)
		return hap_hw_stop_locked(hap);

	vmax_reg = clamp_t(u32, hap->vmax_mv, MIN_VMAX_MV, MAX_SAFE_VMAX_MV) / VMAX_STEP_MV;

	ret = hap_write(hap, HAP_CFG_BASE, HAP_CFG_FAULT_CLR_REG, FAULT_CLR_ALL);
	if (ret)
		return ret;

	ret = hap_write(hap, HAP_CFG_BASE, HAP_CFG_EN_CTL_REG, HAPTICS_EN_BIT);
	if (ret)
		return ret;

	ret = hap_write(hap, HAP_CFG_BASE, HAP_CFG_VMAX_REG, vmax_reg);
	if (ret)
		return ret;

	ret = hap_write(hap, HAP_PTN_BASE, HAP_PTN_DIRECT_PLAY_REG, amplitude);
	if (ret)
		return ret;

	ret = hap_write(hap, HAP_CFG_BASE, HAP_CFG_SPMI_PLAY_REG,
			PLAY_EN_BIT | PAT_SRC_DIRECT_PLAY);
	if (ret)
		return ret;

	hap->playing = true;

	if (!hap_read(hap, HAP_CFG_BASE, HAP_CFG_FAULT_STATUS_REG, &fault) && fault)
		dev_warn(hap->dev, "haptics fault status=0x%02x\n", fault);

	return 0;
}

static void hap_stop_work_fn(struct work_struct *work)
{
	struct mondrian_haptics *hap =
		container_of(work, struct mondrian_haptics, stop_work.work);

	mutex_lock(&hap->lock);
	hap_hw_stop_locked(hap);
	mutex_unlock(&hap->lock);
}

static void hap_play_work_fn(struct work_struct *work)
{
	struct mondrian_haptics *hap =
		container_of(work, struct mondrian_haptics, play_work);
	u8 amp;

	mutex_lock(&hap->lock);
	amp = READ_ONCE(hap->pending_amp);
	if (amp) {
		hap_hw_start_locked(hap, amp);
		mod_delayed_work(system_wq, &hap->stop_work,
				 msecs_to_jiffies(MAX_VIBRATE_MS));
	} else {
		cancel_delayed_work(&hap->stop_work);
		hap_hw_stop_locked(hap);
	}
	mutex_unlock(&hap->lock);
}

static int hap_ff_play(struct input_dev *dev, void *data, struct ff_effect *effect)
{
	struct mondrian_haptics *hap = input_get_drvdata(dev);
	u32 mag = 0;
	u8 amp;

	if (effect->type == FF_RUMBLE) {
		mag = max(effect->u.rumble.strong_magnitude,
			  effect->u.rumble.weak_magnitude);
	} else if (effect->type == FF_CONSTANT) {
		mag = abs(effect->u.constant.level) * 2;
		if (mag > 0xffff)
			mag = 0xffff;
	} else if (effect->type == FF_PERIODIC) {
		mag = effect->u.periodic.magnitude * 2;
		if (mag > 0xffff)
			mag = 0xffff;
	}

	if (mag == 0)
		amp = 0;
	else
		amp = (u8)clamp_t(u32, (mag * 255) / 65535, 0x20, 0xff);

	WRITE_ONCE(hap->pending_amp, amp);
	schedule_work(&hap->play_work);
	return 0;
}

static void hap_input_close(struct input_dev *dev)
{
	struct mondrian_haptics *hap = input_get_drvdata(dev);

	WRITE_ONCE(hap->pending_amp, 0);
	cancel_work_sync(&hap->play_work);
	cancel_delayed_work_sync(&hap->stop_work);
	mutex_lock(&hap->lock);
	hap_hw_stop_locked(hap);
	mutex_unlock(&hap->lock);
}

static ssize_t duration_ms_store(struct device *dev,
				 struct device_attribute *attr,
				 const char *buf, size_t count)
{
	struct mondrian_haptics *hap = dev_get_drvdata(dev);
	unsigned int ms;
	int ret;

	ret = kstrtouint(buf, 0, &ms);
	if (ret)
		return ret;
	if (ms > MAX_VIBRATE_MS)
		ms = MAX_VIBRATE_MS;

	cancel_delayed_work_sync(&hap->stop_work);
	mutex_lock(&hap->lock);
	if (ms == 0) {
		hap_hw_stop_locked(hap);
	} else {
		ret = hap_hw_start_locked(hap, hap->default_amp);
		if (!ret)
			mod_delayed_work(system_wq, &hap->stop_work,
					 msecs_to_jiffies(ms));
	}
	mutex_unlock(&hap->lock);
	return ret ? ret : count;
}
static DEVICE_ATTR_WO(duration_ms);

static ssize_t amplitude_show(struct device *dev,
			      struct device_attribute *attr, char *buf)
{
	struct mondrian_haptics *hap = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", hap->default_amp);
}

static ssize_t amplitude_store(struct device *dev,
			       struct device_attribute *attr,
			       const char *buf, size_t count)
{
	struct mondrian_haptics *hap = dev_get_drvdata(dev);
	unsigned int val;
	int ret = kstrtouint(buf, 0, &val);

	if (ret)
		return ret;
	if (val > 255)
		val = 255;
	mutex_lock(&hap->lock);
	hap->default_amp = (u8)val;
	mutex_unlock(&hap->lock);
	return count;
}
static DEVICE_ATTR_RW(amplitude);

static ssize_t vmax_mv_show(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	struct mondrian_haptics *hap = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", hap->vmax_mv);
}

static ssize_t vmax_mv_store(struct device *dev,
			     struct device_attribute *attr,
			     const char *buf, size_t count)
{
	struct mondrian_haptics *hap = dev_get_drvdata(dev);
	unsigned int val;
	int ret = kstrtouint(buf, 0, &val);

	if (ret)
		return ret;
	val = clamp_t(u32, val, MIN_VMAX_MV, MAX_SAFE_VMAX_MV);
	val = (val / VMAX_STEP_MV) * VMAX_STEP_MV;
	mutex_lock(&hap->lock);
	hap->vmax_mv = val;
	mutex_unlock(&hap->lock);
	return count;
}
static DEVICE_ATTR_RW(vmax_mv);

static ssize_t fault_status_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	struct mondrian_haptics *hap = dev_get_drvdata(dev);
	u8 fault = 0;
	int ret;

	mutex_lock(&hap->lock);
	ret = hap_read(hap, HAP_CFG_BASE, HAP_CFG_FAULT_STATUS_REG, &fault);
	mutex_unlock(&hap->lock);
	if (ret)
		return ret;
	return sysfs_emit(buf, "0x%02x\n", fault);
}
static DEVICE_ATTR_RO(fault_status);

static struct attribute *mondrian_haptics_attrs[] = {
	&dev_attr_duration_ms.attr,
	&dev_attr_amplitude.attr,
	&dev_attr_vmax_mv.attr,
	&dev_attr_fault_status.attr,
	NULL,
};
ATTRIBUTE_GROUPS(mondrian_haptics);

static int hap_hw_init(struct mondrian_haptics *hap)
{
	u8 cfg_type, cfg_sub, cfg_rev;
	u8 ptn_type, ptn_sub, ptn_rev;
	u8 hbst_type, hbst_sub;
	u8 tlra_hi = 0, tlra_lo = 0;
	u16 tlra_cur;
	static const u8 brake_pat[3] = { 0xff, 0x3f, 0x1f };
	int ret;

	ret = hap_read(hap, HAP_CFG_BASE, HAP_CFG_PERPH_TYPE_REG, &cfg_type);
	if (ret)
		return ret;
	ret = hap_read(hap, HAP_CFG_BASE, HAP_CFG_PERPH_SUBTYPE_REG, &cfg_sub);
	if (ret)
		return ret;
	ret = hap_read(hap, HAP_CFG_BASE, HAP_CFG_REVISION2_REG, &cfg_rev);
	if (ret)
		return ret;

	ret = hap_read(hap, HAP_PTN_BASE, HAP_PTN_PERPH_TYPE_REG, &ptn_type);
	if (ret)
		return ret;
	ret = hap_read(hap, HAP_PTN_BASE, HAP_PTN_PERPH_SUBTYPE_REG, &ptn_sub);
	if (ret)
		return ret;
	ret = hap_read(hap, HAP_PTN_BASE, HAP_PTN_REVISION2_REG, &ptn_rev);
	if (ret)
		return ret;

	ret = hap_read(hap, HAP_HBOOST_BASE, HAP_HBOOST_PERPH_TYPE_REG, &hbst_type);
	if (ret)
		return ret;
	ret = hap_read(hap, HAP_HBOOST_BASE, HAP_HBOOST_PERPH_SUBTYPE_REG, &hbst_sub);
	if (ret)
		return ret;

	if (cfg_type != HAP_PERPH_TYPE_HAPTICS || cfg_sub != HAP_SUBTYPE_CFG ||
	    cfg_rev != HAP_REV_HAP520 ||
	    ptn_type != HAP_PERPH_TYPE_HAPTICS || ptn_sub != HAP_SUBTYPE_PTN ||
	    ptn_rev != HAP_REV_HAP520 ||
	    hbst_type != HAP_PERPH_TYPE_HBOOST || hbst_sub != HAP_SUBTYPE_HBOOST) {
		dev_err(hap->dev,
			"unexpected PM8350B haptics IDs: cfg=%02x/%02x/r%u ptn=%02x/%02x/r%u hbst=%02x/%02x\n",
			cfg_type, cfg_sub, cfg_rev, ptn_type, ptn_sub, ptn_rev,
			hbst_type, hbst_sub);
		return -ENODEV;
	}

	ret = hap_hw_stop_locked(hap);
	if (ret)
		return ret;

	hap_read(hap, HAP_CFG_BASE, HAP_CFG_TLRA_OL_HIGH_REG, &tlra_hi);
	hap_read(hap, HAP_CFG_BASE, HAP_CFG_TLRA_OL_LOW_REG, &tlra_lo);
	tlra_cur = ((u16)(tlra_hi & 0x0f) << 8) | tlra_lo;
	if (tlra_cur < 600 || tlra_cur > 2000) {
		u16 code = hap->lra_period_us / TLRA_STEP_US;

		hap_write(hap, HAP_CFG_BASE, HAP_CFG_TLRA_OL_HIGH_REG, (code >> 8) & 0x0f);
		hap_write(hap, HAP_CFG_BASE, HAP_CFG_TLRA_OL_LOW_REG, code & 0xff);
		tlra_cur = code;
	}

	hap_write(hap, HAP_CFG_BASE, HAP_CFG_DRV_WF_SEL_REG,
		  DRV_WF_FMT_2S_COMP | DRV_WF_SINE);
	hap_write(hap, HAP_CFG_BASE, HAP_CFG_BRAKE_MODE_CFG_REG,
		  BRAKE_MODE_OL | BRAKE_WF_SINE);
	regmap_bulk_write(hap->regmap, HAP_PTN_BASE + HAP_PTN_BRAKE_AMP_REG,
			  brake_pat, sizeof(brake_pat));

	hap_update_bits(hap, HAP_CFG_BASE, HAP_CFG_AUTORES_CFG_REG,
			AUTORES_EN_BIT, AUTORES_EN_BIT);

	hap_write(hap, HAP_CFG_BASE, HAP_CFG_VMAX_REG, hap->vmax_mv / VMAX_STEP_MV);
	hap_write(hap, HAP_CFG_BASE, HAP_CFG_EN_CTL_REG, HAPTICS_EN_BIT);

	dev_info(hap->dev, "PM8350B HAP520 initialized: vmax=%umV t_lra=%uus\n",
		 hap->vmax_mv, tlra_cur * TLRA_STEP_US);
	return 0;
}

static int mondrian_haptics_probe(struct platform_device *pdev)
{
	struct mondrian_haptics *hap;
	struct regmap *regmap;
	u32 val_uv = 0, lra_us = 0;
	int ret;

	regmap = dev_get_regmap(pdev->dev.parent, NULL);
	if (!regmap)
		return -EPROBE_DEFER;

	hap = devm_kzalloc(&pdev->dev, sizeof(*hap), GFP_KERNEL);
	if (!hap)
		return -ENOMEM;

	hap->dev = &pdev->dev;
	hap->regmap = regmap;
	hap->vmax_mv = DEFAULT_VMAX_MV;
	hap->lra_period_us = DEFAULT_LRA_PERIOD_US;
	hap->default_amp = 0xff;

	if (!of_property_read_u32(pdev->dev.of_node, "qcom,vmax-microvolt", &val_uv))
		hap->vmax_mv = clamp_t(u32, val_uv / 1000, MIN_VMAX_MV, MAX_SAFE_VMAX_MV);
	if (!of_property_read_u32(pdev->dev.of_node, "qcom,lra-period-us", &lra_us) &&
	    lra_us >= 3000 && lra_us <= 10000)
		hap->lra_period_us = lra_us;

	mutex_init(&hap->lock);
	INIT_WORK(&hap->play_work, hap_play_work_fn);
	INIT_DELAYED_WORK(&hap->stop_work, hap_stop_work_fn);
	platform_set_drvdata(pdev, hap);

	mutex_lock(&hap->lock);
	ret = hap_hw_init(hap);
	mutex_unlock(&hap->lock);
	if (ret)
		return ret;

	hap->input = devm_input_allocate_device(&pdev->dev);
	if (!hap->input)
		return -ENOMEM;

	hap->input->name = "pm8350b-haptics";
	hap->input->id.bustype = BUS_HOST;
	hap->input->close = hap_input_close;
	input_set_drvdata(hap->input, hap);
	input_set_capability(hap->input, EV_FF, FF_RUMBLE);
	input_set_capability(hap->input, EV_FF, FF_CONSTANT);
	input_set_capability(hap->input, EV_FF, FF_PERIODIC);

	ret = input_ff_create_memless(hap->input, NULL, hap_ff_play);
	if (ret)
		return ret;

	return input_register_device(hap->input);
}

static void mondrian_haptics_remove(struct platform_device *pdev)
{
	struct mondrian_haptics *hap = platform_get_drvdata(pdev);

	WRITE_ONCE(hap->pending_amp, 0);
	cancel_work_sync(&hap->play_work);
	cancel_delayed_work_sync(&hap->stop_work);
	mutex_lock(&hap->lock);
	hap_hw_stop_locked(hap);
	mutex_unlock(&hap->lock);
}

static void mondrian_haptics_shutdown(struct platform_device *pdev)
{
	struct mondrian_haptics *hap = platform_get_drvdata(pdev);

	if (!hap)
		return;
	WRITE_ONCE(hap->pending_amp, 0);
	cancel_work_sync(&hap->play_work);
	cancel_delayed_work_sync(&hap->stop_work);
	mutex_lock(&hap->lock);
	hap_hw_stop_locked(hap);
	mutex_unlock(&hap->lock);
}

static const struct of_device_id mondrian_haptics_of_match[] = {
	{ .compatible = "qcom,pm8350b-hv-haptics" },
	{ }
};
MODULE_DEVICE_TABLE(of, mondrian_haptics_of_match);

static struct platform_driver mondrian_haptics_driver = {
	.driver = {
		.name = "mondrian-pm8350b-haptics",
		.of_match_table = mondrian_haptics_of_match,
		.dev_groups = mondrian_haptics_groups,
	},
	.probe = mondrian_haptics_probe,
	.remove = mondrian_haptics_remove,
	.shutdown = mondrian_haptics_shutdown,
};
module_platform_driver(mondrian_haptics_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Qualcomm PM8350B HAP520 HV-Haptics driver for Xiaomi Redmi K60");
