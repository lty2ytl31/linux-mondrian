// SPDX-License-Identifier: GPL-2.0-only
/*
 * Willsemi WL2866D 4-channel Camera PMIC LDO Regulator Driver
 *
 * Copyright (C) 2026 Redmi K60 Mainline Port
 */

#include <linux/delay.h>
#include <linux/err.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>

#define WL2866D_REG_CHIP_REV		0x00
#define WL2866D_REG_LDO_ILIMIT		0x01
#define WL2866D_REG_DISCHARGE		0x02
#define WL2866D_REG_DVDD1_VOUT		0x03
#define WL2866D_REG_DVDD2_VOUT		0x04
#define WL2866D_REG_AVDD1_VOUT		0x05
#define WL2866D_REG_AVDD2_VOUT		0x06
#define WL2866D_REG_LDO_EN		0x0e
#define WL2866D_REG_MAX			0x0f

#define WL2866D_DISCHARGE_ENABLE_ALL	0x8f

#define WL2866D_DVDD_MIN_UV		600000
#define WL2866D_DVDD_STEP_UV		6000
#define WL2866D_AVDD_MIN_UV		1200000
#define WL2866D_AVDD_STEP_UV		12500
#define WL2866D_N_VOLTAGES		256

enum wl2866d_regulators {
	WL2866D_DVDD1 = 0,
	WL2866D_DVDD2,
	WL2866D_AVDD1,
	WL2866D_AVDD2,
	WL2866D_MAX_REGULATORS,
};

static const struct regmap_config wl2866d_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = WL2866D_REG_MAX,
};

static const struct regulator_ops wl2866d_regulator_ops = {
	.enable = regulator_enable_regmap,
	.disable = regulator_disable_regmap,
	.is_enabled = regulator_is_enabled_regmap,
	.list_voltage = regulator_list_voltage_linear,
	.map_voltage = regulator_map_voltage_linear,
	.get_voltage_sel = regulator_get_voltage_sel_regmap,
	.set_voltage_sel = regulator_set_voltage_sel_regmap,
};

#define WL2866D_DESC(_id, _name, _supply, _vreg, _enbit, _min_uv, _step_uv) \
	[WL2866D_##_id] = {						\
		.name = #_name,						\
		.supply_name = _supply,					\
		.of_match = of_match_ptr(#_name),			\
		.regulators_node = of_match_ptr("regulators"),		\
		.id = WL2866D_##_id,					\
		.type = REGULATOR_VOLTAGE,				\
		.owner = THIS_MODULE,					\
		.ops = &wl2866d_regulator_ops,				\
		.n_voltages = WL2866D_N_VOLTAGES,			\
		.min_uV = _min_uv,					\
		.uV_step = _step_uv,					\
		.vsel_reg = _vreg,					\
		.vsel_mask = 0xff,					\
		.enable_reg = WL2866D_REG_LDO_EN,			\
		.enable_mask = BIT(_enbit),				\
		.enable_time = 200,					\
	}

static const struct regulator_desc wl2866d_regulators[WL2866D_MAX_REGULATORS] = {
	WL2866D_DESC(DVDD1, dvdd1, "vin1", WL2866D_REG_DVDD1_VOUT, 0,
		     WL2866D_DVDD_MIN_UV, WL2866D_DVDD_STEP_UV),
	WL2866D_DESC(DVDD2, dvdd2, "vin1", WL2866D_REG_DVDD2_VOUT, 1,
		     WL2866D_DVDD_MIN_UV, WL2866D_DVDD_STEP_UV),
	WL2866D_DESC(AVDD1, avdd1, "vin2", WL2866D_REG_AVDD1_VOUT, 2,
		     WL2866D_AVDD_MIN_UV, WL2866D_AVDD_STEP_UV),
	WL2866D_DESC(AVDD2, avdd2, "vin2", WL2866D_REG_AVDD2_VOUT, 3,
		     WL2866D_AVDD_MIN_UV, WL2866D_AVDD_STEP_UV),
};

static int wl2866d_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct regulator_config config = {};
	struct gpio_desc *reset_gpio;
	struct regmap *regmap;
	unsigned int rev = 0, dvdd1_def = 0;
	int ret, i;

	ret = devm_regulator_get_enable_optional(dev, "vin1");
	if (ret < 0 && ret != -ENODEV)
		return dev_err_probe(dev, ret, "failed to enable vin1\n");

	ret = devm_regulator_get_enable_optional(dev, "vin2");
	if (ret < 0 && ret != -ENODEV)
		return dev_err_probe(dev, ret, "failed to enable vin2\n");

	reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(reset_gpio))
		return dev_err_probe(dev, PTR_ERR(reset_gpio),
				     "failed to get reset gpio\n");

	if (reset_gpio)
		usleep_range(10000, 12000);

	regmap = devm_regmap_init_i2c(client, &wl2866d_regmap_config);
	if (IS_ERR(regmap))
		return dev_err_probe(dev, PTR_ERR(regmap),
				     "failed to init regmap\n");

	ret = regmap_read(regmap, WL2866D_REG_CHIP_REV, &rev);
	if (ret)
		return dev_err_probe(dev, ret, "failed to read chip rev\n");

	ret = regmap_read(regmap, WL2866D_REG_DVDD1_VOUT, &dvdd1_def);
	if (ret)
		return dev_err_probe(dev, ret, "failed to read dvdd1 reg\n");

	dev_info(dev, "WL2866D detected (rev=0x%02x, dvdd1_def=0x%02x)\n",
		 rev, dvdd1_def);

	/* Ensure all outputs start disabled with active discharge configured */
	ret = regmap_write(regmap, WL2866D_REG_LDO_EN, 0x00);
	if (ret)
		return dev_err_probe(dev, ret, "failed to clear LDO_EN\n");

	ret = regmap_write(regmap, WL2866D_REG_DISCHARGE,
			   WL2866D_DISCHARGE_ENABLE_ALL);
	if (ret)
		return dev_err_probe(dev, ret, "failed to configure discharge\n");

	config.dev = dev;
	config.regmap = regmap;

	for (i = 0; i < WL2866D_MAX_REGULATORS; i++) {
		struct regulator_dev *rdev;

		rdev = devm_regulator_register(dev, &wl2866d_regulators[i],
					       &config);
		if (IS_ERR(rdev))
			return dev_err_probe(dev, PTR_ERR(rdev),
					     "failed to register %s\n",
					     wl2866d_regulators[i].name);
	}

	return 0;
}

static const struct of_device_id wl2866d_of_match[] = {
	{ .compatible = "willsemi,wl2866d" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, wl2866d_of_match);

static const struct i2c_device_id wl2866d_id[] = {
	{ "wl2866d" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(i2c, wl2866d_id);

static struct i2c_driver wl2866d_driver = {
	.driver = {
		.name = "wl2866d-regulator",
		.of_match_table = wl2866d_of_match,
	},
	.probe = wl2866d_probe,
	.id_table = wl2866d_id,
};
module_i2c_driver(wl2866d_driver);

MODULE_DESCRIPTION("Willsemi WL2866D Camera PMIC Regulator Driver");
MODULE_LICENSE("GPL");
