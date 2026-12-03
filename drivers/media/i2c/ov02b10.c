// SPDX-License-Identifier: GPL-2.0-only
/* OmniVision OV02B10 macro camera on the Xiaomi Redmi K60. */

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

#define OV02B10_FIRMWARE		"qcom/mondrian/ov02b10-1600x1200.bin"
#define OV02B10_FW_MAGIC		"OV02B10"
#define OV02B10_FW_HEADER_SIZE		12
#define OV02B10_FW_WRITE_SIZE		4
#define OV02B10_RESET_DELAY_US		5000

#define OV02B10_MCLK			19200000
#define OV02B10_LINK_FREQ		336000000LL
#define OV02B10_PIXEL_RATE		67200000LL
#define OV02B10_WIDTH			1600
#define OV02B10_HEIGHT			1200
/* The mode descriptor counts groups of four pixel clocks per line. */
#define OV02B10_HTS			1792
#define OV02B10_VTS			1238
#define OV02B10_MBUS_CODE		MEDIA_BUS_FMT_SBGGR10_1X10

#define OV02B10_CHIP_ID			0x002b
#define OV02B10_REG_ID_HI		CCI_REG8(0x02)
#define OV02B10_REG_ID_LO		CCI_REG8(0x03)
#define OV02B10_PAGE_SELECT		0xfd
#define OV02B10_SW_RESET		0xfc

#define OV02B10_PAGE_EXPOSURE		1
#define OV02B10_REG_EXPOSURE_HI		CCI_REG8(0x0e)
#define OV02B10_REG_EXPOSURE_LO		CCI_REG8(0x0f)
#define OV02B10_REG_ANALOGUE_GAIN	CCI_REG8(0x22)
#define OV02B10_REG_APPLY_CONTROLS	CCI_REG8(0xfe)
#define OV02B10_APPLY_CONTROLS		0x02
#define OV02B10_EXPOSURE_MIN		4
#define OV02B10_EXPOSURE_MARGIN		7
#define OV02B10_EXPOSURE_DEFAULT	0x021a
#define OV02B10_GAIN_MIN		0x10
#define OV02B10_GAIN_MAX		0xf8

#define OV02B10_PAGE_MIPI		3
#define OV02B10_MIPI_STREAM_GATE	0xc2

static const s64 ov02b10_link_frequencies[] = { OV02B10_LINK_FREQ };

struct ov02b10 {
	struct device *dev;
	struct regmap *regmap;
	struct clk *mclk;
	struct gpio_desc *reset;
	struct regulator *dovdd;
	struct regulator *avdd;
	struct v4l2_mbus_config_mipi_csi2 csi2;
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_ctrl *ae[2];
	bool streaming;
};

static inline struct ov02b10 *to_ov02b10(struct v4l2_subdev *sd)
{
	return container_of(sd, struct ov02b10, sd);
}

static int ov02b10_power_on(struct device *dev)
{
	struct ov02b10 *sensor = to_ov02b10(dev_get_drvdata(dev));
	int ret;

	/* Follow the Mondrian module's reset, rail and MCLK sequence. */
	gpiod_set_value_cansleep(sensor->reset, 1);
	fsleep(1000);

	ret = regulator_enable(sensor->dovdd);
	if (ret)
		return ret;
	fsleep(1000);

	ret = regulator_enable(sensor->avdd);
	if (ret)
		goto disable_dovdd;
	fsleep(10000);

	gpiod_set_value_cansleep(sensor->reset, 0);
	ret = clk_prepare_enable(sensor->mclk);
	if (ret)
		goto assert_reset;
	fsleep(10000);

	return 0;

assert_reset:
	gpiod_set_value_cansleep(sensor->reset, 1);
	fsleep(1000);
	regulator_disable(sensor->avdd);
	fsleep(1000);
disable_dovdd:
	regulator_disable(sensor->dovdd);
	fsleep(2000);
	return ret;
}

static int ov02b10_power_off(struct device *dev)
{
	struct ov02b10 *sensor = to_ov02b10(dev_get_drvdata(dev));

	clk_disable_unprepare(sensor->mclk);
	fsleep(5000);
	gpiod_set_value_cansleep(sensor->reset, 1);
	fsleep(1000);
	regulator_disable(sensor->avdd);
	fsleep(1000);
	regulator_disable(sensor->dovdd);
	fsleep(2000);
	return 0;
}

static int ov02b10_write_tables(struct ov02b10 *sensor)
{
	const struct firmware *fw;
	const u8 *write;
	unsigned int init_count, mode_count, i;
	u8 page = 0;
	int ret;

	ret = request_firmware_direct(&fw, OV02B10_FIRMWARE, sensor->dev);
	if (ret)
		return ret;

	ret = -EINVAL;
	if (fw->size < OV02B10_FW_HEADER_SIZE ||
	    memcmp(fw->data, OV02B10_FW_MAGIC, sizeof(OV02B10_FW_MAGIC)))
		goto release;

	/* Little-endian counts, followed by (u8 reg, u8 val, le16 delay_us). */
	init_count = get_unaligned_le16(fw->data + 8);
	mode_count = get_unaligned_le16(fw->data + 10);
	if (!init_count || !mode_count ||
	    fw->size != OV02B10_FW_HEADER_SIZE +
			(init_count + mode_count) * OV02B10_FW_WRITE_SIZE)
		goto release;

	write = fw->data + OV02B10_FW_HEADER_SIZE;
	if (write[0] != OV02B10_SW_RESET || write[1] != 1 ||
	    get_unaligned_le16(write + 2) != OV02B10_RESET_DELAY_US)
		goto release;

	for (i = 0; i < init_count + mode_count; i++, write += OV02B10_FW_WRITE_SIZE) {
		u16 delay = get_unaligned_le16(write + 2);
		u8 reg = write[0];
		u8 value = write[1];

		if (delay > OV02B10_RESET_DELAY_US ||
		    (page == OV02B10_PAGE_MIPI && reg == OV02B10_MIPI_STREAM_GATE)) {
			ret = -EINVAL;
			goto release;
		}

		ret = cci_write(sensor->regmap, CCI_REG8(reg), value, NULL);
		if (ret)
			goto release;
		if (reg == OV02B10_PAGE_SELECT)
			page = value;
		if (delay)
			fsleep(delay);
	}

release:
	release_firmware(fw);
	return ret;
}

static int ov02b10_set_mipi_stream(struct ov02b10 *sensor, bool enable)
{
	int ret = 0;

	cci_write(sensor->regmap, CCI_REG8(OV02B10_PAGE_SELECT), OV02B10_PAGE_MIPI, &ret);
	cci_write(sensor->regmap, CCI_REG8(OV02B10_MIPI_STREAM_GATE), enable, &ret);
	return ret;
}

static int ov02b10_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ov02b10 *sensor = container_of(ctrl->handler, struct ov02b10, ctrls);
	u32 exposure = sensor->ae[0]->val;
	int ret = 0;

	if (pm_runtime_get_if_in_use(sensor->dev) <= 0)
		return 0;

	cci_write(sensor->regmap, CCI_REG8(OV02B10_PAGE_SELECT), OV02B10_PAGE_EXPOSURE, &ret);
	cci_write(sensor->regmap, OV02B10_REG_EXPOSURE_HI, exposure >> 8, &ret);
	cci_write(sensor->regmap, OV02B10_REG_EXPOSURE_LO, exposure & 0xff, &ret);
	cci_write(sensor->regmap, OV02B10_REG_ANALOGUE_GAIN, sensor->ae[1]->val, &ret);
	cci_write(sensor->regmap, OV02B10_REG_APPLY_CONTROLS, OV02B10_APPLY_CONTROLS, &ret);

	pm_runtime_put(sensor->dev);
	return ret;
}

static const struct v4l2_ctrl_ops ov02b10_ctrl_ops = {
	.s_ctrl = ov02b10_set_ctrl,
};

static int ov02b10_init_controls(struct ov02b10 *sensor)
{
	struct v4l2_fwnode_device_properties props;
	struct v4l2_ctrl_handler *handler = &sensor->ctrls;
	struct v4l2_ctrl *ctrl;
	int ret;

	ret = v4l2_fwnode_device_parse(sensor->dev, &props);
	if (ret)
		return ret;

	ret = v4l2_ctrl_handler_init(handler, 8);
	if (ret)
		return ret;

	ctrl = v4l2_ctrl_new_int_menu(handler, NULL, V4L2_CID_LINK_FREQ, 0, 0,
				     ov02b10_link_frequencies);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	v4l2_ctrl_new_std(handler, NULL, V4L2_CID_PIXEL_RATE,
			  OV02B10_PIXEL_RATE, OV02B10_PIXEL_RATE, 1,
			  OV02B10_PIXEL_RATE);

	ctrl = v4l2_ctrl_new_std(handler, NULL, V4L2_CID_HBLANK,
				OV02B10_HTS - OV02B10_WIDTH,
				OV02B10_HTS - OV02B10_WIDTH, 1,
				OV02B10_HTS - OV02B10_WIDTH);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	ctrl = v4l2_ctrl_new_std(handler, NULL, V4L2_CID_VBLANK,
				OV02B10_VTS - OV02B10_HEIGHT,
				OV02B10_VTS - OV02B10_HEIGHT, 1,
				OV02B10_VTS - OV02B10_HEIGHT);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	sensor->ae[0] = v4l2_ctrl_new_std(handler, &ov02b10_ctrl_ops,
					 V4L2_CID_EXPOSURE, OV02B10_EXPOSURE_MIN,
					 OV02B10_VTS - OV02B10_EXPOSURE_MARGIN,
					 1, OV02B10_EXPOSURE_DEFAULT);
	sensor->ae[1] = v4l2_ctrl_new_std(handler, &ov02b10_ctrl_ops,
					 V4L2_CID_ANALOGUE_GAIN, OV02B10_GAIN_MIN,
					 OV02B10_GAIN_MAX, 1, OV02B10_GAIN_MIN);
	v4l2_ctrl_new_fwnode_properties(handler, NULL, &props);
	if (handler->error) {
		ret = handler->error;
		v4l2_ctrl_handler_free(handler);
		return ret;
	}

	v4l2_ctrl_cluster(ARRAY_SIZE(sensor->ae), sensor->ae);
	sensor->sd.ctrl_handler = handler;
	return 0;
}

static const struct v4l2_mbus_framefmt ov02b10_format = {
	.width = OV02B10_WIDTH,
	.height = OV02B10_HEIGHT,
	.code = OV02B10_MBUS_CODE,
	.field = V4L2_FIELD_NONE,
	.colorspace = V4L2_COLORSPACE_RAW,
	.quantization = V4L2_QUANTIZATION_FULL_RANGE,
	.xfer_func = V4L2_XFER_FUNC_NONE,
};

static int ov02b10_init_state(struct v4l2_subdev *sd, struct v4l2_subdev_state *state)
{
	*v4l2_subdev_state_get_format(state, 0) = ov02b10_format;
	return 0;
}

static int ov02b10_enum_mbus_code(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->pad || code->index)
		return -EINVAL;

	code->code = OV02B10_MBUS_CODE;
	return 0;
}

static int ov02b10_enum_frame_size(struct v4l2_subdev *sd,
				   struct v4l2_subdev_state *state,
				   struct v4l2_subdev_frame_size_enum *size)
{
	if (size->pad || size->index || size->code != OV02B10_MBUS_CODE)
		return -EINVAL;

	size->min_width = OV02B10_WIDTH;
	size->max_width = OV02B10_WIDTH;
	size->min_height = OV02B10_HEIGHT;
	size->max_height = OV02B10_HEIGHT;
	return 0;
}

static int ov02b10_set_format(struct v4l2_subdev *sd,
			       struct v4l2_subdev_state *state,
			       struct v4l2_subdev_format *fmt)
{
	if (fmt->pad)
		return -EINVAL;

	fmt->format = ov02b10_format;
	return 0;
}

static int ov02b10_get_selection(struct v4l2_subdev *sd,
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
			.width = OV02B10_WIDTH,
			.height = OV02B10_HEIGHT,
		};
		return 0;
	default:
		return -EINVAL;
	}
}

static int ov02b10_get_mbus_config(struct v4l2_subdev *sd, unsigned int pad,
				   struct v4l2_mbus_config *config)
{
	struct ov02b10 *sensor = to_ov02b10(sd);

	if (pad)
		return -EINVAL;

	config->type = V4L2_MBUS_CSI2_DPHY;
	config->link_freq = OV02B10_LINK_FREQ;
	config->bus.mipi_csi2 = sensor->csi2;
	return 0;
}

static int ov02b10_start_stream(struct ov02b10 *sensor)
{
	int ret;

	ret = pm_runtime_resume_and_get(sensor->dev);
	if (ret < 0)
		return ret;

	ret = ov02b10_write_tables(sensor);
	if (ret) {
		dev_err(sensor->dev, "failed to apply %s: %d\n", OV02B10_FIRMWARE, ret);
		goto power_off;
	}

	ret = __v4l2_ctrl_handler_setup(&sensor->ctrls);
	if (ret)
		goto power_off;

	ret = ov02b10_set_mipi_stream(sensor, true);
	if (!ret)
		return 0;

power_off:
	pm_runtime_put_sync(sensor->dev);
	return ret;
}

static int ov02b10_set_stream(struct v4l2_subdev *sd, int enable)
{
	struct ov02b10 *sensor = to_ov02b10(sd);
	struct v4l2_subdev_state *state;
	int ret = 0;

	state = v4l2_subdev_lock_and_get_active_state(sd);
	if (sensor->streaming == !!enable)
		goto unlock;

	if (enable) {
		ret = ov02b10_start_stream(sensor);
		if (!ret)
			sensor->streaming = true;
	} else {
		ret = ov02b10_set_mipi_stream(sensor, false);
		pm_runtime_put_sync(sensor->dev);
		sensor->streaming = false;
	}

unlock:
	v4l2_subdev_unlock_state(state);
	return ret;
}

static const struct v4l2_subdev_video_ops ov02b10_video_ops = {
	.s_stream = ov02b10_set_stream,
};

static const struct v4l2_subdev_pad_ops ov02b10_pad_ops = {
	.enum_mbus_code = ov02b10_enum_mbus_code,
	.enum_frame_size = ov02b10_enum_frame_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = ov02b10_set_format,
	.get_selection = ov02b10_get_selection,
	.get_mbus_config = ov02b10_get_mbus_config,
};

static const struct v4l2_subdev_ops ov02b10_subdev_ops = {
	.video = &ov02b10_video_ops,
	.pad = &ov02b10_pad_ops,
};

static const struct v4l2_subdev_internal_ops ov02b10_internal_ops = {
	.init_state = ov02b10_init_state,
};

static int ov02b10_parse_endpoint(struct ov02b10 *sensor)
{
	struct v4l2_fwnode_endpoint endpoint = {
		.bus_type = V4L2_MBUS_CSI2_DPHY,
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

	if (endpoint.bus.mipi_csi2.num_data_lanes != 1 ||
	    endpoint.nr_of_link_frequencies != 1 ||
	    endpoint.link_frequencies[0] != OV02B10_LINK_FREQ)
		ret = -EINVAL;
	else
		sensor->csi2 = endpoint.bus.mipi_csi2;

	v4l2_fwnode_endpoint_free(&endpoint);
	return ret;
}

static int ov02b10_identify(struct ov02b10 *sensor)
{
	u64 high, low, id;
	int ret = 0;

	cci_write(sensor->regmap, CCI_REG8(OV02B10_PAGE_SELECT), 0, &ret);
	cci_read(sensor->regmap, OV02B10_REG_ID_HI, &high, &ret);
	cci_read(sensor->regmap, OV02B10_REG_ID_LO, &low, &ret);
	if (ret)
		return dev_err_probe(sensor->dev, ret, "failed to read chip ID\n");

	id = high << 8 | low;
	if (id != OV02B10_CHIP_ID)
		return dev_err_probe(sensor->dev, -ENODEV, "unexpected chip ID %#llx\n", id);

	return 0;
}

static int ov02b10_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct ov02b10 *sensor;
	int ret;

	sensor = devm_kzalloc(dev, sizeof(*sensor), GFP_KERNEL);
	if (!sensor)
		return -ENOMEM;
	sensor->dev = dev;

	ret = ov02b10_parse_endpoint(sensor);
	if (ret)
		return dev_err_probe(dev, ret, "expected a 336 MHz single-lane CSI-2 endpoint\n");

	sensor->mclk = devm_clk_get(dev, NULL);
	if (IS_ERR(sensor->mclk))
		return dev_err_probe(dev, PTR_ERR(sensor->mclk), "failed to get MCLK\n");
	if (clk_get_rate(sensor->mclk) != OV02B10_MCLK)
		return dev_err_probe(dev, -EINVAL, "expected a 19.2 MHz MCLK\n");

	sensor->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(sensor->reset))
		return dev_err_probe(dev, PTR_ERR(sensor->reset), "failed to get reset\n");

	sensor->dovdd = devm_regulator_get(dev, "dovdd");
	if (IS_ERR(sensor->dovdd))
		return dev_err_probe(dev, PTR_ERR(sensor->dovdd), "failed to get I/O supply\n");
	sensor->avdd = devm_regulator_get(dev, "avdd");
	if (IS_ERR(sensor->avdd))
		return dev_err_probe(dev, PTR_ERR(sensor->avdd), "failed to get analogue supply\n");

	sensor->regmap = devm_cci_regmap_init_i2c(client, 8);
	if (IS_ERR(sensor->regmap))
		return dev_err_probe(dev, PTR_ERR(sensor->regmap), "failed to initialize CCI\n");

	v4l2_i2c_subdev_init(&sensor->sd, client, &ov02b10_subdev_ops);
	sensor->sd.internal_ops = &ov02b10_internal_ops;
	sensor->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	sensor->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;
	sensor->pad.flags = MEDIA_PAD_FL_SOURCE;

	ret = ov02b10_power_on(dev);
	if (ret)
		return dev_err_probe(dev, ret, "failed to power on\n");

	ret = ov02b10_identify(sensor);
	if (ret)
		goto power_off;

	ret = ov02b10_init_controls(sensor);
	if (ret)
		goto power_off;

	ret = media_entity_pads_init(&sensor->sd.entity, 1, &sensor->pad);
	if (ret)
		goto free_controls;

	sensor->sd.state_lock = sensor->ctrls.lock;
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
	v4l2_ctrl_handler_free(&sensor->ctrls);
power_off:
	ov02b10_power_off(dev);
	return ret;
}

static void ov02b10_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct ov02b10 *sensor = to_ov02b10(sd);
	struct device *dev = &client->dev;

	v4l2_async_unregister_subdev(sd);
	v4l2_subdev_cleanup(sd);
	media_entity_cleanup(&sd->entity);
	v4l2_ctrl_handler_free(&sensor->ctrls);

	pm_runtime_disable(dev);
	if (!pm_runtime_status_suspended(dev))
		ov02b10_power_off(dev);
	pm_runtime_set_suspended(dev);
}

static DEFINE_RUNTIME_DEV_PM_OPS(ov02b10_pm_ops, ov02b10_power_off,
				 ov02b10_power_on, NULL);

static const struct of_device_id ov02b10_of_match[] = {
	{ .compatible = "ovti,ov02b10" },
	{ }
};
MODULE_DEVICE_TABLE(of, ov02b10_of_match);

static struct i2c_driver ov02b10_driver = {
	.driver = {
		.name = "ov02b10",
		.of_match_table = ov02b10_of_match,
		.pm = pm_ptr(&ov02b10_pm_ops),
	},
	.probe = ov02b10_probe,
	.remove = ov02b10_remove,
};
module_i2c_driver(ov02b10_driver);

MODULE_DESCRIPTION("OmniVision OV02B10 image sensor driver");
MODULE_FIRMWARE(OV02B10_FIRMWARE);
MODULE_LICENSE("GPL");
