/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2020 MediaTek Inc.
 */
#include "hcnstub_plat.h"

static int hcnstub_setup_batdata(struct hcnstub_platdata *platdata, int id)
{
    int ret = 0;

    platdata->bat.id = hcnstub_require_battery_id();
    platdata->bat.is_fastchg = hcnstub_require_battery_is_fastchg();

    return ret;
}

static char *strncpy_stop_semi(const char *src, char *dst, size_t dst_size)
{
    size_t i = 0;

    if (dst_size == 0)
        return dst;

    while (i + 1 < dst_size && src[i] != '\0' && src[i] != ';') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';

    return dst;
}

int hcnstub_setup_camdata(struct hcnstub_platdata *platdata)
{
    int ret = 0;
    int idx = MTKCAM_MAIN_INDEX;
    struct hcnstub_plat_camitem *camitem;
    char *p = mtk_ccm_name;
    char keyword[] = "CAM_Info";


    while ((p = strstr(p, keyword))) {
        // Seek next keyword.
        p += strlen(keyword) + 4;

        platdata->cam.count++;
        camitem = &platdata->cam.items[idx++];
        camitem->is_alive = true;
        strncpy_stop_semi(p, camitem->name, HCNSTUB_STRING_MAXLEN);
    }

    platdata->cam.isReady = true;

    return ret;
}

int hcnstub_setup_lcmdata(struct hcnstub_platdata *platdata)
{
    int ret = 0;

    struct device_node *dsi_node, *endpoint, *remote_node;
    struct drm_panel *panel;

    dsi_node = of_find_compatible_node(NULL, NULL, "mediatek,dsi0");
    if (!dsi_node) {
        ret = -ENODEV;
        goto hcnstub_setup_lcmname_out;
    }

    endpoint = of_graph_get_next_endpoint(dsi_node, NULL);
    if (!endpoint) {
        ret = -ENODEV;
        goto free_dsi_node;
    }

    remote_node = of_graph_get_remote_port_parent(endpoint);
    if (!remote_node) {
        ret = -ENODEV;
        goto free_endpoint; 
    }

    panel = of_drm_find_panel(remote_node);
    if (IS_ERR_OR_NULL(panel)) {
        ret = -ENODEV;
        goto free_remote_node;
    }
    snprintf(platdata->lcm.name, HCNSTUB_STRING_MAXLEN, "%s", panel->dev->driver->name);

free_remote_node:
    of_node_put(remote_node);
free_endpoint:
    of_node_put(endpoint);
free_dsi_node:
    of_node_put(dsi_node);
hcnstub_setup_lcmname_out:
    return ret;
}

#if IS_ENABLED(CONFIG_TCPC_CLASS)
static uint8_t hcnstub_inquire_cc_state(struct tcpc_device *tcpc_dev)
{
    return (tcpm_inquire_typec_attach_state(tcpc_dev) == TYPEC_UNATTACHED?
            CC_STATE_NONE: tcpm_inquire_cc_polarity(tcpc_dev));
}
static int hcnstub_tcpc_notifier(struct notifier_block *nb,
        unsigned long event, void *data)
{
    struct hcnstub_platdata *platdata =
        container_of(nb, struct hcnstub_platdata, tcpc.tcpc_nb);

    switch (event) {
        case TCP_NOTIFY_TYPEC_STATE:
            platdata->tcpc.polarity = hcnstub_inquire_cc_state(platdata->tcpc.tcpc_dev);
            break;
        default:
            break;
    }

    return NOTIFY_OK;
}
static int hcnstub_usb_tcpc_init(struct hcnstub_platdata *platdata)
{
    int ret = 0;
    struct tcpc_device *tcpc_dev;
    const char *tcpc_name = "type_c_port0";

    tcpc_dev = tcpc_dev_get_by_name(tcpc_name);
    if (IS_ERR_OR_NULL(tcpc_dev)) {
        pr_err("get tcpc device fail\n");
        return -ENODEV;
    }

    platdata->tcpc.tcpc_nb.notifier_call = hcnstub_tcpc_notifier;
    ret = register_tcp_dev_notifier(tcpc_dev, &platdata->tcpc.tcpc_nb,
            TCP_NOTIFY_TYPE_USB | TCP_NOTIFY_TYPE_MISC);
    if (ret < 0) {
        pr_err("register notifer fail\n");
        return -EINVAL;
    }
    platdata->tcpc.polarity = hcnstub_inquire_cc_state(tcpc_dev);
    platdata->tcpc.tcpc_dev = tcpc_dev;

    return ret;
}
#endif

/*
 * hcnstub_setup_platdata_later - setup platform data
 */
int hcnstub_setup_platdata(struct hcnstub_platdata *platdata, int id)
{
    int ret = 0;

    ret = hcnstub_setup_batdata(platdata, id);

    return ret;
}

/*
 * hcnstub_setup_platdata_later - setup platform data later
 */
int hcnstub_setup_platdata_later(struct hcnstub_platdata *platdata)
{
    int ret = 0;

    ret = hcnstub_setup_lcmdata(platdata);

#if IS_ENABLED(CONFIG_TCPC_CLASS)
    ret = hcnstub_usb_tcpc_init(platdata);
    if (ret) {
        pr_err("Call hcnstub_usb_tcpc_init failed!\n");
    }
#endif

    return ret;
}
