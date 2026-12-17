// SPDX-License-Identifier: GPL-2.0

/*
 * Copyright (c) 2019 MediaTek Inc.
 */

#include <linux/types.h>
#include <linux/init.h>         /* For init/exit macros */
#include <linux/module.h>       /* For MODULE_ marcros  */
#include <linux/platform_device.h>
#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#ifdef CONFIG_OF
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#endif
//#include <mt-plat/mtk_boot.h>
//#include <mt-plat/upmu_common.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/power_supply.h>
#include <linux/regulator/driver.h>
#include "mtk_charger.h"
#include "charger_class.h"
#include "eta6937.h"

//#define CONFIG_DEBUG_FUNC
#ifdef CONFIG_DEBUG_FUNC
#define DEBUG_FUNC(fmt, ...) pr_info("%s: "fmt, __func__, ##__VA_ARGS__);
#else
#define DEBUG_FUNC(fmt, ...) do { } while(0)
#endif

/**********************************************************
 *
 *   [I2C Slave Setting]
 *
 *********************************************************/

#define GETARRAYNUM(array) (ARRAY_SIZE(array))

const unsigned int VBAT_CV_VTH[] = {
    3500000, 3520000, 3540000, 3560000,
    3580000, 3600000, 3620000, 3640000,
    3660000, 3680000, 3700000, 3720000,
    3740000, 3760000, 3780000, 3800000,
    3820000, 3840000, 3860000, 3880000,
    3900000, 3920000, 3940000, 3960000,
    3980000, 4000000, 4020000, 4040000,
    4060000, 4080000, 4100000, 4120000,
    4140000, 4160000, 4180000, 4200000,
    4220000, 4240000, 4260000, 4280000,
    4300000, 4320000, 4340000, 4360000,
    4380000, 4400000, 4420000, 4440000
};

const unsigned int CS_VTH[] = {
    550000, 650000, 750000, 850000,
    950000, 1050000, 1150000, 1250000,
    1350000, 1450000, 1550000, 1650000,
    1750000, 1850000, 1950000, 2050000,
    2150000, 2250000, 2350000, 2450000,
    2550000, 2650000, 2750000, 2850000,
    2950000, 3050000, 3050000, 3050000,
    3050000, 3050000, 3050000, 3050000
};

const unsigned int INPUT_CS_VTH[] = {
    300000, 500000, 800000, 1200000,
    1500000, 2000000, 3000000, 5000000
};

static const unsigned int IMCHRG_VTH[] = {
    550000, 750000, 950000, 1150000,
    1350000, 1550000, 1750000, 1950000,
    2150000, 2350000, 2550000, 2750000,
    2950000, 3050000, 3050000, 3050000
};

static const char *chg_stat_str[] = {
    "Ready",
    "Charge in Progeress",
    "Charge Done",
    "Fault",
};

static const char *chg_fault_str[] = {
    /* CHARGE MODE */
    "NORMAL",
    "VUBS_OVP",
    "SLEEP_MODE",
    "VBUS_UVLO",
    "VBAT_OVP",
    "THERMAL_SD",
    "TIMER_FAULT",
    "NA",
};

struct eta6937_info {
    struct charger_device *chg_dev;
    struct charger_properties chg_props;
    struct device *dev;
    const char *chg_dev_name;
    const char *eint_name;
    int irq;
    struct regulator_dev *otg_rdev;

    struct power_supply_desc psy_desc;
    struct power_supply_config psy_cfg;
    struct power_supply *psy;
};

unsigned int charging_value_to_parameter(const unsigned int
    *parameter, const unsigned int array_size,
    const unsigned int val)
{
    if (val < array_size) {
        return parameter[val];
    }

    //pr_info("Can't find the parameter\n");
    return parameter[0];
}

unsigned int charging_parameter_to_value(const unsigned int
    *parameter, const unsigned int array_size,
    const unsigned int val)
{
    unsigned int i;
    pr_debug_ratelimited("array_size = %d\n", array_size);

    for (i = 0; i < array_size; i++) {
        if (val == *(parameter + i)) {
            return i;
        }
    }

    //pr_info("NO register value match\n");
    /* TODO: ASSERT(0);    // not find the value */
    return 0;
}

static unsigned int bmt_find_closest_level(const unsigned int *pList,
    unsigned int number,
    unsigned int level)
{
    unsigned int i;
    unsigned int max_value_in_last_element;

    if (pList[0] < pList[1]) {
        max_value_in_last_element = 1;
    } else {
        max_value_in_last_element = 0;
    }

    if (max_value_in_last_element == 1) {
        for (i = (number - 1); i != 0;
            i--) {     /* max value in the last element */
            if (pList[i] <= level) {
                pr_debug_ratelimited("zzf_%d<=%d, i=%d\n",
                    pList[i], level, i);
                return pList[i];
            }
        }

        //pr_info("Can't find closest level\n");
        return pList[0];
        /* return CHARGE_CURRENT_0_00_MA; */
    } else {
        /* max value in the first element */
        for (i = 0; i < number; i++) {
            if (pList[i] <= level) {
                return pList[i];
            }
        }

        //pr_info("Can't find closest level\n");
        return pList[number - 1];
        /* return CHARGE_CURRENT_0_00_MA; */
    }
}


/**********************************************************
 *
 *   [Global Variable]
 *
 *********************************************************/
static struct i2c_client *new_client;

static DEFINE_MUTEX(eta6937_i2c_access);
static DEFINE_MUTEX(eta6937_access_lock);

/**********************************************************
 *
 *   [I2C Function For Read/Write eta6937]
 *
 *********************************************************/
unsigned int eta6937_read_byte(unsigned char cmd,
    unsigned char *returnData)
{
    unsigned char xfers = 2;
    int ret, retries = 1;
    mutex_lock(&eta6937_i2c_access);

    do {
        struct i2c_msg msgs[2] = {
            {
                .addr = new_client->addr,
                .flags = 0,
                .len = 1,
                .buf = &cmd,
            },
            {

                .addr = new_client->addr,
                .flags = I2C_M_RD,
                .len = 1,
                .buf = returnData,
            }
        };
        /*
         * Avoid sending the segment addr to not upset non-compliant
         * DDC monitors.
         */
        ret = i2c_transfer(new_client->adapter, msgs, xfers);

        if (ret == -ENXIO) {
            pr_info("skipping non-existent adapter %s\n",
                new_client->adapter->name);
            break;
        }
    } while (ret != xfers && --retries);

    mutex_unlock(&eta6937_i2c_access);
    return ret == xfers ? 1 : -1;
}

unsigned int eta6937_write_byte(unsigned char cmd,
    unsigned char writeData)
{
    unsigned char xfers = 1;
    int ret, retries = 1;
    unsigned char buf[8];
    mutex_lock(&eta6937_i2c_access);
    buf[0] = cmd;
    memcpy(&buf[1], &writeData, 1);

    do {
        struct i2c_msg msgs[1] = {
            {
                .addr = new_client->addr,
                .flags = 0,
                .len = 1 + 1,
                .buf = buf,
            },
        };
        /*
         * Avoid sending the segment addr to not upset non-compliant
         * DDC monitors.
         */
        ret = i2c_transfer(new_client->adapter, msgs, xfers);

        if (ret == -ENXIO) {
            pr_info("skipping non-existent adapter %s\n",
                new_client->adapter->name);
            break;
        }
    } while (ret != xfers && --retries);

    mutex_unlock(&eta6937_i2c_access);
    return ret == xfers ? 1 : -1;
}

/**********************************************************
 *
 *   [Read / Write Function]
 *
 *********************************************************/
unsigned int eta6937_read_interface(unsigned char RegNum,
    unsigned char *val, unsigned char MASK,
    unsigned char SHIFT)
{
    unsigned char eta6937_reg = 0;
    unsigned int ret = 0;
    ret = eta6937_read_byte(RegNum, &eta6937_reg);
    pr_debug_ratelimited("[%s] Reg[%x]=0x%x\n", __func__,
        RegNum, eta6937_reg);
    eta6937_reg &= (MASK << SHIFT);
    *val = (eta6937_reg >> SHIFT);
    pr_debug_ratelimited("[%s] val=0x%x\n", __func__, *val);
    return ret;
}

unsigned int eta6937_config_interface(unsigned char RegNum,
    unsigned char val, unsigned char MASK,
    unsigned char SHIFT)
{
    unsigned char eta6937_reg = 0;
    unsigned char eta6937_reg_ori = 0;
    unsigned int ret = 0;
    mutex_lock(&eta6937_access_lock);
    ret = eta6937_read_byte(RegNum, &eta6937_reg);
    eta6937_reg_ori = eta6937_reg;
    eta6937_reg &= ~(MASK << SHIFT);
    eta6937_reg |= (val << SHIFT);
    ret = eta6937_write_byte(RegNum, eta6937_reg);
    mutex_unlock(&eta6937_access_lock);
    pr_debug_ratelimited("[%s] write Reg[%x]=0x%x from 0x%x\n", __func__,
        RegNum,
        eta6937_reg, eta6937_reg_ori);
    /* Check */
    /* eta6937_read_byte(RegNum, &eta6937_reg); */
    /* pr_info("[%s] Check Reg[%x]=0x%x\n", __func__,*/
    /* RegNum, eta6937_reg); */
    return ret;
}

/* write one register directly */
unsigned int eta6937_reg_config_interface(unsigned char RegNum,
    unsigned char val)
{
    unsigned int ret = 0;
    ret = eta6937_write_byte(RegNum, val);
    return ret;
}

/**********************************************************
 *
 *   [Internal Function]
 *
 *********************************************************/
/* CON0---------------------------------------------------- */
void eta6937_set_tmr_rst(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON0),
            (unsigned char)(val),
            (unsigned char)(CON0_TMR_RST_MASK),
            (unsigned char)(CON0_TMR_RST_SHIFT));
}

unsigned int eta6937_get_otg_status(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON0),
            (&val),
            (unsigned char)(CON0_OTG_MASK),
            (unsigned char)(CON0_OTG_SHIFT));
    return val;
}

void eta6937_set_en_stat(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON0),
            (unsigned char)(val),
            (unsigned char)(CON0_EN_STAT_MASK),
            (unsigned char)(CON0_EN_STAT_SHIFT));
}

unsigned int eta6937_get_chip_status(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON0),
            (&val),
            (unsigned char)(CON0_STAT_MASK),
            (unsigned char)(CON0_STAT_SHIFT));
    return val;
}

unsigned int eta6937_get_boost_status(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON0),
            (&val),
            (unsigned char)(CON0_BOOST_MASK),
            (unsigned char)(CON0_BOOST_SHIFT));
    return val;
}

unsigned int eta6937_get_fault_status(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON0),
            (&val),
            (unsigned char)(CON0_FAULT_MASK),
            (unsigned char)(CON0_FAULT_SHIFT));
    return val;
}

/* CON1 */
void eta6937_set_input_charging_current(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON1),
            (unsigned char)(val),
            (unsigned char)(CON1_LIN_LIMIT_MASK),
            (unsigned char)(CON1_LIN_LIMIT_SHIFT));
}

void eta6937_set_v_low(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON1),
            (unsigned char)(val),
            (unsigned char)(CON1_LOW_V_MASK),
            (unsigned char)(CON1_LOW_V_SHIFT));
}

void eta6937_set_te(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON1),
            (unsigned char)(val),
            (unsigned char)(CON1_TE_MASK),
            (unsigned char)(CON1_TE_SHIFT));
}

void eta6937_set_nce(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON1),
            (unsigned char)(val),
            (unsigned char)(CON1_CE_MASK),
            (unsigned char)(CON1_CE_SHIFT));
}

unsigned int eta6937_get_nce(void)
{
    unsigned int val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON1),
            (unsigned char *)(&val),
            (unsigned char)(CON1_CE_MASK),
            (unsigned char)(CON1_CE_SHIFT));
    return val;  // nCE
}

void eta6937_set_hz_mode(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON1),
            (unsigned char)(val),
            (unsigned char)(CON1_HZ_MODE_MASK),
            (unsigned char)(CON1_HZ_MODE_SHIFT));
}

void eta6937_set_opa_mode(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON1),
            (unsigned char)(val),
            (unsigned char)(CON1_OPA_MODE_MASK),
            (unsigned char)(CON1_OPA_MODE_SHIFT));
}

/* CON2 */
void eta6937_set_oreg(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON2),
            (unsigned char)(val),
            (unsigned char)(CON2_OREG_MASK),
            (unsigned char)(CON2_OREG_SHIFT));
}

void eta6937_set_otg_pl(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON2),
            (unsigned char)(val),
            (unsigned char)(CON2_OTG_PL_MASK),
            (unsigned char)(CON2_OTG_PL_SHIFT));
}

void eta6937_set_otg_en(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON2),
            (unsigned char)(val),
            (unsigned char)(CON2_OTG_EN_MASK),
            (unsigned char)(CON2_OTG_EN_SHIFT));
}

unsigned int eta6937_get_otg_en(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON2),
            (&val),
            (unsigned char)(CON2_OTG_EN_MASK),
            (unsigned char)(CON2_OTG_EN_SHIFT));
    return val;
}

/* CON3 */
unsigned int eta6937_get_vender_code(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON3),
            (&val),
            (unsigned char)(CON3_VENDER_CODE_MASK),
            (unsigned char)(CON3_VENDER_CODE_SHIFT));
    return val;
}

unsigned int eta6937_get_pn(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON3),
            (&val),
            (unsigned char)(CON3_PIN_MASK),
            (unsigned char)(CON3_PIN_SHIFT));
    return val;
}

unsigned int eta6937_get_revision(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON3),
            (&val),
            (unsigned char)(CON3_REVISION_MASK),
            (unsigned char)(CON3_REVISION_SHIFT));
    return val;
}

/* CON4 */
void eta6937_set_reset(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON4),
            (unsigned char)(val),
            (unsigned char)(CON4_RESET_MASK),
            (unsigned char)(CON4_RESET_SHIFT));
}

void eta6937_set_icharge(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON4),
            (unsigned char)(val),
            (unsigned char)(CON4_I_CHR_MASK),
            (unsigned char)(CON4_I_CHR_SHIFT));
}

void eta6937_set_icharge_offset(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON4),
            (unsigned char)(val),
            (unsigned char)(CON4_ICHR_OFFSET_MASK),
            (unsigned char)(CON4_ICHR_OFFSET_SHIFT));
}

void eta6937_set_iterm(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON4),
            (unsigned char)(val),
            (unsigned char)(CON4_I_TERM_MASK),
            (unsigned char)(CON4_I_TERM_SHIFT));
}

unsigned int eta6937_get_iterm(void)
{
    unsigned int val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON4),
            (unsigned char *)(&val),
            (unsigned char)(CON4_I_TERM_MASK),
            (unsigned char)(CON4_I_TERM_SHIFT));
    return val;
}

/* CON5 */
void eta6937_set_icharge4(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON5),
            (unsigned char)(val),
            (unsigned char)(CON5_ICHG_4_MASK),
            (unsigned char)(CON5_ICHG_4_SHIFT));
}

void eta6937_set_icharge3(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON5),
            (unsigned char)(val),
            (unsigned char)(CON5_ICHG_3_MASK),
            (unsigned char)(CON5_ICHG_3_SHIFT));
}

void eta6937_set_low_charge(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON5),
            (unsigned char)(val),
            (unsigned char)(CON5_LOW_CHG_MASK),
            (unsigned char)(CON5_LOW_CHG_SHIFT));
}

unsigned int eta6937_get_dpm_status(unsigned int val)
{
    unsigned int ret = 0;
    ret = eta6937_config_interface((unsigned char)(ETA6937_CON5),
            (unsigned char)(val),
            (unsigned char)(CON5_DPM_STATUS_MASK),
            (unsigned char)(CON5_DPM_STATUS_SHIFT));
    return ret;
}

unsigned int eta6937_get_cd_status(void)
{
    unsigned char val = 0;
    eta6937_read_interface((unsigned char)(ETA6937_CON5),
            (&val),
            (unsigned char)(CON5_CD_STATUS_MASK),
            (unsigned char)(CON5_CD_STATUS_SHIFT));
    return val;
}

void eta6937_set_vindpm(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON5),
            (unsigned char)(val),
            (unsigned char)(CON5_VINDPM_MASK),
            (unsigned char)(CON5_VINDPM_SHIFT));
}

/* CON6 */
void eta6937_set_imchrg(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON6),
            (unsigned char)(val),
            (unsigned char)(CON6_IMCHRG_MASK),
            (unsigned char)(CON6_IMCHRG_SHIFT));
}

void eta6937_set_vmreg(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON6),
            (unsigned char)(val),
            (unsigned char)(CON6_VMREG_MASK),
            (unsigned char)(CON6_VMREG_SHIFT));
}

/* CON7 */
void eta6937_set_vindpm2(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON7),
            (unsigned char)(val),
            (unsigned char)(CON7_VINDPM_MASK),
            (unsigned char)(CON7_VINDPM_SHIFT));
}

void eta6937_set_en_ilim2(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON7),
            (unsigned char)(val),
            (unsigned char)(CON7_EN_ILIM2_MASK),
            (unsigned char)(CON7_EN_ILIM2_SHIFT));
}

void eta6937_set_iin_limit2(unsigned int val)
{
    eta6937_config_interface((unsigned char)(ETA6937_CON7),
            (unsigned char)(val),
            (unsigned char)(CON7_IIN_LIMIT_2_MASK),
            (unsigned char)(CON7_IIN_LIMIT_2_SHIFT));
}

/**********************************************************
 *
 *   [Internal Function]
 *
 *********************************************************/

static u8 eta6937_find_closest_reg_value(u32 min, u32 max, u32 step, u32 num,
    u32 target)
{
    u32 i = 0, cur_val = 0, next_val = 0;

    /* Smaller than minimum supported value, use minimum one */
    if (target < min) {
        return 0;
    }

    for (i = 0; i < num - 1; i++) {
        cur_val = min + i * step;
        next_val = cur_val + step;

        if (cur_val > max) {
            cur_val = max;
        }

        if (next_val > max) {
            next_val = max;
        }

        if (target >= cur_val && target < next_val) {
            return i;
        }
    }

    /* Greater than maximum supported value, use maximum one */
    return num - 1;
}

#define ETA6937_BAT_VOREG_NUM   64
#define ETA6937_BAT_VOREG_MIN   3500
#define ETA6937_BAT_VOREG_MAX   4440
#define ETA6937_BAT_VOREG_STEP  20
static int eta6937_set_cvreg(unsigned long uV)
{
    u8 data = 0;
    data = eta6937_find_closest_reg_value(
            ETA6937_BAT_VOREG_MIN,
            ETA6937_BAT_VOREG_MAX,
            ETA6937_BAT_VOREG_STEP,
            ETA6937_BAT_VOREG_NUM,
            uV / 1000
        );
    eta6937_set_oreg(data);
    return 0;
}

#define ETA6937_BAT_VMREG_NUM   16
#define ETA6937_BAT_VMREG_MIN   4200
#define ETA6937_BAT_VMREG_MAX   4440
#define ETA6937_BAT_VMREG_STEP  20
static int __maybe_unused eta6937_set_cvmreg(unsigned long uV)
{
    u8 data = 0;
    data = eta6937_find_closest_reg_value(
            ETA6937_BAT_VMREG_MIN,
            ETA6937_BAT_VMREG_MAX,
            ETA6937_BAT_VMREG_STEP,
            ETA6937_BAT_VMREG_NUM,
            uV / 1000
        );
    eta6937_set_vmreg(data);
    return 0;
}

#define ETA6937_MIVR_MINVOL     4200000
static int eta6937_set_mivr(unsigned long uV)
{
    u8 reg_mivr = 0, mivr_low = 0, mivr_high = 0;

    if (uV <= ETA6937_MIVR_MINVOL) {
        uV = ETA6937_MIVR_MINVOL;
    }

    uV = uV - ETA6937_MIVR_MINVOL;
    reg_mivr = (uV / 1000) / 80;
    mivr_low = reg_mivr & 0x7;
    mivr_high = (reg_mivr >> 3) & 0xf;
    eta6937_set_vindpm(mivr_low);
    eta6937_set_vindpm2(mivr_high);
    return 0;
}

static int eta6937_set_ichg(u32 uA)
{
    u8 tmp = 0;
    u32 set_chr_current;
    u32 array_size;
    u32 register_value;
    u32 current_value = uA;
    array_size = GETARRAYNUM(CS_VTH);
    set_chr_current = bmt_find_closest_level(CS_VTH,
            array_size, current_value);
    register_value = charging_parameter_to_value(CS_VTH,
            array_size, set_chr_current);
    tmp = (register_value & 0x7) >> 0;
    eta6937_set_icharge(tmp);
    tmp = (register_value & 0x8) >> 3;
    eta6937_set_icharge3(tmp);
    tmp = (register_value & 0x10) >> 4;
    eta6937_set_icharge4(tmp);
    return 0;
}

static int __maybe_unused eta6937_set_imchg(u32 uA)
{
    u32 set_chr_current;
    u32 array_size;
    u32 register_value;
    u32 current_value = uA;
    array_size = GETARRAYNUM(IMCHRG_VTH);
    set_chr_current = bmt_find_closest_level(IMCHRG_VTH,
            array_size, current_value);
    register_value = charging_parameter_to_value(IMCHRG_VTH,
            array_size, set_chr_current);
    eta6937_set_imchrg(register_value);
    return 0;
}

/**********************************************************
 *
 *   [Internal Function]
 *
 *********************************************************/
static bool eta6937_hw_component_detect(void)
{
    uint8_t retval = 0x0;
    bool eta6937_hw_exist = false;

    if (eta6937_get_vender_code() == 0x02 && eta6937_get_pn() == 0x02) {
        eta6937_hw_exist = true;
    } else {
        eta6937_read_interface((unsigned char)(ETA6937_CON3), (&retval), 0xff, 0);
        pr_info("%s: ETA6937_CON3=0x%02x\n", __func__, retval);
        eta6937_hw_exist = false;
    }

    return eta6937_hw_exist;
}

static int eta6937_enable_charging(struct charger_device *chg_dev,
    bool en)
{
    int status = 0;
    DEBUG_FUNC("en=%d\n", en);

    if (en) {
        eta6937_set_tmr_rst(1);  // ETA6937 kick wdt within 32s.
        eta6937_set_nce(0);
        eta6937_set_hz_mode(0);
        eta6937_set_opa_mode(0);
    } else {
        eta6937_set_nce(1);
    }

    return status;
}

static int eta6937_plug_in(struct charger_device *chg_dev)
{
    pr_info("%s: Do Nothing!\n", __func__);
    return 0;
}

static int eta6937_plug_out(struct charger_device *chg_dev)
{
    return eta6937_enable_charging(chg_dev, false);
}

static int eta6937_get_current(struct charger_device *chg_dev,
    u32 *ichg)
{
    unsigned int ret = 0;
    uint8_t ichg_low, ichg_high, reg_ichg;
    eta6937_read_interface(ETA6937_CON4, &ichg_low,
        CON4_I_CHR_MASK, CON4_I_CHR_SHIFT);
    eta6937_read_interface(ETA6937_CON5, &ichg_high,
        0x3, CON5_ICHG_3_SHIFT);
    reg_ichg = ichg_high << 3 | ichg_low;
    *ichg = CS_VTH[reg_ichg];
    return ret;
}

static int eta6937_set_current(struct charger_device *chg_dev,
    u32 current_value)
{
    unsigned int status = true;
    DEBUG_FUNC("current_value=%d\n", current_value);
    //eta6937_set_tmr_rst(1);
    eta6937_set_ichg(current_value);
    //eta6937_set_imchg(current_value);
    return status;
}

static int eta6937_get_input_current(struct charger_device *chg_dev,
    u32 *aicr)
{
    int ret = 0;
    uint8_t reg_aicr;
    eta6937_read_interface(ETA6937_CON7, &reg_aicr,
        CON7_IIN_LIMIT_2_MASK, CON7_IIN_LIMIT_2_SHIFT);
    *aicr = INPUT_CS_VTH[reg_aicr];
    return ret;
}

static int eta6937_set_input_current(struct charger_device *chg_dev,
    u32 current_value)
{
    unsigned int status = true;
    unsigned int set_chr_current;
    unsigned int array_size;
    unsigned int register_value;
    DEBUG_FUNC("current_value=%d\n", current_value);
    array_size = GETARRAYNUM(INPUT_CS_VTH);
    set_chr_current = bmt_find_closest_level(INPUT_CS_VTH,
            array_size, current_value);
    register_value = charging_parameter_to_value(INPUT_CS_VTH,
            array_size, set_chr_current);
    eta6937_set_en_ilim2(1);
    eta6937_set_iin_limit2(register_value);
    return status;
}

static int eta6937_charger_get_cv(struct charger_device *chg_dev, u32 *uV)
{
    int ret = 0;
    u32 uV_mA;
    uint8_t reg_cv;
    eta6937_read_interface(ETA6937_CON2, &reg_cv,
        CON2_OREG_MASK, CON2_OREG_SHIFT);

    uV_mA = ETA6937_BAT_VOREG_MIN + reg_cv * ETA6937_BAT_VOREG_STEP;
    uV_mA = min(uV_mA, (u32)ETA6937_BAT_VOREG_MAX);
    *uV = uV_mA * 1000;
    return ret;
}

static int eta6937_set_cv_voltage(struct charger_device *chg_dev,
    u32 cv)
{
    unsigned int status = 0;
    DEBUG_FUNC("cv=%d\n", cv);
    //eta6937_set_tmr_rst(1);
    eta6937_set_cvreg(cv);
    //eta6937_set_cvmreg(cv);
    return status;
}

static int eta6937_reset_watch_dog_timer(struct charger_device
    *chg_dev)
{
    unsigned int status = 0;
    eta6937_set_tmr_rst(1);
    return status;
}

static int eta6937_get_vindpm_voltage(struct charger_device *chg_dev, u32 *uV)
{
    int ret = 0;
    uint8_t mivr_low, mivr_high, reg_mivr;
    eta6937_read_interface(ETA6937_CON5, &mivr_low,
        CON5_VINDPM_MASK, CON5_VINDPM_SHIFT);
    eta6937_read_interface(ETA6937_CON7, &mivr_high,
        CON7_VINDPM_MASK, CON7_VINDPM_SHIFT);
    reg_mivr = mivr_high << 3 | mivr_low;
    *uV = ETA6937_MIVR_MINVOL + (reg_mivr * 80) * 1000;
    return ret;
}

static int __maybe_unused eta6937_set_vindpm_voltage(struct charger_device *chg_dev,
    u32 vindpm)
{
    return eta6937_set_mivr(vindpm);
}

static int eta6937_get_charging_status(struct charger_device *chg_dev,
    bool *is_done)
{
    unsigned int status = true;
    unsigned int ret_val;
    ret_val = eta6937_get_chip_status();

    if (ret_val == 0x2) {
        *is_done = true;
    } else {
        *is_done = false;
    }

    return status;
}

static int eta6937_set_ieoc(struct charger_device *chgdev, u32 ieoc)
{
    uint8_t reg;

    ieoc = ieoc / 1000;
    reg = clamp_val(ieoc / 50, 0, 7);

    eta6937_set_iterm(reg);
    return 0;
}

static int eta6937_get_vbus_current(struct charger_device *chgdev, u32 *ichg)
{
    return eta6937_get_current(chgdev, ichg);
}

static int eta6937_enable_te(struct charger_device *chgdev, bool en)
{
    eta6937_set_te(en);
    return 0;
}

static int eta6937_enable_safetytimer(struct charger_device *chg_dev,
    bool en)
{
    int status = 0;
    eta6937_set_tmr_rst(1);
    return status;
}

static unsigned int charging_hw_init(void)
{
    unsigned int status = 0;

	/*
	 * FIXME:
	 *   1)IMCHRG/VMREG;
	 *   2)ITERM;
	 */
    eta6937_reg_config_interface(0x00, 0x80);  /* kick chip watch dog */
    eta6937_reg_config_interface(0x01, 0x08);  /* TE=1, CE=0, HZ_MODE=0, OPA_MODE=0 */
    eta6937_reg_config_interface(0x02, 0xB6);  // voreg:4.40V
    eta6937_reg_config_interface(0x04, 0x01);  // iterm 100 mA
    eta6937_reg_config_interface(0x05, 0x03);  // vindpm 4.2+0.16+0.08 = 4.44
    eta6937_reg_config_interface(0x06, 0x8A);  // IMCHRG 2150mA; VMREG 4.42V
    eta6937_reg_config_interface(0x07, 0x0B);  // en iilim2:1 iin_limit_2:1200mA

    return status;
}

static int eta6937_parse_dt(struct eta6937_info *info,
    struct device *dev)
{
    struct device_node *np = dev->of_node;

    if (!np) {
        pr_info("%s: no of node\n", __func__);
        return -ENODEV;
    }

    if (of_property_read_string(np, "charger_name",
            &info->chg_dev_name) < 0) {
        info->chg_dev_name = "primary_chg";
        pr_info("%s: no charger name\n", __func__);
    }

    if (of_property_read_string(np, "alias_name",
            &(info->chg_props.alias_name)) < 0) {
        info->chg_props.alias_name = "eta6937";
        pr_info("%s: no alias name\n", __func__);
    }

    return 0;
}

static int eta6937_do_event(struct charger_device *chg_dev, u32 event,
    u32 args)
{
    struct eta6937_info *info = NULL;

    if (chg_dev == NULL) {
        return -EINVAL;
    }

    pr_info("%s: event = %d\n", __func__, event);
    info = (struct eta6937_info *)dev_get_drvdata(&chg_dev->dev);

    if (info == NULL) {
        return -EINVAL;
    }

    switch (event) {
        case EVENT_FULL:
            charger_dev_notify(chg_dev, CHARGER_DEV_NOTIFY_EOC);
            power_supply_changed(info->psy);
            break;

        case EVENT_RECHARGE:
            charger_dev_notify(chg_dev, CHARGER_DEV_NOTIFY_RECHG);
            power_supply_changed(info->psy);
            break;

        default:
            break;
    }

    return 0;
}

static int eta6937_dump_info(struct charger_device *chg_dev)
{
    uint32_t ichg = 0, aicr = 0, cv = 0, mivr = 0, ieoc = 0;
    uint32_t chg_en = 0, chg_stat = 0, chg_fault_stat = 0;
    eta6937_get_current(chg_dev, &ichg);
    eta6937_get_input_current(chg_dev, &aicr);
    eta6937_charger_get_cv(chg_dev, &cv);
    eta6937_get_vindpm_voltage(chg_dev, &mivr);
    chg_en = !eta6937_get_nce();
    chg_stat = eta6937_get_chip_status();
    chg_fault_stat = eta6937_get_fault_status();
    ieoc = eta6937_get_iterm();
    pr_info("%s: ICHG = %dmA, AICR = %dmA, CV = %dmV, MIVR = %dmV, IEOC = %dmA\n",
        __func__, ichg / 1000, aicr / 1000, cv / 1000, mivr / 1000, (ieoc * 50 + 50));
    pr_info("%s: CHG_EN = %d, CHG_STAT = \"%s\", CHG_FAULT_STAT=\"%s\"\n",
        __func__, chg_en, chg_stat_str[chg_stat], chg_fault_str[chg_fault_stat]);
    return 0;
}

//#define ETA6937_DUMP_REG
static int eta6937_dump_register(struct charger_device *chg_dev)
{
#ifdef ETA6937_DUMP_REG
    unsigned char i = 0;
    unsigned char eta6937_reg[ETA6937_REG_NUM] = { 0 };
    unsigned int ret = 0;
    char str[512] = {0};
    char *p = &str[0];
    int len = 0;

    for (i = 0; i < ETA6937_REG_NUM; i++) {
        ret = eta6937_read_byte(i, &eta6937_reg[i]);

        if (ret == 0) {
            pr_err("[eta6937] i2c transfor error\n");
            return 1;
        }

        len = sprintf(p, "[CON%d]=0x%02x, ", i, eta6937_reg[i]);

        if (len) {
            p += len;
        }
    }

    pr_info("%s\n", str);
#endif
    eta6937_dump_info(chg_dev);

    return 0;
}


static struct charger_ops eta6937_chg_ops = {
    /* cable plug in/out */
    .plug_in = eta6937_plug_in,
    .plug_out = eta6937_plug_out,
    /* Normal charging */
    .enable = eta6937_enable_charging,
    .is_charging_done = eta6937_get_charging_status,

    .get_charging_current = eta6937_get_current,
    .set_charging_current = eta6937_set_current,
    .get_input_current = eta6937_get_input_current,
    .set_input_current = eta6937_set_input_current,
    .get_constant_voltage = eta6937_charger_get_cv,
    .set_constant_voltage = eta6937_set_cv_voltage,
    .set_mivr = eta6937_set_vindpm_voltage,
    .get_mivr = eta6937_get_vindpm_voltage,

    .kick_wdt = eta6937_reset_watch_dog_timer,
    /* charing termination */
    .set_eoc_current = eta6937_set_ieoc,
    .get_ibus_adc = eta6937_get_vbus_current,
    .enable_termination = eta6937_enable_te,
    /* Safety timer */
    .enable_safety_timer = eta6937_enable_safetytimer,
    /* Do event */
    .event = eta6937_do_event,
    /* Dump register */
    .dump_registers = eta6937_dump_register,
};

static enum power_supply_usb_type eta6937_usb_types[] = {
    POWER_SUPPLY_USB_TYPE_UNKNOWN,
    POWER_SUPPLY_USB_TYPE_SDP,
    POWER_SUPPLY_USB_TYPE_DCP,
    POWER_SUPPLY_USB_TYPE_CDP,
};

static enum power_supply_property eta6937_psy_properties[] = {
    POWER_SUPPLY_PROP_MANUFACTURER,
    POWER_SUPPLY_PROP_ONLINE,
    POWER_SUPPLY_PROP_STATUS,
    POWER_SUPPLY_PROP_CHARGE_TYPE,
    POWER_SUPPLY_PROP_USB_TYPE,
    POWER_SUPPLY_PROP_TYPE,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
    POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX,
    POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
    POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT,
    POWER_SUPPLY_PROP_CURRENT_MAX,
    POWER_SUPPLY_PROP_VOLTAGE_MAX,
};

static int psy_eta6937_property_is_writeable(struct power_supply *psy,
    enum power_supply_property psp)
{
    switch (psp) {
        case POWER_SUPPLY_PROP_STATUS:
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
        case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
        case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
            return 1;

        default:
            return 0;
    }

    return 0;
}

static int psy_eta6937_set_property(struct power_supply *psy,
    enum power_supply_property psp, const union power_supply_propval *val)
{
    int ret = 0;
    struct eta6937_info *info = NULL;
    info = (struct eta6937_info *)power_supply_get_drvdata(psy);

    switch (psp) {
        case POWER_SUPPLY_PROP_STATUS:
            ret = (val->intval) ? eta6937_enable_charging(info->chg_dev, true):
                eta6937_enable_charging(info->chg_dev, false);
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
            ret = eta6937_set_current(info->chg_dev, val->intval);
            break;

        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
            ret = eta6937_set_cv_voltage(info->chg_dev, val->intval);
            break;

        case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
            ret = eta6937_set_input_current(info->chg_dev, val->intval);
            break;

        case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
            ret = eta6937_set_ieoc(info->chg_dev, val->intval);
            break;

        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}
static int psy_eta6937_get_property(struct power_supply *psy,
    enum power_supply_property psp, union power_supply_propval *val)
{
    struct eta6937_info *info = NULL;
    struct power_supply *chg_type_psy = NULL;
    unsigned int ret_val;
    info = (struct eta6937_info *)power_supply_get_drvdata(psy);

    if (info == NULL) {
        pr_info("%s get info fail\n", __func__);
        return -EINVAL;
    }

    chg_type_psy = devm_power_supply_get_by_phandle(info->dev, "charger");
    if (IS_ERR_OR_NULL(chg_type_psy)) {
        pr_err("%s get chg_type_psy fail\n", __func__);
        return -EINVAL;
    }

    switch (psp) {
        case POWER_SUPPLY_PROP_MANUFACTURER:
            val->strval = "ETA";
            break;
        case POWER_SUPPLY_PROP_STATUS:
            ret_val = eta6937_get_chip_status();
            if (ret_val == ETA6937_CHG_STATUS_DONE) {
                val->intval = POWER_SUPPLY_STATUS_FULL;
            } else if (ret_val == ETA6937_CHG_STATUS_FAULT) {
                val->intval = POWER_SUPPLY_STATUS_UNKNOWN;
            } else {
                if (!eta6937_get_nce()) {
                    val->intval = POWER_SUPPLY_STATUS_CHARGING;
                } else {
                    val->intval = POWER_SUPPLY_STATUS_NOT_CHARGING;
                }
            }
            break;
        case POWER_SUPPLY_PROP_ONLINE:
        case POWER_SUPPLY_PROP_TYPE:
        case POWER_SUPPLY_PROP_USB_TYPE:
            power_supply_get_property(chg_type_psy, psp, val);
            break;
        case POWER_SUPPLY_PROP_CHARGE_TYPE:
            ret_val = eta6937_get_chip_status();
            if (ret_val == ETA6937_CHG_STATUS_PROGESS) {
                val->intval = POWER_SUPPLY_CHARGE_TYPE_FAST;
            } else if (ret_val == ETA6937_CHG_STATUS_READY) {
                val->intval = POWER_SUPPLY_CHARGE_TYPE_TRICKLE;
            } else {
                val->intval = POWER_SUPPLY_CHARGE_TYPE_NONE;
            }
            break;
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
            eta6937_get_current(info->chg_dev, &ret_val);
            val->intval = ret_val;
            break;
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX:
            val->intval = CS_VTH[GETARRAYNUM(CS_VTH) - 1];
            break;
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
            eta6937_charger_get_cv(info->chg_dev, &ret_val);
            val->intval = ret_val;
            break;
        case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
            val->intval = ETA6937_BAT_VOREG_MAX * 1000;
            break;
        case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
            eta6937_get_input_current(info->chg_dev, &ret_val);
            val->intval = ret_val;
            break;
        case POWER_SUPPLY_PROP_CHARGE_TERM_CURRENT:
            ret_val = eta6937_get_iterm();
            val->intval = ret_val * 50 + 50;
            break;
        case POWER_SUPPLY_PROP_CURRENT_MAX:
            if (info->psy_desc.type == POWER_SUPPLY_TYPE_USB) {
                val->intval = 500000;
            } else if (info->psy_desc.type == POWER_SUPPLY_TYPE_USB_DCP) {
                val->intval = CS_VTH[GETARRAYNUM(CS_VTH) - 1];
            }
            break;
        case POWER_SUPPLY_PROP_VOLTAGE_MAX:
            if (info->psy_desc.type == POWER_SUPPLY_TYPE_USB) {
                val->intval = 5000000;
            }
            break;

        default:
            return -EINVAL;
    }

    return 0;
}

static char *eta6937_supplied_to[] = {
    "battery",
    "mtk-slave-charger",
};

/**********************************************************
 *
 *   [sysfs register access API]
 *
 *********************************************************/
static unsigned char g_eta6937_reg_addr;
static unsigned char g_eta6937_reg_val;
static ssize_t eta6937_access_show(struct device *dev,
    struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "[CON%d]=0x%02x\n",
            g_eta6937_reg_addr, g_eta6937_reg_val);
}

static ssize_t eta6937_access_store(struct device *dev,
    struct device_attribute *attr,
    const char *buf, size_t size)
{
    int ret = 0;
    char *pvalue = NULL, *addr, *val;
    unsigned int reg_value = 0;
    unsigned int reg_address = 0;
    pr_info("[%s] ret:%u\n", __func__, ret);

    if (buf != NULL && size != 0) {
        pr_info("[%s] buf is %s and size is %zu\n", __func__, buf,
            size);
        pvalue = (char *)buf;

        if (size > 3) {
            addr = strsep(&pvalue, " ");
            ret = kstrtou32(addr, 16,
                    (unsigned int *)&reg_address);
        } else
            ret = kstrtou32(pvalue, 16,
                    (unsigned int *)&reg_address);

        if (size > 3) {
            val = strsep(&pvalue, " ");
            ret = kstrtou32(val, 16, (unsigned int *)&reg_value);
            pr_info(
                "[%s] write eta6937 reg 0x%x with value 0x%x !\n",
                __func__,
                (unsigned int) reg_address, reg_value);
            ret = eta6937_config_interface(reg_address,
                    reg_value, 0xFF, 0x0);
        } else {
            ret = eta6937_read_interface((unsigned char)reg_address,
                    (unsigned char *)&reg_value, 0xFF, 0x0);
            pr_info("[%s] read eta6937 reg 0x%x with value 0x%x !\n",
                __func__, reg_address, reg_value);
            g_eta6937_reg_addr = reg_address;
            g_eta6937_reg_val = reg_value;
        }
    }

    return size;
}
static DEVICE_ATTR_RW(eta6937_access);

static int eta6937_driver_probe(struct i2c_client *client)
{
    int ret = 0;
    struct eta6937_info *info = NULL;

    pr_info("[%s] 20240710-V1.5!\n", __func__);
    info = devm_kzalloc(&client->dev, sizeof(struct eta6937_info),
            GFP_KERNEL);
    if (!info) {
        return -ENOMEM;
    }

    new_client = client;
    info->dev = &client->dev;

    ret = eta6937_parse_dt(info, &client->dev);
    if (ret < 0) {
        return ret;
    }

    if (!eta6937_hw_component_detect()) {
        pr_err("%s: Can not detect eta6937 chip!\n", __func__);
        return -ENODEV;
    }

    charging_hw_init();
    /* Register charger device */
    info->chg_dev = charger_device_register(info->chg_dev_name,
            &client->dev, info,
            &eta6937_chg_ops,
            &info->chg_props);
    if (IS_ERR_OR_NULL(info->chg_dev)) {
        pr_err("%s: register charger device  failed\n", __func__);
        ret = PTR_ERR(info->chg_dev);
        return ret;
    }

    /* FIXME: */
    info->psy_desc.name = info->chg_dev_name;
    info->psy_desc.type = POWER_SUPPLY_TYPE_UNKNOWN;
    info->psy_desc.properties = eta6937_psy_properties;
    info->psy_desc.num_properties = ARRAY_SIZE(eta6937_psy_properties);
    info->psy_desc.property_is_writeable = psy_eta6937_property_is_writeable;
    info->psy_desc.get_property = psy_eta6937_get_property;
    info->psy_desc.set_property = psy_eta6937_set_property;
    info->psy_desc.usb_types = eta6937_usb_types,
          info->psy_desc.num_usb_types = ARRAY_SIZE(eta6937_usb_types),
                info->psy_cfg.drv_data = info;
    info->psy_cfg.of_node = client->dev.of_node;
    info->psy_cfg.supplied_to = eta6937_supplied_to;
    info->psy_cfg.num_supplicants = ARRAY_SIZE(eta6937_supplied_to);
    info->psy = power_supply_register(info->dev, &info->psy_desc, &info->psy_cfg);
    if (IS_ERR(info->psy)) {
        chr_err("register psy fail:%ld\n", PTR_ERR(info->psy));
    }

    device_create_file(&client->dev, &dev_attr_eta6937_access);

    return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id eta6937_of_match[] = {
    {.compatible = "mediatek,eta6937"},
    {},
};
#endif

static const struct i2c_device_id eta6937_i2c_id[] = {
    {"eta6937", 0}, {},
};
static struct i2c_driver eta6937_charger_driver = {
    .driver = {
        .name = "eta6937",
        .owner = THIS_MODULE,
#ifdef CONFIG_OF
        .of_match_table = eta6937_of_match,
#endif
    },
    .probe = eta6937_driver_probe,
    .id_table = eta6937_i2c_id,
};

module_i2c_driver(eta6937_charger_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("I2C eta6937 Driver");
MODULE_AUTHOR("will cai <will.cai@mediatek.com>");
