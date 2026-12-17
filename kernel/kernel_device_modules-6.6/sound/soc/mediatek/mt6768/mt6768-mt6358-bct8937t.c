// SPDX-License-Identifier: GPL-2.0
//
// mt6768-mt6358-ref.c  --  mt6768 mt6358 ref dev speaker
//
// Copyright (c) 2022 MediaTek Inc.

#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>

#include "mt6768-afe-common.h"
#include "mt6768-afe-clk.h"
#include "mt6768-afe-gpio.h"
#include "../../codecs/mt6358.h"
#include "../common/mtk-sp-spk-amp.h"
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include "mt6768-mt6358-bct8937t.h"

enum {
    AMP_MODE1 = 1,
    AMP_MODE2 = 2,
    AMP_MODE3 = 3,
    AMP_MODE4 = 4,
};

struct ext_amp_data {
    int gpio_num;
    int amp_mode;
    int warmup_time;
    int shutdown_time;
};
struct ext_amp_data g_spk_amp_data = {
    .gpio_num = -1,
    .amp_mode = AMP_MODE3,
    .warmup_time = 0,    // in us
    .shutdown_time = 0,  // in us
};

void bct8937t_ext_amp_sel(bool enable)
{
    int i;
    pr_err("%s is begin!", __func__);

    if (enable) {
        if (gpio_is_valid(g_spk_amp_data.gpio_num)) {
            for (i = 0; i < g_spk_amp_data.amp_mode; i++) {
                gpio_set_value(g_spk_amp_data.gpio_num, 0);
                udelay(10);
                gpio_set_value(g_spk_amp_data.gpio_num, 1);
                udelay(20);
            }
        }

        if (g_spk_amp_data.warmup_time > 0) {
            usleep_range(g_spk_amp_data.warmup_time,
                g_spk_amp_data.warmup_time + 1);
        }
    } else {
        if (gpio_is_valid(g_spk_amp_data.gpio_num)) {
            gpio_set_value(g_spk_amp_data.gpio_num, 0);
        }

        if (g_spk_amp_data.shutdown_time > 0) {
            usleep_range(g_spk_amp_data.shutdown_time,
                g_spk_amp_data.shutdown_time + 1);
        }
    }
}
EXPORT_SYMBOL(bct8937t_ext_amp_sel);

void bct8937t_parse_dts_node(void)
{
    struct device_node *np = of_find_compatible_node(NULL, NULL, "hcn,bct8937t_amp");
    pr_err("%s is begin!", __func__);

    if (np) {
        g_spk_amp_data.gpio_num = of_get_named_gpio(np, "ext-amp-gpio", 0);

        if (!gpio_is_valid(g_spk_amp_data.gpio_num))
            pr_info("%s get invalid ext-amp-gpio %d\n",
                __func__, g_spk_amp_data.gpio_num);

        if (of_property_read_u32(np, "extamp-mode", &g_spk_amp_data.amp_mode)) {
            g_spk_amp_data.amp_mode = AMP_MODE3;
        } else {
            if (g_spk_amp_data.amp_mode > AMP_MODE4 || g_spk_amp_data.amp_mode < AMP_MODE1) {
                g_spk_amp_data.amp_mode = AMP_MODE3;
            }
        }

        if (of_property_read_u32(np, "spk-amp-warmup-time-us", &g_spk_amp_data.warmup_time)) {
            pr_err("Cannot find spk-amp-warmup-time-us!");
        }

        if (of_property_read_u32(np, "spk-amp-shutdown-time-us", &g_spk_amp_data.shutdown_time)) {
            pr_err("Cannot find spk-amp-shutdown-time-us!");
        }

        pr_info("%s: gpio=%d, mode=%d, warmup_time=%d, shutdown_time=%d\n",
            __func__, g_spk_amp_data.gpio_num, g_spk_amp_data.amp_mode,
            g_spk_amp_data.warmup_time, g_spk_amp_data.shutdown_time);
    }
}
EXPORT_SYMBOL(bct8937t_parse_dts_node);

static int __init mt6768_mt6358_bct8937t_init(void)
{
    pr_info("mt6768_mt6358_bct8937t_init\n");
    return 0;
}
static void __exit mt6768_mt6358_bct8937t_exit(void)
{
    pr_info("mt6768_mt6358_bct8937t_exit\n");
}

module_init(mt6768_mt6358_bct8937t_init);
module_exit(mt6768_mt6358_bct8937t_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MT6768 MT6358 Reference phone ALSA SoC machine driver");

