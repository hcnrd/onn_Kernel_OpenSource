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
    struct gpio_desc *bias_pos_gpio;
    struct gpio_desc *bias_neg_gpio;
    struct gpio_desc *bl_gpio;

    bool prepared;
    bool enabled;
    int error;
};

/* dsi timing */
#define WIDTH      (800)
#define HEIGHT     (1280)
#define FRAME_RATE (60)
#define HBP        (40)
#define HSA        (4)
#define HFP        (40)
#define VBP        (40)
#define VSA        (4)
#define VFP        (150)

#define DSI_PIXLE_PLL_CLCOK     (248)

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
    _INIT_DCS_CMD(0xF0, 0x5A, 0x59),
    _INIT_DCS_CMD(0xF1, 0xA5, 0xA6),
    _INIT_DCS_CMD(0xB2, 0x06, 0x05, 0x95, 0x96, 0x44, 0x44, 0x09, 0x03, 0x66, 0x80, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x80, 0x80, 0x80, 0x00, 0x00, 0x00, 0x00, 0x55, 0x55, 0x10, 0x20, 0x11, 0x00),
    _INIT_DCS_CMD(0xB3, 0x72, 0x05, 0x01, 0x05, 0x81, 0xFA, 0x00, 0x00, 0xD8, 0x00, 0x00, 0x44, 0x40, 0x40, 0x0F, 0x00, 0xF0, 0x00, 0x00, 0x00, 0x0F, 0x00, 0xF0, 0x00, 0x00, 0x00, 0x0F, 0x00, 0xF0, 0x00, 0x00, 0x00),
    _INIT_DCS_CMD(0xB4, 0x34, 0x01, 0x01, 0x01, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x40, 0x0F, 0x00, 0xF0, 0x00, 0x00, 0x00, 0x0F, 0x00, 0xF0, 0x00, 0x00, 0x00, 0x0F, 0x00, 0xF0, 0x00, 0x00, 0x00),
    _INIT_DCS_CMD(0xB5, 0x00, 0x0D, 0x19, 0x0C, 0x18, 0x26, 0x26, 0x91, 0xA2, 0x33, 0x44, 0x00, 0x26, 0x00, 0xBB, 0xBF, 0x02, 0x08, 0x20, 0x30, 0x50, 0x20, 0x40, 0x23, 0x00, 0x00, 0x00, 0x00),
    _INIT_DCS_CMD(0xB6, 0x26, 0x26, 0x27, 0x27, 0x25, 0x25, 0x23, 0x23, 0x00, 0x00, 0x2D, 0x2D, 0x2C, 0x2C, 0x0F, 0x0F, 0x0D, 0x0D, 0x13, 0x13, 0x11, 0x11, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x3C, 0x00, 0x00),
    _INIT_DCS_CMD(0xB7, 0x26, 0x26, 0x27, 0x27, 0x24, 0x24, 0x22, 0x22, 0x00, 0x00, 0x2D, 0x2D, 0x2C, 0x2C, 0x0E, 0x0E, 0x0C, 0x0C, 0x12, 0x12, 0x10, 0x10, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x3C, 0x00, 0x00),
    _INIT_DCS_CMD(0xB8, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x20, 0x10, 0x80, 0x00),
    _INIT_DCS_CMD(0xB9, 0x00, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x0F, 0xF0, 0x00, 0x00, 0x0F, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0, 0x00, 0x00, 0x0F, 0xFF, 0xFF, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00),
    _INIT_DCS_CMD(0xBB, 0x01, 0x02, 0x03, 0x0A, 0x04, 0x13, 0x14, 0x12, 0x16, 0x46, 0x00, 0x15, 0x16, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00),
    _INIT_DCS_CMD(0xBC, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0xFF, 0xF8, 0x0B, 0x34, 0x50, 0x5B, 0xD9, 0xAA, 0x40, 0xA9, 0x00),
    _INIT_DCS_CMD(0xBD, 0xA9, 0x82, 0x52, 0x2E, 0x00, 0x8F, 0xC4, 0x09, 0xC3, 0x86, 0x03, 0x2E, 0x15, 0x00, 0x00),
    _INIT_DCS_CMD(0xBE, 0x0A, 0x88, 0x43, 0x35, 0x33, 0x00, 0x00, 0x38, 0x00, 0xB2, 0xAF, 0xB2, 0xAF, 0x00, 0x00, 0x33),
    _INIT_DCS_CMD(0xBF, 0x0C, 0x19, 0x0C, 0x19, 0x00, 0x11, 0x04, 0x18, 0x10, 0x22),
    _INIT_DCS_CMD(0xCA, 0x00, 0x40, 0x00, 0x19, 0x46, 0x94, 0x41, 0x8F, 0x00, 0x00, 0x50, 0x50, 0x5A, 0x5A, 0x64, 0x64, 0x32, 0x32, 0x11, 0x00, 0x01, 0x01, 0x0A, 0x06, 0x02, 0x02, 0x05, 0x00, 0x00, 0x8C, 0x3C),
    _INIT_DCS_CMD(0xFB, 0x86, 0x40),
    _INIT_DCS_CMD(0xC0, 0x40, 0x13, 0x01, 0xFF, 0xFF, 0xFF, 0xF1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x3F, 0xFF, 0x00, 0xFF, 0x00, 0xCC),
    _INIT_DCS_CMD(0xC1, 0x00, 0x28, 0x96, 0x96, 0x04, 0x28, 0x28, 0x04, 0x00, 0x05, 0x22, 0x72, 0x00, 0x20, 0x07, 0x10, 0x10, 0xFF, 0x00, 0xE3, 0x00, 0x2C, 0x2C, 0x10),
    _INIT_DCS_CMD(0xC2, 0x00),
    _INIT_DCS_CMD(0xC3, 0x00, 0xFF, 0x40, 0x4D, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xEF, 0x20, 0x20, 0x20, 0x20, 0x20, 0x2A, 0x2A, 0x2A, 0x2A, 0x2A, 0x2A),
    _INIT_DCS_CMD(0xC4, 0x0C, 0x33, 0x28, 0x49, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0xE0, 0x20, 0xF0, 0x00, 0xFF, 0x3F, 0x00, 0x00),
    _INIT_DCS_CMD(0xC5, 0x03, 0x2F, 0x7D, 0x78, 0x23, 0x80, 0x04, 0x05, 0x07, 0x07, 0x04, 0x18, 0x22, 0x05, 0x00, 0x20, 0x13, 0x04, 0x46, 0x03, 0x64, 0xFF, 0x01, 0x14, 0x38, 0x20, 0x00, 0x83, 0x20, 0xFF),
    _INIT_DCS_CMD(0xC6, 0xA0, 0x99, 0x28, 0x2B, 0x2B, 0x28, 0x00, 0x00, 0x04, 0x04, 0x00, 0x11, 0x40, 0x00, 0x98, 0x98, 0x60, 0x80, 0x1D),
    _INIT_DCS_CMD(0xC7, 0x44, 0x56, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x70, 0x44, 0x56, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x70, 0x42, 0x00, 0x21, 0xFF, 0xFF, 0x04, 0x04, 0x03),
    _INIT_DCS_CMD(0x80, 0xDF, 0xDD, 0xD7, 0xD2, 0xCE, 0xC9, 0xC5, 0xC1, 0xBE, 0xB4, 0xAC, 0xA5, 0x9F, 0x99, 0x94, 0x8B, 0x82, 0x7B, 0x74, 0x73, 0x6C, 0x65, 0x5D, 0x54, 0x48, 0x39, 0x2E, 0x21, 0x1D, 0x18, 0x14, 0x0F),
    _INIT_DCS_CMD(0x81, 0xDF, 0xDC, 0xD6, 0xD1, 0xCC, 0xC7, 0xC3, 0xBF, 0xBC, 0xB2, 0xAA, 0xA3, 0x9D, 0x97, 0x92, 0x89, 0x81, 0x79, 0x72, 0x72, 0x6B, 0x64, 0x5C, 0x53, 0x47, 0x38, 0x2E, 0x20, 0x1D, 0x18, 0x14, 0x0F),
    _INIT_DCS_CMD(0x82, 0xDF, 0xDC, 0xD7, 0xD1, 0xCD, 0xC8, 0xC4, 0xC0, 0xBD, 0xB3, 0xAB, 0xA4, 0x9E, 0x98, 0x93, 0x8A, 0x82, 0x7A, 0x73, 0x73, 0x6C, 0x64, 0x5C, 0x53, 0x48, 0x38, 0x2E, 0x21, 0x1D, 0x18, 0x14, 0x0F),
    _INIT_DCS_CMD(0x83, 0x01, 0x0A, 0x05, 0x02, 0x02, 0x09, 0x05, 0x02, 0x02, 0x0A, 0x05, 0x02, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00),
    _INIT_DCS_CMD(0x84, 0xCE, 0x2B, 0xB9, 0x14, 0xD7, 0xD8, 0x89, 0x75, 0x6C, 0xE9, 0x7A, 0xFA, 0x65, 0x7D, 0x44, 0xD3, 0x20, 0xD8, 0xF3, 0x2A, 0xB9, 0x14, 0x28, 0x2E, 0x24, 0x20, 0x18),
    _INIT_DCS_CMD(0xC8, 0x46, 0x00, 0xC9, 0x40, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x23),
    _INIT_DCS_CMD(0xD5, 0x01, 0xFE, 0x00),
    _INIT_DCS_CMD(0x89, 0x60, 0x60),
    _INIT_DCS_CMD(0xF0, 0xA5, 0xA6),
    _INIT_DCS_CMD(0xF1, 0x5A, 0x59),
    _INIT_DCS_CMD(0x35, 0x00),

    _INIT_DCS_CMD(0x11),
    _INIT_DELAY_CMD(120),
    _INIT_DCS_CMD(0x29),
    _INIT_DELAY_CMD(20),
    _INIT_DCS_CMD(0x6D, 0x02, 0x00),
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

#if IS_ENABLED(CONFIG_PANEL_GATEIC_LP62701)
static struct regmap *lp62701_regmap = NULL;
enum {
    VOP_VOL_REG = 0x0,
    VON_VOL_REG = 0x1,
    DIS_REG = 0x3,
    CON_REG = 0xff,
};
static int lcm_panel_bias_regulator_init(struct lcm *ctx)
{
    int ret = 0;
    static int gateic_inited = 0;
    struct device_node *np = ctx->dev->of_node;
    struct device_node *gateic_node;
    struct i2c_client *gateic_i2cdev;

    if (gateic_inited) {
        return ret;
    }

    gateic_node = of_parse_phandle(np, "gate-ic", 0);

    if (!gateic_node) {
        pr_err("get gateic node failed\n");
        return -1;
    }

    gateic_i2cdev = of_find_i2c_device_by_node(gateic_node);

    if (!gateic_i2cdev) {
        pr_err("get gateic i2cdev failed\n");
        return -2;
    }

    lp62701_regmap = dev_get_regmap(&gateic_i2cdev->dev, NULL);

    if (!lp62701_regmap) {
        pr_err("%s(), get regmap failed!\n", __func__);
        return -ENOMEM;
    }

    gateic_inited = 1;
    return ret; /* must be 0 */
}

static int lcm_panel_bias_enable(struct lcm *ctx, bool en)
{
    int ret = 0;
    uint32_t i, retry_times = 3;
    uint32_t con_reg;

    if (lcm_panel_bias_regulator_init(ctx)) {
        pr_err("%s(), lcm_panel get gateic regmap fialed!\n", __func__);
        return -ENODEV;
    }

    if (lp62701_regmap == NULL) {
        pr_err("%s(), lp62701_regmap is NULL, we don't have gateic!\n", __func__);
        return -ENODEV;
    }

    // Wait for LP62701 is alive!
    for (i = 0; i < retry_times; i++) {
        ret = regmap_read(lp62701_regmap, CON_REG, &con_reg);

        if (!ret) {
            goto lcm_panel_attached_gateic;
        }

        MSLEEP(100);
    }

    pr_err("%s(), we can't attached lp62701!\n", __func__);
    return ret;
lcm_panel_attached_gateic:

    if (en) {
        regmap_write(lp62701_regmap, VOP_VOL_REG, 0x13);  // VOP:+5.9V
        regmap_write(lp62701_regmap, VON_VOL_REG, 0x13);  // VON:-5.9V
    }

    regmap_write(lp62701_regmap, DIS_REG, (en ? 0x3 : 0x0));
    return 0;
}
#endif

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
#if IS_ENABLED(CONFIG_PANEL_GATEIC_LP62701)
    lcm_panel_bias_enable(ctx, false);
    MSLEEP(5);
#endif
    /* turn off bias */
    gpiod_set_value(ctx->bias_neg_gpio, 0);
    MSLEEP(2);
    gpiod_set_value(ctx->bias_pos_gpio, 0);
    MSLEEP(2);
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
    gpiod_set_value(ctx->bias_pos_gpio, 1);
    MSLEEP(2);
    gpiod_set_value(ctx->bias_neg_gpio, 1);
    MSLEEP(5);
#if IS_ENABLED(CONFIG_PANEL_GATEIC_LP62701)
    /* turn on pmu bias */
    lcm_panel_bias_enable(ctx, true);
    MSLEEP(5);
#endif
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

    ctx->bias_pos_gpio = devm_gpiod_get_index(dev, "biasen", 0, GPIOD_OUT_HIGH);

    if (IS_ERR(ctx->bias_pos_gpio)) {
        dev_err(dev, "%s: cannot get bias-pos-gpios %ld\n",
            __func__, PTR_ERR(ctx->bias_pos_gpio));
        return PTR_ERR(ctx->bias_pos_gpio);
    }

    ctx->bias_neg_gpio = devm_gpiod_get_index(dev, "biasen", 1, GPIOD_OUT_HIGH);

    if (IS_ERR(ctx->bias_neg_gpio)) {
        dev_err(dev, "%s: cannot get bias-neg-gpios %ld\n",
            __func__, PTR_ERR(ctx->bias_neg_gpio));
        return PTR_ERR(ctx->bias_neg_gpio);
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
    pr_info("%s+ lcm=JT109WXC016\n", __func__);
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
    pr_info("%s- lcm=JT109WXC016\n", __func__);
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
    { .compatible = "JT109WXC016", },
    {}
};

MODULE_DEVICE_TABLE(of, lcm_of_match);

static struct mipi_dsi_driver lcm_driver = {
    .probe = lcm_probe,
    .remove = lcm_remove,
    .driver = {
        .name = "panel-JT109WXC016",
        .owner = THIS_MODULE,
        .of_match_table = lcm_of_match,
    },
};

module_mipi_dsi_driver(lcm_driver);

MODULE_AUTHOR("hcn-drv team");
MODULE_DESCRIPTION("hcn panel Driver");
MODULE_LICENSE("GPL");
