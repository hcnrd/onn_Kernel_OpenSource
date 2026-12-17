/* SPDX-License-Identifier: GPL-2.0 */
/*
* Copyright (c) 2022 Southchip Semiconductor Technology(Shanghai) Co., Ltd.
*/

#define pr_fmt(fmt) "[eta696x]:%s: " fmt, __func__

#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_gpio.h>
#include <linux/err.h>
#include <linux/bitops.h>
#include <linux/math64.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/regulator/driver.h>
#include <linux/iio/consumer.h>
#include <linux/linear_range.h>
#if IS_ENABLED(CONFIG_USB_MTK_HDRC)
#include <mtk_musb.h>
#endif

#include "mtk_charger.h"
#include "charger_class.h"

#include "eta696x.h"

enum {
    PN_eta6963,
};

static int pn_data[] = {
    [PN_eta6963] = 0x07,
};

struct chg_para {
    int vlim;
    int ilim;
    int vreg;
    int ichg;
};

struct eta6963_platform_data {
    int iprechg;
    int iterm;
    int boostv;
    int boosti;
    struct chg_para usb;
    int boot_mode;
    int boot_type;
};

/* map with mtk_chg_type_det.c */
enum attach_type {
    ATTACH_TYPE_NONE,
    ATTACH_TYPE_PWR_RDY,
    ATTACH_TYPE_TYPEC,
    ATTACH_TYPE_PD,
    ATTACH_TYPE_PD_SDP,
    ATTACH_TYPE_PD_DCP,
    ATTACH_TYPE_PD_NONSTD,
};

enum {
    PORT_STAT_NOINFO = 0,
    PORT_STAT_SDP,
    PORT_STAT_CDP,
    PORT_STAT_DCP,
    PORT_STAT_HVDCP,
    PORT_STAT_UNKNOWN_TA,
    PORT_STAT_NON_STD,
    PORT_STAT_OTG,
};

static const char *const eta6963_port_stat_names[] = {
    [ETA6963_VBUS_TYPE_NONE] = "No Input",
    [ETA6963_VBUS_TYPE_SDP] = "SDP",
    [ETA6963_VBUS_TYPE_CDP] = "CDP",
    [ETA6963_VBUS_TYPE_DCP] = "DCP",
    [ETA6963_VBUS_TYPE_HVDCP] = "HVDCP",
    [ETA6963_VBUS_TYPE_UNKNOWN] = "Unknown TA",
    [ETA6963_VBUS_TYPE_NON_STD] = "NonStandard",
    [ETA6963_VBUS_TYPE_OTG] = "OTG",
};

static const char *chg_stat_str[] = {
    "Not Charging",
    "Pre-Charge",
    "Fast Charging",
    "Charge Termination",
};

enum {
    ETA6963_RANGE_F_IAICR = 0,
    ETA6963_RANGE_F_VOREG,
    ETA6963_RANGE_F_VMIVR,
    ETA6963_RANGE_F_ICHG,
    ETA6963_RANGE_F_MAX,
};

static const struct linear_range eta6963_chg_ranges[ETA6963_RANGE_F_MAX] = {
    LINEAR_RANGE_IDX(ETA6963_RANGE_F_IAICR, 100000,  0x0, 0x1F, 100000),
    LINEAR_RANGE_IDX(ETA6963_RANGE_F_VOREG, 3848000, 0x0, 0x18, 32000),
    LINEAR_RANGE_IDX(ETA6963_RANGE_F_VMIVR, 3900000, 0x0, 0x0F, 100000),
    LINEAR_RANGE_IDX(ETA6963_RANGE_F_ICHG,  0,       0x0, 0x32, 60000),
};


struct eta6963 {
    struct device *dev;
    struct i2c_client *client;

    int part_no;
    //int revision;

    const char *chg_dev_name;
    const char *eint_name;

    int irq_gpio;

    enum power_supply_type chg_type;
    enum power_supply_usb_type psy_usb_type;

    int status;
    int irq;

    struct mutex i2c_rw_lock;

    bool charge_enabled;    /* Register bit status */
    bool power_good;
    bool vbus_good;
    int input_curr_limit;

    struct eta6963_platform_data *platform_data;
    struct charger_device *chg_dev;
    struct power_supply_desc psy_desc;
    struct power_supply *psy;
    struct regulator_dev *otg_rdev;

    /* VCDT */
    struct iio_channel *chan_vbus;

    /* bc12 det */
    struct mutex attach_lock;
    struct workqueue_struct *wq;
    struct delayed_work bc12_dwork;
    atomic_t bc12_cnt;
    atomic_t attach;
    bool bc12_dn;
    int bc12_timeout;
};

static struct eta6963 *sc_ex = NULL;

static const struct charger_properties eta6963_chg_props = {
    .alias_name = "eta6963",
};

static int __eta6963_read_reg(struct eta6963 *sc, u8 reg, u8 *data)
{
    s32 ret;
    ret = i2c_smbus_read_byte_data(sc->client, reg);

    if (ret < 0) {
        pr_err("i2c read fail: can't read from reg 0x%02X\n", reg);
        return ret;
    }

    *data = (u8) ret;
    return 0;
}

static int __eta6963_write_reg(struct eta6963 *sc, int reg, u8 val)
{
    s32 ret;
    ret = i2c_smbus_write_byte_data(sc->client, reg, val);

    if (ret < 0) {
        pr_err("i2c write fail: can't write 0x%02X to reg 0x%02X: %d\n",
            val, reg, ret);
        return ret;
    }

    return 0;
}

static int eta6963_read_byte(struct eta6963 *sc, u8 reg, u8 *data)
{
    int ret;
    mutex_lock(&sc->i2c_rw_lock);
    ret = __eta6963_read_reg(sc, reg, data);
    mutex_unlock(&sc->i2c_rw_lock);
    return ret;
}

static int eta6963_write_byte(struct eta6963 *sc, u8 reg, u8 data)
{
    int ret;
    mutex_lock(&sc->i2c_rw_lock);
    ret = __eta6963_write_reg(sc, reg, data);
    mutex_unlock(&sc->i2c_rw_lock);

    if (ret) {
        pr_err("Failed: reg=%02X, ret=%d\n", reg, ret);
    }

    return ret;
}

static int eta6963_update_bits(struct eta6963 *sc, u8 reg, u8 mask, u8 data)
{
    int ret;
    u8 tmp;
    mutex_lock(&sc->i2c_rw_lock);
    ret = __eta6963_read_reg(sc, reg, &tmp);

    if (ret) {
        pr_err("Failed: reg=%02X, ret=%d\n", reg, ret);
        goto out;
    }

    tmp &= ~mask;
    tmp |= data & mask;
    ret = __eta6963_write_reg(sc, reg, tmp);

    if (ret) {
        pr_err("Failed: reg=%02X, ret=%d\n", reg, ret);
    }

out:
    mutex_unlock(&sc->i2c_rw_lock);
    return ret;
}

static int eta6963_enable_otg(struct eta6963 *sc)
{
    u8 val = 1 << CON1_OTG_CONFIG_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON1,
            CON1_OTG_CONFIG_MASK << CON1_OTG_CONFIG_SHIFT, val);
}

static int eta6963_disable_otg(struct eta6963 *sc)
{
    u8 val = 0 << CON1_OTG_CONFIG_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON1,
            CON1_OTG_CONFIG_MASK << CON1_OTG_CONFIG_SHIFT, val);
}

static int eta6963_enable_charger(struct eta6963 *sc)
{
    int ret;
    u8 val = 1 << CON1_CHG_CONFIG_SHIFT;
    ret = eta6963_update_bits(sc, ETA696X_CON1,
            CON1_CHG_CONFIG_MASK << CON1_CHG_CONFIG_SHIFT, val);
    return ret;
}

static int eta6963_disable_charger(struct eta6963 *sc)
{
    int ret;
    u8 val = 0 << CON1_CHG_CONFIG_SHIFT;
    ret = eta6963_update_bits(sc, ETA696X_CON1,
            CON1_CHG_CONFIG_MASK << CON1_CHG_CONFIG_SHIFT, val);
    return ret;
}

static int eta6963_get_ce(struct eta6963 *sc)
{
    int ret;
    u8 retval = 0;

    ret = eta6963_read_byte(sc, ETA696X_CON1, &retval);
    if (ret) {
        return ret;
    }

    retval = retval & (CON1_CHG_CONFIG_MASK << CON1_CHG_CONFIG_SHIFT);
    retval >>= CON1_CHG_CONFIG_SHIFT;
    return retval;
}

static int eta6963_get_charger_type(struct eta6963 *sc)
{
    int ret;
    u8 retval = 0;
    int vbus_stat = 0;

    ret = eta6963_read_byte(sc, ETA696X_CON8, &retval);
    if (ret) {
        return ret;
    }

    vbus_stat = (retval & (CON8_VBUS_STAT_MASK << CON8_VBUS_STAT_SHIFT));
    vbus_stat >>= CON8_VBUS_STAT_SHIFT;
    return vbus_stat;
}

static int eta6963_set_charge_current(struct eta6963 *sc, int curr)
{
    u8 ichg;

    if (curr < 0) {
        curr = 0;
    }

    ichg = (curr - 0) / 60;
    ichg = clamp_val(ichg, eta6963_chg_ranges[ETA6963_RANGE_F_ICHG].min_sel,
            eta6963_chg_ranges[ETA6963_RANGE_F_ICHG].max_sel);
    return eta6963_update_bits(sc, ETA696X_CON2,
            CON2_ICHG_MASK << CON2_ICHG_SHIFT, ichg << CON2_ICHG_SHIFT);
}

static int eta6963_set_term_current(struct eta6963 *sc, int curr)
{
    u8 iterm;

    if (curr < 60) {
        curr = 60;
    }

    iterm = (curr - 60) / 60;
    return eta6963_update_bits(sc, ETA696X_CON3,
            CON3_ITERM_MASK << CON3_ITERM_SHIFT, iterm << CON3_ITERM_SHIFT);
}

static int eta6963_get_term_current(struct eta6963 *sc, int *curr)
{
    u8 reg_val;
    int iterm;
    int ret;
    ret = eta6963_read_byte(sc, ETA696X_CON3, &reg_val);

    if (!ret) {
        iterm = (reg_val & (CON3_ITERM_MASK << CON3_ITERM_SHIFT)) >> CON3_ITERM_SHIFT;
        iterm = iterm * 60 + 60;
        *curr = iterm * 1000;
    }

    return ret;
}

static int eta6963_set_prechg_current(struct eta6963 *sc, int curr)
{
    u8 iprechg;

    if (curr < 60) {
        curr = 60;
    }

    iprechg = (curr - 60) / 60;
    return eta6963_update_bits(sc, ETA696X_CON3,
            CON3_IPRECHG_MASK << CON3_IPRECHG_SHIFT, iprechg << CON3_IPRECHG_SHIFT);
}

static int eta6963_set_chargevolt(struct eta6963 *sc, int volt)
{
    u8 val;

    if (volt < 3848) {
        volt = 3848;
    }

    val = (volt - 3848) / 32;
    val = clamp_val(val, eta6963_chg_ranges[ETA6963_RANGE_F_VOREG].min_sel,
            eta6963_chg_ranges[ETA6963_RANGE_F_VOREG].max_sel);
    return eta6963_update_bits(sc, ETA696X_CON4,
            CON4_VREG_MASK << CON4_VREG_SHIFT, val << CON4_VREG_SHIFT);
}

static int eta6963_get_chargevol(struct eta6963 *sc, int *volt)
{
    u8 reg_val;
    int vchg;
    int ret;
    ret = eta6963_read_byte(sc, ETA696X_CON4, &reg_val);

    if (!ret) {
        vchg = (reg_val & (CON4_VREG_MASK << CON4_VREG_SHIFT)) >> CON4_VREG_SHIFT;
        vchg = vchg * 32 + 3848;
        *volt = vchg * 1000;
    }

    return ret;
}

static int eta6963_is_otg_enable(struct eta6963 *sc)
{
    uint8_t val;
    int otg_enable = 0;
    int ret;

    ret = eta6963_read_byte(sc, ETA696X_CON1, &val);
    if (ret < 0) {
        dev_err(sc->dev, "read otg_enable failed :%d\n", ret);
        return ret;
    } else {
        otg_enable = !!(val & (CON1_CHG_CONFIG_MASK << CON1_OTG_CONFIG_SHIFT));
        return otg_enable;
    }
}

static int eta6963_set_input_volt_limit(struct eta6963 *sc, int volt)
{
    u8 val;

    if (volt < 3900) {
        volt = 3900;
    }

    //eta6963_set_force_vindpm(sc, true);
    val = (volt - 3900) / 100;
    val = clamp_val(val, eta6963_chg_ranges[ETA6963_RANGE_F_VMIVR].min_sel,
            eta6963_chg_ranges[ETA6963_RANGE_F_VMIVR].max_sel);
    return eta6963_update_bits(sc, ETA696X_CON6,
            CON6_VINDPM_MASK << CON6_VINDPM_SHIFT, val << CON6_VINDPM_SHIFT);
}

static int eta6963_set_input_current_limit(struct eta6963 *sc, int curr)
{
    u8 val;

    if (curr > sc->input_curr_limit) {
        curr = sc->input_curr_limit;
    }

    if (curr < 100) {
        curr = 100;
    }

    val = (curr - 100) / 100;
    val = clamp_val(val, eta6963_chg_ranges[ETA6963_RANGE_F_IAICR].min_sel,
            eta6963_chg_ranges[ETA6963_RANGE_F_IAICR].max_sel);
    return eta6963_update_bits(sc, ETA696X_CON0, CON0_IINLIM_MASK << CON0_IINLIM_SHIFT,
            val << CON0_IINLIM_SHIFT);
}

static int eta6963_get_input_volt_limit(struct eta6963 *sc, u32 *volt)
{
    u8 reg_val;
    int vchg;
    int ret;
    ret = eta6963_read_byte(sc, ETA696X_CON6, &reg_val);

    if (!ret) {
        vchg = (reg_val & (CON6_VINDPM_MASK << CON6_VINDPM_SHIFT)) >> CON6_VINDPM_SHIFT;
        vchg = vchg * 100 + 3900;
        *volt = vchg * 1000;
    }

    return ret;
}

static int eta6963_get_input_current_limit(struct  eta6963 *sc, u32 *curr)
{
    u8 reg_val;
    int aicr;
    int ret;

    ret = eta6963_read_byte(sc, ETA696X_CON0, &reg_val);
    if (!ret) {
        aicr = (reg_val & (CON0_IINLIM_MASK << CON0_IINLIM_SHIFT)) >> CON0_IINLIM_SHIFT;
        aicr = aicr * 100 + 100;
        *curr = aicr * 1000;
    }

    return ret;
}

static int __maybe_unused eta6963_set_watchdog_timer(struct eta6963 *sc, u8 timeout)
{
    u8 val;
    val = (timeout - 0) / 30;
    val <<= CON5_WATCHDOG_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON5,
            CON5_WATCHDOG_MASK << CON5_WATCHDOG_SHIFT, val);
}

static int eta6963_disable_watchdog_timer(struct eta6963 *sc)
{
    return eta6963_update_bits(sc, ETA696X_CON5,
            CON5_WATCHDOG_MASK << CON5_WATCHDOG_SHIFT, 0);
}

static int eta6963_reset_watchdog_timer(struct eta6963 *sc)
{
    u8 val = 1 << CON1_WDT_RST_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON1,
            CON1_WDT_RST_MASK << CON1_WDT_RST_SHIFT, val);
}

static int eta6963_force_dpdm(struct eta6963 *sc)
{
    int ret;
    u8 val = CON7_FORCE_DPDM_MASK << CON7_FORCE_DPDM_SHIFT;
    ret = eta6963_update_bits(sc, ETA696X_CON7,
            CON7_FORCE_DPDM_MASK << CON7_FORCE_DPDM_SHIFT, val);
    pr_info("Force DPDM %s\n", !ret ? "successfully" : "failed");
    return ret;
}

static int __maybe_unused eta6963_reset_chip(struct eta6963 *sc)
{
    int ret;
    u8 val = CON11_REG_RST_MASK << CON11_REG_RST_SHIFT;
    ret = eta6963_update_bits(sc, ETA696X_CON11,
            CON11_REG_RST_MASK << CON11_REG_RST_SHIFT, val);
    return ret;
}

static int eta6963_enable_hiz_mode(struct eta6963 *sc, bool en)
{
    u8 val;

    if (en) {
        val = CON0_EN_HIZ_MASK << CON0_EN_HIZ_SHIFT;
    } else {
        val = 0 << CON0_EN_HIZ_SHIFT;
    }

    return eta6963_update_bits(sc, ETA696X_CON0,
            CON0_EN_HIZ_MASK << CON0_EN_HIZ_SHIFT, val);
}

static int __maybe_unused eta6963_exit_hiz_mode(struct eta6963 *sc)
{
    u8 val = 0 << CON0_EN_HIZ_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON0,
            CON0_EN_HIZ_MASK << CON0_EN_HIZ_SHIFT, val);
}

static int __maybe_unused eta6963_get_hiz_mode(struct eta6963 *sc, u8 *state)
{
    u8 val;
    int ret;
    ret = eta6963_read_byte(sc, ETA696X_CON0, &val);

    if (ret) {
        return ret;
    }

    *state = (val & (CON0_EN_HIZ_MASK << CON0_EN_HIZ_SHIFT)) >> CON0_EN_HIZ_SHIFT;
    return 0;
}

static int eta6963_enable_term(struct eta6963 *sc, bool enable)
{
    u8 val;
    int ret;

    if (enable) {
        val = 1 << CON5_EN_TERM_SHIFT;
    } else {
        val = 0 << CON5_EN_TERM_SHIFT;
    }

    ret = eta6963_update_bits(sc, ETA696X_CON5,
            CON5_EN_TERM_MASK << CON5_EN_TERM_SHIFT, val);
    return ret;
}

static int eta6963_set_boost_current(struct eta6963 *sc, int curr)
{
    u8 temp;

    if (curr <= 500) {
        temp = 0;
    }

    if (curr <= 1200) {
        temp = 1;
    }

    return eta6963_update_bits(sc, ETA696X_CON2,
            CON2_BOOST_LIM_MASK << CON2_BOOST_LIM_SHIFT,
            temp << CON2_BOOST_LIM_SHIFT);
}

static int eta6963_set_boost_voltage(struct eta6963 *sc, int volt)
{
    u8 val = 0;

    if (volt < 4850) {
        volt = 4850;
    }

    val = (volt - 4850) / 150;
    return eta6963_update_bits(sc, ETA696X_CON6,
            CON6_BOOSTV_MASK << CON6_BOOSTV_SHIFT, val);
}

static int eta6963_enable_safety_timer(struct eta6963 *sc)
{
    const u8 val = 1 << CON5_EN_TIMER_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON5, CON5_EN_TIMER_MASK << CON5_EN_TIMER_SHIFT,
            val);
}

static int eta6963_disable_safety_timer(struct eta6963 *sc)
{
    const u8 val = 0 << CON5_EN_TIMER_SHIFT;
    return eta6963_update_bits(sc, ETA696X_CON5, CON5_EN_TIMER_MASK << CON5_EN_TIMER_SHIFT,
            val);
}

static inline bool eta6963_is_meta_mode(struct eta6963 *sc)
{
    struct eta6963_platform_data *pdata = dev_get_platdata(sc->dev);

    return (pdata->boot_mode == 1 ||
        pdata->boot_mode == 5);
}

static struct eta6963_platform_data *eta6963_parse_dt(struct device_node *np,
    struct eta6963 *sc)
{
    int ret;
    struct eta6963_platform_data *pdata;
    struct device_node *boot_np;
    const struct {
        u32 size;
        u32 tag;
        u32 boot_mode;
        u32 boot_type;
    } *tag;

    pdata = devm_kzalloc(sc->dev, sizeof(struct eta6963_platform_data),
            GFP_KERNEL);
    if (!pdata) {
        return NULL;
    }

    if (of_property_read_string(np, "charger_name", &sc->chg_dev_name) < 0) {
        sc->chg_dev_name = "primary_chg";
        pr_warn("no charger name\n");
    }

    if (of_property_read_string(np, "eint_name", &sc->eint_name) < 0) {
        sc->eint_name = "chr_stat";
        pr_warn("no eint name\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,usb-vlim", &pdata->usb.vlim);
    if (ret) {
        pdata->usb.vlim = 4500;
        pr_err("Failed to read node of eta,eta6963,usb-vlim\n");
    }

    sc->irq_gpio = of_get_named_gpio(np, "eta,intr-gpio", 0);
    if (sc->irq_gpio < 0) {
        pr_err("sc,intr-gpio is not available\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,usb-ilim", &pdata->usb.ilim);
    if (ret) {
        pdata->usb.ilim = 2000;
        pr_err("Failed to read node of eta,eta6963,usb-ilim\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,usb-vreg", &pdata->usb.vreg);
    if (ret) {
        pdata->usb.vreg = 4200;
        pr_err("Failed to read node of eta,eta6963,usb-vreg\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,usb-ichg", &pdata->usb.ichg);
    if (ret) {
        pdata->usb.ichg = 2000;
        pr_err("Failed to read node of eta,eta6963,usb-ichg\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,precharge-current",
            &pdata->iprechg);
    if (ret) {
        pdata->iprechg = 180;
        pr_err("Failed to read node of eta,eta6963,precharge-current\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,termination-current",
            &pdata->iterm);
    if (ret) {
        pdata->iterm = 180;
        pr_err("Failed to read node of eta,eta6963,termination-current\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,boost-voltage",
            &pdata->boostv);
    if (ret) {
        pdata->boostv = 5000;
        pr_err("Failed to read node of eta,eta6963,boost-voltage\n");
    }

    ret = of_property_read_u32(np, "eta,eta6963,boost-current",
            &pdata->boosti);
    if (ret) {
        pdata->boosti = 1200;
        pr_err("Failed to read node of eta,eta6963,boost-current\n");
    }

    /* mediatek boot mode */
    boot_np = of_parse_phandle(np, "boot_mode", 0);
    if (boot_np) {
        tag = of_get_property(boot_np, "atag,boot", NULL);
        if (tag) {
            pdata->boot_mode = tag->boot_mode;
            pdata->boot_type = tag->boot_type;
        }
    }

    sc->dev->platform_data = pdata;

    return pdata;
}

static int eta6963_get_charge_stat(struct eta6963 *sc, int *state)
{
    int ret;
    u8 val, retval = 0;

    if (!sc->charge_enabled) {
        *state = POWER_SUPPLY_STATUS_DISCHARGING;
        goto eta6963_get_charge_stat_out;
    }
    ret = eta6963_read_byte(sc, ETA696X_CON8, &val);
    if (!ret) {
        if (((val & (CON8_VBUS_STAT_MASK << CON8_VBUS_STAT_SHIFT)) >> CON8_VBUS_STAT_SHIFT)
            == ETA6963_VBUS_TYPE_OTG) {  // OTG
            *state = POWER_SUPPLY_STATUS_DISCHARGING;
            goto eta6963_get_charge_stat_out;
        }

        val = (val & (CON8_CHRG_STAT_MASK << CON8_CHRG_STAT_SHIFT)) >> CON8_CHRG_STAT_SHIFT;
        retval = val;

        switch (val) {
            case ETA696X_CHRG_STAT_IDLE:
                ret = eta6963_read_byte(sc, ETA696X_CON8, &val);

                if (val & (CON8_PG_STAT_MASK << CON8_PG_STAT_SHIFT)) {
                    *state = POWER_SUPPLY_STATUS_CHARGING;
                } else {
                    *state = POWER_SUPPLY_STATUS_NOT_CHARGING;
                }

                break;

            case ETA696X_CHRG_STAT_PRECHG:
            case ETA696X_CHRG_STAT_FASTCHG:
                *state = POWER_SUPPLY_STATUS_CHARGING;
                break;

            case ETA696X_CHRG_STAT_CHGDONE:
                *state = POWER_SUPPLY_STATUS_FULL;
                break;

            default:
                *state = POWER_SUPPLY_STATUS_UNKNOWN;
                break;
        }
    }

eta6963_get_charge_stat_out:
    return retval;
}

static int eta6963_get_charge_type(struct eta6963 *sc, int *state)
{
    int type;
    u8 chg_stat = eta6963_get_charge_stat(sc, state);

    switch(chg_stat) {
        case ETA696X_CHRG_STAT_FASTCHG:
            type = POWER_SUPPLY_CHARGE_TYPE_FAST;
            break;
        case ETA696X_CHRG_STAT_PRECHG:
            type = POWER_SUPPLY_CHARGE_TYPE_TRICKLE;
            break;
        case ETA696X_CHRG_STAT_IDLE:
        case ETA696X_CHRG_STAT_CHGDONE:
        default:
            type = POWER_SUPPLY_CHARGE_TYPE_NONE;
            break;
    }

    return type;
}

/* bc12 function */
static int eta6963_enable_bc12_det(struct eta6963 *sc, bool en)
{
    int i, attach;
    static const int max_wait_cnt = 250;
#if IS_ENABLED(CONFIG_USB_MTK_HDRC)
    en ? Charger_Detect_Init() : Charger_Detect_Release();
#endif

    if (en) {
        pr_debug("check CDP block\n");

        for (i = 0; i < max_wait_cnt; i++) {
            if (is_usb_rdy()) {
                break;
            }

            mutex_lock(&sc->attach_lock);
            attach = atomic_read(&sc->attach);
            mutex_unlock(&sc->attach_lock);

            if (attach == ATTACH_TYPE_TYPEC) {
                msleep(100);
            } else {
                pr_debug("change attach:%d, disable bc12\n", attach);
                en = false;
                break;
            }
        }

        if (i == max_wait_cnt) {
            pr_info("CDP timeout\n");
        } else {
            pr_debug("CDP free\n");
        }

        // Force dpdm with bc12.
        eta6963_force_dpdm(sc);
    }

    return 0;
}

static void eta696x_report_chg_type(struct eta6963 *sc)
{
    int attach, usb_stat = ETA6963_VBUS_TYPE_NONE;
    mutex_lock(&sc->attach_lock);
    attach = atomic_read(&sc->attach);

    /* For debug log. */
    if (attach > ATTACH_TYPE_NONE) {
        usb_stat = eta6963_get_charger_type(sc);
        pr_info("attach=%d, usb_stat=\"%s\"\n", attach,
            eta6963_port_stat_names[usb_stat]);
    }

    switch (attach) {
        case ATTACH_TYPE_NONE:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
            goto eta6963_report_chg_type_out;

        case ATTACH_TYPE_TYPEC:
            // Apply bc12 usb_stat.
            break;

        case ATTACH_TYPE_PD_SDP:
            usb_stat = PORT_STAT_SDP;
            break;

        case ATTACH_TYPE_PD_DCP:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB_DCP;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_DCP;
            goto eta6963_report_chg_type_out;

        case ATTACH_TYPE_PD_NONSTD:
            usb_stat = PORT_STAT_NON_STD;
            break;

        default:
            pr_err("Invalid attach state\n");
            break;
    }

    switch (usb_stat) {
        case PORT_STAT_SDP:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_SDP;
            break;

        case PORT_STAT_CDP:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB_CDP;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_CDP;
            break;

        case PORT_STAT_DCP:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB_DCP;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_DCP;
            break;

        case PORT_STAT_NON_STD:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_DCP;
            break;

        case PORT_STAT_UNKNOWN_TA:
            sc->psy_desc.type = POWER_SUPPLY_TYPE_USB;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
            break;

        default:
            pr_err("Unknown port stat\n");
            sc->psy_desc.type = POWER_SUPPLY_TYPE_UNKNOWN;
            sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_UNKNOWN;
            break;
    }

eta6963_report_chg_type_out:
    mutex_unlock(&sc->attach_lock);
    eta6963_enable_bc12_det(sc, false);
    power_supply_changed(sc->psy);
}

static int eta6963_start_bc12_det(struct eta6963 *sc)
{
    int ret = 0;

    if (sc->bc12_dn) {
        pr_info("Start bc12 detect!\n");

        mutex_lock(&sc->attach_lock);
        sc->bc12_dn = false;
        mutex_unlock(&sc->attach_lock);

        enable_irq(sc->irq);
        eta6963_enable_bc12_det(sc, true);
        queue_delayed_work(sc->wq, &sc->bc12_dwork, msecs_to_jiffies(sc->bc12_timeout));
    } else {
        pr_info("bc12 detect has already!\n");
    }

    return ret;
}

static int eta6963_stop_bc12_det(struct eta6963 *sc)
{
    mutex_lock(&sc->attach_lock);
    sc->bc12_dn = true;  // Force cancel bc12 detect.
    mutex_unlock(&sc->attach_lock);

    queue_delayed_work(sc->wq, &sc->bc12_dwork, msecs_to_jiffies(0));

    return 0;
}

/*
 * TODO: eta6963 chg bc12 work
 *
 *   1) eta6963 start bc12 via attach=ATTACH_TYPE_TYPEC;
 *   2) bc12_dn will be set by interrupt or detected timeout;
 *   3) when bc12 has done, report charger type to psy;
 *
 */
static void eta6963_chg_bc12_dwork_func(struct work_struct *unused)
{
    uint32_t max_try_times = 10;  // 200ms*10=2000ms
    struct eta6963 *sc = sc_ex;
    int usb_stat = eta6963_get_charger_type(sc);

    pr_debug("%s: bc12_dn=%d, bc12_cnt=%d, usb_stat=%02x!\n", __func__,
            sc->bc12_dn, atomic_read(&sc->bc12_cnt), usb_stat);

    if (sc->bc12_dn || atomic_read(&sc->bc12_cnt) >= max_try_times) {
        pr_info("times=%d, bc12 detect with bc12_dn=%d\n",
            atomic_read(&sc->bc12_cnt), sc->bc12_dn);
        disable_irq(sc->irq);
        mutex_lock(&sc->attach_lock);
        sc->bc12_dn = true;
        mutex_unlock(&sc->attach_lock);
        atomic_set(&sc->bc12_cnt, 0);
        eta696x_report_chg_type(sc);
        goto eta6963_chg_bc12_dwork_func_out;
    }

    // Update bc12_dn in each cycle.
    if (usb_stat > 0) {
        mutex_lock(&sc->attach_lock);
        sc->bc12_dn = true;
        mutex_unlock(&sc->attach_lock);
    }

    atomic_inc(&sc->bc12_cnt);
    queue_delayed_work(sc->wq, &sc->bc12_dwork, msecs_to_jiffies(sc->bc12_timeout));
eta6963_chg_bc12_dwork_func_out:
    return;
}

static int eta6963_chg_set_online(struct eta6963 *sc,
    const union power_supply_propval *val)
{
    int attach = val->intval;

    mutex_lock(&sc->attach_lock);
    if (attach == atomic_read(&sc->attach)) {
        pr_info("attach is same(%d)\n", attach);
        mutex_unlock(&sc->attach_lock);
        return 0;
    }
    pr_info("%s: attach changed (%d=>%d)\n", __func__,
            atomic_read(&sc->attach), attach);
    atomic_set(&sc->attach, attach);
    mutex_unlock(&sc->attach_lock);

    /* Skip charger type detection to speed up meta boot.*/
    if (attach > ATTACH_TYPE_NONE && eta6963_is_meta_mode(sc)) {
        pr_info("force SDP in meta mode\n");
        sc->psy_desc.type = POWER_SUPPLY_TYPE_USB;
        sc->psy_usb_type = POWER_SUPPLY_USB_TYPE_SDP;
        power_supply_changed(sc->psy);
        return 0;
    }

    switch (attach) {
        case ATTACH_TYPE_TYPEC:
            pr_info("using tradtional bc12 flow!\n");
            eta6963_start_bc12_det(sc);
            break;
        case ATTACH_TYPE_NONE:
            eta6963_stop_bc12_det(sc);
            break;
        case ATTACH_TYPE_PD_SDP:
        case ATTACH_TYPE_PD_DCP:
        case ATTACH_TYPE_PD_NONSTD:
        default:
            break;
    }

    return 0;
}

static int eta6963_get_ichg(struct charger_device *chg_dev, u32 *curr);
static int eta6963_get_aicr(struct charger_device *chg_dev, u32 *curr);
static int eta6963_get_vchg(struct charger_device *chg_dev, u32 *volt);
static int eta6963_get_mivr(struct charger_device *chgdev, u32 *volt);
static int eta6963_dump_info(struct charger_device *chg_dev)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    uint32_t ichg = 0, aicr = 0, cv = 0, mivr = 0, ieoc = 0;
    uint32_t data, chg_en = 0, chg_stat = 0;
    int ret = 0;

    eta6963_get_ichg(chg_dev, &ichg);
    eta6963_get_aicr(chg_dev, &aicr);
    eta6963_get_vchg(chg_dev, &cv);
    eta6963_get_mivr(chg_dev, &mivr);

    ret = eta6963_get_term_current(sc, &ieoc);
    if (ret < 0) {
        ieoc = sc->platform_data->iterm;
    }
    chg_stat = eta6963_get_charge_stat(sc, &data);
    chg_en = eta6963_get_ce(sc);

    pr_info("%s: ICHG = %dmA, AICR = %dmA, CV = %dmV, MIVR = %dmV, IEOC = %dmA\n",
        __func__, ichg / 1000, aicr / 1000, cv / 1000, mivr / 1000, ieoc / 1000);
    pr_info("%s: CHG_EN = %d, CHG_STAT = \"%s\"\n",
        __func__, chg_en, chg_stat_str[chg_stat]);

    return 0;
}

//#define ETA6963_DUMP_REG
static int eta6963_dump_regs(struct eta6963 *sc)
{
#ifdef ETA6963_DUMP_REG
    int addr;
    u8 eta6963_reg[ETA696X_REG_NUM] = {0x0};
    int ret;
    char str[512] = {0};
    char *p = &str[0];
    int len = 0;

    for (addr = 0x0; addr < ETA696X_REG_NUM; addr++) {
        ret = eta6963_read_byte(sc, addr, &eta6963_reg[addr]);
        if (ret) {
            return -ENODEV;
        }
        len = sprintf(p, "[CON%d]=0x%02x, ", addr, eta6963_reg[addr]);
        if (len) {
            p += len;
        }
    }

    pr_info("%s\n", str);
#endif
    eta6963_dump_info(sc->chg_dev);

    return 0;
}

static irqreturn_t eta6963_irq_handler(int irq, void *data)
{
    int ret, attach;
    u8 reg_val;
    struct eta6963 *sc = data;

    pm_stay_awake(sc->dev);
    ret = eta6963_read_byte(sc, ETA696X_CON8, &reg_val);
    if (ret) {
        return IRQ_HANDLED;
    }

    sc->power_good = !!(reg_val & (CON8_PG_STAT_MASK << CON8_PG_STAT_SHIFT));
    sc->vbus_good = !!(reg_val & (CON8_VBUS_STAT_MASK << CON8_VBUS_STAT_SHIFT));

    if (sc->vbus_good) {
        mutex_lock(&sc->attach_lock);
        sc->bc12_dn = true;
        attach = atomic_read(&sc->attach);
        mutex_unlock(&sc->attach_lock);

        if (attach < ATTACH_TYPE_PD &&
            !queue_delayed_work(sc->wq, &sc->bc12_dwork, msecs_to_jiffies(0))) {
            pr_debug("bc12 delayed work has already queued!\n");
        }
    }

    pm_relax(sc->dev);

    return IRQ_HANDLED;
}

static int eta6963_register_interrupt(struct eta6963 *sc)
{
    int ret = 0;
    ret = devm_gpio_request(sc->dev, sc->irq_gpio, "chr-irq");

    if (ret < 0) {
        pr_err("failed to request GPIO%d ; ret = %d", sc->irq_gpio, ret);
        return ret;
    }

    ret = gpio_direction_input(sc->irq_gpio);

    if (ret < 0) {
        pr_err("failed to set GPIO%d ; ret = %d", sc->irq_gpio, ret);
        return ret;
    }

    sc->irq = gpio_to_irq(sc->irq_gpio);

    if (ret < 0) {
        pr_err("failed gpio to irq GPIO%d ; ret = %d", sc->irq_gpio, ret);
        return ret;
    }

    ret = devm_request_threaded_irq(sc->dev, sc->irq, NULL,
            eta6963_irq_handler,
            IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
            "chr_stat", sc);

    if (ret < 0) {
        pr_err("request thread irq failed:%d\n", ret);
        return ret;
    } else {
        pr_err("request thread irq pass:%d  sc->irq =%d\n", ret, sc->irq);
    }
    disable_irq(sc->irq);

    return 0;
}

static int eta6963_init_device(struct eta6963 *sc)
{
    int ret;
    eta6963_disable_watchdog_timer(sc);
    //eta6963_enable_ico(sc, false);
    ret = eta6963_set_prechg_current(sc, sc->platform_data->iprechg);

    if (ret) {
        pr_err("Failed to set prechg current, ret = %d\n", ret);
    }

    ret = eta6963_set_term_current(sc, sc->platform_data->iterm);

    if (ret) {
        pr_err("Failed to set termination current, ret = %d\n", ret);
    }

    ret = eta6963_set_boost_voltage(sc, sc->platform_data->boostv);

    if (ret) {
        pr_err("Failed to set boost voltage, ret = %d\n", ret);
    }

    ret = eta6963_set_boost_current(sc, sc->platform_data->boosti);

    if (ret) {
        pr_err("Failed to set boost current, ret = %d\n", ret);
    }

    // OVP=10.5V, 9V input
    eta6963_update_bits(sc, ETA696X_CON6,
            CON6_OVP_MASK << CON6_OVP_SHIFT, 0x2 << CON6_OVP_SHIFT);
    return 0;
}

static void determine_initial_status(struct eta6963 *sc)
{
    eta6963_irq_handler(sc->irq, (void *) sc);
}

static int eta6963_detect_device(struct eta6963 *sc)
{
    int ret;
    u8 data;
    ret = eta6963_read_byte(sc, 0x0b, &data);

    if (!ret) {
        sc->part_no = (data & CON11_PN_MASK) >> CON11_PN_SHIFT;
        //sc->revision =
        //    (data & eta6963_DEV_REV_MASK) >> eta6963_DEV_REV_SHIFT;
    }

    return ret;
}

static int eta6963_charging(struct charger_device *chg_dev, bool enable)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    int ret = 0;
    u8 val;

    if (enable) {
        eta6963_enable_hiz_mode(sc, false);
        ret = eta6963_enable_charger(sc);
    } else {
        ret = eta6963_disable_charger(sc);
        eta6963_enable_hiz_mode(sc, true);
    }

    pr_info("%s charger %s\n", enable ? "enable" : "disable",
        !ret ? "successfully" : "failed");
    ret = eta6963_read_byte(sc, ETA696X_CON1, &val);

    if (!ret) {
        sc->charge_enabled = !!(val & CON1_CHG_CONFIG_MASK);
    }

    return ret;
}

static int eta6963_do_event(struct charger_device *chgdev, u32 event, u32 args)
{
    struct eta6963 *sc = charger_get_data(chgdev);

    pr_info("%s: event=%d\n", __func__, event);
    switch (event) {
        case EVENT_FULL:
            charger_dev_notify(chgdev, CHARGER_DEV_NOTIFY_EOC);
            power_supply_changed(sc->psy);
            break;
        case EVENT_RECHARGE:
            charger_dev_notify(chgdev, CHARGER_DEV_NOTIFY_RECHG);
            power_supply_changed(sc->psy);
            break;
        default:
            break;
    }

    return 0;
}

static int eta6963_plug_in(struct charger_device *chg_dev)
{
    /* Do nothing. */
    return 0;
}

static int eta6963_plug_out(struct charger_device *chg_dev)
{
    int ret;
    ret = eta6963_charging(chg_dev, false);

    if (ret) {
        pr_err("Failed to disable charging:%d\n", ret);
    }

    return ret;
}

static int eta6963_dump_register(struct charger_device *chg_dev)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    eta6963_dump_regs(sc);
    return 0;
}

static int eta6963_is_charging_enable(struct charger_device *chg_dev, bool *en)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    *en = sc->charge_enabled;
    return 0;
}

static int eta6963_is_charging_done(struct charger_device *chg_dev, bool *done)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    int ret;
    u8 val;
    ret = eta6963_read_byte(sc, ETA696X_CON8, &val);

    if (!ret) {
        val = val & (CON8_CHRG_STAT_MASK << CON8_CHRG_STAT_SHIFT);
        val = val >> CON8_CHRG_STAT_SHIFT;
        *done = (val == ETA696X_CHRG_STAT_CHGDONE);
    }

    return ret;
}

static int eta6963_set_ichg(struct charger_device *chg_dev, u32 curr)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    return eta6963_set_charge_current(sc, curr / 1000);
}

static int eta6963_get_ichg(struct charger_device *chg_dev, u32 *curr)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    u8 reg_val;
    int ichg;
    int ret;
    ret = eta6963_read_byte(sc, ETA696X_CON2, &reg_val);

    if (!ret) {
        ichg = (reg_val & (CON2_ICHG_MASK << CON2_ICHG_SHIFT)) >> CON2_ICHG_SHIFT;
        ichg = ichg * 60 + 0;
        *curr = ichg * 1000;
    }

    return ret;
}

static int eta6963_get_min_ichg(struct charger_device *chg_dev, u32 *curr)
{
    *curr = 60 * 1000;
    return 0;
}

static int eta6963_set_vchg(struct charger_device *chg_dev, u32 volt)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    return eta6963_set_chargevolt(sc, volt / 1000);
}

static int eta6963_get_vchg(struct charger_device *chg_dev, u32 *volt)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    return eta6963_get_chargevol(sc, volt);
}

static int eta6963_set_mivr(struct charger_device *chg_dev, u32 volt)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    return eta6963_set_input_volt_limit(sc, volt / 1000);
}

static int eta6963_get_mivr(struct charger_device *chgdev, u32 *volt)
{
    struct eta6963 *sc = dev_get_drvdata(&chgdev->dev);
    return eta6963_get_input_volt_limit(sc, volt);
}

static int eta6963_set_aicr(struct charger_device *chg_dev, u32 curr)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    sc->input_curr_limit = curr / 1000;
    return eta6963_set_input_current_limit(sc, sc->input_curr_limit);
}

static int eta6963_get_aicr(struct charger_device *chg_dev, u32 *curr)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    return eta6963_get_input_current_limit(sc, curr);
}

static int eta6963_kick_wdt(struct charger_device *chg_dev)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    return eta6963_reset_watchdog_timer(sc);
}

static int eta6963_set_ieoc(struct charger_device *chgdev, u32 ieoc)
{
    struct eta6963 *sc = dev_get_drvdata(&chgdev->dev);
    return eta6963_set_term_current(sc, ieoc / 1000);
}

static int eta6963_enable_te(struct charger_device *chgdev, bool en)
{
    struct eta6963 *sc = dev_get_drvdata(&chgdev->dev);
    return eta6963_enable_term(sc, en);
}

static int eta6963_enable_hz(struct charger_device *chgdev, bool en)
{
    struct eta6963 *sc = dev_get_drvdata(&chgdev->dev);
    return eta6963_enable_hiz_mode(sc, en);
}

static int eta6963_set_otg(struct charger_device *chg_dev, bool en)
{
    int ret;
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);

    if (en) {
        ret = eta6963_disable_charger(sc);
        ret = eta6963_enable_otg(sc);
    } else {
        ret = eta6963_disable_otg(sc);
        ret = eta6963_enable_charger(sc);
    }

    pr_info("%s OTG %s\n", en ? "enable" : "disable",
        !ret ? "successfully" : "failed");
    return ret;
}

static int eta6963_enable_discharge(struct charger_device *chg_dev, bool en)
{
    int ret;
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);

    if (en) {
        ret = eta6963_disable_charger(sc);
    } else {
        ret = eta6963_enable_charger(sc);
    }

    return ret;
}

static int __maybe_unused eta6963_enable_chg_type_det(struct charger_device *chgdev, bool en)
{
    struct eta6963 *sc = dev_get_drvdata(&chgdev->dev);
    union power_supply_propval val;

    pr_info("en=%d\n", en);
    val.intval =  en ? ATTACH_TYPE_TYPEC : ATTACH_TYPE_NONE;
    eta6963_chg_set_online(sc, &val);

    return 0;
}

static int eta6963_get_vbus_voltage(struct charger_device *chgdev, u32 *vbus)
{
    int ret;
    u32 adc_vbus = 0;
    struct eta6963 *sc = dev_get_drvdata(&chgdev->dev);

    if (!IS_ERR_OR_NULL(sc->chan_vbus)) {
        ret = iio_read_channel_processed(sc->chan_vbus, &adc_vbus);
        if (ret < 0) {
            pr_notice("[%s]read fail,ret=%d\n", __func__, ret);
            ret = -EOPNOTSUPP;
        }
    } else {
        pr_notice("[%s]chan error %p\n", __func__, sc->chan_vbus);
        ret = -EOPNOTSUPP;
    }

#define R_CHARGER_1 330
#define R_CHARGER_2 39
    adc_vbus = (((R_CHARGER_1 +
            R_CHARGER_2) * 100 * adc_vbus) /
            R_CHARGER_2) / 100;

    *vbus = adc_vbus * 1000;

    return ret;
}

static int eta6963_get_vbus_current(struct charger_device *chgdev, u32 *ichg)
{
    return eta6963_get_ichg(chgdev, ichg);
}

static int eta6963_set_enable_otg(bool en)
{
    int ret;

    if (en) {
        ret = eta6963_disable_charger(sc_ex);
        //gpio_set_value(sc_ex->otg_enable_pin, true);
        //msleep(30);
        ret = eta6963_enable_otg(sc_ex);
    } else {
        //gpio_set_value(sc_ex->otg_enable_pin, false);
        //msleep(30);
        ret = eta6963_disable_otg(sc_ex);
        ret = eta6963_enable_charger(sc_ex);
    }

    pr_info("%s OTG %s\n", en ? "enable" : "disable",
        !ret ? "successfully" : "failed");
    return ret;
}

static int eta6963_set_safety_timer(struct charger_device *chg_dev, bool en)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    int ret;

    if (en) {
        ret = eta6963_enable_safety_timer(sc);
    } else {
        ret = eta6963_disable_safety_timer(sc);
    }

    return ret;
}

static int eta6963_is_safety_timer_enabled(struct charger_device *chg_dev,
    bool *en)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    int ret;
    u8 reg_val;
    ret = eta6963_read_byte(sc, ETA696X_CON5, &reg_val);

    if (!ret) {
        *en = !!(reg_val & CON5_EN_TIMER_MASK);
    }

    return ret;
}

static int eta6963_set_boost_ilmt(struct charger_device *chg_dev, u32 curr)
{
    struct eta6963 *sc = dev_get_drvdata(&chg_dev->dev);
    int ret;

    ret = eta6963_set_boost_current(sc, curr / 1000);
    return ret;
}

static enum power_supply_usb_type eta6963_chg_psy_usb_types[] = {
    POWER_SUPPLY_USB_TYPE_UNKNOWN,
    POWER_SUPPLY_USB_TYPE_SDP,
    POWER_SUPPLY_USB_TYPE_CDP,
    POWER_SUPPLY_USB_TYPE_DCP,
};


static enum power_supply_property eta6963_chg_psy_properties[] = {
    POWER_SUPPLY_PROP_MANUFACTURER,
    POWER_SUPPLY_PROP_ONLINE,
    POWER_SUPPLY_PROP_STATUS,
    POWER_SUPPLY_PROP_CHARGE_TYPE,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX,
    POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
    POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT,
    POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT,
    POWER_SUPPLY_PROP_USB_TYPE,
    POWER_SUPPLY_PROP_TYPE,
    POWER_SUPPLY_PROP_CURRENT_MAX,
    POWER_SUPPLY_PROP_VOLTAGE_MAX,
};

static int eta6963_chg_property_is_writeable(struct power_supply *psy,
    enum power_supply_property psp)
{
    switch (psp) {
        case POWER_SUPPLY_PROP_ONLINE:
        case POWER_SUPPLY_PROP_STATUS:
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
        case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
        case POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT:
        case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
            return 1;

        default:
            return 0;
    }

    return 0;
}

static int eta6963_chg_get_property(struct power_supply *psy,
    enum power_supply_property psp,
    union power_supply_propval *val)
{
    int ret = 0;
    u32 _val;
    int data;
    struct eta6963 *sc = power_supply_get_drvdata(psy);

    switch (psp) {
        case POWER_SUPPLY_PROP_MANUFACTURER:
            val->strval = "ETA";
            break;

        case POWER_SUPPLY_PROP_ONLINE:
            mutex_lock(&sc->attach_lock);
            val->intval = atomic_read(&sc->attach);
            mutex_unlock(&sc->attach_lock);
            break;

        case POWER_SUPPLY_PROP_STATUS:
            ret = eta6963_get_charge_stat(sc, &data);
            if (ret < 0) {
                break;
            }
            val->intval = data;
            break;

        case POWER_SUPPLY_PROP_CHARGE_TYPE:
            val->intval = eta6963_get_charge_type(sc, &data);
            break;

        case POWER_SUPPLY_PROP_USB_TYPE:
            val->intval = sc->psy_usb_type;
            break;

        case POWER_SUPPLY_PROP_TYPE:
            val->intval = sc->psy_desc.type;
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
            eta6963_get_ichg(sc->chg_dev, &data);
            val->intval = data;
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX:
            val->intval = linear_range_get_max_value(&eta6963_chg_ranges[ETA6963_RANGE_F_ICHG]);
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
            ret = eta6963_get_chargevol(sc, &data);
            if (ret < 0) {
                break;
            }
            val->intval = data;
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
            val->intval = linear_range_get_max_value(&eta6963_chg_ranges[ETA6963_RANGE_F_VOREG]);
            break;

        case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
            ret = eta6963_get_input_current_limit(sc, &_val);

            if (ret < 0) {
                break;
            }

            val->intval = _val;
            break;

        case POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT:
            ret = eta6963_get_input_volt_limit(sc, &_val);
            if (ret < 0) {
                break;
            }
            val->intval = _val;
            break;

        case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
            ret = eta6963_get_term_current(sc, &data);
            if (ret < 0) {
                break;
            }
            val->intval = data;
            break;

        case POWER_SUPPLY_PROP_CURRENT_MAX:
            if (sc->psy_desc.type == POWER_SUPPLY_TYPE_USB) {
                val->intval = 500000;
            } else if (sc->psy_desc.type == POWER_SUPPLY_TYPE_USB_DCP) {
                val->intval = 3000000;
            }
            break;

        case POWER_SUPPLY_PROP_VOLTAGE_MAX:
            if (sc->psy_desc.type == POWER_SUPPLY_TYPE_USB) {
                val->intval = 5000000;
            }
            break;

        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}

static int eta6963_chg_set_property(struct power_supply *psy,
    enum power_supply_property psp,
    const union power_supply_propval *val)
{
    int ret = 0;
    struct eta6963 *sc = power_supply_get_drvdata(psy);

    switch (psp) {
        case POWER_SUPPLY_PROP_ONLINE:
            eta6963_chg_set_online(sc, val);
            break;

        case POWER_SUPPLY_PROP_STATUS:
            ret = (val->intval) ? eta6963_enable_charger(sc):
                eta6963_disable_charger(sc);
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
            ret = eta6963_set_charge_current(sc, val->intval / 1000);
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
            ret = eta6963_set_chargevolt(sc, val->intval / 1000);
            break;

        case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
            sc->input_curr_limit = val->intval / 1000;
            ret = eta6963_set_input_current_limit(sc, sc->input_curr_limit);
            break;

        case POWER_SUPPLY_PROP_INPUT_VOLTAGE_LIMIT:
            ret = eta6963_set_input_volt_limit(sc, val->intval / 1000);
            break;

        case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
            ret = eta6963_set_term_current(sc, val->intval / 1000);
            break;

        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}

static int eta6963_boost_enable(struct regulator_dev *rdev)
{
    struct eta6963 *sc = rdev_get_drvdata(rdev);

    pr_info("%s\n", __func__);
    eta6963_enable_hiz_mode(sc, false);
    return eta6963_set_enable_otg(1);
}

static int eta6963_boost_disable(struct regulator_dev *rdev)
{
    pr_info("%s\n", __func__);
    return eta6963_set_enable_otg(0);
}

static int eta6963_boost_is_enabled(struct regulator_dev *rdev)
{
    struct eta6963 *sc = rdev_get_drvdata(rdev);
    return eta6963_is_otg_enable(sc);
}

static int eta6963_regulator_set_voltage_sel(struct regulator_dev *rdev, unsigned sel)
{
    struct eta6963 *sc = rdev_get_drvdata(rdev);
    eta6963_update_bits(sc, rdev->desc->vsel_reg,
        CON6_BOOSTV_MASK << CON6_BOOSTV_SHIFT, sel);
    return 0;
}

static int eta6963_regulator_get_voltage_sel(struct regulator_dev *rdev)
{
    struct eta6963 *sc = rdev_get_drvdata(rdev);
    uint8_t val;
    eta6963_read_byte(sc, rdev->desc->vsel_reg, &val);
    val = val & (CON6_BOOSTV_MASK << CON6_BOOSTV_SHIFT);
    val >>= CON6_BOOSTV_SHIFT;
    return val;
}

static int eta6963_regulator_set_current_limit(struct regulator_dev *rdev,
    int min_uA, int max_uA)
{
    struct eta6963 *sc = rdev_get_drvdata(rdev);
    unsigned int n_currents = rdev->desc->n_current_limits;
    int i, sel = -1;

    if (n_currents == 0) {
        return -EINVAL;
    }

    if (rdev->desc->curr_table) {
        const unsigned int *curr_table = rdev->desc->curr_table;
        bool ascend = curr_table[n_currents - 1] > curr_table[0];

        /* search for closest to maximum */
        if (ascend) {
            for (i = n_currents - 1; i >= 0; i--) {
                if (min_uA <= curr_table[i] &&
                    curr_table[i] <= max_uA) {
                    sel = i;
                    break;
                }
            }
        } else {
            for (i = 0; i < n_currents; i++) {
                if (min_uA <= curr_table[i] &&
                    curr_table[i] <= max_uA) {
                    sel = i;
                    break;
                }
            }
        }
    }

    if (sel < 0) {
        return -EINVAL;
    }

    eta6963_update_bits(sc, rdev->desc->csel_reg,
        CON2_BOOST_LIM_MASK << CON2_BOOST_LIM_SHIFT, sel);
    return 0;
}

static int eta6963_regulator_get_current_limit(struct regulator_dev *rdev)
{
    struct eta6963 *sc = rdev_get_drvdata(rdev);
    uint8_t val;
    eta6963_read_byte(sc, rdev->desc->csel_reg, &val);
    val = val & (CON2_BOOST_LIM_MASK << CON2_BOOST_LIM_SHIFT);
    val >>= CON2_BOOST_LIM_SHIFT;

    if (rdev->desc->curr_table) {
        if (val >= rdev->desc->n_current_limits) {
            return -EINVAL;
        }

        return rdev->desc->curr_table[val];
    }

    return -EINVAL;
}

static const struct regulator_ops eta6963_chg_otg_ops = {
    .enable = eta6963_boost_enable,
    .disable = eta6963_boost_disable,
    .is_enabled = eta6963_boost_is_enabled,
    .list_voltage = regulator_list_voltage_linear,
    .set_voltage_sel = eta6963_regulator_set_voltage_sel,
    .get_voltage_sel = eta6963_regulator_get_voltage_sel,
    .set_current_limit = eta6963_regulator_set_current_limit,
    .get_current_limit = eta6963_regulator_get_current_limit,
};

static const u32 eta6963_boost_oc_threshold[] = {
    500000, 1200000,
}; /* uA */

static const struct regulator_desc eta6963_otg_rdesc = {
    .name = "usb-otg-vbus",
    .of_match = "eta696x,otg-vbus",
    .type = REGULATOR_VOLTAGE,
    .owner = THIS_MODULE,
    .ops = &eta6963_chg_otg_ops,
    .min_uV = 4850000,
    .uV_step = 150000, /* step 150mV */
    .n_voltages = 4, /* 4850mV to 5300mV */
    .vsel_reg = ETA696X_CON6,
    .vsel_mask = GENMASK(5, 4),
    .curr_table = eta6963_boost_oc_threshold,
    .n_current_limits = ARRAY_SIZE(eta6963_boost_oc_threshold),
    .csel_reg = ETA696X_CON2,
    .csel_mask = GENMASK(7, 7),
};

static char *eta6963_psy_supplied_to[] = {
    "battery",
    "mtk-master-charger",
};

static const struct power_supply_desc eta6963_psy_desc = {
    .type = POWER_SUPPLY_TYPE_USB,
    .usb_types = eta6963_chg_psy_usb_types,
    .num_usb_types = ARRAY_SIZE(eta6963_chg_psy_usb_types),
    .properties = eta6963_chg_psy_properties,
    .num_properties = ARRAY_SIZE(eta6963_chg_psy_properties),
    .property_is_writeable = eta6963_chg_property_is_writeable,
    .get_property = eta6963_chg_get_property,
    .set_property = eta6963_chg_set_property,
};
static int eta6963_chg_init_psy(struct eta6963 *sc)
{
    struct power_supply_config cfg = {
        .drv_data = sc,
        .of_node = sc->dev->of_node,
        .supplied_to = eta6963_psy_supplied_to,
        .num_supplicants = ARRAY_SIZE(eta6963_psy_supplied_to),
    };
    memcpy(&sc->psy_desc, &eta6963_psy_desc, sizeof(sc->psy_desc));
    sc->psy_desc.name = sc->chg_dev_name;
    sc->psy = devm_power_supply_register(sc->dev, &sc->psy_desc,
            &cfg);
    return IS_ERR(sc->psy) ? PTR_ERR(sc->psy) : 0;
}

static struct charger_ops eta6963_chg_ops = {
    /* cable plug in/out */
    .plug_in = eta6963_plug_in,
    .plug_out = eta6963_plug_out,
    /* enable */
    .enable = eta6963_charging,
    .is_enabled = eta6963_is_charging_enable,
    /* charging current */
    .set_charging_current = eta6963_set_ichg,
    .get_charging_current = eta6963_get_ichg,
    .get_min_charging_current = eta6963_get_min_ichg,
    /* charging voltage */
    .set_constant_voltage = eta6963_set_vchg,
    .get_constant_voltage = eta6963_get_vchg,
    /* input current limit */
    .set_input_current = eta6963_set_aicr,
    .get_input_current = eta6963_get_aicr,
    .get_min_input_current = NULL,
    /* MIVR */
    .set_mivr = eta6963_set_mivr,
    .get_mivr = eta6963_get_mivr,
    .get_mivr_state = NULL,
    /* ADC */
    .get_adc = NULL,
    .get_vbus_adc = eta6963_get_vbus_voltage,
    .get_ibus_adc = eta6963_get_vbus_current,
    .get_ibat_adc = NULL,
    .get_tchg_adc = NULL,
    .get_zcv = NULL,
    /* charing termination */
    .set_eoc_current = eta6963_set_ieoc,
    .enable_termination = eta6963_enable_te,
    .reset_eoc_state = NULL,
    .safety_check = NULL,
    .is_charging_done = eta6963_is_charging_done,
    /* power path */
    .enable_powerpath = NULL,
    .is_powerpath_enabled = NULL,
    /* timer */
    .enable_safety_timer = eta6963_set_safety_timer,
    .is_safety_timer_enabled = eta6963_is_safety_timer_enabled,
    .kick_wdt = eta6963_kick_wdt,
    /* AICL */
    .run_aicl = NULL,
    /* PE+/PE+20 */
    .send_ta_current_pattern = NULL,
    .set_pe20_efficiency_table = NULL,
    .send_ta20_current_pattern = NULL,
    .reset_ta = NULL,
    .enable_cable_drop_comp = NULL,
    /* OTG */
    .set_boost_current_limit = eta6963_set_boost_ilmt,
    .enable_otg = eta6963_set_otg,
    .enable_discharge = eta6963_enable_discharge,
    /* charger type detection */
    .enable_chg_type_det = eta6963_enable_chg_type_det,
    /* misc */
    .dump_registers = eta6963_dump_register,
    .enable_hz = eta6963_enable_hz,
    /* event */
    .event = eta6963_do_event,
    /* 6pin battery */
    .enable_6pin_battery_charging = NULL,
};

static ssize_t
eta6963_show_registers(struct device *dev, struct device_attribute *attr,
    char *buf)
{
    struct eta6963 *sc = dev_get_drvdata(dev);
    u8 addr;
    u8 val;
    u8 tmpbuf[200];
    int len;
    int idx = 0;
    int ret;
    idx = snprintf(buf, PAGE_SIZE, "%s:\n", "eta6963 Reg");

    for (addr = 0x0; addr <= 0x0b; addr++) {
        ret = eta6963_read_byte(sc, addr, &val);

        if (ret == 0) {
            len = snprintf(tmpbuf, PAGE_SIZE - idx,
                    "Reg[%.2x] = 0x%.2x\n", addr, val);
            memcpy(&buf[idx], tmpbuf, len);
            idx += len;
        }
    }

    return idx;
}

static ssize_t
eta6963_store_registers(struct device *dev,
    struct device_attribute *attr, const char *buf,
    size_t count)
{
    struct eta6963 *sc = dev_get_drvdata(dev);
    int ret;
    unsigned int reg;
    unsigned int val;
    ret = sscanf(buf, "%x %x", &reg, &val);

    if (ret == 2 && reg < 0x0b) {
        eta6963_write_byte(sc, (unsigned char) reg,
            (unsigned char) val);
    }

    return count;
}

static DEVICE_ATTR(registers, S_IRUGO | S_IWUSR, eta6963_show_registers,
    eta6963_store_registers);

static struct attribute *eta6963_attributes[] = {
    &dev_attr_registers.attr,
    NULL,
};

static const struct attribute_group eta6963_attr_group = {
    .attrs = eta6963_attributes,
};

static struct of_device_id eta6963_charger_match_table[] = {
    { .compatible = "eta696x_charger", .data = &pn_data[PN_eta6963], },
    {},
};
MODULE_DEVICE_TABLE(of, eta6963_charger_match_table);

static int eta6963_charger_probe(struct i2c_client *client)
{
    struct eta6963 *sc;
    const struct of_device_id *match;
    struct device_node *node = client->dev.of_node;
    struct regulator_config config = { };
    int ret = 0;
    pr_info("[ETA] %s Enter!\n", __func__);
    sc = devm_kzalloc(&client->dev, sizeof(struct eta6963), GFP_KERNEL);

    if (!sc) {
        return -ENOMEM;
    }

    sc->dev = &client->dev;
    sc->client = client;
    i2c_set_clientdata(client, sc);
    mutex_init(&sc->i2c_rw_lock);
    ret = eta6963_detect_device(sc);

    if (ret) {
        pr_err("No eta6963 device found!\n");
        return -ENODEV;
    }

    match = of_match_node(eta6963_charger_match_table, node);

    if (match == NULL) {
        pr_err("device tree match not found\n");
        return -EINVAL;
    }

    sc->platform_data = eta6963_parse_dt(node, sc);

    if (!sc->platform_data) {
        pr_err("No platform data provided.\n");
        return -EINVAL;
    }

    ret = eta6963_chg_init_psy(sc);

    if (ret < 0) {
        dev_err(sc->dev, "failed to init power supply!\n");
        return -EINVAL;
    }

    ret = eta6963_init_device(sc);
    if (ret) {
        pr_err("Failed to init device\n");
        return ret;
    }

    eta6963_register_interrupt(sc);
    sc->chg_dev = charger_device_register(sc->chg_dev_name,
            &client->dev, sc,
            &eta6963_chg_ops,
            &eta6963_chg_props);
    if (IS_ERR_OR_NULL(sc->chg_dev)) {
        ret = PTR_ERR(sc->chg_dev);
        return ret;
    }
    pr_info("Register charger device with %s.\n", sc->chg_dev_name);

    sc->chan_vbus = devm_iio_channel_get(sc->dev, "pmic_vbus");
    if (IS_ERR_OR_NULL(sc->chan_vbus)) {
        pr_err("Can not find VCDT for vbus!\n");
        return -ENODEV;
    }

    /* eta6963 chg bc12 det */
    atomic_set(&sc->attach, ATTACH_TYPE_NONE);
    atomic_set(&sc->bc12_cnt, 0);
    sc->bc12_timeout = 200;  // bc12 det timeout with 200ms
    sc->bc12_dn = true;
    mutex_init(&sc->attach_lock);
    sc->wq = create_singlethread_workqueue(dev_name(sc->dev));
    if (IS_ERR(sc->wq)) {
        return dev_err_probe(&client->dev,
                PTR_ERR(sc->wq), "Failed to create workqueue\n");
    }
    INIT_DELAYED_WORK(&sc->bc12_dwork, eta6963_chg_bc12_dwork_func);

    ret = sysfs_create_group(&sc->dev->kobj, &eta6963_attr_group);
    if (ret) {
        dev_err(sc->dev, "failed to register sysfs. err: %d\n", ret);
    }

    /* otg regulator */
    config.dev = &client->dev;
    config.driver_data = sc;
    sc->otg_rdev = devm_regulator_register(&client->dev,
            &eta6963_otg_rdesc, &config);

    if (IS_ERR(sc->otg_rdev)) {
        ret = PTR_ERR(sc->otg_rdev);
        dev_err(sc->dev, "failed to register otg_rdev. err: %d\n", ret);
        return ret;
    }

    sc_ex = sc;
    determine_initial_status(sc);

    pr_info("eta6963 probe successfully, Part Num:%d!\n", sc->part_no);

    return 0;
}

static void eta6963_charger_remove(struct i2c_client *client)
{
    struct eta6963 *sc = i2c_get_clientdata(client);
    sysfs_remove_group(&sc->dev->kobj, &eta6963_attr_group);
}

static void eta6963_charger_shutdown(struct i2c_client *client)
{
}

static struct i2c_driver eta6963_charger_driver = {
    .driver = {
        .name = "eta6963-charger",
        .owner = THIS_MODULE,
        .of_match_table = eta6963_charger_match_table,
    },

    .probe = eta6963_charger_probe,
    .remove = eta6963_charger_remove,
    .shutdown = eta6963_charger_shutdown,

};

module_i2c_driver(eta6963_charger_driver);

MODULE_DESCRIPTION("SC eta6963 Charger Driver");
MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("South Chip");

