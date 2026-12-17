#ifndef __HCNSTUB_PLAT_H_
#define __HCNSTUB_PLAT_H_

#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/of_irq.h>
#include <linux/of_graph.h>

#include <tcpm.h>
#include <drm/drm_panel.h>
#include "mtk_panel_ext.h"
#include "mtk_disp_notify.h"
#include "imgsensor.h"

#include "hcnstub_earlyparam.h"

extern struct IMGSENSOR gimgsensor;
extern char mtk_ccm_name[];


#define HCNSTUB_STRING_MAXLEN  (64)

/*
 * struct hcnstub_plat_bat
 */
struct hcnstub_plat_bat {
    int id;
    bool is_fastchg;
};

/*
 * struct hcnstub_plat_lcm
 */
struct hcnstub_plat_lcm {
    char name[HCNSTUB_STRING_MAXLEN];
};

/*
 * struct hcnstub_plat_cam
 */
enum {
    MTKCAM_MAIN_INDEX = IMGSENSOR_SENSOR_IDX_MAIN,
    MTKCAM_SUB_INDEX,
    MTKCAM_MAIN2_INDEX,
    MTKCAM_SUB2_INDEX,
    MTKCAM_MAIN3_INDEX,
    MTKCAM_MAX_INDEX = IMGSENSOR_SENSOR_IDX_MAX_NUM,
};
struct hcnstub_plat_camitem {
    int sensor_id;
    char name[HCNSTUB_STRING_MAXLEN];
    bool is_alive;
};
struct hcnstub_plat_cam {
    int count;
    struct hcnstub_plat_camitem items[MTKCAM_MAX_INDEX];
    bool isReady;
};

/*
 * struct hcnstub_plat_tcpc
 *
 */
enum {
    CC_STATE_CC1 = 0,
    CC_STATE_CC2,
    CC_STATE_NONE,
    CC_STATE_MAX = CC_STATE_NONE + 1,
};
static const char *cc_state_str[CC_STATE_MAX] = {
    "cc1",
    "cc2",
    "none",
};
struct hcnstub_plat_tcpc {

    struct tcpc_device *tcpc_dev;
    struct notifier_block tcpc_nb;

    uint8_t polarity;
};

struct hcnstub_platdata {
    struct hcnstub_plat_bat bat;
    struct hcnstub_plat_lcm lcm;
    struct hcnstub_plat_cam cam;
    struct hcnstub_plat_tcpc tcpc;
};

extern int hcnstub_setup_platdata(struct hcnstub_platdata *platdata, int id);
extern int hcnstub_setup_platdata_later(struct hcnstub_platdata *platdata);
extern int hcnstub_setup_camdata(struct hcnstub_platdata *platdata);
extern int hcnstub_setup_lcmdata(struct hcnstub_platdata *platdata);
#endif
