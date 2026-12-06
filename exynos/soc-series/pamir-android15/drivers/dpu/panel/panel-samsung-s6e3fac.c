// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2020 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * Samsung S6E3FAC Panel driver.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/lcd.h>
#include <linux/of_platform.h>
#include <linux/module.h>

#include <drm/display/drm_dsc.h>

#include "panel-samsung-drv.h"
#include "panel-samsung-s6e3fac-mdnie.h"

static const struct exynos_panel_mdnie_data s6e3fac_mdnie_data = {
	.ui = s6e3fac_mdnie_ui,
	.night = s6e3fac_mdnie_night,
	.night_steps = s6e3fac_mdnie_night_steps,
};

static unsigned char SEQ_PPS_SLICE[sizeof(struct drm_dsc_picture_parameter_set)] = {
	/* 1080x2340, Slice Info : 540x117 */
	0x11, 0x00, 0x00, 0x89, 0x30, 0x80, 0x09, 0x24,
	0x04, 0x38, 0x00, 0x75, 0x02, 0x1C, 0x02, 0x1C,
	0x02, 0x00, 0x02, 0x0E, 0x00, 0x20, 0x0B, 0x64,
	0x00, 0x07, 0x00, 0x0C, 0x00, 0xD4, 0x00, 0xDF,
	0x18, 0x00, 0x10, 0xF0, 0x03, 0x0C, 0x20, 0x00,
	0x06, 0x0B, 0x0B, 0x33, 0x0E, 0x1C, 0x2A, 0x38,
	0x46, 0x54, 0x62, 0x69, 0x70, 0x77, 0x79, 0x7B,
	0x7D, 0x7E, 0x01, 0x02, 0x01, 0x00, 0x09, 0x40,
	0x09, 0xBE, 0x19, 0xFC, 0x19, 0xFA, 0x19, 0xF8,
	0x1A, 0x38, 0x1A, 0x78, 0x1A, 0xB6, 0x2A, 0xF6,
	0x2B, 0x34, 0x2B, 0x74, 0x3B, 0x74, 0x6B, 0xF4,
};

static int s6e3fac_disable(struct drm_panel *panel)
{
	struct exynos_panel *ctx;

	ctx = container_of(panel, struct exynos_panel, panel);
	mutex_lock(&ctx->panel_cmd_lock);
	if (ctx->vddr && ctx->enabled) {
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9f, 0xa5, 0xa5);
		EXYNOS_DCS_WRITE_SEQ(ctx, MIPI_DCS_SET_DISPLAY_OFF);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9f, 0x5a, 0x5a);
	}
	ctx->enabled = false;
	mutex_unlock(&ctx->panel_cmd_lock);
	panel_info(ctx, "+\n");
	return 0;
}

static int s6e3fac_unprepare(struct drm_panel *panel)
{
	struct exynos_panel *ctx;

	ctx = container_of(panel, struct exynos_panel, panel);

	panel_info(ctx, "+\n");
	if (ctx->vddr && ctx->rainbow_powered) {
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9f, 0xa5, 0xa5);
		EXYNOS_DCS_WRITE_SEQ(ctx, MIPI_DCS_ENTER_SLEEP_MODE);
		EXYNOS_DCS_WRITE_SEQ_DELAY(ctx, 120, 0x9f, 0x5a, 0x5a);
	}
	return exynos_panel_set_power(ctx, false);
}

static int s6e3fac_prepare(struct drm_panel *panel)
{
	struct exynos_panel *ctx;

	ctx = container_of(panel, struct exynos_panel, panel);

	panel_info(ctx, "+\n");
	return exynos_panel_set_power(ctx, true);
}

/* Normal brightness steps from the stock S6E3FAC Rainbow R0 panel. */
static const u16 s6e3fac_r0_brightness[] = {
	0x0008, 0x000A, 0x000C, 0x000E, 0x0011, 0x0014, 0x0018, 0x001B,
	0x001F, 0x0022, 0x0026, 0x002A, 0x002E, 0x0033, 0x0037, 0x003B,
	0x0040, 0x0044, 0x0049, 0x004E, 0x0053, 0x0057, 0x005C, 0x0061,
	0x0066, 0x006C, 0x0071, 0x0076, 0x007B, 0x0081, 0x0086, 0x008C,
	0x0091, 0x0097, 0x009D, 0x00A2, 0x00A8, 0x00AE, 0x00B4, 0x00BA,
	0x00BF, 0x00C5, 0x00CB, 0x00D2, 0x00D8, 0x00DE, 0x00E4, 0x00EA,
	0x00F1, 0x00F7, 0x00FD, 0x0104, 0x010A, 0x0111, 0x0117, 0x011E,
	0x0124, 0x012B, 0x0131, 0x0138, 0x013F, 0x0146, 0x014C, 0x0153,
	0x015A, 0x0161, 0x0168, 0x016F, 0x0176, 0x017D, 0x0184, 0x018B,
	0x0192, 0x0199, 0x01A0, 0x01A7, 0x01AF, 0x01B6, 0x01BD, 0x01C4,
	0x01CC, 0x01D3, 0x01DB, 0x01E2, 0x01E9, 0x01F1, 0x01F8, 0x0200,
	0x0207, 0x020F, 0x0217, 0x021E, 0x0226, 0x022D, 0x0235, 0x023D,
	0x0245, 0x024C, 0x0254, 0x025C, 0x0264, 0x026C, 0x0274, 0x027B,
	0x0283, 0x028B, 0x0293, 0x029B, 0x02A3, 0x02AB, 0x02B3, 0x02BC,
	0x02C4, 0x02CC, 0x02D4, 0x02DC, 0x02E4, 0x02ED, 0x02F5, 0x02FD,
	0x0305, 0x030E, 0x0316, 0x031E, 0x0327, 0x032F, 0x0337, 0x0340,
	0x0348, 0x0351, 0x0359, 0x0362, 0x036A, 0x0373, 0x037B, 0x0384,
	0x038D, 0x0395, 0x039E, 0x03A6, 0x03AF, 0x03B8, 0x03C1, 0x03C9,
	0x03D2, 0x03DB, 0x03E4, 0x03EC, 0x03F5, 0x03FE, 0x0407, 0x0410,
	0x0419, 0x0422, 0x042B, 0x0433, 0x043C, 0x0445, 0x044E, 0x0457,
	0x0460, 0x0469, 0x0473, 0x047C, 0x0485, 0x048E, 0x0497, 0x04A0,
	0x04A9, 0x04B2, 0x04BC, 0x04C5, 0x04CE, 0x04D7, 0x04E1, 0x04EA,
	0x04F3, 0x04FC, 0x0506, 0x050F, 0x0518, 0x0522, 0x052B, 0x0535,
	0x053E, 0x0548, 0x0551, 0x055A, 0x0564, 0x056D, 0x0577, 0x0580,
	0x058A, 0x0594, 0x059D, 0x05A7, 0x05B0, 0x05BA, 0x05C4, 0x05CD,
	0x05D7, 0x05E0, 0x05EA, 0x05F4, 0x05FE, 0x0607, 0x0611, 0x061B,
	0x0625, 0x062E, 0x0638, 0x0642, 0x064C, 0x0656, 0x0660, 0x0669,
	0x0673, 0x067D, 0x0687, 0x0691, 0x069B, 0x06A5, 0x06AF, 0x06B9,
	0x06C3, 0x06CD, 0x06D7, 0x06E1, 0x06EB, 0x06F5, 0x06FF, 0x0709,
	0x0713, 0x071D, 0x0727, 0x0732, 0x073C, 0x0746, 0x0750, 0x075A,
	0x0764, 0x076F, 0x0779, 0x0783, 0x078D, 0x0798, 0x07A2, 0x07AC,
	0x07B7, 0x07C1, 0x07CB, 0x07D6, 0x07E0, 0x07EA, 0x07F5, 0x07FF,
};

static int s6e3fac_set_brightness(struct exynos_panel *exynos_panel, u16 br)
{
	u16 brightness;

	if (br && of_device_is_compatible(exynos_panel->dev->of_node,
					   "samsung,s6e3fac-rainbow-r0"))
		br = s6e3fac_r0_brightness[min_t(u16, br, ARRAY_SIZE(s6e3fac_r0_brightness) - 1)];

	brightness = (br & 0xff) << 8 | br >> 8;
	return exynos_dcs_set_brightness(exynos_panel, brightness);
}

static void s6e3fac_set_vrefresh(struct exynos_panel *ctx,
				const struct drm_display_mode *pmode)
{
	int vrefresh = drm_mode_vrefresh(pmode);

	panel_info(ctx, "+\n");

	EXYNOS_DCS_WRITE_SEQ(ctx, 0xF0, 0x5A, 0x5A);

#if defined(CONFIG_EXYNOS_CMD_SVSYNC)
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xB9, 0x04);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xB0, 0x00, 0x04, 0xB9);
	if (vrefresh == 120) {
		/* TE start timing is advanced by about 3msec due to SV-Sync
		 *	default value : 2339(active line) + 15(vbp+1) - 2 = 0x930
		 *	modified value : default value - 878(modifying line) = 0x5C3
		 */
		EXYNOS_DCS_WRITE_SEQ(ctx, 0xB9, 0x05, 0xC3, 0x00, 0x0F);
	} else {
		/* TE start timing is advanced by about 3msec due to SV-Sync
		 *	default value : 2339(active line) + 15(vbp+1) - 2 = 0x930
		 *	modified value : default value - 439(modifying line) = 0x77A
		 */
		EXYNOS_DCS_WRITE_SEQ(ctx, 0xB9, 0x07, 0x7A, 0x00, 0x0F);
	}
#endif

	/* {0xF2, 0xXX}; 120HS : 0x01, 60HS : 0x00, 60NS : 0x01 */
	/* {0x60, 0xXX}; 120HS : 0x00, 60HS : 0x08, 60NS : 0x18 */
	if (vrefresh == 60) {
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9F, 0xA5, 0xA5);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0xF2, 0x01);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x60, 0x18);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9F, 0x5A, 0x5A);
	} else if (vrefresh == 120) {
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9F, 0xA5, 0xA5);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0xF2, 0x01);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x60, 0x00);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9F, 0x5A, 0x5A);
	} else if (vrefresh == 30) {
		// lp mode
	} else {
		panel_err(ctx, "not supported fps(%d)\n", vrefresh);
		goto end;
	}

	/* Panelupdate : gamma set, ltps set, transition control update */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xF7, 0x0F);

end:
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xF0, 0xA5, 0xA5);

	panel_info(ctx, "-\n");
}

static void s6e3fac_mode_set(struct exynos_panel *ctx,
		const struct exynos_panel_mode *pmode, unsigned int flags)
{
	panel_info(ctx, "+\n");

	mutex_lock(&ctx->panel_cmd_lock);
	if (ctx->enabled && (SEAMLESS_MODESET_VREF & flags))
		s6e3fac_set_vrefresh(ctx, &pmode->mode);
	mutex_unlock(&ctx->panel_cmd_lock);

	panel_info(ctx, "-\n");
}

static void s6e3fac_lp_mode_set(struct exynos_panel *ctx,
		const struct exynos_panel_mode *pmode)
{
	if (!ctx->enabled)
		return;

	panel_info(ctx, "enter %dhz LP mode\n", drm_mode_vrefresh(&pmode->mode));
}

static int s6e3fac_enable(struct drm_panel *panel)
{
	struct exynos_panel *ctx = container_of(panel, struct exynos_panel, panel);
	const struct exynos_panel_mode *pmode = ctx->current_mode;

	panel_info(ctx, "+\n");
	if (!pmode) {
		panel_err(ctx, "no current mode set\n");
		return -EINVAL;
	}

	exynos_panel_reset(ctx);

	/* DSC related configuration */
	exynos_dcs_compression_mode(ctx, true);
	EXYNOS_PPS_LONG_WRITE_TABLE(ctx, SEQ_PPS_SLICE);

	if (ctx->vddr) {
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9f, 0xa5, 0xa5);
		EXYNOS_DCS_WRITE_SEQ_DELAY(ctx, 127, 0x11);
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x9f, 0x5a, 0x5a);
	} else {
		EXYNOS_DCS_WRITE_SEQ_DELAY(ctx, 10, 0x11);
	}

	EXYNOS_DCS_WRITE_SEQ(ctx, 0xf0, 0x5a, 0x5a);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xfc, 0x5a, 0x5a);

	/* CASET */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x2a, 0x00, 0x00, 0x04, 0x37);
	/* PASET */
	if (ctx->vddr)
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x2b, 0x00, 0x00, 0x09, 0x23);
	else
		EXYNOS_DCS_WRITE_SEQ(ctx, 0x2b, 0x00, 0x00, 0x09, 0x5f);

	/* ESD flag: [2]=VLIN3, [6]=VLIN1 error check*/
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xED, 0x04, 0x40, 0x20);

	/* FAB_FFC_1362 */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xB0, 0x00, 0x36, 0xC5);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xC5, 0x01);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xB0, 0x00, 0x3A, 0xC5);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xC5, 0x2D, 0x58);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xB0, 0x00, 0x52, 0xC5);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xC5, 0x2D, 0x58);

	/* enable brightness control */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x53, 0x28);

	/* ACL on */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x55, 0x01);

	/* Default brightness aor40% */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x51, 0x02, 0xED);

	/* Panelupdate : gamma set, ltps set, transition control update */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xF7, 0x0F);

	/* TE on */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x35);

	/* TSP HSYNC */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xB9, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00,
			0x00, 0x11, 0x03);

	/* vrefresh rate configuration */
	s6e3fac_set_vrefresh(ctx, &pmode->mode);

	EXYNOS_DCS_WRITE_SEQ(ctx, 0xf0, 0xa5, 0xa5);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0xfc, 0xa5, 0xa5);

	/* display on */
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x9F, 0xA5, 0xA5);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x29);
	EXYNOS_DCS_WRITE_SEQ(ctx, 0x9F, 0x5A, 0x5A);
	mutex_lock(&ctx->panel_cmd_lock);
	ctx->enabled = true;
	if (exynos_panel_mdnie_apply(ctx))
		panel_warn(ctx, "could not restore mDNIe settings\n");
	mutex_unlock(&ctx->panel_cmd_lock);

	if (pmode->exynos_mode.is_lp_mode)
		s6e3fac_lp_mode_set(ctx, pmode);


	panel_info(ctx, "-\n");

	return 0;
}

/* drm_display_mode
 *
 * @clock: vtotal * htotal * fps / 1000
 * @hdisplay = horizon resolution
 * @hsync_start = hdisplay + hfp
 * @hsync_end = hdisplay + hfp + hsa
 * @htotal = hdisplay + hfp + hsa + hbp
 * @vdisplay = vertical resolution,
 * @vsync_start = vdisplay + vfp
 * @vsync_end = vdisplay + vfp + vsa
 * @vtotal = vdisplay + vfp + vsa + + vbp
 */
static const struct exynos_panel_mode s6e3fac_mode[] = {
	{
		.mode = { DRM_MODE("1080x2340@60", DRM_MODE_TYPE_DRIVER, 153158,
				1080, 1081, 1082, 1083, 0, 2340, 2355, 2356,
				2357, 0, 0) },
		.exynos_mode = { EXYNOS_MODE(MIPI_DSI_CLOCK_NON_CONTINUOUS,
				8, false, true, 2, 2, 117)},
	},
	{
		.mode = { DRM_MODE("1080x2340@120", DRM_MODE_TYPE_DRIVER, 306316,
				1080, 1081, 1082, 1083, 0, 2340, 2355, 2356,
				2357, 0, 0) },
		.exynos_mode = { EXYNOS_MODE(MIPI_DSI_CLOCK_NON_CONTINUOUS,
				8, false, true, 2, 2, 117)},
	}
};

static const struct exynos_panel_mode s6e3fac_lp_mode[] = {
	{
		.mode = { DRM_MODE("1080x2340@30", DRM_MODE_TYPE_DRIVER, 76579,
				1080, 1081, 1082, 1083, 0, 2340, 2355, 2356,
				2357, 0, 0) },
		.exynos_mode = { EXYNOS_MODE(MIPI_DSI_CLOCK_NON_CONTINUOUS,
				8, true, true, 2, 2, 117)},
	},
};

static const struct drm_panel_funcs s6e3fac_drm_funcs = {
	.disable = s6e3fac_disable,
	.unprepare = s6e3fac_unprepare,
	.prepare = s6e3fac_prepare,
	.enable = s6e3fac_enable,
	.get_modes = exynos_panel_get_modes,
};

static const struct exynos_panel_funcs s6e3fac_exynos_funcs = {
	.set_brightness = s6e3fac_set_brightness,
	.set_lp_mode = s6e3fac_lp_mode_set,
	.mode_set = s6e3fac_mode_set,
};

const struct exynos_panel_desc samsung_s6e3fac = {
	.data_lane_cnt = 4,
	.max_brightness = 1023, /* TODO check */
	.dft_brightness = 511, /* TODO check */
	.width_mm = 75,
	.height_mm = 165,
	.modes = s6e3fac_mode,
	.num_modes = ARRAY_SIZE(s6e3fac_mode),
	.lp_modes = s6e3fac_lp_mode,
	.num_lp_modes = ARRAY_SIZE(s6e3fac_lp_mode),
	.panel_func = &s6e3fac_drm_funcs,
	.exynos_panel_func = &s6e3fac_exynos_funcs,
};

static const struct exynos_panel_desc samsung_s6e3fac_r0 = {
	.data_lane_cnt = 4,
	.max_brightness = ARRAY_SIZE(s6e3fac_r0_brightness) - 1,
	.dft_brightness = 128,
	.width_mm = 75,
	.height_mm = 165,
	.modes = s6e3fac_mode,
	.num_modes = ARRAY_SIZE(s6e3fac_mode),
	.lp_modes = s6e3fac_lp_mode,
	.num_lp_modes = ARRAY_SIZE(s6e3fac_lp_mode),
	.panel_func = &s6e3fac_drm_funcs,
	.exynos_panel_func = &s6e3fac_exynos_funcs,
};

static const struct of_device_id exynos_panel_of_match[] = {
	{ .compatible = "samsung,s6e3fac-rainbow-r0", .data = &samsung_s6e3fac_r0 },
	{ .compatible = "samsung,s6e3fac", .data = &samsung_s6e3fac },
	{ }
};
MODULE_DEVICE_TABLE(of, exynos_panel_of_match);

static int s6e3fac_probe(struct mipi_dsi_device *dsi)
{
	int ret = exynos_panel_probe(dsi);

	if (!ret && of_device_is_compatible(dsi->dev.of_node, "samsung,s6e3fac-rainbow-r0"))
		exynos_panel_mdnie_register(mipi_dsi_get_drvdata(dsi), &s6e3fac_mdnie_data);
	return ret;
}

static void s6e3fac_remove(struct mipi_dsi_device *dsi)
{
	exynos_panel_mdnie_unregister(mipi_dsi_get_drvdata(dsi));
	exynos_panel_remove(dsi);
}

static struct mipi_dsi_driver exynos_panel_driver = {
	.probe = s6e3fac_probe,
	.remove = s6e3fac_remove,
	.driver = {
		.name = "panel-samsung-s6e3fac",
		.of_match_table = exynos_panel_of_match,
	},
};
module_mipi_dsi_driver(exynos_panel_driver);

MODULE_AUTHOR("Wonyoeng choi <won0.choi@samsung.com>");
MODULE_DESCRIPTION("MIPI-DSI based Samsung s6e3fac panel driver");
MODULE_LICENSE("GPL");
