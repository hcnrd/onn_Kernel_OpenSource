// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (c) 2018-2019, The Linux Foundation. All rights reserved.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/regmap.h>
#include <linux/i2c.h>
#include <linux/mutex.h>
#include <linux/of_gpio.h>
#include <linux/gpio.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/usb/typec.h>
#include <linux/usb/typec_mux.h>

#if IS_ENABLED(CONFIG_MTK_USB_TYPEC_MUX)
#include "../../../../../drivers/misc/mediatek/typec/mux/mux_switch.h"
#endif

#define OPLUS_ARCH_EXTENDS

#include <linux/regulator/consumer.h>

#include "bct4480-i2c.h"
#include "../../../../../drivers/misc/mediatek/typec/tcpc/inc/tcpm.h"

#define bct4480_I2C_NAME    "bct4480-driver"

#define HL5280_DEVICE_REG_VALUE 0x49

#define BCT4480_DEVICE_ID  0x00
#define BCT4480_SWITCH_SETTINGS 0x04
#define BCT4480_SWITCH_CONTROL  0x05
#define BCT4480_SWITCH_STATUS0  0x06
#define BCT4480_SWITCH_STATUS1  0x07
#define BCT4480_SLOW_L          0x08
#define BCT4480_SLOW_R          0x09
#define BCT4480_SLOW_MIC        0x0A
#define BCT4480_SLOW_SENSE      0x0B
#define BCT4480_SLOW_GND        0x0C
#define BCT4480_DELAY_L_R       0x0D
#define BCT4480_DELAY_L_MIC     0x0E
#define BCT4480_DELAY_L_SENSE   0x0F
#define BCT4480_DELAY_L_AGND    0x10
#define BCT4480_FUN_EN          0x12
#define BCT4480_JACK_STATUS     0x17
#define BCT4480_RESET           0x1E
#define BCT4480_MASK            0x30

#undef dev_dbg
#define dev_dbg dev_info

#ifndef OPLUS_ARCH_EXTENDS
#define OPLUS_ARCH_EXTENDS
#endif

#define USB_TYPEC_NORMAL  (0)
#define USB_TYPEC_REVERSE (1)

enum switch_vendor {
    BCT4480 = 0,
    HL5280,
    DIO4480,
};

#ifdef OPLUS_ARCH_EXTENDS
//static unsigned int debug_reg[32];
#endif /*OPLUS_ARCH_EXTENDS*/

//static struct regulator *vio28_reg = NULL;

struct bct4480_priv {
    struct regmap *regmap;
    struct device *dev;
    struct tcpc_device *tcpc_dev;
    struct notifier_block pd_nb;
    atomic_t usbc_mode;
    struct work_struct usbc_analog_work;
    struct blocking_notifier_head bct4480_notifier;
    struct mutex notification_lock;
    unsigned int hs_det_pin;
    int hs_det_level;
    enum switch_vendor vendor;
    bool plug_state;
    bool b_dynamic_sense_to_ground;
    /* add start for DP */
    struct typec_mux *mux;
    /* add end for DP */
    struct delayed_work accdet_work;
#ifdef OPLUS_ARCH_EXTENDS
    struct delayed_work hp_work;
#endif
};

struct bct4480_reg_val {
    u16 reg;
    u8 val;
};

static const struct regmap_config bct4480_regmap_config = {
    .reg_bits = 8,
    .val_bits = 8,
    .max_register = BCT4480_MASK,
};

static const struct bct4480_reg_val fsa_reg_i2c_defaults[] = {
    {BCT4480_SWITCH_CONTROL, 0x18},
    {BCT4480_SLOW_L, 0x00},
    {BCT4480_SLOW_R, 0x00},
    {BCT4480_SLOW_MIC, 0x00},
    {BCT4480_SLOW_SENSE, 0x00},
    {BCT4480_SLOW_GND, 0x00},
    {BCT4480_DELAY_L_R, 0x00},
    {BCT4480_DELAY_L_MIC, 0x1E},
    {BCT4480_DELAY_L_SENSE, 0x00},
    {BCT4480_DELAY_L_AGND, 0x09},
    {BCT4480_SWITCH_SETTINGS, 0x98},
};

#ifdef OPLUS_ARCH_EXTENDS
struct bct4480_priv *g_fsa_priv = NULL;
static int dio_status = 0;
#endif

static int chipid = -1;
module_param(chipid, int, 0444);

extern void typec_headphone_irq_handler(int state);

static void bct4480_usbc_update_settings(struct bct4480_priv *fsa_priv,
                                         u32 switch_control, u32 switch_enable)
{
    if (!fsa_priv->regmap) {
        dev_info(fsa_priv->dev, "%s: regmap invalid\n", __func__);
        return;
    }

    if (fsa_priv->vendor == DIO4480)
        return;

    regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, 0x80);
    regmap_write(fsa_priv->regmap, BCT4480_SWITCH_CONTROL, switch_control);
    /* bct4480 chip hardware requirement */
    usleep_range(50, 55);
    regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, switch_enable);
}

static ssize_t test_show(struct device *dev,
        struct device_attribute *attr, char *buf)
{
    struct bct4480_priv *fsa_priv = g_fsa_priv;
    int i, len = 0;
    unsigned int registers[4] = {0};

    for (i = 0; i <= 3; i++) {
        regmap_read(fsa_priv->regmap, i + BCT4480_SWITCH_SETTINGS, &registers[i]);
    }
    len = snprintf(buf, 32, "0x%02x,0x%02x,0x%02x,0x%02x",
            registers[0], registers[1], registers[2], registers[3]);

    return len;
}

static ssize_t test_store(struct device *dev,
        struct device_attribute *attr, const char *buf, size_t count)
{
    struct bct4480_priv *fsa_priv = g_fsa_priv;
    int ret, val;

    ret = sscanf(buf, "%d", &val);
    if (ret == 1) {
        if (val == 2) {
            /* activate switches */
            bct4480_usbc_update_settings(fsa_priv, 0x00, 0x9F);
            usleep_range(1000, 1005);
        } else if (val == 1){
            /* deactivate switches */
            bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
        }
    }

    return count;
}

static DEVICE_ATTR(test, S_IRUGO | S_IWUSR,
        test_show, test_store);

static struct attribute *bct4480_attrs[] = {
    &dev_attr_test.attr,
    NULL,
};
static const struct attribute_group bct4480_attr_group = {
    .attrs = bct4480_attrs,
};

static void __maybe_unused accdet_work_callback(struct work_struct *work)
{
    struct bct4480_priv *fsa_priv = g_fsa_priv;
    pr_info("%s,%s,cur_eint_state===%d\n", __FILE__,__func__,fsa_priv->plug_state);
    typec_headphone_irq_handler(fsa_priv->plug_state);
}

static int bct4480_usbc_event_changed(struct notifier_block *nb,
                                      unsigned long evt, void *ptr)
{
    struct bct4480_priv *fsa_priv =
        container_of(nb, struct bct4480_priv, pd_nb);
    struct device *dev;
    struct tcp_notify *noti = ptr;

    if (!fsa_priv)
        return -EINVAL;

    dev = fsa_priv->dev;

    if (!dev)
        return -EINVAL;

    if (fsa_priv->vendor == HL5280)
        dev_info(dev, "%s: switch chip is HL5280\n", __func__);

    dev_info(dev, "%s: typeC event:%ld, plug_state:%d\n",
            __func__, evt, fsa_priv->plug_state);
    switch (evt) {
        case TCP_NOTIFY_TYPEC_STATE:
            dev_info(dev, "%s: old_state: %d, new_state: %d\n",
                     __func__, noti->typec_state.old_state, noti->typec_state.new_state);

            if (noti->typec_state.new_state == TYPEC_ATTACHED_AUDIO) {
                /* AUDIO plug in */
                dev_info(dev, "%s: audio plug in\n", __func__);
                fsa_priv->plug_state = true;
                pm_stay_awake(fsa_priv->dev);
                cancel_work_sync(&fsa_priv->usbc_analog_work);
                schedule_work(&fsa_priv->usbc_analog_work);
                //schedule_delayed_work(&fsa_priv->accdet_work, msecs_to_jiffies(1));
                typec_headphone_irq_handler(1);
            } else if (fsa_priv->plug_state == true
                       && noti->typec_state.new_state == TYPEC_UNATTACHED) {
                /* AUDIO plug out */
                typec_headphone_irq_handler(0);
                //schedule_delayed_work(&fsa_priv->accdet_work, msecs_to_jiffies(1));
                dev_info(dev, "%s: audio plug out\n", __func__);
                fsa_priv->plug_state = false;
                pm_stay_awake(fsa_priv->dev);
                cancel_work_sync(&fsa_priv->usbc_analog_work);
                schedule_work(&fsa_priv->usbc_analog_work);
            }
            break;
#if 0
        case TCP_NOTIFY_PLUG_OUT:
            dev_info(dev, "%s: typec plug out\n", __func__);
            break;
#endif
        default:
            break;
    };

    return NOTIFY_OK;
}

static int bct4480_usbc_analog_setup_switches(struct bct4480_priv *fsa_priv)
{
    int rc = 0;
    struct device *dev;
    unsigned int switch_status = 0;
    unsigned int jack_status = 0;
    //int state;
    int i = 0;

    if (!fsa_priv)
        return -EINVAL;

    dev = fsa_priv->dev;

    if (!dev)
        return -EINVAL;

    mutex_lock(&fsa_priv->notification_lock);
    dev_info(dev, "%s: plug_state %d\n", __func__, fsa_priv->plug_state);

#if 0
    for (i = 0 ; i <= 0x1f ; i++)
        regmap_read(fsa_priv->regmap, i, &debug_reg[i]);
    dev_info(dev, "%s dump reg:0x00:%02x,0x01:%02x,0x02:%02x,0x03:%02x,0x04:%02x,0x05:%02x,0x06:%02x,0x07:%02x\n",__func__, debug_reg[0], debug_reg[1], debug_reg[2], debug_reg[3], debug_reg[4], debug_reg[5], debug_reg[6], debug_reg[7]);
    dev_info(dev, "%s dump reg:0x08:%02x,0x09:%02x,0x0A:%02x,0x0B:%02x,0x0C:%02x,0x0D:%02x,0x0E:%02x,0x0F:%02x\n", __func__, debug_reg[8], debug_reg[9], debug_reg[10], debug_reg[11], debug_reg[12], debug_reg[13], debug_reg[14], debug_reg[15]);
    dev_info(dev, "%s dump reg:0x10:%02x,0x11:%02x,0x12:%02x,0x13:%02x,0x14:%02x,0x15:%02x,0x16:%02x,0x17:%02x\n ", __func__, debug_reg[16], debug_reg[17], debug_reg[18], debug_reg[19], debug_reg[20], debug_reg[21], debug_reg[22], debug_reg[23]);
    dev_info(dev, "%s dump reg:0x18:%02x,0x19:%02x,0x1A:%02x,0x1B:%02x,0x1C:%02x,0x1D:%02x,0x1E:%02x,0x1F:%02x\n", __func__, debug_reg[24], debug_reg[25], debug_reg[26], debug_reg[27], debug_reg[28], debug_reg[29], debug_reg[30], debug_reg[31]);
#endif

    if (fsa_priv->plug_state) {
        //pr_info("plugin regulator_get_voltage(%d)\n", regulator_get_voltage(vio28_reg));
        if (fsa_priv->vendor == DIO4480) {
            /* activate switches */
            regmap_write(fsa_priv->regmap, BCT4480_RESET, 0x01);//reset DIO4480
            usleep_range(1000, 1005);
            regmap_write(fsa_priv->regmap, BCT4480_FUN_EN, 0x09);

            for (i = 0; i < 100 ; i++) {
                usleep_range(10 * 1000, 10 * 1005);
                regmap_read(fsa_priv->regmap, 0x18, &switch_status);

                if (switch_status & 0x4) {
                    dev_info(dev, "%s: Audio jack detection and configuration has occurred.\n",
                            __func__);
                    i = 100;
                }
            }

            dev_info(dev, "%s: set reg[0x%x] done.111\n", __func__, BCT4480_FUN_EN);
            dio_status = 0;
        } else {
            /* activate switches */
            bct4480_usbc_update_settings(fsa_priv, 0x00, 0x9F);
            usleep_range(1000, 1005);
            regmap_write(fsa_priv->regmap, BCT4480_FUN_EN, 0x09);
            usleep_range(4000, 4005);
            dev_info(dev, "%s: set reg[0x%x] done.222\n", __func__, BCT4480_FUN_EN);
        }

        usleep_range(8000, 8005);
        regmap_read(fsa_priv->regmap, BCT4480_JACK_STATUS, &jack_status);
        dev_info(dev, "%s: reg[0x%x]=0x%x.\n", __func__, BCT4480_JACK_STATUS, jack_status);

        if ((jack_status & 0x2) && (fsa_priv->vendor != DIO4480)) {
            //for 3 pole, mic switch to SBU2
            dev_info(dev, "%s: set mic to sbu2 for 3 pole.\n", __func__);
            bct4480_usbc_update_settings(fsa_priv, 0x00, 0x9F);
            usleep_range(4000, 4005);
        }

        regmap_read(fsa_priv->regmap, BCT4480_SWITCH_STATUS0, &switch_status);
        dev_info(dev, "%s: reg[0x%x]=0x%x.\n", __func__, BCT4480_SWITCH_STATUS0, switch_status);
        regmap_read(fsa_priv->regmap, BCT4480_SWITCH_STATUS1, &switch_status);
        dev_info(dev, "%s: reg[0x%x]=0x%x.\n", __func__, BCT4480_SWITCH_STATUS1, switch_status);

        if (fsa_priv->vendor == DIO4480) {
            regmap_read(fsa_priv->regmap, BCT4480_JACK_STATUS, &switch_status);
            dev_info(dev, "%s: reg[0x17]=0x%x.\n", __func__, switch_status);

            if (switch_status == 0x01) {
                dev_info(dev, "%s: error status,swap MIC_GND\n", __func__);
                regmap_write(fsa_priv->regmap, BCT4480_RESET, 0x01);//reset DIO4480
                usleep_range(1000, 1005);
                regmap_write(fsa_priv->regmap, BCT4480_SWITCH_CONTROL, 0x00);//GND - GSBU1, MIC - SBU2
                regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, 0x9f);
                usleep_range(10000, 10005);
                dio_status = 1;
            }
        }
#if 0
        schedule_delayed_work(&fsa_priv->accdet_work, msecs_to_jiffies(1));
        schedule_work(&fsa_priv->accdet_work);
        typec_headphone_irq_handler(1);
        if (gpio_is_valid(fsa_priv->hs_det_pin)) {
          dev_info(dev, "%s: set hs_det_pin to enable.\n", __func__);
          state = gpio_get_value(fsa_priv->hs_det_pin);
          dev_info(dev, "%s: before hs_det_pin state = %d.\n", __func__, state);
          usleep_range(1000, 1005);
          //dev_info(dev, "%s: panzhao test sleep 300ms\n", __func__);
          gpio_direction_output(fsa_priv->hs_det_pin, fsa_priv->hs_det_level);
          state = gpio_get_value(fsa_priv->hs_det_pin);
          dev_info(dev, "%s: after hs_det_pin state = %d.\n", __func__, state);
        }
#endif
    } else {
#if 0
        pr_info("plugout regulator_get_voltage(%d)\n", regulator_get_voltage(vio28_reg));
        if (gpio_is_valid(fsa_priv->hs_det_pin)) {
          dev_info(dev, "%s: set hs_det_pin to disable.\n", __func__);
          state = gpio_get_value(fsa_priv->hs_det_pin);
          dev_info(dev, "%s: before hs_det_pin state = %d.\n", __func__, state);
          gpio_direction_output(fsa_priv->hs_det_pin, !fsa_priv->hs_det_level);
          state = gpio_get_value(fsa_priv->hs_det_pin);
          dev_info(dev, "%s: after hs_det_pin state = %d.\n", __func__, state);
        }
        typec_headphone_irq_handler(0);
#endif
        if (fsa_priv->vendor == DIO4480) {
            regmap_write(fsa_priv->regmap, BCT4480_RESET, 0x01);//reset DIO4480
            usleep_range(1000, 1005);
            regmap_write(fsa_priv->regmap, BCT4480_SWITCH_CONTROL, 0x18);
            regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, 0x98);
            dev_info(dev, "%s: plugout. set to usb mode\n", __func__);
        } else {
            /* deactivate switches */
            bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
        }

        //schedule_work(&fsa_priv->accdet_work);
    }

#if 0
    for (i = 0 ; i <= 0x1f ; i++)
        regmap_read(fsa_priv->regmap, i, &debug_reg[i]);
    dev_info(dev, "%s: end dump reg\n", __func__);
    dev_info(dev, "%s dump reg:0x00:%02x,0x01:%02x,0x02:%02x,0x03:%02x,0x04:%02x,0x05:%02x,0x06:%02x,0x07:%02x\n", __func__, debug_reg[0], debug_reg[1], debug_reg[2], debug_reg[3], debug_reg[4], debug_reg[5], debug_reg[6], debug_reg[7]);
    dev_info(dev, "%s dump reg:0x08:%02x,0x09:%02x,0x0A:%02x,0x0B:%02x,0x0C:%02x,0x0D:%02x,0x0E:%02x,0x0F:%02x\n", __func__, debug_reg[8], debug_reg[9], debug_reg[10], debug_reg[11], debug_reg[12], debug_reg[13], debug_reg[14], debug_reg[15]);
    dev_info(dev, "%s dump reg:0x10:%02x,0x11:%02x,0x12:%02x,0x13:%02x,0x14:%02x,0x15:%02x,0x16:%02x,0x17:%02x\n", __func__, debug_reg[16], debug_reg[17], debug_reg[18], debug_reg[19], debug_reg[20], debug_reg[21], debug_reg[22], debug_reg[23]);
    dev_info(dev, "%s dump reg:0x18:%02x,0x19:%02x,0x1A:%02x,0x1B:%02x,0x1C:%02x,0x1D:%02x,0x1E:%02x,0x1F:%02x\n", __func__, debug_reg[24], debug_reg[25], debug_reg[26], debug_reg[27], debug_reg[28], debug_reg[29], debug_reg[30], debug_reg[31]);
#endif
    mutex_unlock(&fsa_priv->notification_lock);
    return rc;
}

/*
 * bct4480_reg_notifier - register notifier block with fsa driver
 *
 * @nb - notifier block of bct4480
 * @node - phandle node to bct4480 device
 *
 * Returns 0 on success, or error code
 */
int bct4480_reg_notifier(struct notifier_block *nb,
                         struct device_node *node)
{
    int rc = 0;
    struct i2c_client *client = of_find_i2c_device_by_node(node);
    struct bct4480_priv *fsa_priv;

    if (!client)
        return -EINVAL;

    fsa_priv = (struct bct4480_priv *)i2c_get_clientdata(client);

    if (!fsa_priv)
        return -EINVAL;

    rc = blocking_notifier_chain_register
         (&fsa_priv->bct4480_notifier, nb);

    if (rc)
        return rc;

    /*
     * as part of the init sequence check if there is a connected
     * USB C analog adapter
     */
    dev_dbg(fsa_priv->dev, "%s: verify if USB adapter is already inserted\n",
            __func__);
    rc = bct4480_usbc_analog_setup_switches(fsa_priv);
    return rc;
}
EXPORT_SYMBOL(bct4480_reg_notifier);

/*
 * bct4480_unreg_notifier - unregister notifier block with fsa driver
 *
 * @nb - notifier block of bct4480
 * @node - phandle node to bct4480 device
 *
 * Returns 0 on pass, or error code
 */
int bct4480_unreg_notifier(struct notifier_block *nb,
                           struct device_node *node)
{
    struct i2c_client *client = of_find_i2c_device_by_node(node);
    struct bct4480_priv *fsa_priv;

    if (!client)
        return -EINVAL;

    fsa_priv = (struct bct4480_priv *)i2c_get_clientdata(client);

    if (!fsa_priv)
        return -EINVAL;

    bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
    return blocking_notifier_chain_unregister
           (&fsa_priv->bct4480_notifier, nb);
}
EXPORT_SYMBOL(bct4480_unreg_notifier);

static int bct4480_validate_display_port_settings(struct bct4480_priv *fsa_priv)
{
    u32 switch_status = 0;
    regmap_read(fsa_priv->regmap, BCT4480_SWITCH_STATUS1, &switch_status);

    if ((switch_status != 0x23) && (switch_status != 0x1C)) {
        pr_info("AUX SBU1/2 switch status is invalid = %u\n",
                switch_status);
        return -EIO;
    }

    return 0;
}
/*
 * bct4480_switch_event - configure FSA switch position based on event
 *
 * @node - phandle node to bct4480 device
 * @event - fsa_function enum
 *
 * Returns int on whether the switch happened or not
 */
int bct4480_switch_event(struct device_node *node,
                         enum fsa_function event)
{
    int switch_control = 0;
#ifndef OPLUS_ARCH_EXTENDS
    struct i2c_client *client = of_find_i2c_device_by_node(node);
    struct bct4480_priv *fsa_priv;

    if (!client)
        return -EINVAL;

    fsa_priv = (struct bct4480_priv *)i2c_get_clientdata(client);

    if (!fsa_priv)
        return -EINVAL;

#else
    struct bct4480_priv *fsa_priv = g_fsa_priv;

    if (!fsa_priv) {
        pr_info("fsa_priv is NULL\n");
        return -EINVAL;
    }

#endif

    if (!fsa_priv->regmap)
        return -EINVAL;

    pr_info("%s - switch event: %d\n", __func__, event);

    if (fsa_priv->vendor != DIO4480)
        return -EINVAL;

    switch (event) {
        case FSA_MIC_GND_SWAP:
            if (fsa_priv->vendor == DIO4480) {
                if (dio_status) {
                    pr_info("%s - switch event: %d delay 0ms\n", __func__, event);
                    regmap_write(fsa_priv->regmap, BCT4480_RESET, 0x01);
                    usleep_range(1000, 1005);
                    regmap_write(fsa_priv->regmap, BCT4480_SWITCH_CONTROL, 0x07); //GND - GSBU2, MIC - SBU1
                    regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, 0x9f);
                    dio_status = 0;
                }
            } else {
                regmap_read(fsa_priv->regmap, BCT4480_SWITCH_CONTROL,
                            &switch_control);

                if ((switch_control & 0x07) == 0x07)
                    switch_control = 0x0;
                else
                    switch_control = 0x7;
            }

            bct4480_usbc_update_settings(fsa_priv, switch_control, 0x9F);
            break;

        case FSA_USBC_ORIENTATION_CC1:
            bct4480_usbc_update_settings(fsa_priv, 0x18, 0xF8);
            return bct4480_validate_display_port_settings(fsa_priv);

        case FSA_USBC_ORIENTATION_CC2:
            bct4480_usbc_update_settings(fsa_priv, 0x78, 0xF8);
            return bct4480_validate_display_port_settings(fsa_priv);

        //case FSA_USBC_DISPLAYPORT_DISCONNECTED:
        //    bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
        //    break;

        default:
            break;
    }

    return 0;
}
EXPORT_SYMBOL(bct4480_switch_event);

#ifdef OPLUS_ARCH_EXTENDS
int bct4480_sense_to_ground(bool bstate)
{
    struct bct4480_priv *fsa_priv = g_fsa_priv;

    if (!fsa_priv) {
        pr_info("fsa_priv is NULL\n");
        return -EINVAL;
    }

    if (!fsa_priv->b_dynamic_sense_to_ground) {
        pr_info("Not support dynamic sense to ground\n");
        return 0;
    }

    if (fsa_priv->vendor != BCT4480) {
        pr_info("Chip is not bct4480, not support sense to ground\n");
        return 0;
    }

    if (fsa_priv->plug_state) {
        pr_info("Headset is plug in, do nothing\n");
        return 0;
    }

    pr_info("%s: bstate = %d", __func__, bstate);

    if (bstate)
        regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, 0x9D);

    else
        regmap_write(fsa_priv->regmap, BCT4480_SWITCH_SETTINGS, 0x98);

    return 0;
}

EXPORT_SYMBOL(bct4480_sense_to_ground);
#endif

#if 0
static int bct4480_parse_dt(struct bct4480_priv *fsa_priv,
                            struct device *dev)
{
    struct device_node *dNode = dev->of_node;
    int ret = 0;
    int hs_det_level = 0;
    int state = 0;
    int sense_to_ground = 0;
    vio28_reg = regulator_get(dev, "fsa_audio");

    if (IS_ERR_OR_NULL(vio28_reg))
        pr_info("%s: VIO28_reg is NULL\n", __func__);

    /*set 3v*/
    ret = regulator_set_voltage(vio28_reg, 3000000, 3000000);

    if (ret)
        pr_info("regulator_set_voltage(%d) failed!\n", ret);

    //pr_info("regulator_get_voltage(%d)\n", regulator_get_voltage(vio28_reg));

    if (dNode == NULL)
        return -ENODEV;

    if (!fsa_priv) {
        pr_info("%s: fsa_priv is NULL\n", __func__);
        return -ENOMEM;
    }

    fsa_priv->hs_det_pin = of_get_named_gpio(dNode,
                                             "bct4480,hs-det-gpio", 0);

    if (!gpio_is_valid(fsa_priv->hs_det_pin)) {
        pr_info("%s: hs-det-gpio in dt node is missing\n", __func__);
        return -ENODEV;
    }

    ret = of_property_read_u32(dNode,
                               "bct4480,hs-det-level", &hs_det_level);

    if (ret) {
        pr_info("%s: hs-det-level request fail\n", __func__);
        fsa_priv->hs_det_level = 0;
    } else
        fsa_priv->hs_det_level = hs_det_level;

    ret = of_property_read_u32(dNode,
                               "bct4480,dynamic-sense-to-gnd", &sense_to_ground);

    if (ret) {
        pr_info("%s: read prop sense-to-gnd fail\n", __func__);
        fsa_priv->b_dynamic_sense_to_ground = false;
    } else
        fsa_priv->b_dynamic_sense_to_ground = sense_to_ground;

    ret = gpio_request(fsa_priv->hs_det_pin, "bct4480_hs_det");

    if (ret) {
        pr_info("%s: hs-det-gpio request fail\n", __func__);
        return ret;
    }

    dev_info(dev, "%s: hs_det_pin gpio = %d.\n", __func__, fsa_priv->hs_det_pin);
    gpio_direction_output(fsa_priv->hs_det_pin, !fsa_priv->hs_det_level);
    state = gpio_get_value(fsa_priv->hs_det_pin);
    dev_info(dev, "%s: init hs_det_pin state = %d.\n", __func__, state);
    return ret;
}
#endif

static void bct4480_usbc_analog_work_fn(struct work_struct *work)
{
    struct bct4480_priv *fsa_priv =
        container_of(work, struct bct4480_priv, usbc_analog_work);

    if (!fsa_priv) {
        pr_info("%s: fsa container invalid\n", __func__);
        return;
    }

    bct4480_usbc_analog_setup_switches(fsa_priv);
    pm_relax(fsa_priv->dev);
}

static void bct4480_update_reg_defaults(struct regmap *regmap)
{
    u8 i;

    for (i = 0; i < ARRAY_SIZE(fsa_reg_i2c_defaults); i++)
        regmap_write(regmap, fsa_reg_i2c_defaults[i].reg,
                     fsa_reg_i2c_defaults[i].val);
}

#if 0
/* add start for DP */
static int bct4480_mux_set(struct typec_mux *mux, int state)
{
    //struct bct4480_priv *fsa_priv = typec_mux_get_drvdata(mux);
    struct tcp_notify *data = state->data;
    int ret = 0;
    //enum typec_orientation orientation;
    int orientation;

#if 0
     //Debug Message
     dev_info(fsa_priv->dev, "bct4480_mux_set\n");
     dev_info(fsa_priv->dev, "state->mode : %d\n", state->mode);
     dev_info(fsa_priv->dev, "data-> polarity : %d\n", data->ama_dp_state.polarity);
     dev_info(fsa_priv->dev, "data-> signal : %d\n", data->ama_dp_state.signal);
     dev_info(fsa_priv->dev, "data-> pin_assignment : %d\n", data->ama_dp_state.pin_assignment);
     dev_info(fsa_priv->dev, "data-> active : %d\n", data->ama_dp_state.active);
#endif

    if (state->mode == TCP_NOTIFY_AMA_DP_STATE) {
        //dev_info(fsa_priv->dev, "%s DP state = %d\n", __func__, data->ama_dp_state.polarity);
        orientation = data->ama_dp_state.polarity;

        switch (orientation) {
            case USB_TYPEC_NORMAL:
                /* switch cc1 side */
                bct4480_usbc_update_settings(fsa_priv, 0x18, 0xF8);
                return bct4480_validate_display_port_settings(fsa_priv);

            case USB_TYPEC_REVERSE:
                bct4480_usbc_update_settings(fsa_priv, 0x78, 0xF8);
                return bct4480_validate_display_port_settings(fsa_priv);
                break;

            default:
                break;
        }
    } else if (state->mode == TCP_NOTIFY_TYPEC_STATE) {
        if ((data->typec_state.old_state == TYPEC_ATTACHED_SRC
             || data->typec_state.old_state == TYPEC_ATTACHED_SNK)
            && data->typec_state.new_state == TYPEC_UNATTACHED) {
            bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
            //dev_info(fsa_priv->dev, "Plug out\n");
        }
    }

    return ret;
}
#endif

int ext_bct4480_mux_set(struct typec_mux_state *state)
{
    //struct bct4480_priv *fsa_priv = typec_mux_get_drvdata(mux);
    struct bct4480_priv *fsa_priv = g_fsa_priv;
    struct tcp_notify *data = state->data;
    int ret = 0;
    int orientation;

    if (state->mode == TCP_NOTIFY_AMA_DP_STATE) {
        orientation = data->ama_dp_state.polarity;

        switch (orientation) {
            case USB_TYPEC_NORMAL:
                /* switch cc1 side */
                bct4480_usbc_update_settings(fsa_priv, 0x18, 0xF8);
                return bct4480_validate_display_port_settings(fsa_priv);

            case USB_TYPEC_REVERSE:
                bct4480_usbc_update_settings(fsa_priv, 0x78, 0xF8);
                return bct4480_validate_display_port_settings(fsa_priv);
                break;

            default:
                break;
        }
    } else if (state->mode == TCP_NOTIFY_TYPEC_STATE) {
        if ((data->typec_state.old_state == TYPEC_ATTACHED_SRC
             || data->typec_state.old_state == TYPEC_ATTACHED_SNK)
            && data->typec_state.new_state == TYPEC_UNATTACHED) {
            bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
        }
    }

    return ret;
}
EXPORT_SYMBOL(ext_bct4480_mux_set);
/* add end for DP */
/*
#ifdef OPLUS_ARCH_EXTENDS
static void hp_work_callback(struct work_struct *work)
{
    struct bct4480_priv *fsa_priv = g_fsa_priv;

    if (fsa_priv->plug_state == true)
        return;

    if (tcpm_inquire_typec_attach_state(fsa_priv->tcpc_dev) == TYPEC_ATTACHED_AUDIO) {
        pr_info("%s: TYPEC_ATTACHED_AUDIO is inserted\n", __func__);
        fsa_priv->plug_state = true;
        pm_stay_awake(fsa_priv->dev);
        cancel_work_sync(&fsa_priv->usbc_analog_work);
        schedule_work(&fsa_priv->usbc_analog_work);
    } else
        pr_info("%s: TYPEC_ATTACHED_AUDIO is not inserted\n", __func__);
}
#endif
*/
static int bct4480_probe(struct i2c_client *i2c)
{
    struct bct4480_priv *fsa_priv;
    int rc = 0;
    unsigned int reg_value = 0;
    /* add start for DP */
    struct device *dev = &i2c->dev;
    //struct typec_mux_desc mux_desc;
    /* add end for DP */
    fsa_priv = devm_kzalloc(&i2c->dev, sizeof(*fsa_priv),
                            GFP_KERNEL);

    if (!fsa_priv)
        return -ENOMEM;

    fsa_priv->dev = &i2c->dev;
    //bct4480_parse_dt(fsa_priv, &i2c->dev);
    fsa_priv->regmap = devm_regmap_init_i2c(i2c, &bct4480_regmap_config);

    if (IS_ERR_OR_NULL(fsa_priv->regmap)) {
        dev_info(fsa_priv->dev, "%s: Failed to initialize regmap: %d\n",
                 __func__, rc);

        if (!fsa_priv->regmap) {
            rc = -EINVAL;
            goto err_data;
        }

        rc = PTR_ERR(fsa_priv->regmap);
        goto err_data;
    }

    regmap_read(fsa_priv->regmap, BCT4480_DEVICE_ID, &reg_value);
    dev_info(fsa_priv->dev, "%s: device id reg value: 0x%x\n", __func__, reg_value);

    if (HL5280_DEVICE_REG_VALUE == reg_value) {
        dev_info(fsa_priv->dev, "%s: switch chip is HL5280\n", __func__);
        fsa_priv->vendor = HL5280;
    } else if (0xF1 == reg_value) {
        dev_info(fsa_priv->dev, "%s: switch chip is DIO4480\n", __func__);
        fsa_priv->vendor = DIO4480;
    } else {
        dev_info(fsa_priv->dev, "%s: switch chip is BCT4480\n", __func__);
        fsa_priv->vendor = BCT4480;
    }

    if (fsa_priv->vendor != DIO4480)
        bct4480_update_reg_defaults(fsa_priv->regmap);

    if (fsa_priv->vendor == DIO4480) {
        regmap_write(fsa_priv->regmap, 0x1e, 0x01);//reset DIO4480
        usleep_range(1 * 1000, 1 * 1005);
    }

    fsa_priv->plug_state = false;
    fsa_priv->tcpc_dev = tcpc_dev_get_by_name("type_c_port0");

    if (!fsa_priv->tcpc_dev) {
        pr_info("%s get tcpc device type_c_port0 fail\n", __func__);
        goto err_data;
    }

    fsa_priv->pd_nb.notifier_call = bct4480_usbc_event_changed;
    fsa_priv->pd_nb.priority = 0;
    rc = register_tcp_dev_notifier(fsa_priv->tcpc_dev, &fsa_priv->pd_nb, TCP_NOTIFY_TYPE_ALL);

    if (rc < 0) {
        pr_info("%s: register tcpc notifer fail\n", __func__);
        goto err_data;
    }

    mutex_init(&fsa_priv->notification_lock);
    dev_info(fsa_priv->dev, "bct4480: begin typec PD register action\n");
    /* add start for DP part */
    /* Setting MUX callback */
    //mux_desc.drvdata = fsa_priv;
    //mux_desc.fwnode = dev->fwnode;
    //mux_desc.set = bct4480_mux_set;
#if IS_ENABLED(CONFIG_MTK_USB_TYPEC_MUX)
    //fsa_priv->mux = mtk_typec_mux_register(dev, &mux_desc);
#else
    //fsa_priv->mux = typec_mux_register(dev, &mux_desc);
#endif

    if (IS_ERR(fsa_priv->mux)) {
        dev_info(dev, "error registering typec mux: %ld\n",
                 PTR_ERR(fsa_priv->mux));
        return PTR_ERR(fsa_priv->mux);
    }

    /* add end for DP part */
    i2c_set_clientdata(i2c, fsa_priv);
    INIT_WORK(&fsa_priv->usbc_analog_work,
              bct4480_usbc_analog_work_fn);
    fsa_priv->bct4480_notifier.rwsem =
        (struct rw_semaphore)__RWSEM_INITIALIZER
        ((fsa_priv->bct4480_notifier).rwsem);
    fsa_priv->bct4480_notifier.head = NULL;
#ifdef OPLUS_ARCH_EXTENDS
    g_fsa_priv = fsa_priv;
#endif
#ifdef OPLUS_ARCH_EXTENDS
    //INIT_DELAYED_WORK(&fsa_priv->hp_work, hp_work_callback);
    //schedule_delayed_work(&fsa_priv->hp_work, msecs_to_jiffies(2000));
#endif
#if 0
    INIT_DELAYED_WORK(&fsa_priv->accdet_work, accdet_work_callback);
    schedule_delayed_work(&fsa_priv->accdet_work, msecs_to_jiffies(10000));
#endif
    chipid = fsa_priv->vendor;
    rc = sysfs_create_group(&fsa_priv->dev->kobj, &bct4480_attr_group);
    if (rc) {
        dev_err(fsa_priv->dev, "failed to register sysfs. rc:%d\n", rc);
    }

    dev_info(fsa_priv->dev, "bct4480: probe ok\n");
    return 0;
err_data:

    if (gpio_is_valid(fsa_priv->hs_det_pin))
        gpio_free(fsa_priv->hs_det_pin);

    devm_kfree(&i2c->dev, fsa_priv);
    return rc;
}

static void bct4480_remove(struct i2c_client *i2c)
{
    struct bct4480_priv *fsa_priv =
        (struct bct4480_priv *)i2c_get_clientdata(i2c);

    if (!fsa_priv)
        return;

    sysfs_remove_group(&fsa_priv->dev->kobj, &bct4480_attr_group);

    bct4480_usbc_update_settings(fsa_priv, 0x18, 0x98);
    cancel_work_sync(&fsa_priv->usbc_analog_work);
    pm_relax(fsa_priv->dev);
    mutex_destroy(&fsa_priv->notification_lock);
#ifdef OPLUS_ARCH_EXTENDS
    register_tcp_dev_notifier(fsa_priv->tcpc_dev, &fsa_priv->pd_nb, TCP_NOTIFY_TYPE_ALL);

    if (gpio_is_valid(fsa_priv->hs_det_pin))
        gpio_free(fsa_priv->hs_det_pin);

    devm_kfree(&i2c->dev, fsa_priv);
#endif
    dev_set_drvdata(&i2c->dev, NULL);
}

static const struct of_device_id bct4480_i2c_dt_match[] = {
    {
        .compatible = "mediatek,bct4480-i2c",
    },
    {}
};

static const struct i2c_device_id bct4480_i2c_id[] = {
    { "bct4480", 0 },
    { }
};
MODULE_DEVICE_TABLE(i2c, bct4480_i2c_id);

static struct i2c_driver bct4480_i2c_driver = {
    .driver = {
        .name = bct4480_I2C_NAME,
        .of_match_table = bct4480_i2c_dt_match,
    },
    .probe = bct4480_probe,
    .remove = bct4480_remove,
    .id_table = bct4480_i2c_id,
};

static int __init bct4480_init(void)
{
    int rc;
    pr_info("bct4480: try to register I2C driver\n");
    rc = i2c_add_driver(&bct4480_i2c_driver);

    if (rc)
        pr_info("bct4480: Failed to register I2C driver: %d\n", rc);

    pr_info("bct4480: success to register I2C driver\n");
    return rc;
}
//late_initcall_sync(bct4480_init);

static void __exit bct4480_exit(void)
{
    i2c_del_driver(&bct4480_i2c_driver);
}
/* TODO: */
module_init(bct4480_init);
//late_initcall_sync(bct4480_init);
module_exit(bct4480_exit);

MODULE_DESCRIPTION("bct4480 I2C driver");
MODULE_LICENSE("GPL v2");
