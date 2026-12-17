// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2021 MediaTek Inc.
 */

#include <linux/backlight.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_panel.h>
#include <drm/drm_modes.h>
#include <linux/delay.h>
#include <drm/drm_connector.h>
#include <drm/drm_device.h>
#include <linux/gpio/consumer.h>
#include <linux/regulator/consumer.h>
#include <video/mipi_display.h>
#include <video/of_videomode.h>
#include <video/videomode.h>
#include <linux/module.h>
#include <linux/of_platform.h>
#include <linux/of_graph.h>
#include <linux/platform_device.h>
#define CONFIG_MTK_PANEL_EXT
#if defined(CONFIG_MTK_PANEL_EXT)
#include "../mediatek/mediatek_v2/mtk_panel_ext.h"
#include "../mediatek/mediatek_v2/mtk_log.h"
#include "../mediatek/mediatek_v2/mtk_drm_graphics_base.h"
#endif

#include "../../../misc/mediatek/gate_ic/gate_i2c.h"


#define VAC			(2560)
#define HAC			(3840)
#define FRAME_HEIGHT		(2560)
#define FRAME_WIDTH		(3840)
#define DATA_RATE		(1095)
/*----------------144hz------------------*/
#define HSA_144			(22)
#define HBP_144			(70)
#define HFP_144			(84)
#define VSA_144			(2)
#define VBP_144			(22)
#define VFP_144			(78)
#define DATA_RATE_KHZ_144HZ	(1094700)

/*----------------120hz,60hz,30hz------------------*/
#define HSA_120			(22)
#define HBP_120			(120)
#define HFP_120			(129)
#define VSA_120			(2)
#define VBP_120			(228)
#define VFP_120			(70)
#define VFP_60			(2930)
#define VFP_30			(8650)
#define DATA_RATE_KHZ_120HZ	(1094700)
/*-----------------90hz,50hz,48hz----------------------*/
#define HSA_90			(22)
#define HBP_90			(260)
#define HFP_90			(318)
#define VSA_90			(2)
#define VBP_90			(188)
#define VFP_90			(52)
#define VFP_50			(2294)
#define VFP_48			(2504)
#define DATA_RATE_KHZ_90HZ	(1094700)

#define PHYSICAL_WIDTH  234662
#define PHYSICAL_HEIGHT 156442

struct panel_desc {
	const struct drm_display_mode *modes;
	unsigned int bpc;

	/**
	 * @width_mm: width of the panel's active display area
	 * @height_mm: height of the panel's active display area
	 */
	struct {
		unsigned int width_mm;
		unsigned int height_mm;
	} size;

	unsigned long mode_flags;
	enum mipi_dsi_pixel_format format;
	const struct panel_init_cmd *init_cmds;
	unsigned int lanes;
};

struct boe {
	struct device *dev;
	struct mipi_dsi_device *dsi;
	struct drm_panel panel;
	struct backlight_device *backlight;
	struct gpio_desc *reset_gpio;
	struct gpio_desc *bias_pos;
	struct gpio_desc *bias_neg;
	struct regulator *reg;
	bool prepared;
	bool enabled;
	int error;
	unsigned int gate_ic;
	bool display_dual_swap;
};

#define boe_dcs_write_seq(ctx, seq...)                                     \
	({                                                                     \
		const u8 d[] = {seq};                                          \
		BUILD_BUG_ON_MSG(ARRAY_SIZE(d) > 64,                           \
				 "DCS sequence too big for stack");            \
		boe_dcs_write(ctx, d, ARRAY_SIZE(d));                      \
	})
#define boe_dcs_write_seq_static(ctx, seq...)                              \
	({                                                                     \
		static const u8 d[] = {seq};                                   \
		boe_dcs_write(ctx, d, ARRAY_SIZE(d));                      \
	})

static inline struct boe *panel_to_boe(struct drm_panel *panel)
{
	return container_of(panel, struct boe, panel);
}

#ifdef PANEL_SUPPORT_READBACK
static int boe_dcs_read(struct boe *ctx, u8 cmd, void *data, size_t len)
{
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	ssize_t ret;

	if (ctx->error < 0)
		return 0;

	ret = mipi_dsi_dcs_read(dsi, cmd, data, len);
	if (ret < 0) {
		dev_err(ctx->dev, "error %d reading dcs seq:(%#x)\n", ret, cmd);
		ctx->error = ret;
	}

	return ret;
}

static void boe_panel_get_data(struct boe *ctx)
{
	u8 buffer[3] = {0};
	static int ret;

	if (ret == 0) {
		ret = boe_dcs_read(ctx, 0x0A, buffer, 1);
		dev_info(ctx->dev, "return %d data(0x%08x) to dsi engine\n",
			 ret, buffer[0] | (buffer[1] << 8));
	}
}
#endif

static void boe_dcs_write(struct boe *ctx, const void *data, size_t len)
{
	struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
	ssize_t ret;
	char *addr;

	if (ctx->error < 0)
		return;

	addr = (char *)data;
	if ((int)*addr < 0xB0)
		ret = mipi_dsi_dcs_write_buffer(dsi, data, len);
	else
		ret = mipi_dsi_generic_write(dsi, data, len);

	if (ret < 0) {
		dev_err(ctx->dev, "error %zd writing seq: %ph\n", ret, data);
		ctx->error = ret;
	}
}

/* rc_buf_thresh will right shift 6bits (which means the values here will be divided by 64)
 * when setting to PPS8~PPS11 registers in mtk_dsc_config() function, so the original values
 * need left sihft 6bit (which means the original values are multiplied by 64), so that
 * PPS8~PPS11 registers can get right setting
 */
static unsigned int rc_buf_thresh[14] = {
	896, 1792, 2688, 3584, 4480, 5376, 6272,
	6720, 7168, 7616, 7744, 7872, 8000, 8064,
};
static unsigned int range_min_qp[15]={0, 4, 5,  5,  7,  7,  7,  7,  7,  7,   9,   9,   9,   13,   16};
static unsigned int range_max_qp[15]={8, 8, 9,  10,  11,  11,  11,  12,  13,  14,  14,  15,  15,  16,  17};
static int range_bpg_ofs[15]={2, 0, 0, -2, -4, -6, -8, -8, -8, -10, -10, -12, -12, -12, -12};

static void boe_panel_init(struct boe *ctx)
{
	pr_info("%s +\n", __func__);

	gpiod_set_value(ctx->reset_gpio, 1);
	mdelay(5);
	gpiod_set_value(ctx->reset_gpio, 0);
	mdelay(5);
	gpiod_set_value(ctx->reset_gpio, 1);
	mdelay(11);

	boe_dcs_write_seq_static(ctx, 0xFF,0x23);
	boe_dcs_write_seq_static(ctx, 0xFB,0x01);
	boe_dcs_write_seq_static(ctx, 0x89,0xA4);
	boe_dcs_write_seq_static(ctx, 0x8B,0xC1);

	boe_dcs_write_seq_static(ctx, 0xFF,0x27);
	boe_dcs_write_seq_static(ctx, 0xFB,0x01);
	boe_dcs_write_seq_static(ctx, 0xD0,0x23);
	boe_dcs_write_seq_static(ctx, 0xD1,0x05,0x05);

	boe_dcs_write_seq_static(ctx, 0xFF,0x25);
	boe_dcs_write_seq_static(ctx, 0xFB,0x01);
	boe_dcs_write_seq_static(ctx, 0x19,0x1F);
	boe_dcs_write_seq_static(ctx, 0xFF,0xF0);
	boe_dcs_write_seq_static(ctx, 0xFB,0x01);
	boe_dcs_write_seq_static(ctx, 0xE6,0x02);

	boe_dcs_write_seq_static(ctx, 0xFF,0xD0);
	boe_dcs_write_seq_static(ctx, 0xFB,0x01);
	boe_dcs_write_seq_static(ctx, 0x1C,0x99);
	boe_dcs_write_seq_static(ctx, 0x1D,0x09);

	boe_dcs_write_seq_static(ctx, 0xFF,0x10);
	boe_dcs_write_seq_static(ctx, 0xFB,0x01);
	boe_dcs_write_seq_static(ctx, 0x3B,0x03,0xE6,0x46,0x04,0x04,0x00,0x80,0x18,0xBE);
	boe_dcs_write_seq_static(ctx, 0x60,0x00);
	boe_dcs_write_seq_static(ctx, 0x90,0x03,0x00);
	boe_dcs_write_seq_static(ctx, 0x91, 0xAB, 0xA8, 0x00, 0x14, 0xD2, 0x00,
				 0x00, 0x00, 0x02, 0x52, 0x00, 0x0D, 0x05,
				 0x7A, 0x02, 0xDD);
	boe_dcs_write_seq_static(ctx, 0x92,0x10,0xF0);
	boe_dcs_write_seq_static(ctx, 0xB2,0x91,0x80);
	boe_dcs_write_seq_static(ctx, 0xB3,0x40);
	boe_dcs_write_seq_static(ctx, 0x11);
	mdelay(101);
	boe_dcs_write_seq_static(ctx, 0x29);
	mdelay(20);

	pr_info("%s -\n", __func__);
}

static int boe_disable(struct drm_panel *panel)
{
	struct boe *ctx = panel_to_boe(panel);

	pr_info("%s+++\n", __func__);

	if (!ctx->enabled)
		return 0;

	if (ctx->backlight) {
		ctx->backlight->props.power = FB_BLANK_POWERDOWN;
		backlight_update_status(ctx->backlight);
	}

	ctx->enabled = false;

	pr_info("%s---\n", __func__);

	return 0;
}

static int boe_unprepare(struct drm_panel *panel)
{
	struct boe *ctx = panel_to_boe(panel);

	pr_info("%s+++\n", __func__);

	if (!ctx->prepared)
		return 0;

	boe_dcs_write_seq_static(ctx, 0x28);
	usleep_range(10000, 11000);
	boe_dcs_write_seq_static(ctx, 0x10);
	msleep(100);

	gpiod_set_value(ctx->reset_gpio, 0);
	usleep_range(3000, 3100);

	if (ctx->gate_ic == 0) {
		gpiod_set_value(ctx->bias_neg, 0);
		usleep_range(3000, 3100);
		gpiod_set_value(ctx->bias_pos, 0);
		usleep_range(4000, 4100);
	}
#if IS_ENABLED(CONFIG_RT4831A_I2C)
	else if (ctx->gate_ic == 4831) {
		pr_info("%s, Using gate-ic 4831\n", __func__);
		_gate_ic_i2c_panel_bias_enable(0);
		_gate_ic_Power_off();
	}
#endif
	ctx->error = 0;
	ctx->prepared = false;

	pr_info("%s---\n", __func__);

	return 0;
}
static int boe_prepare(struct drm_panel *panel)
{
	struct boe *ctx = panel_to_boe(panel);
	int ret;

	pr_info("%s+++\n", __func__);

	if (ctx->prepared)
		return 0;

#if IS_ENABLED(CONFIG_RT4831A_I2C)
	if (ctx->gate_ic == 4831) {
		pr_info("%s, Using gate-ic 4831\n", __func__);
		_gate_ic_Power_on();
		/*rt4831a co-work with leds_i2c*/
		_gate_ic_i2c_panel_bias_enable(1);
		usleep_range(5000, 5100);
	}
#endif
	if (ctx->gate_ic == 0) {
		gpiod_set_value(ctx->bias_pos, 1);
		usleep_range(5000, 5100);
		gpiod_set_value(ctx->bias_neg, 1);
		usleep_range(5000, 5100);
	}

	boe_panel_init(ctx);
	ret = ctx->error;
	if (ret < 0) {
		pr_info("Send initial code error!\n");
		boe_unprepare(panel);
	}

	ctx->prepared = true;

#if defined(CONFIG_MTK_PANEL_EXT)
	mtk_panel_tch_rst(panel);
#endif

#ifdef PANEL_SUPPORT_READBACK
	lcm_panel_get_data(ctx);
#endif

	pr_info("%s---\n", __func__);

	return ret;
}

static int boe_enable(struct drm_panel *panel)
{
	struct boe *ctx = panel_to_boe(panel);

	pr_info("%s+++\n", __func__);

	if (ctx->enabled)
		return 0;

	if (ctx->backlight) {
		ctx->backlight->props.power = FB_BLANK_UNBLANK;
		backlight_update_status(ctx->backlight);
	}

	ctx->enabled = true;

	pr_info("%s---\n", __func__);

	return 0;
}

static struct drm_display_mode perf_mode_144hz = {
	.clock = (HAC + HFP_144 + HSA_144 + HBP_144)*(VAC + VFP_144 + VSA_144 + VBP_144)*144/1000,
	.hdisplay = HAC,
	.hsync_start = HAC + HFP_144,
	.hsync_end = HAC + HFP_144 + HSA_144,
	.htotal = HAC + HFP_144 + HSA_144+ HBP_144,
	.vdisplay = VAC,
	.vsync_start = VAC + VFP_144,
	.vsync_end = VAC + VFP_144 + VSA_144,
	.vtotal = VAC + VFP_144+ VSA_144 + VBP_144,
};

static struct drm_display_mode perf_mode_120hz = {
	.clock = (HAC + HFP_120 + HSA_120 + HBP_120)*(VAC + VFP_120 + VSA_120 + VBP_120)*120/1000,
	.hdisplay = HAC,
	.hsync_start = HAC + HFP_120,
	.hsync_end = HAC + HFP_120 + HSA_120,
	.htotal = HAC + HFP_120 + HSA_120+ HBP_120,
	.vdisplay = VAC,
	.vsync_start = VAC + VFP_120,
	.vsync_end = VAC + VFP_120 + VSA_120,
	.vtotal = VAC + VFP_120+ VSA_120 + VBP_120,
};

static struct drm_display_mode perf_mode_60hz = {
	.clock = (HAC + HFP_120 + HSA_120 + HBP_120)*(VAC + VFP_60 + VSA_120 + VBP_120)*60/1000,
	.hdisplay = HAC,
	.hsync_start = HAC + HFP_120,
	.hsync_end = HAC + HFP_120 + HSA_120,
	.htotal = HAC + HFP_120 + HSA_120+ HBP_120,
	.vdisplay = VAC,
	.vsync_start = VAC + VFP_60,
	.vsync_end = VAC + VFP_60 + VSA_120,
	.vtotal = VAC + VFP_60+ VSA_120 + VBP_120,
};

static struct drm_display_mode perf_mode_30hz = {
	.clock = (HAC + HFP_120 + HSA_120 + HBP_120)*(VAC + VFP_30 + VSA_120 + VBP_120)*30/1000,
	.hdisplay = HAC,
	.hsync_start = HAC + HFP_120,
	.hsync_end = HAC + HFP_120 + HSA_120,
	.htotal = HAC + HFP_120 + HSA_120+ HBP_120,
	.vdisplay = VAC,
	.vsync_start = VAC + VFP_30,
	.vsync_end = VAC + VFP_30 + VSA_120,
	.vtotal = VAC + VFP_30+ VSA_120 + VBP_120,
};

static struct drm_display_mode perf_mode_90hz = {
	.clock = (HAC + HFP_90 + HSA_90 + HBP_90)*(VAC + VFP_90 + VSA_90 + VBP_90)*90/1000,
	.hdisplay = HAC,
	.hsync_start = HAC + HFP_90,
	.hsync_end = HAC + HFP_90 + HSA_90,
	.htotal = HAC + HFP_90 + HSA_90+ HBP_90,
	.vdisplay = VAC,
	.vsync_start = VAC + VFP_90,
	.vsync_end = VAC + VFP_90 + VSA_90,
	.vtotal = VAC + VFP_90+ VSA_90 + VBP_90,
};

#if defined(CONFIG_MTK_PANEL_EXT)
static struct mtk_panel_params ext_params_144hz = {
	.pll_clk = DATA_RATE / 2,
	.physical_width_um = PHYSICAL_WIDTH,
	.physical_height_um = PHYSICAL_HEIGHT,
	.data_rate = DATA_RATE,
	.data_rate_khz = DATA_RATE_KHZ_144HZ,
	.is_cphy = 1,
	.output_mode = MTK_PANEL_DUAL_PORT,
	.lcm_cmd_if = MTK_PANEL_DUAL_PORT,
	.vdo_per_frame_lp_enable = 1,
	// .cust_esd_check = 0,
	// .esd_check_enable = 1,
	// .lcm_esd_check_table[0] = {
	//	.cmd = 0x00,
	//	.count = 1,
	//	.para_list[0] = 0x9c,
	// },
	.phy_timcon = {
		.da_hs_exit = 0x13, //old 0x15
		.hs_prpr = 0x0a, //old 0x08
	},
	.lp_perline_en = 0,//clk per line lp
	.change_fps_by_vfp_send_cmd=0,
	.lcm_color_mode = MTK_DRM_COLOR_MODE_DISPLAY_P3,
	.dsc_params = {
		.enable                =  1,
		.dual_dsc_enable       =  1,
		.ver                   =  18,
		.slice_mode            =  1,
		.rgb_swap              =  0,
		.dsc_cfg               =  40,
		.rct_on                =  1,
		.bit_per_channel       =  10,
		.dsc_line_buf_depth    =  11,
		.bp_enable             =  1,
		.bit_per_pixel         =  128,
		.pic_height            =  2560,
		.pic_width             =  1920,
		.slice_height          =  20,
		.slice_width           =  960,
		.chunk_size            =  960,
		.xmit_delay            =  512,
		.dec_delay             =  776,
		.scale_value           =  32,
		.increment_interval    =  594,
		.decrement_interval    =  13,
		.line_bpg_offset       =  13,
		.nfl_bpg_offset        =  1402,
		.slice_bpg_offset      =  733,
		.initial_offset        =  6144,
		.final_offset          =  4336,
		.flatness_minqp        =  7,
		.flatness_maxqp        =  16,
		.rc_model_size         =  8192,
		.rc_edge_factor        =  6,
		.rc_quant_incr_limit0  =  15,
		.rc_quant_incr_limit1  =  15,
		.rc_tgt_offset_hi      =  3,
		.rc_tgt_offset_lo      =  3,
		.ext_pps_cfg = {
			.enable = 1,
			.rc_buf_thresh = rc_buf_thresh,
			.range_min_qp = range_min_qp,
			.range_max_qp = range_max_qp,
			.range_bpg_ofs = range_bpg_ofs,
		},
	},
};

static struct mtk_panel_params ext_params_120hz = {
	.pll_clk = DATA_RATE / 2,
	.physical_width_um = PHYSICAL_WIDTH,
	.physical_height_um = PHYSICAL_HEIGHT,
	.data_rate = DATA_RATE,
	.data_rate_khz = DATA_RATE_KHZ_120HZ,
	.is_cphy = 1,
	.output_mode = MTK_PANEL_DUAL_PORT,
	.lcm_cmd_if = MTK_PANEL_DUAL_PORT,
	.vdo_per_frame_lp_enable = 1,
	// .cust_esd_check = 0,
	// .esd_check_enable = 1,
	// .lcm_esd_check_table[0] = {
	//	.cmd = 0x00,
	//	.count = 1,
	//	.para_list[0] = 0x9c,
	// },
	.phy_timcon = {
		.da_hs_exit = 0x13, //old 0x15
		.hs_prpr = 0x0a, //old 0x08
	},
	.lp_perline_en = 0,//clk per line lp
	.change_fps_by_vfp_send_cmd=0,
	.lcm_color_mode = MTK_DRM_COLOR_MODE_DISPLAY_P3,
	.dsc_params = {
		.enable                =  1,
		.dual_dsc_enable       =  1,
		.ver                   =  18,
		.slice_mode            =  1,
		.rgb_swap              =  0,
		.dsc_cfg               =  40,
		.rct_on                =  1,
		.bit_per_channel       =  10,
		.dsc_line_buf_depth    =  11,
		.bp_enable             =  1,
		.bit_per_pixel         =  128,
		.pic_height            =  2560,
		.pic_width             =  1920,
		.slice_height          =  20,
		.slice_width           =  960,
		.chunk_size            =  960,
		.xmit_delay            =  512,
		.dec_delay             =  776,
		.scale_value           =  32,
		.increment_interval    =  594,
		.decrement_interval    =  13,
		.line_bpg_offset       =  13,
		.nfl_bpg_offset        =  1402,
		.slice_bpg_offset      =  733,
		.initial_offset        =  6144,
		.final_offset          =  4336,
		.flatness_minqp        =  7,
		.flatness_maxqp        =  16,
		.rc_model_size         =  8192,
		.rc_edge_factor        =  6,
		.rc_quant_incr_limit0  =  15,
		.rc_quant_incr_limit1  =  15,
		.rc_tgt_offset_hi      =  3,
		.rc_tgt_offset_lo      =  3,
		.ext_pps_cfg = {
			.enable = 1,
			.rc_buf_thresh = rc_buf_thresh,
			.range_min_qp = range_min_qp,
			.range_max_qp = range_max_qp,
			.range_bpg_ofs = range_bpg_ofs,
		},
	},
};

static struct mtk_panel_params ext_params_60hz = {
	.pll_clk = DATA_RATE / 2,
	.physical_width_um = PHYSICAL_WIDTH,
	.physical_height_um = PHYSICAL_HEIGHT,
	.data_rate = DATA_RATE,
	.data_rate_khz = DATA_RATE_KHZ_120HZ,
	.is_cphy = 1,
	.output_mode = MTK_PANEL_DUAL_PORT,
	.lcm_cmd_if = MTK_PANEL_DUAL_PORT,
	.vdo_per_frame_lp_enable = 1,
	// .cust_esd_check = 0,
	// .esd_check_enable = 1,
	// .lcm_esd_check_table[0] = {
	//	.cmd = 0x00,
	//	.count = 1,
	//	.para_list[0] = 0x9c,
	// },
	.phy_timcon = {
		.da_hs_exit = 0x13, //old 0x15
		.hs_prpr = 0x0a, //old 0x08
	},
	.lp_perline_en = 0,//clk per line lp
	.change_fps_by_vfp_send_cmd=0,
	.lcm_color_mode = MTK_DRM_COLOR_MODE_DISPLAY_P3,
	.dsc_params = {
		.enable                =  1,
		.dual_dsc_enable       =  1,
		.ver                   =  18,
		.slice_mode            =  1,
		.rgb_swap              =  0,
		.dsc_cfg               =  40,
		.rct_on                =  1,
		.bit_per_channel       =  10,
		.dsc_line_buf_depth    =  11,
		.bp_enable             =  1,
		.bit_per_pixel         =  128,
		.pic_height            =  2560,
		.pic_width             =  1920,
		.slice_height          =  20,
		.slice_width           =  960,
		.chunk_size            =  960,
		.xmit_delay            =  512,
		.dec_delay             =  776,
		.scale_value           =  32,
		.increment_interval    =  594,
		.decrement_interval    =  13,
		.line_bpg_offset       =  13,
		.nfl_bpg_offset        =  1402,
		.slice_bpg_offset      =  733,
		.initial_offset        =  6144,
		.final_offset          =  4336,
		.flatness_minqp        =  7,
		.flatness_maxqp        =  16,
		.rc_model_size         =  8192,
		.rc_edge_factor        =  6,
		.rc_quant_incr_limit0  =  15,
		.rc_quant_incr_limit1  =  15,
		.rc_tgt_offset_hi      =  3,
		.rc_tgt_offset_lo      =  3,
		.ext_pps_cfg = {
			.enable = 1,
			.rc_buf_thresh = rc_buf_thresh,
			.range_min_qp = range_min_qp,
			.range_max_qp = range_max_qp,
			.range_bpg_ofs = range_bpg_ofs,
		},
	},
};

static struct mtk_panel_params ext_params_30hz = {
	.pll_clk = DATA_RATE / 2,
	.physical_width_um = PHYSICAL_WIDTH,
	.physical_height_um = PHYSICAL_HEIGHT,
	.data_rate = DATA_RATE,
	.data_rate_khz = DATA_RATE_KHZ_120HZ,
	.is_cphy = 1,
	.output_mode = MTK_PANEL_DUAL_PORT,
	.lcm_cmd_if = MTK_PANEL_DUAL_PORT,
	.vdo_per_frame_lp_enable = 1,
	// .cust_esd_check = 0,
	// .esd_check_enable = 1,
	// .lcm_esd_check_table[0] = {
	//	.cmd = 0x00,
	//	.count = 1,
	//	.para_list[0] = 0x9c,
	// },
	.phy_timcon = {
		.da_hs_exit = 0x13, //old 0x15
		.hs_prpr = 0x0a, //old 0x08
	},
	.lp_perline_en = 0,//clk per line lp
	.change_fps_by_vfp_send_cmd=0,
	.lcm_color_mode = MTK_DRM_COLOR_MODE_DISPLAY_P3,
	.dsc_params = {
		.enable                =  1,
		.dual_dsc_enable       =  1,
		.ver                   =  18,
		.slice_mode            =  1,
		.rgb_swap              =  0,
		.dsc_cfg               =  40,
		.rct_on                =  1,
		.bit_per_channel       =  10,
		.dsc_line_buf_depth    =  11,
		.bp_enable             =  1,
		.bit_per_pixel         =  128,
		.pic_height            =  2560,
		.pic_width             =  1920,
		.slice_height          =  20,
		.slice_width           =  960,
		.chunk_size            =  960,
		.xmit_delay            =  512,
		.dec_delay             =  776,
		.scale_value           =  32,
		.increment_interval    =  594,
		.decrement_interval    =  13,
		.line_bpg_offset       =  13,
		.nfl_bpg_offset        =  1402,
		.slice_bpg_offset      =  733,
		.initial_offset        =  6144,
		.final_offset          =  4336,
		.flatness_minqp        =  7,
		.flatness_maxqp        =  16,
		.rc_model_size         =  8192,
		.rc_edge_factor        =  6,
		.rc_quant_incr_limit0  =  15,
		.rc_quant_incr_limit1  =  15,
		.rc_tgt_offset_hi      =  3,
		.rc_tgt_offset_lo      =  3,
		.ext_pps_cfg = {
			.enable = 1,
			.rc_buf_thresh = rc_buf_thresh,
			.range_min_qp = range_min_qp,
			.range_max_qp = range_max_qp,
			.range_bpg_ofs = range_bpg_ofs,
		},
	},
};

static struct mtk_panel_params ext_params_90hz = {
	.pll_clk = DATA_RATE / 2,
	.physical_width_um = PHYSICAL_WIDTH,
	.physical_height_um = PHYSICAL_HEIGHT,
	.data_rate = DATA_RATE,
	.data_rate_khz = DATA_RATE_KHZ_90HZ,
	.is_cphy = 1,
	.output_mode = MTK_PANEL_DUAL_PORT,
	.lcm_cmd_if = MTK_PANEL_DUAL_PORT,
	.vdo_per_frame_lp_enable = 1,
	// .cust_esd_check = 0,
	// .esd_check_enable = 1,
	// .lcm_esd_check_table[0] = {
	//	.cmd = 0x00,
	//	.count = 1,
	//	.para_list[0] = 0x9c,
	// },
	.phy_timcon = {
		.da_hs_exit = 0x13, //old 0x15
		.hs_prpr = 0x0a, //old 0x08
	},
	.lp_perline_en = 0,//clk per line lp
	.change_fps_by_vfp_send_cmd=0,
	.lcm_color_mode = MTK_DRM_COLOR_MODE_DISPLAY_P3,
	.dsc_params = {
		.enable                =  1,
		.dual_dsc_enable       =  1,
		.ver                   =  18,
		.slice_mode            =  1,
		.rgb_swap              =  0,
		.dsc_cfg               =  40,
		.rct_on                =  1,
		.bit_per_channel       =  10,
		.dsc_line_buf_depth    =  11,
		.bp_enable             =  1,
		.bit_per_pixel         =  128,
		.pic_height            =  2560,
		.pic_width             =  1920,
		.slice_height          =  20,
		.slice_width           =  960,
		.chunk_size            =  960,
		.xmit_delay            =  512,
		.dec_delay             =  776,
		.scale_value           =  32,
		.increment_interval    =  594,
		.decrement_interval    =  13,
		.line_bpg_offset       =  13,
		.nfl_bpg_offset        =  1402,
		.slice_bpg_offset      =  733,
		.initial_offset        =  6144,
		.final_offset          =  4336,
		.flatness_minqp        =  7,
		.flatness_maxqp        =  16,
		.rc_model_size         =  8192,
		.rc_edge_factor        =  6,
		.rc_quant_incr_limit0  =  15,
		.rc_quant_incr_limit1  =  15,
		.rc_tgt_offset_hi      =  3,
		.rc_tgt_offset_lo      =  3,
		.ext_pps_cfg = {
			.enable = 1,
			.rc_buf_thresh = rc_buf_thresh,
			.range_min_qp = range_min_qp,
			.range_max_qp = range_max_qp,
			.range_bpg_ofs = range_bpg_ofs,
		},
	},
};
#endif

static int panel_ext_reset(struct drm_panel *panel, int on)
{
	struct boe *ctx = panel_to_boe(panel);

	gpiod_set_value(ctx->reset_gpio, on);

	return 0;
}

struct drm_display_mode *get_mode_by_id_hfp(struct drm_connector *connector,
	unsigned int mode)
{
	struct drm_display_mode *m;
	unsigned int i = 0;

	list_for_each_entry(m, &connector->modes, head) {
		if (i == mode)
			return m;
		i++;
	}
	return NULL;
}

static int mtk_panel_ext_param_set(struct drm_panel *panel,
			struct drm_connector *connector, unsigned int mode)
{
	struct mtk_panel_ext *ext = find_panel_ext(panel);
	int ret = 0;
	struct drm_display_mode *m = get_mode_by_id_hfp(connector, mode);

	if (!m) {
		pr_info("[error]%s:%d invalid display_mode\n", __func__, __LINE__);
		return ret;
	}

	if (drm_mode_vrefresh(m) == 144)
		ext->params = &ext_params_144hz;
	else if (drm_mode_vrefresh(m) == 120)
		ext->params = &ext_params_120hz;
	else if (drm_mode_vrefresh(m) == 90)
		ext->params = &ext_params_90hz;
	else if (drm_mode_vrefresh(m) == 60)
		ext->params = &ext_params_60hz;
	else if (drm_mode_vrefresh(m) == 30)
		ext->params = &ext_params_30hz;
	else
		ret = 0;

	pr_info("%s fps:%d.\n", __func__, drm_mode_vrefresh(m));

	return ret;
}

static struct mtk_panel_funcs ext_funcs = {
	.reset = panel_ext_reset,
	.ext_param_set = mtk_panel_ext_param_set,
};

static int boe_get_modes(struct drm_panel *panel,
					struct drm_connector *connector)
{
	struct drm_display_mode *mode;
	struct drm_display_mode *mode2;
	struct drm_display_mode *mode3;
	struct drm_display_mode *mode4;
	struct drm_display_mode *mode5;

	pr_info("%s+++\n", __func__);

	mode = drm_mode_duplicate(connector->dev, &perf_mode_144hz);
	if (!mode) {
		pr_info("failed to add mode %ux%ux@%u\n",
			perf_mode_144hz.hdisplay, perf_mode_144hz.vdisplay,
			drm_mode_vrefresh(&perf_mode_144hz));
		return -ENOMEM;
	}
	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_probed_add(connector, mode);

	mode2 = drm_mode_duplicate(connector->dev, &perf_mode_120hz);
	if (!mode2) {
		dev_info(connector->dev->dev, "failed to add mode %ux%ux@%u\n",
			 perf_mode_120hz.hdisplay, perf_mode_120hz.vdisplay,
			 drm_mode_vrefresh(&perf_mode_120hz));
		return -ENOMEM;
	}
	drm_mode_set_name(mode2);
	mode2->type = DRM_MODE_TYPE_DRIVER;
	drm_mode_probed_add(connector, mode2);

	mode3 = drm_mode_duplicate(connector->dev, &perf_mode_90hz);
	if (!mode3) {
		dev_info(connector->dev->dev, "failed to add mode %ux%ux@%u\n",
			 perf_mode_90hz.hdisplay, perf_mode_90hz.vdisplay,
			 drm_mode_vrefresh(&perf_mode_90hz));
		return -ENOMEM;
	}
	drm_mode_set_name(mode3);
	mode3->type = DRM_MODE_TYPE_DRIVER;
	drm_mode_probed_add(connector, mode3);

	mode4 = drm_mode_duplicate(connector->dev, &perf_mode_60hz);
	if (!mode4) {
		dev_info(connector->dev->dev, "failed to add mode %ux%ux@%u\n",
			 perf_mode_60hz.hdisplay, perf_mode_60hz.vdisplay,
			 drm_mode_vrefresh(&perf_mode_60hz));
		return -ENOMEM;
	}
	drm_mode_set_name(mode4);
	mode4->type = DRM_MODE_TYPE_DRIVER;
	drm_mode_probed_add(connector, mode4);

	mode5 = drm_mode_duplicate(connector->dev, &perf_mode_30hz);
	if (!mode5) {
		dev_info(connector->dev->dev, "failed to add mode %ux%ux@%u\n",
			 perf_mode_30hz.hdisplay, perf_mode_30hz.vdisplay,
			 drm_mode_vrefresh(&perf_mode_30hz));
		return -ENOMEM;
	}
	drm_mode_set_name(mode5);
	mode5->type = DRM_MODE_TYPE_DRIVER;
	drm_mode_probed_add(connector, mode5);

	pr_info("%s---\n", __func__);
	return 1;
}

static const struct drm_panel_funcs boe_drm_funcs = {
	.disable = boe_disable,
	.unprepare = boe_unprepare,
	.prepare = boe_prepare,
	.enable = boe_enable,
	.get_modes = boe_get_modes,
};

static int boe_probe(struct mipi_dsi_device *dsi)
{
	struct device_node *dsi_node, *remote_node = NULL, *endpoint = NULL;
	struct device *dev = &dsi->dev;
	struct device_node *backlight;
#ifdef AP_RESOLUTION_SWITCH
	unsigned int res_switch;
#endif
	struct boe *ctx;
	unsigned int value;
	int ret;

	pr_info("%s+++\n", __func__);

	dsi_node = of_get_parent(dev->of_node);
	if (dsi_node) {
		endpoint = of_graph_get_next_endpoint(dsi_node, NULL);
		if (endpoint) {
			remote_node = of_graph_get_remote_port_parent(endpoint);
			if (!remote_node) {
				pr_info("No panel connected,skip probe lcm\n");
				return -ENODEV;
			}
			pr_info("device node name:%s\n", remote_node->name);
		}
	}
	if (remote_node != dev->of_node) {
		pr_info("%s+ skip probe due to not current lcm\n", __func__);
		return -ENODEV;
	}

	ctx = devm_kzalloc(dev, sizeof(struct boe), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	mipi_dsi_set_drvdata(dsi, ctx);
	ctx->dev = dev;
	dsi->lanes = 3;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_SYNC_PULSE;

#ifdef AP_RESOLUTION_SWITCH
	pr_info("%s+++ %d\n", __func__, __LINE__);
	pr_info(" %d get dts res-switch\n", __LINE__);
	ret = of_property_read_u32(dev->of_node, "res-switch", &res_switch);
	if (ret < 0){
		res_switch = 0;
		pr_info(" %d no use res-switch %d\n", __LINE__, res_switch);
	}else{
		res_switch_type = (enum RES_SWITCH_TYPE)res_switch;
		pr_info(" %d AP res-switch %d\n", __LINE__, res_switch_type);
	}
#endif
	backlight = of_parse_phandle(dev->of_node, "backlight", 0);
	if (backlight) {
		ctx->backlight = of_find_backlight_by_node(backlight);
		of_node_put(backlight);
		if (!ctx->backlight)
			return -EPROBE_DEFER;
	}

	ret = of_property_read_u32(dev->of_node, "gate-ic", &value);
	if (ret < 0) {
		pr_info("%s, Failed to find gate-ic\n", __func__);
		value = 0;
	} else {
		pr_info("%s, Find gate-ic, value=%d\n", __func__, value);
		ctx->gate_ic = value;
	}

	if (ctx->gate_ic == 0) {
		ctx->bias_pos = devm_gpiod_get_index(dev, "bias", 0, GPIOD_OUT_HIGH);
		if (IS_ERR(ctx->bias_pos)) {
			dev_info(dev, "cannot get bias-gpios 0 %ld\n",
				 PTR_ERR(ctx->bias_pos));
			return PTR_ERR(ctx->bias_pos);
		}

		ctx->bias_neg = devm_gpiod_get_index(dev, "bias", 1, GPIOD_OUT_HIGH);
		if (IS_ERR(ctx->bias_neg)) {
			dev_info(dev, "cannot get bias-gpios 1 %ld\n",
				 PTR_ERR(ctx->bias_neg));
			return PTR_ERR(ctx->bias_neg);
		}
	}

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->reset_gpio)) {
		dev_err(dev, "cannot get reset-gpios %ld\n",
			PTR_ERR(ctx->reset_gpio));
		return PTR_ERR(ctx->reset_gpio);
	}

	/*
	 * ctx->hwen = devm_gpiod_get(dev, "pm-enable", GPIOD_OUT_HIGH);
	 * if (IS_ERR(ctx->hwen)) {
	 *	dev_err(dev, "cannot get hwen-gpios %ld\n",
	 *	PTR_ERR(ctx->hwen));
	 *	return PTR_ERR(ctx->hwen);
	 * }
	 * devm_gpiod_put(dev, ctx->hwen);
	 */

	ctx->prepared = true;
	ctx->enabled = true;
	drm_panel_init(&ctx->panel, dev, &boe_drm_funcs, DRM_MODE_CONNECTOR_DSI);

	ctx->panel.dev = dev;
	ctx->panel.funcs = &boe_drm_funcs;

	drm_panel_add(&ctx->panel);

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		dev_err(dev, "mipi_dsi_attach fail, ret=%d\n", ret);
		return -EPROBE_DEFER;
	}

#if defined(CONFIG_MTK_PANEL_EXT)
	mtk_panel_tch_handle_reg(&ctx->panel);
	ret = mtk_panel_ext_create(dev, &ext_params_144hz, &ext_funcs, &ctx->panel);
	if (ret < 0)
		return ret;
#endif

	pr_info("%s-\n", __func__);

	return ret;
}
static void boe_remove(struct mipi_dsi_device *dsi)
{
	struct boe *ctx = mipi_dsi_get_drvdata(dsi);
#if defined(CONFIG_MTK_PANEL_EXT)
	struct mtk_panel_ctx *ext_ctx = find_panel_ctx(&ctx->panel);
#endif

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);

#if defined(CONFIG_MTK_PANEL_EXT)
	if (ext_ctx != NULL) {
		mtk_panel_detach(ext_ctx);
		mtk_panel_remove(ext_ctx);
	}
#endif
}
static const struct of_device_id boe_of_match[] = {
	{
		.compatible = "boe,nt36536e,vdo,144hz",
	},
	{}
};
MODULE_DEVICE_TABLE(of, boe_of_match);
static struct mipi_dsi_driver boe_driver = {
	.probe = boe_probe,
	.remove = boe_remove,
	.driver = {
			.name = "panel-nt36536e-boe-vdo-wqxga-dual-cphy-144hz",
			.owner = THIS_MODULE,
			.of_match_table = boe_of_match,
		},
};
module_mipi_dsi_driver(boe_driver);
MODULE_AUTHOR("Hancheng Liu <hancheng.liu@mediatek.com>");
MODULE_DESCRIPTION("boe nt36536e wqxga3840 Panel Driver");
MODULE_LICENSE("GPL");
