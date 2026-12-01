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
#include <linux/math.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/regulator/consumer.h>
#include <linux/soc/qcom/smem.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_bridge.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

/* UEFI publishes the per-panel LHBM white-balance table in this SMEM item. */
#define M11A_SMEM_LHBM_TABLE		498
/* Stock mi,local-hbm-ui-ready-delay-num-frame = 4. */
#define M11A_LHBM_UI_READY_FRAMES	4

enum m11a_lhbm_state {
	M11A_LHBM_OFF,
	M11A_LHBM_ACTIVE,
	M11A_LHBM_NEEDS_OFF,
};

struct m11a_42_02_0a_dsc {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct drm_dsc_config dsc;
	struct regulator_bulk_data *supplies;
	struct gpio_desc *reset_gpio;
	unsigned int refresh_rate;

	/*
	 * Local HBM (fingerprint illumination).  lhbm_lock serializes every
	 * LHBM transition, backlight update and panel power-down.  It must
	 * never be held while calling into the backlight or DRM core.
	 */
	struct mutex lhbm_lock;
	enum m11a_lhbm_state lhbm_state;
	bool lhbm_prepared;
	bool lhbm_smem_valid;
	u8 lhbm_rgb[6];
	u8 lhbm_df[3];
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

/*
 * Local HBM (LHBM) illuminates only the fingerprint region at ~1000 nit so the
 * under-display Goodix sensor can capture a frame.  Sequences and the alpha
 * curve are taken from the stock M11A 42 02 0a panel description and the
 * LineageOS mi_disp driver (M11A_PANEL_PA branch).  The white-balance RGB
 * values come from the SMEM table UEFI fills at boot.
 */
static const u16 m11a_lhbm_alpha[328] = {
	0x000, 0x112, 0x116, 0x113, 0x115, 0x132, 0x1b2, 0x25b,
	0x2f5, 0x31f, 0x346, 0x36b, 0x38e, 0x3b0, 0x3d1, 0x3eb,
	0x409, 0x426, 0x442, 0x462, 0x47d, 0x491, 0x4aa, 0x4c8,
	0x4db, 0x4ed, 0x4fa, 0x515, 0x51c, 0x537, 0x542, 0x55c,
	0x570, 0x584, 0x593, 0x5a1, 0x5c3, 0x5c7, 0x5e9, 0x600,
	0x60d, 0x61f, 0x63a, 0x64c, 0x66c, 0x678, 0x68d, 0x69e,
	0x6b3, 0x6c3, 0x6ce, 0x6de, 0x6ee, 0x6fd, 0x70c, 0x71b,
	0x72a, 0x739, 0x748, 0x756, 0x765, 0x773, 0x781, 0x78f,
	0x79d, 0x79b, 0x7a9, 0x7c6, 0x7cc, 0x7e1, 0x7ee, 0x7eb,
	0x7f8, 0x815, 0x822, 0x81f, 0x83c, 0x848, 0x83d, 0x851,
	0x86d, 0x879, 0x886, 0x882, 0x88e, 0x8aa, 0x8a5, 0x8b9,
	0x8bd, 0x8d8, 0x8e4, 0x8e7, 0x903, 0x906, 0x911, 0x925,
	0x928, 0x93b, 0x93e, 0x949, 0x954, 0x966, 0x969, 0x974,
	0x97f, 0x981, 0x994, 0x99e, 0x9a9, 0x9b3, 0x9bd, 0x9c8,
	0x9ca, 0x9dc, 0x9e6, 0x9f0, 0x9fa, 0x9f4, 0xa06, 0xa18,
	0xa22, 0xa24, 0xa26, 0xa2f, 0xa39, 0xa43, 0xa44, 0xa66,
	0xa67, 0xa69, 0xa82, 0xa83, 0xa85, 0xa8e, 0xaa7, 0xaa1,
	0xaaa, 0xac3, 0xab4, 0xac5, 0xade, 0xae7, 0xae0, 0xae9,
	0xafa, 0xafb, 0xb14, 0xb0d, 0xb15, 0xb2e, 0xb37, 0xb38,
	0xb38, 0xb51, 0xb49, 0xb62, 0xb6b, 0xb63, 0xb6c, 0xb84,
	0xb8c, 0xb95, 0xb9d, 0xb95, 0xba6, 0xbb6, 0xbb6, 0xbb7,
	0xbc7, 0xbc7, 0xbcf, 0xbd7, 0xbe7, 0xbf7, 0xbf7, 0xc07,
	0xc07, 0xc17, 0xc1f, 0xc27, 0xc2f, 0xc37, 0xc3f, 0xc47,
	0xc56, 0xc5e, 0xc5e, 0xc66, 0xc75, 0xc7d, 0xc85, 0xc8c,
	0xc94, 0xc9b, 0xca3, 0xcab, 0xcb2, 0xcba, 0xcc1, 0xcc9,
	0xcd0, 0xcd7, 0xcdf, 0xce6, 0xcee, 0xcf5, 0xcfc, 0xd04,
	0xd0b, 0xd12, 0xd19, 0xd19, 0xd20, 0xd1f, 0xd2e, 0xd35,
	0xd3d, 0xd44, 0xd4b, 0xd52, 0xd61, 0xd60, 0xd6f, 0xd6e,
	0xd7d, 0xd7c, 0xd83, 0xd8a, 0xd99, 0xd98, 0xd97, 0xda6,
	0xdac, 0xdb3, 0xdba, 0xdc1, 0xdc8, 0xdc7, 0xdcd, 0xdd4,
	0xddb, 0xde2, 0xde8, 0xdf7, 0xdfe, 0xe04, 0xe0b, 0xe0a,
	0xe18, 0xe1f, 0xe25, 0xe2c, 0xe2b, 0xe39, 0xe40, 0xe46,
	0xe45, 0xe53, 0xe5a, 0xe60, 0xe67, 0xe6d, 0xe63, 0xe72,
	0xe78, 0xe87, 0xe85, 0xe93, 0xe92, 0xe98, 0xe9e, 0xea5,
	0xeab, 0xeb1, 0xeb8, 0xebe, 0xec4, 0xeca, 0xed8, 0xed7,
	0xedd, 0xee3, 0xef1, 0xeef, 0xef6, 0xefc, 0xf02, 0xf00,
	0xf0e, 0xf0c, 0xf1a, 0xf28, 0xf26, 0xf34, 0xf3a, 0xf40,
	0xf4e, 0xf4c, 0xf52, 0xf58, 0xf5e, 0xf64, 0xf6a, 0xf70,
	0xf76, 0xf7c, 0xf82, 0xf88, 0xf8e, 0xf94, 0xf99, 0xf9f,
	0xf9d, 0xfab, 0xfa9, 0xfb7, 0xfbc, 0xfc2, 0xfc0, 0xfce,
	0xfd3, 0xfd9, 0xfd7, 0xfe5, 0xfea, 0xfe8, 0xff6, 0xfff,
};

/* One DCS write from the stock command stream (type 0x39 long / 0x15 short). */
struct m11a_lhbm_cmd {
	u8 type;
	u8 len;
	u8 data[8];
};

#define M11A_LHBM_CMD(t, ...) { .type = (t), .len = sizeof((u8[]){ __VA_ARGS__ }), .data = { __VA_ARGS__ } }

/*
 * Complete stock normal-white-1000nit stream (32 packets, all HS).  The
 * three brightness-dependent packets are replaced at send time:
 *   [25] df <- entry brightness * 4 (or 0x051c below 328), kept for the session
 *   [27] d0 <- white-balance RGB from SMEM (or the stock default)
 *   [29] 87 <- alpha curve for the current brightness
 * Stock does not send 0x51 while LHBM is on; brightness is restored on exit.
 */
#define M11A_LHBM_ON_DF		25
#define M11A_LHBM_ON_D0		27
#define M11A_LHBM_ON_ALPHA	29

static const struct m11a_lhbm_cmd m11a_lhbm_on_seq[] = {
	M11A_LHBM_CMD(0x39, 0xf0, 0x55, 0xaa, 0x52, 0x08, 0x02),
	M11A_LHBM_CMD(0x15, 0xcc, 0x00),
	M11A_LHBM_CMD(0x39, 0xf0, 0x55, 0xaa, 0x52, 0x08, 0x07),
	M11A_LHBM_CMD(0x39, 0xc0, 0xb1),
	M11A_LHBM_CMD(0x39, 0xf0, 0x55, 0xaa, 0x52, 0x08, 0x00),
	M11A_LHBM_CMD(0x39, 0xdf, 0x45, 0x00, 0x00),
	M11A_LHBM_CMD(0x39, 0x6f, 0x13),
	M11A_LHBM_CMD(0x39, 0xdf, 0x02, 0xd0, 0x0b, 0x42),
	M11A_LHBM_CMD(0x39, 0x6f, 0x1b),
	M11A_LHBM_CMD(0x39, 0xdf, 0x02, 0x54, 0x0a, 0xc6),
	M11A_LHBM_CMD(0x39, 0x6f, 0x1f),
	M11A_LHBM_CMD(0x39, 0xdf, 0x03, 0x4c, 0x0b, 0xbe),
	M11A_LHBM_CMD(0x39, 0x6f, 0x2b),
	M11A_LHBM_CMD(0x39, 0xdf, 0x3f, 0xff, 0x3f, 0xff, 0x3f, 0xff),
	M11A_LHBM_CMD(0x39, 0x6f, 0x32),
	M11A_LHBM_CMD(0x39, 0xdf, 0x00, 0x00, 0x13, 0x00, 0x00, 0x00),
	M11A_LHBM_CMD(0x39, 0x6f, 0x38),
	M11A_LHBM_CMD(0x39, 0xdf, 0x00, 0x40),
	M11A_LHBM_CMD(0x39, 0x6f, 0x88),
	M11A_LHBM_CMD(0x39, 0xdf, 0x40),
	M11A_LHBM_CMD(0x39, 0x6f, 0x00),
	M11A_LHBM_CMD(0x39, 0x88, 0x01, 0x02, 0xd0, 0x0b, 0x44),
	M11A_LHBM_CMD(0x39, 0x53, 0x20),
	M11A_LHBM_CMD(0x39, 0xf0, 0x55, 0xaa, 0x52, 0x08, 0x00),
	M11A_LHBM_CMD(0x39, 0x6f, 0x4c),
	M11A_LHBM_CMD(0x39, 0xdf, 0x05, 0x1c),
	M11A_LHBM_CMD(0x39, 0xf0, 0x55, 0xaa, 0x52, 0x08, 0x02),
	M11A_LHBM_CMD(0x39, 0xd0, 0x0b, 0x06, 0x09, 0x97, 0x0b, 0x69),
	M11A_LHBM_CMD(0x39, 0x6f, 0x01),
	M11A_LHBM_CMD(0x39, 0x87, 0x0d, 0xff),
	M11A_LHBM_CMD(0x39, 0x87, 0x21),
	M11A_LHBM_CMD(0x39, 0x85, 0x00),
};

/* Complete stock off-to-normal stream (5 packets); [2] restores brightness. */
#define M11A_LHBM_OFF_BL	2

static const struct m11a_lhbm_cmd m11a_lhbm_off_seq[] = {
	M11A_LHBM_CMD(0x39, 0xf0, 0x55, 0xaa, 0x52, 0x08, 0x02),
	M11A_LHBM_CMD(0x15, 0xcc, 0x00),
	M11A_LHBM_CMD(0x39, 0x51, 0x07, 0xff),
	M11A_LHBM_CMD(0x39, 0x86, 0x00),
	M11A_LHBM_CMD(0x39, 0x87, 0x20),
};

static int m11a_lhbm_write_cmd(struct mipi_dsi_device *dsi,
			       const struct m11a_lhbm_cmd *cmd)
{
	struct mipi_dsi_msg msg = {
		.channel = dsi->channel,
		.type = cmd->type,
		.tx_buf = cmd->data,
		.tx_len = cmd->len,
	};

	/* Stock sends these in HS mode; do not inherit the LPM mode flag. */
	return dsi->host->ops->transfer(dsi->host, &msg);
}

static int m11a_lhbm_write_buf(struct mipi_dsi_device *dsi, u8 type,
			       const u8 *buf, size_t len)
{
	struct m11a_lhbm_cmd cmd = { .type = type, .len = len };

	if (len > sizeof(cmd.data))
		return -EINVAL;
	memcpy(cmd.data, buf, len);
	return m11a_lhbm_write_cmd(dsi, &cmd);
}

/* Read the UEFI white-balance table; M11A uses the first 6 bytes for 1000nit. */
static void m11a_lhbm_read_smem(struct m11a_42_02_0a_dsc *ctx)
{
#if IS_ENABLED(CONFIG_QCOM_SMEM)
	size_t size = 0;
	void *ptr;
	unsigned int i;

	ptr = qcom_smem_get(QCOM_SMEM_HOST_ANY, M11A_SMEM_LHBM_TABLE, &size);
	if (IS_ERR(ptr) || size < sizeof(ctx->lhbm_rgb)) {
		dev_warn(&ctx->dsi->dev,
			 "LHBM SMEM table unavailable, using panel default white balance\n");
		return;
	}

	memcpy(ctx->lhbm_rgb, ptr, sizeof(ctx->lhbm_rgb));
	for (i = 0; i < sizeof(ctx->lhbm_rgb); i += 2) {
		if (((u16)ctx->lhbm_rgb[i] << 8 | ctx->lhbm_rgb[i + 1]) == 0) {
			dev_warn(&ctx->dsi->dev,
				 "LHBM SMEM table has zero entry, using panel default white balance\n");
			return;
		}
	}
	ctx->lhbm_smem_valid = true;
#endif
}

static void m11a_lhbm_fill_df(u16 bl, u8 df[3])
{
	u16 v = bl > 327 ? bl * 4 : 0x051c;

	df[0] = 0xdf;
	df[1] = v >> 8;
	df[2] = v & 0xff;
}

static void m11a_lhbm_fill_alpha(u16 bl, u8 alpha[3])
{
	alpha[0] = 0x87;
	if (bl > 327) {
		alpha[1] = 0x1f;
		alpha[2] = 0xff;
	} else {
		u16 a = m11a_lhbm_alpha[bl];

		alpha[1] = 0x10 | ((a >> 8) & 0x0f);
		alpha[2] = a & 0xff;
	}
}

/* Send the full on stream; df is the entry value, alpha tracks bl. */
static int m11a_lhbm_send_on(struct m11a_42_02_0a_dsc *ctx, const u8 df[3],
			     u16 bl)
{
	u8 d0[7] = { 0xd0 };
	u8 alpha[3];
	unsigned int i;
	int ret;

	if (ctx->lhbm_smem_valid) {
		memcpy(&d0[1], ctx->lhbm_rgb, 6);
	} else {
		/* Stock default for M11A when no calibration is present. */
		d0[1] = 0x0b; d0[2] = 0x06; d0[3] = 0x09;
		d0[4] = 0x97; d0[5] = 0x0b; d0[6] = 0x69;
	}
	m11a_lhbm_fill_alpha(bl, alpha);

	for (i = 0; i < ARRAY_SIZE(m11a_lhbm_on_seq); i++) {
		const struct m11a_lhbm_cmd *cmd = &m11a_lhbm_on_seq[i];
		const u8 *data = cmd->data;
		u8 len = cmd->len;

		switch (i) {
		case M11A_LHBM_ON_DF:
			data = df;
			break;
		case M11A_LHBM_ON_D0:
			data = d0;
			len = sizeof(d0);
			break;
		case M11A_LHBM_ON_ALPHA:
			data = alpha;
			break;
		}
		ret = m11a_lhbm_write_buf(ctx->dsi, cmd->type, data, len);
		if (ret < 0)
			return ret;
	}
	return 0;
}

static int m11a_lhbm_send_off(struct m11a_42_02_0a_dsc *ctx, u16 bl)
{
	u8 bl_cmd[3] = { 0x51, bl >> 8, bl & 0xff };
	unsigned int i;
	int ret;

	for (i = 0; i < ARRAY_SIZE(m11a_lhbm_off_seq); i++) {
		const struct m11a_lhbm_cmd *cmd = &m11a_lhbm_off_seq[i];
		const u8 *data = i == M11A_LHBM_OFF_BL ? bl_cmd : cmd->data;

		ret = m11a_lhbm_write_buf(ctx->dsi, cmd->type, data, cmd->len);
		if (ret < 0)
			return ret;
	}
	return 0;
}

static int m11a_lhbm_disable(struct m11a_42_02_0a_dsc *ctx, u16 brightness)
{
	int ret;

	ret = m11a_lhbm_send_off(ctx, brightness);
	ctx->lhbm_state = ret < 0 ? M11A_LHBM_NEEDS_OFF : M11A_LHBM_OFF;

	return ret;
}

static int m11a_lhbm_apply(struct m11a_42_02_0a_dsc *ctx, u16 brightness)
{
	int ret, off_ret;

	ret = m11a_lhbm_send_on(ctx, ctx->lhbm_df, brightness);
	if (!ret) {
		ctx->lhbm_state = M11A_LHBM_ACTIVE;
		return 0;
	}

	/* An interrupted ON sequence may already have enabled the DDIC. */
	off_ret = m11a_lhbm_disable(ctx, brightness);
	if (off_ret < 0)
		dev_err_ratelimited(&ctx->dsi->dev,
				    "Failed to stop LHBM after update failure: %d\n",
				    off_ret);

	return ret;
}

static int m11a_lhbm_set(struct m11a_42_02_0a_dsc *ctx, bool on)
{
	unsigned int rate, wait_us;
	u16 brightness;
	int ret = 0;

	mutex_lock(&ctx->lhbm_lock);
	brightness = backlight_get_brightness(ctx->panel.backlight);

	if (!on) {
		if (ctx->lhbm_state != M11A_LHBM_OFF)
			ret = m11a_lhbm_disable(ctx, brightness);
		goto out;
	}

	if (ctx->lhbm_state != M11A_LHBM_OFF) {
		ret = -EBUSY;
		goto out;
	}
	if (!ctx->lhbm_prepared || !brightness) {
		ret = -ENODEV;
		goto out;
	}

	m11a_lhbm_fill_df(brightness, ctx->lhbm_df);
	ret = m11a_lhbm_apply(ctx, brightness);
	if (ret < 0)
		goto out;

	/* Stock waits 4 frames before the sensor may capture. */
	rate = ctx->refresh_rate ? ctx->refresh_rate : 120;
	wait_us = DIV_ROUND_UP(M11A_LHBM_UI_READY_FRAMES * 1000000U, rate);
	usleep_range(wait_us, wait_us + 1000);

out:
	mutex_unlock(&ctx->lhbm_lock);
	return ret;
}

static ssize_t fingerprint_hbm_show(struct device *dev,
				    struct device_attribute *attr, char *buf)
{
	struct m11a_42_02_0a_dsc *ctx = dev_get_drvdata(dev);
	bool active;

	mutex_lock(&ctx->lhbm_lock);
	active = ctx->lhbm_state != M11A_LHBM_OFF;
	mutex_unlock(&ctx->lhbm_lock);

	return sysfs_emit(buf, "%d\n", active);
}

static ssize_t fingerprint_hbm_store(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t count)
{
	struct m11a_42_02_0a_dsc *ctx = dev_get_drvdata(dev);
	bool on;
	int ret;

	ret = kstrtobool(buf, &on);
	if (ret)
		return ret;
	ret = m11a_lhbm_set(ctx, on);
	if (ret)
		return ret;
	return count;
}
static DEVICE_ATTR_RW(fingerprint_hbm);

static struct attribute *m11a_lhbm_attrs[] = {
	&dev_attr_fingerprint_hbm.attr,
	NULL,
};

static const struct attribute_group m11a_lhbm_group = {
	.attrs = m11a_lhbm_attrs,
};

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

	m11a_lhbm_read_smem(ctx);

	mutex_lock(&ctx->lhbm_lock);
	ctx->lhbm_prepared = true;
	mutex_unlock(&ctx->lhbm_lock);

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

	/* End any LHBM session before the DDIC loses power. */
	mutex_lock(&ctx->lhbm_lock);
	if (ctx->lhbm_state != M11A_LHBM_OFF) {
		ret = m11a_lhbm_disable(ctx, 0);
		if (ret < 0)
			dev_err(dev, "Failed to end LHBM: %d\n", ret);
	}
	ctx->lhbm_prepared = false;

	ret = m11a_42_02_0a_dsc_off(ctx);
	if (ret < 0)
		dev_err(dev, "Failed to un-initialize panel: %d\n", ret);

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	m11a_42_02_0a_power_off(ctx);
	ctx->lhbm_state = M11A_LHBM_OFF;
	mutex_unlock(&ctx->lhbm_lock);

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
	struct m11a_42_02_0a_dsc *ctx = m11a_bridge_ctx(bridge);

	/* A full modeset powers the panel down before selecting its new rate. */
	mutex_lock(&ctx->lhbm_lock);
	ctx->refresh_rate = drm_mode_vrefresh(adjusted_mode);
	mutex_unlock(&ctx->lhbm_lock);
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
	struct m11a_42_02_0a_dsc *ctx = mipi_dsi_get_drvdata(dsi);
	u16 brightness;
	int ret;

	mutex_lock(&ctx->lhbm_lock);
	brightness = backlight_get_brightness(bl);

	if (!ctx->lhbm_prepared) {
		ret = 0;
	} else if (ctx->lhbm_state == M11A_LHBM_NEEDS_OFF ||
		   (ctx->lhbm_state == M11A_LHBM_ACTIVE && !brightness)) {
		ret = m11a_lhbm_disable(ctx, brightness);
	} else if (ctx->lhbm_state == M11A_LHBM_ACTIVE) {
		/* Stock keeps the entry DF and only updates alpha. */
		ret = m11a_lhbm_apply(ctx, brightness);
	} else {
		dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;
		ret = mipi_dsi_dcs_set_display_brightness_large(dsi, brightness);
		dsi->mode_flags |= MIPI_DSI_MODE_LPM;
	}
	mutex_unlock(&ctx->lhbm_lock);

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
		.power = BACKLIGHT_POWER_OFF,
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

	ret = devm_mutex_init(dev, &ctx->lhbm_lock);
	if (ret)
		return ret;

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

	ret = devm_mipi_dsi_attach(dev, dsi);
	if (ret)
		return ret;

	return devm_device_add_group(dev, &m11a_lhbm_group);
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
