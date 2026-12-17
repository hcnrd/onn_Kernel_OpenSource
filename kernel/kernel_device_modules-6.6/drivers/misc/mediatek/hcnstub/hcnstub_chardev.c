/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2020 MediaTek Inc.
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/gpio/consumer.h>
#include <linux/miscdevice.h>
#include <linux/ioctl.h>
#include <linux/types.h>
#include <linux/mutex.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>

#include "hcnstub_plat.h"

#undef pr_fmt
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

/* ioctl list */
#define HCNSTUBMAGIC 'm'
#define HCNSTUB_IOC_BASE 0
#define HCNSTUB_CAM_IOC_BASE (HCNSTUB_IOC_BASE+1)
#define HCNSTUB_USBCC_IOC_BASE (HCNSTUB_IOC_BASE+MTKCAM_MAIN3_INDEX+1)

#define HCNSTUB_IOC_GET_LCMNAME \
    _IOR(HCNSTUBMAGIC, HCNSTUB_IOC_BASE+0, char *)
#define HCNSTUB_IOC_GET_MAINCAMNAME \
    _IOR(HCNSTUBMAGIC, HCNSTUB_CAM_IOC_BASE+MTKCAM_MAIN_INDEX, char *)
#define HCNSTUB_IOC_GET_SUBCAMNAME \
    _IOR(HCNSTUBMAGIC, HCNSTUB_CAM_IOC_BASE+MTKCAM_SUB_INDEX, char *)
#define HCNSTUB_IOC_GET_MAIN2CAMNAME \
    _IOR(HCNSTUBMAGIC, HCNSTUB_CAM_IOC_BASE+MTKCAM_MAIN2_INDEX, char *)
#define HCNSTUB_IOC_GET_SUB2CAMNAME \
    _IOR(HCNSTUBMAGIC, HCNSTUB_CAM_IOC_BASE+MTKCAM_SUB2_INDEX, char *)
#define HCNSTUB_IOC_GET_MAIN3CAMNAME \
    _IOR(HCNSTUBMAGIC, HCNSTUB_CAM_IOC_BASE+MTKCAM_MAIN3_INDEX, char *)
#define HCNSTUB_IOC_GET_USBCC_STATE \
    _IOR(HCNSTUBMAGIC, HCNSTUB_USB_IOC_BASE, int)
/*
 * struct hcnstub_data
 *
 * @board_id: hcn board_id
 * @open_cnt:
 * @mutex:
 * @miscdev:
 * @platdata:
 */
struct hcnstub_data {
    uint32_t board_id;
    atomic_t open_cnt;
    struct mutex mutex;
    struct miscdevice miscdev;
    struct hcnstub_platdata platdata;
    struct delayed_work dwork_setup_platdata;
};
static struct hcnstub_data *my_hcnstub = NULL;

/*
 * hcnstub file operation
 */
static int hcnstub_open(struct inode *inode, struct file *pfile)
{
    struct hcnstub_data *data = my_hcnstub;
    int ret = 0;

    if (!data) {
        pr_err("%s: device has not init done!\n", __func__);
        return -ENODEV;
    }

    // FIXME:
    if (unlikely(!data->platdata.cam.isReady)) {
        ret = hcnstub_setup_camdata(&data->platdata);
    }

    mutex_lock(&data->mutex);
    if (atomic_read(&data->open_cnt) == 0) {
        pfile->private_data = data;
        ret = nonseekable_open(inode, pfile);
    }
    atomic_inc(&data->open_cnt);
    mutex_unlock(&data->mutex);

    return ret;
}

static int hcnstub_release(struct inode *inode, struct file *pfile)
{
    struct hcnstub_data *data =
        (struct hcnstub_data *)pfile->private_data;

    mutex_lock(&data->mutex);
    atomic_dec(&data->open_cnt);
    if (atomic_read(&data->open_cnt) == 0) {
        pfile->private_data = NULL;
    }
    mutex_unlock(&data->mutex);

    return 0;
}

static ssize_t hcnstub_read(
struct file *pfile, char __user *buffer, size_t count, loff_t *pos)
{
    int len = 0;
    char kbuf[1024] = {'\0'};
    int idx;
    struct hcnstub_plat_camitem *camitem;
    struct hcnstub_data *data =
        (struct hcnstub_data *)pfile->private_data;

    /* bootup ddr */
    len += sprintf(kbuf+len, "bootddr=%s\n",
            hcnstub_require_bootddr());
    /* battery info */
    len += sprintf(kbuf+len, "bat.id=%d\n",
            data->platdata.bat.id);
    len += sprintf(kbuf+len, "bat.is_fastchg=%d\n",
            data->platdata.bat.is_fastchg);
    /* usb info */
    len += sprintf(kbuf+len, "usb.cc_state=%s\n",
            cc_state_str[data->platdata.tcpc.polarity]);
    /* lcm info */
    len += sprintf(kbuf+len, "lcm.name=%s\n",
            data->platdata.lcm.name);

    /* cam info */
    len += sprintf(kbuf+len, "cam.count=%d\n",
            data->platdata.cam.count);
    for (idx = MTKCAM_MAIN_INDEX; idx < MTKCAM_MAX_INDEX; idx++) {
        camitem = &data->platdata.cam.items[idx];
        if (camitem->is_alive) {
            len += sprintf(kbuf+len, "cam[%d].name=%s, id=0x%04x\n",
                    idx, camitem->name, camitem->sensor_id);
        }
    }

    return simple_read_from_buffer(buffer, count, pos, kbuf, len);
}

static long hcnstub_ioctl(struct file *pfile, unsigned int cmd,
        unsigned long arg)
{
    int ret = 0;
    struct hcnstub_data *data =
        (struct hcnstub_data *)pfile->private_data;

    if (_IOC_TYPE(cmd) != HCNSTUBMAGIC) {
        pr_err("ioctl magic error!\n");
        return -ENOTTY;
    }

#ifdef MTK_K510
    if (!access_ok((void __user *)arg, _IOC_SIZE(cmd))) {
        pr_err("ioctl size error!\n");
        return -ENOTTY;
    }
#endif

    switch (cmd) {
        case HCNSTUB_IOC_GET_LCMNAME:
            snprintf((char *)arg, HCNSTUB_STRING_MAXLEN, "%s", data->platdata.lcm.name);
            break;
        case HCNSTUB_IOC_GET_MAINCAMNAME:
        case HCNSTUB_IOC_GET_SUBCAMNAME:
        case HCNSTUB_IOC_GET_MAIN2CAMNAME:
        case HCNSTUB_IOC_GET_SUB2CAMNAME:
        case HCNSTUB_IOC_GET_MAIN3CAMNAME:
            {
                int idx = _IOC_NR(cmd) - HCNSTUB_CAM_IOC_BASE;
                struct hcnstub_plat_camitem *camitem = &data->platdata.cam.items[idx];
                // FIXME: Make sure camera is alive.
                if (camitem->is_alive) {
                    snprintf((char *)arg, HCNSTUB_STRING_MAXLEN, "%s", camitem->name);
                } else {
                    ret = -ENODEV;
                }
            }
            break;
        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}

static struct file_operations hcnstub_miscdev_fops = {
    .owner = THIS_MODULE,
    .llseek = no_llseek,
    .read = hcnstub_read,
    .open = hcnstub_open,
    .release = hcnstub_release,
    .unlocked_ioctl = hcnstub_ioctl,
#ifdef CONFIG_COMPAT
    .compat_ioctl = hcnstub_ioctl
#endif
};

static int hcnstub_register_chardev(struct hcnstub_data *data)
{
    data->miscdev.minor = MISC_DYNAMIC_MINOR;
    data->miscdev.name = "hcnstub";
    data->miscdev.fops = &hcnstub_miscdev_fops;

    return misc_register(&data->miscdev);
}

static void hcnstub_setup_later_workfn(struct work_struct *work)
{
    struct hcnstub_data *data = container_of(work,
            struct hcnstub_data, dwork_setup_platdata.work);

    hcnstub_setup_platdata_later(&data->platdata);
}

static int __init hcnstub_init(void)
{
    struct hcnstub_data *data;
    int ret;

    pr_debug("%s: enter!\n", __func__);

    data = kzalloc(sizeof(struct hcnstub_data), GFP_KERNEL);
    if (!data) {
        pr_err("%s(), kzalloc failed with error %ld\n",
                __func__, PTR_ERR(data));
        return -ENOMEM;
    }
    my_hcnstub = data;
    atomic_set(&data->open_cnt, 0);
    mutex_init(&data->mutex);

    ret = hcnstub_register_chardev(data);
    if (ret) {
        pr_err("%s(), register chardev failed!\n", __func__);
        return ret;
    }

    data->board_id = hcnstub_require_board_id();
    pr_info("%s() success with board_id=0x%02x\n", __func__, data->board_id);

    hcnstub_setup_platdata(&data->platdata, data->board_id);
    INIT_DELAYED_WORK(&data->dwork_setup_platdata, hcnstub_setup_later_workfn);
    schedule_delayed_work(&data->dwork_setup_platdata, msecs_to_jiffies(1000));

    return 0;
}

static void __exit hcnstub_exit(void)
{
    pr_debug("%s: enter!\n", __func__);

    if (my_hcnstub) {
        kfree(my_hcnstub);
        my_hcnstub = NULL;
    }
}

late_initcall_sync(hcnstub_init);
module_exit(hcnstub_exit);

MODULE_DESCRIPTION("hcn-drv for stub test chardev");
MODULE_AUTHOR("hcn-drv team");
MODULE_LICENSE("GPL");

