// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2019 MediaTek Inc.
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
#include <linux/regmap.h>

#define CONFIG_MTK_PANEL_EXT
#if defined(CONFIG_MTK_PANEL_EXT)
#include "../../mediatek/mediatek_v2/mtk_panel_ext.h"
#include "../../mediatek/mediatek_v2/mtk_drm_graphics_base.h"
#endif

#include "../../mediatek/mediatek_v2/mtk_corner_pattern/mtk_data_hw_roundedpattern.h"

#ifdef pr_fmt
#undef pr_fmt
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt
#endif

struct lcm {
    struct device *dev;
    struct drm_panel panel;
    struct mipi_dsi_device *dsi;
    struct backlight_device *backlight;
    /* gpio */
    struct regulator *iovcc;
    struct gpio_desc *reset_gpio;
    struct gpio_desc *bl_gpio;

    bool prepared;
    bool enabled;
    int error;
};

/* dsi timing */
#define WIDTH      (1024)
#define HEIGHT     (600)
#define FRAME_RATE (60)
#define HBP        (136)
#define HSA        (24)
#define HFP        (160)
#define VBP        (21)
#define VSA        (2)
#define VFP        (12)

#define DSI_PIXLE_PLL_CLCOK     (146)

#define LCM_PHYSICAL_WIDTH      (146976)
#define LCM_PHYSICAL_HEIGHT     (235161)

/* panel command */
enum dsi_cmd_type {
    INIT_DCS_CMD,
    INIT_GENERIC_CMD,
    DELAY_CMD,
};

struct panel_init_cmd {
    enum dsi_cmd_type type;
    size_t len;
    const char *data;
};

#define _INIT_GENERIC_CMD(...) { \
        .type = INIT_GENERIC_CMD, \
        .len = sizeof((char[]){__VA_ARGS__}), \
        .data = (char[]){__VA_ARGS__} }

#define _INIT_DCS_CMD(...) { \
        .type = INIT_DCS_CMD, \
        .len = sizeof((char[]){__VA_ARGS__}), \
        .data = (char[]){__VA_ARGS__} }

#define _INIT_DELAY_CMD(...) { \
        .type = DELAY_CMD,\
        .len = sizeof((char[]){__VA_ARGS__}), \
        .data = (char[]){__VA_ARGS__} }

static const struct panel_init_cmd lcm_init_cmd[] = {
	_INIT_DCS_CMD(0x30,0x00),
	_INIT_DCS_CMD(0xF7,0x49,0x61,0x02,0x00),
	_INIT_DCS_CMD(0x30,0x01),
	_INIT_DCS_CMD(0x04,0x0C),
	_INIT_DCS_CMD(0x0B,0x13),
	_INIT_DCS_CMD(0x1F,0x00),
	_INIT_DCS_CMD(0x23,0x38),
	_INIT_DCS_CMD(0x28,0x18),
	_INIT_DCS_CMD(0x29,0x29),
	_INIT_DCS_CMD(0x2A,0x01),
	_INIT_DCS_CMD(0x2B,0x29),
	_INIT_DCS_CMD(0x2C,0x01),
	_INIT_DCS_CMD(0x30,0x02),
	_INIT_DCS_CMD(0x00,0x05),
	_INIT_DCS_CMD(0x01,0x22),
	_INIT_DCS_CMD(0x02,0x08),
	_INIT_DCS_CMD(0x03,0x12),
	_INIT_DCS_CMD(0x04,0x16),
	_INIT_DCS_CMD(0x05,0x64),
	_INIT_DCS_CMD(0x06,0x00),
	_INIT_DCS_CMD(0x07,0x00),
	_INIT_DCS_CMD(0x08,0x78),
	_INIT_DCS_CMD(0x09,0x00),
	_INIT_DCS_CMD(0x0A,0x04),
	_INIT_DCS_CMD(0x0B,0x16,0x17,0x0B,0x0D,0x0D,0x0D,0x11,0x10,0x07,0x07,0x09),
	_INIT_DCS_CMD(0x0C,0x09,0x1E,0x1E,0x1C,0x1C,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D),
	_INIT_DCS_CMD(0x0D,0x0A,0x05,0x0B,0x0D,0x0D,0x0D,0x11,0x10,0x06,0x06,0x08),
	_INIT_DCS_CMD(0x0E,0x08,0x1F,0x1F,0x1D,0x1D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D),
	_INIT_DCS_CMD(0x0F,0x0A,0x05,0x0D,0x0B,0x0D,0x0D,0x11,0x10,0x1D,0x1D,0x1F),
	_INIT_DCS_CMD(0x10,0x1F,0x08,0x08,0x06,0x06,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D),
	_INIT_DCS_CMD(0x11,0x16,0x17,0x0D,0x0B,0x0D,0x0D,0x11,0x10,0x1C,0x1C,0x1E),
	_INIT_DCS_CMD(0x12,0x1E,0x09,0x09,0x07,0x07,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D),
	_INIT_DCS_CMD(0x13,0x00,0x00,0x00,0x00),
	_INIT_DCS_CMD(0x14,0x00,0x00,0x41,0x41),
	_INIT_DCS_CMD(0x15,0x00,0x00,0x00,0x00),
	_INIT_DCS_CMD(0x17,0x00),
	_INIT_DCS_CMD(0x18,0x85),
	_INIT_DCS_CMD(0x19,0x06,0x09),
	_INIT_DCS_CMD(0x1A,0x05,0x08),
	_INIT_DCS_CMD(0x1B,0x0A,0x04),
	_INIT_DCS_CMD(0x26,0x00),
	_INIT_DCS_CMD(0x27,0x00),
	_INIT_DCS_CMD(0x30,0x06),
	_INIT_DCS_CMD(0x12,0x3F,0x27,0x28,0x35,0x1B,0x17,0x16,0x13,0x10,0x01,0x23,0x1B,0x10,0x30),
	_INIT_DCS_CMD(0x13,0x3F,0x27,0x28,0x35,0x1D,0x18,0x16,0x13,0x10,0x02,0x24,0x1B,0x10,0x30),
	_INIT_DCS_CMD(0x30,0x0A),
	_INIT_DCS_CMD(0x02,0x4F),
	_INIT_DCS_CMD(0x0B,0x40),
	_INIT_DCS_CMD(0x30,0x0D),
	_INIT_DCS_CMD(0x10,0x05),
	_INIT_DCS_CMD(0x11,0x0C),
	_INIT_DCS_CMD(0x12,0x05),
	_INIT_DCS_CMD(0x13,0x0C),
	_INIT_DCS_CMD(0x02,0x19),
	_INIT_DCS_CMD(0x0D,0x04),
	_INIT_DCS_CMD(0x30,0x00),

    _INIT_DCS_CMD(0x11),
    _INIT_DELAY_CMD(120),
    _INIT_DCS_CMD(0x29),
    _INIT_DELAY_CMD(20),
    {},  /* End */
};

static inline void MSLEEP(unsigned long msec)
{
    unsigned long usec = msec * 1000;
    usleep_range(usec, usec + 100);
}

static inline struct lcm *panel_to_lcm(struct drm_panel *panel)
{
    return container_of(panel, struct lcm, panel);
}

static void lcm_dcs_write(struct lcm *ctx, const void *data, size_t len)
{
    struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
    ssize_t ret;
    char *addr;

    if (ctx->error < 0) {
        return;
    }

    addr = (char *)data;

    if ((int)*addr < 0xB0) {
        ret = mipi_dsi_dcs_write_buffer(dsi, data, len);
    } else {
        ret = mipi_dsi_generic_write(dsi, data, len);
    }

    if (ret < 0) {
        dev_err(ctx->dev, "error %zd writing seq: %ph\n", ret, data);
        ctx->error = ret;
    }
}
#define lcm_dcs_write_seq_static(ctx, seq...) \
    ({\
        static const u8 d[] = { seq };\
        lcm_dcs_write(ctx, d, ARRAY_SIZE(d));\
    })


static int lcm_panel_init_dcs_cmd(struct lcm *ctx)
{
    struct mipi_dsi_device *dsi = ctx->dsi;
    int i, err = 0;
    const struct panel_init_cmd *init_cmds = &lcm_init_cmd[0];

    for (i = 0; init_cmds[i].len != 0; i++) {
        const struct panel_init_cmd *cmd = &init_cmds[i];

        switch (cmd->type) {
            case DELAY_CMD:
                msleep(cmd->data[0]);
                err = 0;
                break;

            case INIT_DCS_CMD:
                err = mipi_dsi_dcs_write(dsi, cmd->data[0],
                        cmd->len <= 1 ? NULL :
                        &cmd->data[1],
                        cmd->len - 1);
                break;

            case INIT_GENERIC_CMD:
                err = mipi_dsi_generic_write(dsi, &cmd->data[0],
                        cmd->len);
                break;

            default:
                err = -EINVAL;
                break;
        }

        if (err < 0) {
            pr_debug("failed to write command %u\n", i);
            return err;
        }
    }

    return 0;
}

/*
 * lcm_panel_iovcc_enable_disable - enable/disable iovcc
 */
static int lcm_panel_iovcc_enable_disable(struct lcm *ctx, int enable)
{
    static int lcm_iovcc_init = 0;
    struct device *dev = ctx->dev;
    int ret = 0;

    /* please only get regulator once in a driver */
    if (unlikely(!lcm_iovcc_init)) {
        /* try iovcc ldo */
        ctx->iovcc = devm_regulator_get(dev, "iovcc");

        if (IS_ERR(ctx->iovcc)) {
            dev_err(dev, "%s: cannot get iovcc ldo %ld\n",
                __func__, PTR_ERR(ctx->iovcc));
            return PTR_ERR(ctx->iovcc);
        }

        // Check if supported first.
        if (regulator_is_supported_voltage(ctx->iovcc, 1800000, 1800000)) {
            ret = regulator_set_voltage(ctx->iovcc, 1800000, 1800000);

            if (ret < 0) {
                pr_err("set voltage iovcc_fail, ret = %d\n", ret);
                return ret;
            }
        }

        lcm_iovcc_init = 1;
    }

    ret = enable ? regulator_enable(ctx->iovcc) : regulator_disable(ctx->iovcc);
    pr_debug("%s enable=%d\n", __func__, enable);
    return 0;
}

static int lcm_disable(struct drm_panel *panel)
{
    struct lcm *ctx = panel_to_lcm(panel);

    if (!ctx->enabled) {
        return 0;
    }

    ctx->enabled = false;
    return 0;
}

static int lcm_unprepare(struct drm_panel *panel)
{
    struct lcm *ctx = panel_to_lcm(panel);
    int ret = 0;

    if (!ctx->prepared) {
        return 0;
    }

    lcm_dcs_write_seq_static(ctx, MIPI_DCS_SET_DISPLAY_OFF);
    MSLEEP(20);
    lcm_dcs_write_seq_static(ctx, MIPI_DCS_ENTER_SLEEP_MODE);
    MSLEEP(120);
    ctx->error = 0;
    ctx->prepared = false;
    /* lcd-rst output low */
    gpiod_set_value(ctx->reset_gpio, 0);
    MSLEEP(1);
    /* trun off backlight */
    gpiod_set_value(ctx->bl_gpio, 0);
    MSLEEP(5);
    /* turn off iovcc finally */
    lcm_panel_iovcc_enable_disable(ctx, 0);
    MSLEEP(1);
    return ret;
}

static int lcm_panel_init(struct lcm *ctx)
{
    gpiod_set_value(ctx->reset_gpio, 1);
    MSLEEP(10);
    gpiod_set_value(ctx->reset_gpio, 0);
    MSLEEP(10);
    gpiod_set_value(ctx->reset_gpio, 1);
    MSLEEP(40);
    return lcm_panel_init_dcs_cmd(ctx);
}

static int lcm_prepare(struct drm_panel *panel)
{
    struct lcm *ctx = panel_to_lcm(panel);
    int ret = 0;
    pr_info("%s+\n", __func__);

    if (ctx->prepared) {
        return 0;
    }

    /* turn on iovcc firstly */
    lcm_panel_iovcc_enable_disable(ctx, 1);
    MSLEEP(1);
    // turn on bl power
    gpiod_set_value(ctx->bl_gpio, 1);
    MSLEEP(5);
    /* lcm init */
    ret = lcm_panel_init(ctx);
    ctx->error = ret;

    if (ret < 0) {
        lcm_unprepare(panel);
    }

    ctx->prepared = true;
    pr_info("%s-\n", __func__);
    return ret;
}

static int lcm_enable(struct drm_panel *panel)
{
    struct lcm *ctx = panel_to_lcm(panel);

    if (ctx->enabled) {
        return 0;
    }

    ctx->enabled = true;
    return 0;
}

static struct drm_display_mode default_mode = {
    .clock = (WIDTH + HFP + HSA + HBP) * (HEIGHT + VFP + VSA + VBP) * FRAME_RATE / 1000,
    .hdisplay = WIDTH,
    .hsync_start = WIDTH + HFP,
    .hsync_end = WIDTH + HFP + HSA,
    .htotal = WIDTH + HFP + HSA + HBP,
    .vdisplay = HEIGHT,
    .vsync_start = HEIGHT + VFP,
    .vsync_end = HEIGHT + VFP + VSA,
    .vtotal = HEIGHT + VFP + VSA + VBP,
};

#if defined(CONFIG_MTK_PANEL_EXT)
static struct mtk_panel_params ext_params = {
    .pll_clk = DSI_PIXLE_PLL_CLCOK,
    .data_rate = DSI_PIXLE_PLL_CLCOK * 2,
    .ssc_enable = 0,
    .lane_swap_en = 0,
    .physical_width = LCM_PHYSICAL_WIDTH / 1000,
    .physical_height = LCM_PHYSICAL_HEIGHT / 1000,
};

static int panel_ata_check(struct drm_panel *panel)
{
    /* Customer test by own ATA tool */
    return 1;
}

static int panel_ext_reset(struct drm_panel *panel, int on)
{
    struct lcm *ctx = panel_to_lcm(panel);
    gpiod_set_value(ctx->reset_gpio, on);
    return 0;
}

static struct mtk_panel_funcs ext_funcs = {
    .reset = panel_ext_reset,
    .ata_check = panel_ata_check,
};
#endif

static int lcm_get_modes(struct drm_panel *panel,
    struct drm_connector *connector)
{
    struct drm_display_mode *mode;
    mode = drm_mode_duplicate(connector->dev, &default_mode);

    if (!mode) {
        dev_info(connector->dev->dev, "failed to add mode %ux%ux@%u\n",
            default_mode.hdisplay, default_mode.vdisplay,
            drm_mode_vrefresh(&default_mode));
        return -ENOMEM;
    }

    drm_mode_set_name(mode);
    mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
    drm_mode_probed_add(connector, mode);
    connector->display_info.width_mm = LCM_PHYSICAL_WIDTH / 1000;
    connector->display_info.height_mm = LCM_PHYSICAL_HEIGHT / 1000;
    return 1;
}

static const struct drm_panel_funcs lcm_drm_funcs = {
    .disable = lcm_disable,
    .unprepare = lcm_unprepare,
    .prepare = lcm_prepare,
    .enable = lcm_enable,
    .get_modes = lcm_get_modes,
};

static int panel_of_parse_gpio(struct lcm *ctx)
{
    int ret = 0;
    struct device *dev = ctx->dev;
    ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);

    if (IS_ERR(ctx->reset_gpio)) {
        dev_err(dev, "cannot get reset-gpios %ld\n",
            PTR_ERR(ctx->reset_gpio));
        return PTR_ERR(ctx->reset_gpio);
    }

    ctx->bl_gpio = devm_gpiod_get(dev, "bl", GPIOD_OUT_HIGH);

    if (IS_ERR(ctx->bl_gpio)) {
        dev_err(dev, "cannot get bl-gpios %ld\n",
            PTR_ERR(ctx->bl_gpio));
        return PTR_ERR(ctx->bl_gpio);
    }

    ret = lcm_panel_iovcc_enable_disable(ctx, 1);

    if (ret) {
        return -EPROBE_DEFER;
    }

    return ret;
}

static int lcm_probe(struct mipi_dsi_device *dsi)
{
    struct device *dev = &dsi->dev;
    struct device_node *dsi_node, *remote_node = NULL, *endpoint = NULL;
    struct lcm *ctx;
    int ret;
    unsigned int lcm_degree = 0;
    int probe_ret;
    pr_info("%s+ lcm=RS070WS105A4\n", __func__);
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

    ctx = devm_kzalloc(dev, sizeof(struct lcm), GFP_KERNEL);

    if (!ctx) {
        return -ENOMEM;
    }

    mipi_dsi_set_drvdata(dsi, ctx);
    ctx->dev = dev;
    ctx->dsi = dsi;
    dsi->lanes = 4;
    dsi->format = MIPI_DSI_FMT_RGB888;
    dsi->mode_flags = MIPI_DSI_MODE_VIDEO |
        MIPI_DSI_MODE_VIDEO_BURST |
        MIPI_DSI_MODE_LPM |
        MIPI_DSI_MODE_NO_EOT_PACKET;
    ret = panel_of_parse_gpio(ctx);

    if (ret) {
        pr_info("%s+ Can not parse gpio info!\n", __func__);
        return ret;
    }

    ctx->prepared = true;
    ctx->enabled = true;
    drm_panel_init(&ctx->panel, dev, &lcm_drm_funcs, DRM_MODE_CONNECTOR_DSI);
    drm_panel_add(&ctx->panel);
    ret = mipi_dsi_attach(dsi);

    if (ret < 0) {
        drm_panel_remove(&ctx->panel);
    }

#if defined(CONFIG_MTK_PANEL_EXT)
    mtk_panel_tch_handle_reg(&ctx->panel);
    ret = mtk_panel_ext_create(dev, &ext_params, &ext_funcs, &ctx->panel);

    if (ret < 0) {
        return ret;
    }

#endif
    probe_ret = of_property_read_u32(dev->of_node, "lcm-degree", &lcm_degree);

    if (probe_ret < 0) {
        lcm_degree = 0;
    } else {
        ext_params.lcm_degree = lcm_degree;
    }

    pr_info("%s- lcm degree:%u\n", __func__, ext_params.lcm_degree);
    pr_info("%s- lcm=RS070WS105A4\n", __func__);
    return ret;
}

static void lcm_remove(struct mipi_dsi_device *dsi)
{
    struct lcm *ctx = mipi_dsi_get_drvdata(dsi);
#if defined(CONFIG_MTK_PANEL_EXT)
    struct mtk_panel_ctx *ext_ctx = find_panel_ctx(&ctx->panel);
#endif
    mipi_dsi_detach(dsi);
    drm_panel_remove(&ctx->panel);
#if defined(CONFIG_MTK_PANEL_EXT)
    mtk_panel_detach(ext_ctx);
    mtk_panel_remove(ext_ctx);
#endif
}

static const struct of_device_id lcm_of_match[] = {
    { .compatible = "RS070WS105A4", },
    {}
};

MODULE_DEVICE_TABLE(of, lcm_of_match);

static struct mipi_dsi_driver lcm_driver = {
    .probe = lcm_probe,
    .remove = lcm_remove,
    .driver = {
        .name = "panel-RS070WS105A4",
        .owner = THIS_MODULE,
        .of_match_table = lcm_of_match,
    },
};

module_mipi_dsi_driver(lcm_driver);

MODULE_AUTHOR("hcn-drv team");
MODULE_DESCRIPTION("hcn panel Driver");
MODULE_LICENSE("GPL");
