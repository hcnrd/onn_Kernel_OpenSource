// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2016 MediaTek Inc.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <drm/drm_panel.h>
#include "mid_tpd.h"

static bool tpd_smwp_en = false;
module_param(tpd_smwp_en, bool, 0644);

bool mid_tpd_get_smwp_en(void)
{
	return tpd_smwp_en;
}
EXPORT_SYMBOL(mid_tpd_get_smwp_en);

int mid_tpd_set_smwp_en(int en)
{
	tpd_smwp_en = !!en;

	return 0;
}
EXPORT_SYMBOL(mid_tpd_set_smwp_en);

static void tpd_swap_xy(int *x, int *y, int xmax, int ymax)
{
	int temp = 0;
	temp = *x;
	*x = *y;
	*y = temp;
	/*
	 * revert x & y.
	 */
	*x = xmax - *x;
	*y = ymax - *y;
}
void mid_tpd_rotate_90(int *x, int *y, int xmax, int ymax)
{
	*x = xmax - *x;
	*x = (*x * ymax) / xmax;
	*y = (*y * xmax) / ymax;
	tpd_swap_xy(x, y, xmax, ymax);
}
EXPORT_SYMBOL(mid_tpd_rotate_90);
void mid_tpd_rotate_180(int *x, int *y, int xmax, int ymax)
{
	*y = ymax - *y;
	*x = xmax - *x;
}
EXPORT_SYMBOL(mid_tpd_rotate_180);
void mid_tpd_rotate_270(int *x, int *y, int xmax, int ymax)
{
	*y = ymax + 1 - *y;
	*x = (*x * ymax) / xmax;
	*y = (*y * xmax) / ymax;
	tpd_swap_xy(x, y, xmax, ymax);
}
EXPORT_SYMBOL(mid_tpd_rotate_270);

struct device_node *mid_tpd_get_panel_np(struct device_node *np)
{
    int i = 0;
    int count = 0;
    struct device_node *node = NULL;
    struct drm_panel *panel = NULL;

    count = of_count_phandle_with_args(np, "panel", NULL);
    if (count <= 0) {
        return ERR_PTR(-ENODEV);
    }

    for (i = 0; i < count; i++) {
        node = of_parse_phandle(np, "panel", i);
        panel = of_drm_find_panel(node);
        of_node_put(node);
        if (!IS_ERR(panel)) {
            pr_info("%s find drm_panel successfully\n", __func__);
            return node;
        }
    }
    pr_err("%s find drm_panel failed!\n", __func__);

    return ERR_PTR(-ENODEV);
}
EXPORT_SYMBOL(mid_tpd_get_panel_np);

int mid_tpd_check_panel(struct device_node *np)
{
    int i = 0;
    int count = 0;
    struct device_node *node = NULL;
    struct drm_panel *panel = NULL;

    count = of_count_phandle_with_args(np, "panel", NULL);
    if (count <= 0) {
        return 0;
    }

    for (i = 0; i < count; i++) {
        node = of_parse_phandle(np, "panel", i);
        panel = of_drm_find_panel(node);
        of_node_put(node);
        if (!IS_ERR(panel)) {
            pr_info("%s find drm_panel successfully\n", __func__);
            return 0;
        }
    }
    pr_err("%s find drm_panel failed!\n", __func__);

    return PTR_ERR(panel);
}
EXPORT_SYMBOL(mid_tpd_check_panel);

MODULE_DESCRIPTION("hcn-drv solution for tpd");
MODULE_AUTHOR("hcn-drv");
MODULE_LICENSE("GPL v2");
