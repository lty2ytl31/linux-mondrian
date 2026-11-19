// SPDX-License-Identifier: GPL-2.0-only
/*
 * Xiaomi Redmi K60 M11A 42 02 0a panel.
 * Command sequence generated with linux-mdss-dsi-panel-driver-generator from
 * the device's downstream panel description; DSC values follow the
 * Qualcomm and Xiaomi display driver and the Diting mainline port by royka1.
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/device-id/of.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/regulator/consumer.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_bridge.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

struct m11a_42_02_0a_dsc {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct drm_dsc_config dsc;
	struct regulator_bulk_data *supplies;
	struct gpio_desc *reset_gpio;
	unsigned int refresh_rate;
};

struct m11a_bridge {
	struct drm_bridge bridge;
	struct m11a_42_02_0a_dsc *ctx;
};

static const struct regulator_bulk_data m11a_42_02_0a_dsc_supplies[] = {
	{ .supply = "vddio" },
	{ .supply = "vddd" },
	{ .supply = "vci" },
};

static int m11a_42_02_0a_power_on(struct m11a_42_02_0a_dsc *ctx)
{
	int ret;

	ret = regulator_enable(ctx->supplies[0].consumer);
	if (ret)
		return ret;
	msleep(20);
	ret = regulator_enable(ctx->supplies[1].consumer);
	if (ret)
		goto disable_vddio;
	msleep(30);
	ret = regulator_enable(ctx->supplies[2].consumer);
	if (ret)
		goto disable_vddd;
	msleep(15);
	return 0;

disable_vddd:
	regulator_disable(ctx->supplies[1].consumer);
disable_vddio:
	regulator_disable(ctx->supplies[0].consumer);
	return ret;
}

static void m11a_42_02_0a_power_off(struct m11a_42_02_0a_dsc *ctx)
{
	regulator_disable(ctx->supplies[2].consumer);
	msleep(10);
	regulator_disable(ctx->supplies[1].consumer);
	msleep(10);
	regulator_disable(ctx->supplies[0].consumer);
	msleep(10);
}

static inline
struct m11a_42_02_0a_dsc *to_m11a_42_02_0a_dsc(struct drm_panel *panel)
{
	return container_of_const(panel, struct m11a_42_02_0a_dsc, panel);
}

static void m11a_42_02_0a_dsc_reset(struct m11a_42_02_0a_dsc *ctx)
{
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(11000, 12000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(1000, 2000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(11000, 12000);
}

static int m11a_42_02_0a_dsc_on(struct m11a_42_02_0a_dsc *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x1a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc2, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x0e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb4, 0x1f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xaa, 0x55, 0xa5, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf5, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb1, 0x06, 0x06);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc4, 0xe3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xaa, 0x55, 0xa5, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x18);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf8, 0x19);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc5, 0x0b, 0x0b, 0x0b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc0, 0x20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc6,
				     0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55,
				     0x55);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xaa, 0x55, 0xa5, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x1b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf4, 0x55);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x19);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf2, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xaa, 0x55, 0xa5, 0x81);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x18);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xaa, 0x55, 0xa5, 0x81);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x07);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfc, 0x08);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2a, 0x00, 0x00, 0x05, 0x9f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2b, 0x00, 0x00, 0x0c, 0x7f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x90, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x91,
				     0xab, 0xa8, 0x00, 0x20, 0xd2, 0x00, 0x02,
				     0x86, 0x03, 0x5e, 0x00, 0x0a, 0x03, 0x5b,
				     0x02, 0x63, 0x10, 0xf0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5a, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2,
				     0x00, 0x00, 0x00, 0x00, 0x15);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x05);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2, 0x01, 0x00, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x0e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2,
				     0x00, 0x00, 0x10, 0x13, 0x32);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xe4,
				     0x80, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00,
				     0x00, 0x00, 0x33);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x0a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xe4,
				     0x80, 0x03, 0x00, 0x10, 0x00, 0x53);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3b, 0x00, 0x18, 0x00, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x53, 0x20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x51,
				     0x00, 0x00, 0x0f, 0xff, 0x0f, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9c, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2c, 0x00);
	if (ctx->refresh_rate == 120)
		mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2f, 0x00);
	else
		mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2f, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5f, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x26, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x8b, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc0, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x31);
	if (ctx->refresh_rate == 120)
		mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xdf, 0x20);
	else
		mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xdf, 0x21);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xcc, 0x30);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xce, 0x01);
	mipi_dsi_msleep(&dsi_ctx, 20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xcc, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc3,
				     0x90, 0x04, 0x20, 0x13, 0xff, 0x00, 0x04,
				     0x20, 0x0e, 0xff, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x0b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc3,
				     0x06, 0x30, 0x1d, 0x06, 0x67, 0x14);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x11);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc3,
				     0x06, 0x30, 0x1d, 0x06, 0x67, 0x14);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x17);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc3,
				     0x06, 0x30, 0x1d, 0x06, 0x67, 0x14);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x1d);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc3,
				     0x06, 0x30, 0x1d, 0x06, 0x67, 0x14);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x23);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc3,
				     0x06, 0x30, 0x1d, 0x06, 0x67, 0x14);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xbe, 0x45);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x05);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xbe, 0x88);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x07);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb5, 0x2a, 0x1e, 0x00, 0x32);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb7,
				     0x40, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45,
				     0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c,
				     0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x51, 0x51,
				     0x51, 0x51, 0x51, 0x51);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x19);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb7,
				     0x17, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd,
				     0xee, 0xff, 0xff, 0xff, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x25);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb7,
				     0xba, 0xff, 0x77, 0xef, 0x67, 0xdf, 0x57,
				     0xcf, 0x47, 0xbf, 0x37, 0xaf, 0x27, 0x9f,
				     0x17, 0x8f, 0x07, 0x7f, 0xff, 0xff, 0xff,
				     0xff, 0xff, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x07);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc0, 0xb1);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x18);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb4,
				     0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00,
				     0x10, 0x00, 0x10, 0x00, 0x10, 0x00, 0x10,
				     0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00,
				     0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x46);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb4,
				     0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00,
				     0x10, 0x00, 0x10, 0x00, 0x10, 0x00, 0x10,
				     0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00,
				     0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x74);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb4,
				     0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00,
				     0x10, 0x00, 0x10, 0x00, 0x10, 0x00, 0x10,
				     0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x00,
				     0x10);
	mipi_dsi_dcs_exit_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 120);
	mipi_dsi_dcs_set_display_on_multi(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x04);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x16);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2, 0x19);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x16);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd4, 0x18);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x2f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2, 0x28);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x2f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd4, 0x27);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2, 0x18);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x6f, 0x48);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd4, 0x17);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf0,
				     0x55, 0xaa, 0x52, 0x08, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xbf, 0x0a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb3, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb6, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xbf, 0x1a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb3, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb6, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xbf, 0x2a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb3, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb6, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xbf, 0x3a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb3, 0x00, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb6, 0x00, 0xc8);

	return dsi_ctx.accum_err;
}

static int m11a_42_02_0a_dsc_off(struct m11a_42_02_0a_dsc *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x28, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x10, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 100);

	return dsi_ctx.accum_err;
}

static int m11a_42_02_0a_dsc_prepare(struct drm_panel *panel)
{
	struct m11a_42_02_0a_dsc *ctx = to_m11a_42_02_0a_dsc(panel);
	struct device *dev = &ctx->dsi->dev;
	struct drm_dsc_picture_parameter_set pps;
	int ret;

	ret = m11a_42_02_0a_power_on(ctx);
	if (ret < 0) {
		dev_err(dev, "Failed to enable regulators: %d\n", ret);
		return ret;
	}

	m11a_42_02_0a_dsc_reset(ctx);

	ret = m11a_42_02_0a_dsc_on(ctx);
	if (ret < 0) {
		dev_err(dev, "Failed to initialize panel: %d\n", ret);
		gpiod_set_value_cansleep(ctx->reset_gpio, 1);
		m11a_42_02_0a_power_off(ctx);
		return ret;
	}

	drm_dsc_pps_payload_pack(&pps, &ctx->dsc);

	ret = mipi_dsi_picture_parameter_set(ctx->dsi, &pps);
	if (ret < 0) {
		dev_err(panel->dev, "failed to transmit PPS: %d\n", ret);
		goto err_power_off;
	}

	ret = mipi_dsi_compression_mode(ctx->dsi, true);
	if (ret < 0) {
		dev_err(dev, "failed to enable compression mode: %d\n", ret);
		goto err_power_off;
	}

	msleep(28); /* TODO: Is this panel-dependent? */

	return 0;

err_power_off:
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	m11a_42_02_0a_power_off(ctx);
	return ret;
}

static int m11a_42_02_0a_dsc_unprepare(struct drm_panel *panel)
{
	struct m11a_42_02_0a_dsc *ctx = to_m11a_42_02_0a_dsc(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	ret = m11a_42_02_0a_dsc_off(ctx);
	if (ret < 0)
		dev_err(dev, "Failed to un-initialize panel: %d\n", ret);

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	m11a_42_02_0a_power_off(ctx);

	return 0;
}

/* Both modes use the same 1.2 Gbit/s per-lane DSC transfer rate. */
#define M11A_MODE(hfp, rate, preferred) { \
	.clock = (1440 + (hfp) + 12 + 8) * 3236 * (rate) / 1000, \
	.hdisplay = 1440, \
	.hsync_start = 1440 + (hfp), \
	.hsync_end = 1440 + (hfp) + 12, \
	.htotal = 1440 + (hfp) + 12 + 8, \
	.vdisplay = 3200, \
	.vsync_start = 3216, \
	.vsync_end = 3230, \
	.vtotal = 3236, \
	.width_mm = 70, \
	.height_mm = 154, \
	.type = DRM_MODE_TYPE_DRIVER | (preferred), \
}

static const struct drm_display_mode m11a_modes[] = {
	M11A_MODE(8, 120, DRM_MODE_TYPE_PREFERRED),
	M11A_MODE(420, 60, 0),
};

static int m11a_42_02_0a_dsc_get_modes(struct drm_panel *panel,
				       struct drm_connector *connector)
{
	struct drm_display_mode *mode;
	unsigned int i;

	connector->display_info.width_mm = 70;
	connector->display_info.height_mm = 154;

	for (i = 0; i < ARRAY_SIZE(m11a_modes); i++) {
		mode = drm_mode_duplicate(connector->dev, &m11a_modes[i]);
		if (!mode)
			return i;
		drm_mode_set_name(mode);
		drm_mode_probed_add(connector, mode);
	}

	return ARRAY_SIZE(m11a_modes);
}

static const struct drm_panel_funcs m11a_42_02_0a_dsc_panel_funcs = {
	.prepare = m11a_42_02_0a_dsc_prepare,
	.unprepare = m11a_42_02_0a_dsc_unprepare,
	.get_modes = m11a_42_02_0a_dsc_get_modes,
};

static struct m11a_42_02_0a_dsc *m11a_bridge_ctx(struct drm_bridge *bridge)
{
	return container_of(bridge, struct m11a_bridge, bridge)->ctx;
}

static void m11a_bridge_destroy(struct drm_bridge *bridge)
{
	drm_panel_put(&m11a_bridge_ctx(bridge)->panel);
}

static int m11a_bridge_attach(struct drm_bridge *bridge,
			      struct drm_encoder *encoder,
			      enum drm_bridge_attach_flags flags)
{
	return flags & DRM_BRIDGE_ATTACH_NO_CONNECTOR ? 0 : -EINVAL;
}

static void m11a_bridge_mode_set(struct drm_bridge *bridge,
				 const struct drm_display_mode *mode,
				 const struct drm_display_mode *adjusted_mode)
{
	/* A full modeset powers the panel down before selecting its new rate. */
	m11a_bridge_ctx(bridge)->refresh_rate = drm_mode_vrefresh(adjusted_mode);
}

static void m11a_bridge_pre_enable(struct drm_bridge *bridge,
				   struct drm_atomic_commit *commit)
{
	drm_panel_prepare(&m11a_bridge_ctx(bridge)->panel);
}

static void m11a_bridge_enable(struct drm_bridge *bridge,
			       struct drm_atomic_commit *commit)
{
	drm_panel_enable(&m11a_bridge_ctx(bridge)->panel);
}

static void m11a_bridge_disable(struct drm_bridge *bridge,
				struct drm_atomic_commit *commit)
{
	drm_panel_disable(&m11a_bridge_ctx(bridge)->panel);
}

static void m11a_bridge_post_disable(struct drm_bridge *bridge,
				     struct drm_atomic_commit *commit)
{
	drm_panel_unprepare(&m11a_bridge_ctx(bridge)->panel);
}

static int m11a_bridge_get_modes(struct drm_bridge *bridge,
				 struct drm_connector *connector)
{
	return drm_panel_get_modes(&m11a_bridge_ctx(bridge)->panel, connector);
}

static const struct drm_bridge_funcs m11a_bridge_funcs = {
	.destroy = m11a_bridge_destroy,
	.attach = m11a_bridge_attach,
	.mode_set = m11a_bridge_mode_set,
	.atomic_pre_enable = m11a_bridge_pre_enable,
	.atomic_enable = m11a_bridge_enable,
	.atomic_disable = m11a_bridge_disable,
	.atomic_post_disable = m11a_bridge_post_disable,
	.get_modes = m11a_bridge_get_modes,
	.atomic_create_state = drm_atomic_helper_bridge_create_state,
	.atomic_duplicate_state = drm_atomic_helper_bridge_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_bridge_destroy_state,
	.atomic_get_input_bus_fmts = drm_atomic_helper_bridge_propagate_bus_fmt,
};

static int m11a_42_02_0a_dsc_bl_update_status(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness = backlight_get_brightness(bl);
	int ret;

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;
	ret = mipi_dsi_dcs_set_display_brightness_large(dsi, brightness);
	dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	return ret < 0 ? ret : 0;
}

static const struct backlight_ops m11a_42_02_0a_dsc_bl_ops = {
	.update_status = m11a_42_02_0a_dsc_bl_update_status,
};

static struct backlight_device *
m11a_42_02_0a_dsc_create_backlight(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	const struct backlight_properties props = {
		.type = BACKLIGHT_RAW,
		.brightness = 1023,
		.max_brightness = 2047,
	};

	return devm_backlight_device_register(dev, dev_name(dev), dev, dsi,
					      &m11a_42_02_0a_dsc_bl_ops, &props);
}

/* NT37801 DSC values from Qualcomm's M11A panel configuration. */
static void m11a_42_02_0a_set_rc_params(struct drm_dsc_config *dsc)
{
	static const u8 min_qp[DSC_NUM_BUF_RANGES] = {
		0, 4, 5, 5, 7, 7, 7, 7, 7, 8, 9, 9, 9, 12, 16,
	};
	static const u8 max_qp[DSC_NUM_BUF_RANGES] = {
		8, 8, 9, 10, 11, 11, 11, 12, 13, 14, 14, 15, 15, 16, 17,
	};
	static const s8 bpg_offset[DSC_NUM_BUF_RANGES] = {
		2, 0, 0, -2, -4, -6, -8, -8, -8, -10, -10, -10, -12, -12, -12,
	};
	int i;

	for (i = 0; i < DSC_NUM_BUF_RANGES; i++) {
		dsc->rc_range_params[i].range_min_qp = min_qp[i];
		dsc->rc_range_params[i].range_max_qp = max_qp[i];
		dsc->rc_range_params[i].range_bpg_offset = bpg_offset[i] &
			DSC_RANGE_BPG_OFFSET_MASK;
	}
	dsc->first_line_bpg_offset = 13;
	dsc->initial_offset = 6144;
	dsc->initial_xmit_delay = 512;
	dsc->flatness_min_qp = 7;
	dsc->flatness_max_qp = 16;
	dsc->rc_quant_incr_limit0 = 15;
	dsc->rc_quant_incr_limit1 = 15;
}

static int m11a_42_02_0a_dsc_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct m11a_42_02_0a_dsc *ctx;
	struct m11a_bridge *panel_bridge;
	int ret;

	ctx = devm_drm_panel_alloc(dev, struct m11a_42_02_0a_dsc, panel,
				   &m11a_42_02_0a_dsc_panel_funcs,
				   DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ret = devm_regulator_bulk_get_const(dev,
					    ARRAY_SIZE(m11a_42_02_0a_dsc_supplies),
					    m11a_42_02_0a_dsc_supplies,
					    &ctx->supplies);
	if (ret < 0)
		return ret;

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "Failed to get reset-gpios\n");

	ctx->dsi = dsi;
	ctx->refresh_rate = 120;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB101010;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_CLOCK_NON_CONTINUOUS | MIPI_DSI_MODE_LPM |
			  MIPI_DSI_MODE_DSC_ALL_SLICES_IN_PKT;

	ctx->panel.prepare_prev_first = true;

	ctx->panel.backlight = m11a_42_02_0a_dsc_create_backlight(dsi);
	if (IS_ERR(ctx->panel.backlight))
		return dev_err_probe(dev, PTR_ERR(ctx->panel.backlight),
				     "Failed to create backlight\n");

	/* Register a bridge so each modeset can select the panel's DDIC rate. */
	panel_bridge = devm_drm_bridge_alloc(dev, struct m11a_bridge, bridge,
					   &m11a_bridge_funcs);
	if (IS_ERR(panel_bridge))
		return PTR_ERR(panel_bridge);

	panel_bridge->ctx = ctx;
	drm_panel_get(&ctx->panel);
	panel_bridge->bridge.of_node = dev->of_node;
	panel_bridge->bridge.ops = DRM_BRIDGE_OP_MODES;
	panel_bridge->bridge.type = DRM_MODE_CONNECTOR_DSI;
	panel_bridge->bridge.pre_enable_prev_first = true;
	ret = devm_drm_bridge_add(dev, &panel_bridge->bridge);
	if (ret)
		return ret;

	/* This panel only supports DSC; unconditionally enable it */
	dsi->dsc = &ctx->dsc;

	ctx->dsc.dsc_version_major = 1;
	ctx->dsc.dsc_version_minor = 2;

	ctx->dsc.slice_height = 32;
	ctx->dsc.slice_width = 720;
	/*
	 * TODO: hdisplay should be read from the selected mode once
	 * it is passed back to drm_panel (in prepare?)
	 */
	WARN_ON(1440 % ctx->dsc.slice_width);
	ctx->dsc.slice_count = 1440 / ctx->dsc.slice_width;
	ctx->dsc.bits_per_component = 10;
	ctx->dsc.bits_per_pixel = 8 << 4; /* 4 fractional bits */
	ctx->dsc.block_pred_enable = true;
	m11a_42_02_0a_set_rc_params(&ctx->dsc);

	return devm_mipi_dsi_attach(dev, dsi);
}

static const struct of_device_id m11a_42_02_0a_dsc_of_match[] = {
	{ .compatible = "xiaomi,m11a-42-02-0a" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, m11a_42_02_0a_dsc_of_match);

static struct mipi_dsi_driver m11a_42_02_0a_dsc_driver = {
	.probe = m11a_42_02_0a_dsc_probe,
	.driver = {
		.name = "panel-m11a-42-02-0a-dsc",
		.of_match_table = m11a_42_02_0a_dsc_of_match,
	},
};
module_mipi_dsi_driver(m11a_42_02_0a_dsc_driver);

MODULE_AUTHOR("linux-mdss-dsi-panel-driver-generator contributors");
MODULE_DESCRIPTION("DRM driver for xiaomi 42 02 0a cmd mode dsc dsi panel");
MODULE_LICENSE("GPL");
