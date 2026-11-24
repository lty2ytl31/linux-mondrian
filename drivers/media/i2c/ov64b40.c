// SPDX-License-Identifier: GPL-2.0-only
/*
 * OmniVision OV64B40 sensor driver for the Redmi K60 C-PHY module.
 *
 * The sensor's operating mode is provided as a firmware register sequence.
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/unaligned.h>
#include <media/v4l2-cci.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fwnode.h>
#include <media/v4l2-subdev.h>

#define OV64B40_FIRMWARE			"qcom/mondrian/ov64b40-4624x3472.bin"
#define OV64B40_FW_MAGIC			"OV64B40"
#define OV64B40_FW_HEADER_SIZE			12
#define OV64B40_FW_REG_SIZE			3

#define OV64B40_MCLK				19200000
#define OV64B40_LINK_FREQ			840000000LL
#define OV64B40_PIXEL_RATE			1152000000LL

#define OV64B40_NATIVE_WIDTH			9248
#define OV64B40_NATIVE_HEIGHT			6944
#define OV64B40_WIDTH				4624
#define OV64B40_HEIGHT				3472
/* The sensor's line length register counts groups of ten pixel clocks. */
#define OV64B40_HTS				10560
#define OV64B40_VTS				3628
#define OV64B40_MBUS_CODE			MEDIA_BUS_FMT_SBGGR10_1X10

#define OV64B40_CHIP_ID				0x5664
#define OV64B40_REG_CHIP_ID			CCI_REG16(0x300a)
#define OV64B40_REG_MODE_SELECT			CCI_REG8(0x0100)
#define OV64B40_MODE_STANDBY			0
#define OV64B40_MODE_STREAMING			1
#define OV64B40_SW_RESET			0x0103

#define OV64B40_REG_EXPOSURE			CCI_REG24(0x3500)
#define OV64B40_EXPOSURE_MIN			8
#define OV64B40_EXPOSURE_MARGIN			30
#define OV64B40_EXPOSURE_DEFAULT		3584
#define OV64B40_REG_ANALOGUE_GAIN		CCI_REG16(0x3508)
#define OV64B40_GAIN_MIN			0x0100
#define OV64B40_GAIN_MAX			0x0ff0

#define OV64B40_REG_GROUP_HOLD			CCI_REG8(0x3208)
#define OV64B40_GROUP_START			0x00
#define OV64B40_GROUP_END			0x10
#define OV64B40_GROUP_LAUNCH			0xa0

/* Companion DW9800V voice-coil actuator on the same CCI I2C bus. */
#define DW9800V_I2C_ADDR			0x0c
#define DW9800V_REG_CONTROL			0x02
#define DW9800V_CTRL_ACTIVE			0x00
#define DW9800V_CTRL_POWER_DOWN			0x01
#define DW9800V_CTRL_RING_EN			0x02
#define DW9800V_REG_VCM_MSB			0x03
#define DW9800V_REG_VCM_LSB			0x04
#define DW9800V_REG_MODE			0x06
#define DW9800V_MODE_SAC3			0x40
#define DW9800V_REG_PRESC			0x07
#define DW9800V_PRESC_MONDRIAN			0x06
#define DW9800V_FOCUS_MAX			1023
#define DW9800V_FOCUS_DEFAULT			380
#define DW9800V_PARK_STEP			64

static const s64 ov64b40_link_freq_menu[] = { OV64B40_LINK_FREQ };

/* Supply order matches the Mondrian module's power sequence. */
static const char * const ov64b40_supply_names[] = {
	"avdd2",
	"dovdd",
	"avdd",
	"dvdd",
};

struct ov64b40 {
	struct device *dev;
	struct regmap *regmap;
	struct i2c_client *vcm;
	struct clk *mclk;
	struct gpio_desc *reset;
	struct regulator_bulk_data supplies[ARRAY_SIZE(ov64b40_supply_names)];
	struct v4l2_mbus_config_mipi_csi2 csi2;
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct v4l2_ctrl_handler ctrl_handler;
	struct v4l2_ctrl *ae_ctrls[2];
	struct v4l2_ctrl *focus_ctrl;
	u16 focus_pos;
	bool streaming;
};

static inline struct ov64b40 *to_ov64b40(struct v4l2_subdev *sd)
{
	return container_of(sd, struct ov64b40, sd);
}

static int ov64b40_vcm_write(struct i2c_client *vcm, u8 reg, u8 val)
{
	u8 buf[2] = { reg, val };
	int ret;

	ret = i2c_master_send(vcm, buf, sizeof(buf));
	return ret < 0 ? ret : 0;
}

static int ov64b40_vcm_set_pos(struct ov64b40 *sensor, u16 pos)
{
	int ret;

	if (!sensor->vcm)
		return 0;

	if (pos > DW9800V_FOCUS_MAX)
		pos = DW9800V_FOCUS_MAX;

	ret = ov64b40_vcm_write(sensor->vcm, DW9800V_REG_VCM_MSB,
				(pos >> 8) & 0x03);
	if (ret)
		return ret;

	return ov64b40_vcm_write(sensor->vcm, DW9800V_REG_VCM_LSB, pos & 0xff);
}

static void ov64b40_vcm_init(struct ov64b40 *sensor)
{
	int ret;

	if (!sensor->vcm)
		return;

	ret = ov64b40_vcm_write(sensor->vcm, DW9800V_REG_CONTROL,
				DW9800V_CTRL_ACTIVE);
	if (ret)
		goto err;
	fsleep(1000);

	ret = ov64b40_vcm_write(sensor->vcm, DW9800V_REG_CONTROL,
				DW9800V_CTRL_RING_EN);
	if (ret)
		goto err;
	ret = ov64b40_vcm_write(sensor->vcm, DW9800V_REG_MODE,
				DW9800V_MODE_SAC3);
	if (ret)
		goto err;
	ret = ov64b40_vcm_write(sensor->vcm, DW9800V_REG_PRESC,
				DW9800V_PRESC_MONDRIAN);
	if (ret)
		goto err;

	ret = ov64b40_vcm_set_pos(sensor, sensor->focus_pos);
	if (!ret)
		return;

err:
	dev_warn_once(sensor->dev, "DW9800V VCM init failed: %d\n", ret);
}

static void ov64b40_vcm_standby(struct ov64b40 *sensor)
{
	int pos;

	if (!sensor->vcm)
		return;

	for (pos = sensor->focus_pos; pos > 0; pos -= DW9800V_PARK_STEP) {
		if (ov64b40_vcm_set_pos(sensor, pos))
			break;
		fsleep(1000);
	}

	ov64b40_vcm_set_pos(sensor, 0);
	ov64b40_vcm_write(sensor->vcm, DW9800V_REG_CONTROL,
			  DW9800V_CTRL_POWER_DOWN);
}

static int ov64b40_power_on(struct device *dev)
{
	struct ov64b40 *sensor = to_ov64b40(dev_get_drvdata(dev));
	unsigned int i;
	int ret;

	gpiod_set_value_cansleep(sensor->reset, 1);
	fsleep(1000);

	ret = clk_prepare_enable(sensor->mclk);
	if (ret)
		return ret;

	fsleep(1000);
	for (i = 0; i < ARRAY_SIZE(sensor->supplies); i++) {
		ret = regulator_enable(sensor->supplies[i].consumer);
		if (ret)
			goto disable_supplies;
	}

	fsleep(1000);
	gpiod_set_value_cansleep(sensor->reset, 0);
	fsleep(5000);
	ov64b40_vcm_init(sensor);
	return 0;

disable_supplies:
	while (i)
		regulator_disable(sensor->supplies[--i].consumer);
	clk_disable_unprepare(sensor->mclk);

	return ret;
}

static int ov64b40_power_off(struct device *dev)
{
	struct ov64b40 *sensor = to_ov64b40(dev_get_drvdata(dev));
	unsigned int i = ARRAY_SIZE(sensor->supplies);

	ov64b40_vcm_standby(sensor);
	gpiod_set_value_cansleep(sensor->reset, 1);
	fsleep(2000);
	while (i)
		regulator_disable(sensor->supplies[--i].consumer);
	fsleep(1000);
	clk_disable_unprepare(sensor->mclk);

	return 0;
}

static int ov64b40_write_tables(struct ov64b40 *sensor)
{
	const struct firmware *fw;
	const u8 *reg;
	unsigned int init_count, mode_count, i;
	int ret;

	ret = request_firmware_direct(&fw, OV64B40_FIRMWARE, sensor->dev);
	if (ret)
		return ret;

	ret = -EINVAL;
	if (fw->size < OV64B40_FW_HEADER_SIZE ||
	    memcmp(fw->data, OV64B40_FW_MAGIC, sizeof(OV64B40_FW_MAGIC)))
		goto out;

	init_count = get_unaligned_le16(fw->data + 8);
	mode_count = get_unaligned_le16(fw->data + 10);
	if (!init_count || !mode_count ||
	    fw->size != OV64B40_FW_HEADER_SIZE +
			(init_count + mode_count) * OV64B40_FW_REG_SIZE)
		goto out;

	reg = fw->data + OV64B40_FW_HEADER_SIZE;
	if (get_unaligned_le16(reg) != OV64B40_SW_RESET || reg[2] != 1)
		goto out;

	for (i = 0; i < init_count + mode_count; i++, reg += OV64B40_FW_REG_SIZE) {
		u16 address = get_unaligned_le16(reg);

		if (address == CCI_REG_ADDR(OV64B40_REG_MODE_SELECT)) {
			ret = -EINVAL;
			goto out;
		}

		ret = cci_write(sensor->regmap, CCI_REG8(address), reg[2], NULL);
		if (ret)
			goto out;
		if (address == OV64B40_SW_RESET)
			fsleep(5000);
	}

out:
	release_firmware(fw);
	return ret;
}

static int ov64b40_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ov64b40 *sensor = container_of(ctrl->handler, struct ov64b40,
					     ctrl_handler);
	int release_ret = 0;
	int ret;

	ret = pm_runtime_get_if_in_use(sensor->dev);
	if (ret <= 0)
		return ret < 0 ? ret : 0;

	ret = cci_write(sensor->regmap, OV64B40_REG_GROUP_HOLD,
			OV64B40_GROUP_START, NULL);
	if (ret)
		goto out;

	cci_write(sensor->regmap, OV64B40_REG_EXPOSURE,
		  sensor->ae_ctrls[0]->val, &ret);
	cci_write(sensor->regmap, OV64B40_REG_ANALOGUE_GAIN,
		  sensor->ae_ctrls[1]->val, &ret);
	cci_write(sensor->regmap, OV64B40_REG_GROUP_HOLD,
		  OV64B40_GROUP_END, &release_ret);
	cci_write(sensor->regmap, OV64B40_REG_GROUP_HOLD,
		  OV64B40_GROUP_LAUNCH, &release_ret);

out:
	pm_runtime_put(sensor->dev);
	return ret ?: release_ret;
}

static const struct v4l2_ctrl_ops ov64b40_ctrl_ops = {
	.s_ctrl = ov64b40_set_ctrl,
};

static int ov64b40_set_vcm_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ov64b40 *sensor = container_of(ctrl->handler, struct ov64b40,
					     ctrl_handler);
	int ret;

	if (ctrl->id != V4L2_CID_FOCUS_ABSOLUTE)
		return -EINVAL;

	sensor->focus_pos = ctrl->val;
	ret = pm_runtime_get_if_in_use(sensor->dev);
	if (ret <= 0)
		return ret < 0 ? ret : 0;

	ret = ov64b40_vcm_set_pos(sensor, sensor->focus_pos);
	pm_runtime_put(sensor->dev);
	return ret;
}

static const struct v4l2_ctrl_ops ov64b40_vcm_ctrl_ops = {
	.s_ctrl = ov64b40_set_vcm_ctrl,
};

static int ov64b40_init_controls(struct ov64b40 *sensor)
{
	struct v4l2_ctrl_handler *handler = &sensor->ctrl_handler;
	struct v4l2_fwnode_device_properties props;
	struct v4l2_ctrl *ctrl;
	int ret;

	ret = v4l2_fwnode_device_parse(sensor->dev, &props);
	if (ret)
		return ret;

	ret = v4l2_ctrl_handler_init(handler, 9);
	if (ret)
		return ret;

	ctrl = v4l2_ctrl_new_int_menu(handler, NULL, V4L2_CID_LINK_FREQ, 0, 0,
				     ov64b40_link_freq_menu);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	v4l2_ctrl_new_std(handler, NULL, V4L2_CID_PIXEL_RATE,
			  OV64B40_PIXEL_RATE, OV64B40_PIXEL_RATE, 1,
			  OV64B40_PIXEL_RATE);

	ctrl = v4l2_ctrl_new_std(handler, NULL, V4L2_CID_HBLANK,
				OV64B40_HTS - OV64B40_WIDTH,
				OV64B40_HTS - OV64B40_WIDTH, 1,
				OV64B40_HTS - OV64B40_WIDTH);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	ctrl = v4l2_ctrl_new_std(handler, NULL, V4L2_CID_VBLANK,
				OV64B40_VTS - OV64B40_HEIGHT,
				OV64B40_VTS - OV64B40_HEIGHT, 1,
				OV64B40_VTS - OV64B40_HEIGHT);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	sensor->ae_ctrls[0] =
		v4l2_ctrl_new_std(handler, &ov64b40_ctrl_ops, V4L2_CID_EXPOSURE,
				  OV64B40_EXPOSURE_MIN,
				  OV64B40_VTS - OV64B40_EXPOSURE_MARGIN, 2,
				  OV64B40_EXPOSURE_DEFAULT);
	sensor->ae_ctrls[1] =
		v4l2_ctrl_new_std(handler, &ov64b40_ctrl_ops, V4L2_CID_ANALOGUE_GAIN,
				  OV64B40_GAIN_MIN, OV64B40_GAIN_MAX, 2,
				  OV64B40_GAIN_MIN);

	if (sensor->vcm)
		sensor->focus_ctrl =
			v4l2_ctrl_new_std(handler, &ov64b40_vcm_ctrl_ops,
					  V4L2_CID_FOCUS_ABSOLUTE,
					  0, DW9800V_FOCUS_MAX, 1,
					  DW9800V_FOCUS_DEFAULT);

	v4l2_ctrl_new_fwnode_properties(handler, NULL, &props);

	if (handler->error) {
		ret = handler->error;
		v4l2_ctrl_handler_free(handler);
		return ret;
	}

	v4l2_ctrl_cluster(ARRAY_SIZE(sensor->ae_ctrls), sensor->ae_ctrls);
	sensor->sd.ctrl_handler = handler;

	return 0;
}

static const struct v4l2_mbus_framefmt ov64b40_format = {
	.width = OV64B40_WIDTH,
	.height = OV64B40_HEIGHT,
	.code = OV64B40_MBUS_CODE,
	.field = V4L2_FIELD_NONE,
	.colorspace = V4L2_COLORSPACE_RAW,
	.quantization = V4L2_QUANTIZATION_FULL_RANGE,
	.xfer_func = V4L2_XFER_FUNC_NONE,
};

static int ov64b40_init_state(struct v4l2_subdev *sd,
			      struct v4l2_subdev_state *state)
{
	*v4l2_subdev_state_get_format(state, 0) = ov64b40_format;
	return 0;
}

static int ov64b40_enum_mbus_code(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->pad || code->index)
		return -EINVAL;

	code->code = OV64B40_MBUS_CODE;
	return 0;
}

static int ov64b40_enum_frame_size(struct v4l2_subdev *sd,
				   struct v4l2_subdev_state *state,
				   struct v4l2_subdev_frame_size_enum *size)
{
	if (size->pad || size->index || size->code != OV64B40_MBUS_CODE)
		return -EINVAL;

	size->min_width = OV64B40_WIDTH;
	size->max_width = OV64B40_WIDTH;
	size->min_height = OV64B40_HEIGHT;
	size->max_height = OV64B40_HEIGHT;
	return 0;
}

static int ov64b40_set_format(struct v4l2_subdev *sd,
			       struct v4l2_subdev_state *state,
			       struct v4l2_subdev_format *fmt)
{
	if (fmt->pad)
		return -EINVAL;

	fmt->format = ov64b40_format;
	return 0;
}

static int ov64b40_get_selection(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  struct v4l2_subdev_selection *sel)
{
	if (sel->pad)
		return -EINVAL;

	switch (sel->target) {
	case V4L2_SEL_TGT_NATIVE_SIZE:
	case V4L2_SEL_TGT_CROP_BOUNDS:
	case V4L2_SEL_TGT_CROP_DEFAULT:
	case V4L2_SEL_TGT_CROP:
		sel->r = (struct v4l2_rect) {
			.width = OV64B40_NATIVE_WIDTH,
			.height = OV64B40_NATIVE_HEIGHT,
		};
		return 0;
	default:
		return -EINVAL;
	}
}

static int ov64b40_get_mbus_config(struct v4l2_subdev *sd, unsigned int pad,
				    struct v4l2_mbus_config *config)
{
	struct ov64b40 *sensor = to_ov64b40(sd);

	if (pad)
		return -EINVAL;

	config->type = V4L2_MBUS_CSI2_CPHY;
	config->link_freq = OV64B40_LINK_FREQ;
	config->bus.mipi_csi2 = sensor->csi2;
	return 0;
}

static int ov64b40_start_stream(struct ov64b40 *sensor)
{
	int ret;

	ret = pm_runtime_resume_and_get(sensor->dev);
	if (ret < 0)
		return ret;

	ret = ov64b40_write_tables(sensor);
	if (ret) {
		dev_err(sensor->dev, "failed to apply %s: %d\n", OV64B40_FIRMWARE, ret);
		goto power_off;
	}

	ret = __v4l2_ctrl_handler_setup(&sensor->ctrl_handler);
	if (ret)
		goto power_off;

	ret = cci_write(sensor->regmap, OV64B40_REG_MODE_SELECT,
			OV64B40_MODE_STREAMING, NULL);
	if (!ret)
		return 0;

power_off:
	pm_runtime_put_sync(sensor->dev);
	return ret;
}

static int ov64b40_set_stream(struct v4l2_subdev *sd, int enable)
{
	struct ov64b40 *sensor = to_ov64b40(sd);
	struct v4l2_subdev_state *state;
	int ret = 0;

	state = v4l2_subdev_lock_and_get_active_state(sd);
	if (sensor->streaming == !!enable)
		goto unlock;

	if (enable) {
		ret = ov64b40_start_stream(sensor);
		if (ret)
			goto unlock;
	} else {
		ret = cci_write(sensor->regmap, OV64B40_REG_MODE_SELECT,
				OV64B40_MODE_STANDBY, NULL);
		pm_runtime_put(sensor->dev);
	}

	sensor->streaming = !!enable;

unlock:
	v4l2_subdev_unlock_state(state);
	return ret;
}

static const struct v4l2_subdev_video_ops ov64b40_video_ops = {
	.s_stream = ov64b40_set_stream,
};

static const struct v4l2_subdev_pad_ops ov64b40_pad_ops = {
	.enum_mbus_code = ov64b40_enum_mbus_code,
	.enum_frame_size = ov64b40_enum_frame_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = ov64b40_set_format,
	.get_selection = ov64b40_get_selection,
	.get_mbus_config = ov64b40_get_mbus_config,
};

static const struct v4l2_subdev_ops ov64b40_subdev_ops = {
	.video = &ov64b40_video_ops,
	.pad = &ov64b40_pad_ops,
};

static const struct v4l2_subdev_internal_ops ov64b40_internal_ops = {
	.init_state = ov64b40_init_state,
};

static int ov64b40_parse_endpoint(struct ov64b40 *sensor)
{
	struct v4l2_fwnode_endpoint endpoint = {
		.bus_type = V4L2_MBUS_CSI2_CPHY,
	};
	struct fwnode_handle *ep;
	int ret;

	ep = fwnode_graph_get_next_endpoint(dev_fwnode(sensor->dev), NULL);
	if (!ep)
		return -ENXIO;

	ret = v4l2_fwnode_endpoint_alloc_parse(ep, &endpoint);
	fwnode_handle_put(ep);
	if (ret)
		return ret;

	if (endpoint.bus.mipi_csi2.num_data_lanes != 3 ||
	    endpoint.nr_of_link_frequencies != 1 ||
	    endpoint.link_frequencies[0] != OV64B40_LINK_FREQ)
		ret = -EINVAL;
	else
		sensor->csi2 = endpoint.bus.mipi_csi2;

	v4l2_fwnode_endpoint_free(&endpoint);

	return ret;
}

static int ov64b40_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct ov64b40 *sensor;
	unsigned int i;
	u64 chip_id;
	int ret;

	sensor = devm_kzalloc(dev, sizeof(*sensor), GFP_KERNEL);
	if (!sensor)
		return -ENOMEM;
	sensor->dev = dev;

	ret = ov64b40_parse_endpoint(sensor);
	if (ret)
		return dev_err_probe(dev, ret, "expected a three-trio 840 MHz C-PHY endpoint\n");

	sensor->mclk = devm_clk_get(dev, NULL);
	if (IS_ERR(sensor->mclk))
		return dev_err_probe(dev, PTR_ERR(sensor->mclk), "failed to get MCLK\n");
	if (clk_get_rate(sensor->mclk) != OV64B40_MCLK)
		return dev_err_probe(dev, -EINVAL, "expected a 19.2 MHz MCLK\n");

	sensor->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(sensor->reset))
		return dev_err_probe(dev, PTR_ERR(sensor->reset), "failed to get reset\n");

	for (i = 0; i < ARRAY_SIZE(sensor->supplies); i++)
		sensor->supplies[i].supply = ov64b40_supply_names[i];

	ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(sensor->supplies),
				      sensor->supplies);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get supplies\n");

	sensor->regmap = devm_cci_regmap_init_i2c(client, 16);
	if (IS_ERR(sensor->regmap))
		return dev_err_probe(dev, PTR_ERR(sensor->regmap), "failed to initialize CCI\n");

	sensor->focus_pos = DW9800V_FOCUS_DEFAULT;
	sensor->vcm = devm_i2c_new_dummy_device(dev, client->adapter,
						DW9800V_I2C_ADDR);
	if (IS_ERR(sensor->vcm)) {
		dev_warn(dev, "DW9800V VCM unavailable: %ld\n",
			 PTR_ERR(sensor->vcm));
		sensor->vcm = NULL;
	}

	v4l2_i2c_subdev_init(&sensor->sd, client, &ov64b40_subdev_ops);
	sensor->sd.internal_ops = &ov64b40_internal_ops;
	sensor->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	sensor->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;

	ret = ov64b40_power_on(dev);
	if (ret)
		return dev_err_probe(dev, ret, "failed to power on\n");

	ret = cci_read(sensor->regmap, OV64B40_REG_CHIP_ID, &chip_id, NULL);
	if (ret) {
		dev_err_probe(dev, ret, "failed to read chip ID\n");
		goto power_off;
	}

	if (chip_id != OV64B40_CHIP_ID) {
		ret = dev_err_probe(dev, -ENODEV, "unexpected chip ID %#llx\n", chip_id);
		goto power_off;
	}

	ret = ov64b40_init_controls(sensor);
	if (ret)
		goto power_off;

	sensor->pad.flags = MEDIA_PAD_FL_SOURCE;
	ret = media_entity_pads_init(&sensor->sd.entity, 1, &sensor->pad);
	if (ret)
		goto free_controls;

	sensor->sd.state_lock = sensor->ctrl_handler.lock;
	ret = v4l2_subdev_init_finalize(&sensor->sd);
	if (ret)
		goto cleanup_entity;

	pm_runtime_set_active(dev);
	pm_runtime_enable(dev);

	ret = v4l2_async_register_subdev_sensor(&sensor->sd);
	if (ret)
		goto cleanup_subdev;

	pm_runtime_idle(dev);
	return 0;

cleanup_subdev:
	pm_runtime_disable(dev);
	pm_runtime_set_suspended(dev);
	v4l2_subdev_cleanup(&sensor->sd);
cleanup_entity:
	media_entity_cleanup(&sensor->sd.entity);
free_controls:
	v4l2_ctrl_handler_free(&sensor->ctrl_handler);
power_off:
	ov64b40_power_off(dev);
	return ret;
}

static void ov64b40_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct ov64b40 *sensor = to_ov64b40(sd);
	struct device *dev = &client->dev;

	v4l2_async_unregister_subdev(sd);
	v4l2_subdev_cleanup(sd);
	media_entity_cleanup(&sd->entity);
	v4l2_ctrl_handler_free(&sensor->ctrl_handler);

	pm_runtime_disable(dev);
	if (!pm_runtime_status_suspended(dev))
		ov64b40_power_off(dev);
	pm_runtime_set_suspended(dev);
}

static DEFINE_RUNTIME_DEV_PM_OPS(ov64b40_pm_ops, ov64b40_power_off,
				 ov64b40_power_on, NULL);

static const struct of_device_id ov64b40_of_match[] = {
	{ .compatible = "ovti,ov64b40" },
	{ }
};
MODULE_DEVICE_TABLE(of, ov64b40_of_match);

static struct i2c_driver ov64b40_driver = {
	.driver = {
		.name = "ov64b40",
		.of_match_table = ov64b40_of_match,
		.pm = pm_ptr(&ov64b40_pm_ops),
	},
	.probe = ov64b40_probe,
	.remove = ov64b40_remove,
};
module_i2c_driver(ov64b40_driver);

MODULE_DESCRIPTION("OmniVision OV64B40 image sensor driver");
MODULE_FIRMWARE(OV64B40_FIRMWARE);
MODULE_LICENSE("GPL");
