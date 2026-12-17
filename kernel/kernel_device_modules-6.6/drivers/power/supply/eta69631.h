/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2022 Southchip Semiconductor Technology(Shanghai) Co., Ltd.
 */
#ifndef __ETA69631_HEADER__
#define __ETA69631_HEADER__


#define ETA69631_CON0      0x00
#define ETA69631_CON1      0x01
#define ETA69631_CON2      0x02
#define ETA69631_CON3      0x03
#define ETA69631_CON4      0x04
#define ETA69631_CON5      0x05
#define ETA69631_CON6      0x06
#define ETA69631_CON7      0x07
#define ETA69631_CON8      0x08
#define ETA69631_CON9      0x09
#define ETA69631_CON10     0x0A
#define ETA69631_CON11     0x0B
#define ETA69631_CON12     0x0C
#define ETA69631_CON13     0x0D
#define ETA69631_CON14     0x0E
#define ETA69631_REG_NUM   15

/**********************************************************
 *
 *   [MASK/SHIFT]
 *
 *********************************************************/
//CON0
#define CON0_EN_HIZ_MASK    0x01
#define CON0_EN_HIZ_SHIFT   7
#define CON0_BATLOWV1_MASK  0x01
#define CON0_BATLOWV1_SHIFT 6
#define CON0_IINLIM_MASK    0x1F
#define CON0_IINLIM_SHIFT   0

//CON1
#define CON1_PFM_MASK           0x01
#define CON1_PFM_SHIFT          7
#define CON1_WDT_RST_MASK       0x01
#define CON1_WDT_RST_SHIFT      6
#define CON1_OTG_CONFIG_MASK    0x01
#define CON1_OTG_CONFIG_SHIFT   5
#define CON1_CHG_CONFIG_MASK    0x01
#define CON1_CHG_CONFIG_SHIFT   4
#define CON1_SYS_MIN_MASK       0x07
#define CON1_SYS_MIN_SHIFT      1
#define CON1_MIN_VBAT_SEL_MASK  0x01
#define CON1_MIN_VBAT_SEL_SHIFT 0

//CON2
#define CON2_ICHG_MASK    0xFF
#define CON2_ICHG_SHIFT   0

//CON3
#define CON3_IPRECHG_MASK   0x0F
#define CON3_IPRECHG_SHIFT  4
#define CON3_ITERM_MASK     0x0F
#define CON3_ITERM_SHIFT    0

//CON4
#define CON4_VREG_MASK      0x3F
#define CON4_VREG_SHIFT     2
#define CON0_BATLOWV0_MASK  0x01
#define CON0_BATLOWV0_SHIFT 1
#define CON4_VRECHG_MASK    0x01
#define CON4_VRECHG_SHIFT   0

//CON5
#define CON5_EN_TERM_MASK      0x01
#define CON5_EN_TERM_SHIFT     7
#define CON5_STAT_DIS_MASK     0x01
#define CON5_STAT_DIS_SHIFT    6
#define CON5_WATCHDOG_MASK     0x03
#define CON5_WATCHDOG_SHIFT    4
#define CON5_EN_TIMER_MASK     0x01
#define CON5_EN_TIMER_SHIFT    3
#define CON5_CHG_TIMER_MASK    0x03
#define CON5_CHG_TIMER_SHIFT   1
#define CON5_JEITA_ISET_MASK   0x01
#define CON5_JEITA_ISET_SHIFT  0

//CON6
#define CON6_RFU_MASK     0x01
#define CON6_RFU_SHIFT    7
#define CON6_VINDPM_MASK  0x7F
#define CON6_VINDPM_SHIFT 0

//CON7
#define CON7_FORCE_DPDM_MASK        0x01
#define CON7_FORCE_DPDM_SHIFT       7
#define CON7_TMR2X_EN_MASK          0x01
#define CON7_TMR2X_EN_SHIFT         6
#define CON7_BATFET_Disable_MASK    0x01
#define CON7_BATFET_Disable_SHIF    5
#define CON7_BATFET_DLY_MASK        0x01
#define CON7_BATFET_DLY_SHIFT       3
#define CON7_BATFET_RST_EN_MASK     0x01
#define CON7_BATFET_RST_EN_SHIFT    2
#define CON7_VDPM_BAT_TRACK_MASK    0x03
#define CON7_VDPM_BAT_TRACK_SHIFT   0

//CON8
#define CON8_VBUS_STAT_MASK      0x07
#define CON8_VBUS_STAT_SHIFT     5
#define CON8_CHRG_STAT_MASK      0x03
#define CON8_CHRG_STAT_SHIFT     3
#define CON8_PG_STAT_MASK        0x01
#define CON8_PG_STAT_SHIFT       2
#define CON8_THERM_STAT_MASK     0x01
#define CON8_THERM_STAT_SHIFT    1
#define CON8_VSYS_STAT_MASK      0x01
#define CON8_VSYS_STAT_SHIFT     0

//CON9
#define CON9_WATCHDOG_FAULT_MASK      0x01
#define CON9_WATCHDOG_FAULT_SHIFT     7
#define CON9_OTG_FAULT_MASK           0x01
#define CON9_OTG_FAULT_SHIFT          6
#define CON9_CHRG_FAULT_MASK          0x03
#define CON9_CHRG_FAULT_SHIFT         4
#define CON9_BAT_FAULT_MASK           0x01
#define CON9_BAT_FAULT_SHIFT          3
#define CON9_NTC_FAULT_MASK           0x07
#define CON9_NTC_FAULT_SHIFT          0

//CON10
#define CON10_VBUS_GD_MASK       0x01
#define CON10_VBUS_GD_SHIFT      7
#define CON10_VINDPM_STAT_MASK   0x01
#define CON10_VINDPM_STAT_SHIFT  6
#define CON10_IINDPM_STAT_MASK   0x01
#define CON10_IINDPM_STAT_SHIFT  5
#define CON10_CV_STAT_MASK       0x01
#define CON10_CV_STAT_SHIFT      4
#define CON10_TOPOFF_STAT_MASK   0x01
#define CON10_TOPOFF_STAT_SHIFT  3
#define CON10_ACOV_STAT_MASK     0x01
#define CON10_ACOV_STAT_SHIFT    2
#define CON10_VINDPM_INT_MASK    0x01
#define CON10_VINDPM_INT_SHIFT   1
#define CON10_INT_MASK_MASK      0x03
#define CON10_INT_MASK_SHIFT     0

//CON11
#define CON11_REG_RST_MASK      0x01
#define CON11_REG_RST_SHIFT     7
#define CON11_PIN_MASK          0x0F
#define CON11_PIN_SHIFT         3
#define CON11_ETA_PART_ID_MASK  0x01
#define CON11_ETA_PART_ID_SHIFT 2
#define CON11_DEV_REV_MASK      0x03
#define CON11_DEV_REV_SHIFT     0

//CON12
#define CON12_BOOSTV_MASK      0x1f
#define CON12_BOOSTV_SHIFT     3
#define CON12_BOOST_LIM_MASK   0x7
#define CON12_BOOST_LIM_SHIFT  0

//CON13
#define CON13_VREG_FT_MASK        0x01
#define CON13_VREG_FT_SHIFT       7
#define CON13_TSHIPM_ENTSEL_MASK  0x01
#define CON13_TSHIPM_ENTSEL_SHIFT 6
#define CON13_VBUS_OVP_MASK       0x03
#define CON13_VBUS_OVP_SHIFT      4
#define CON13_TREG_MASK           0x03
#define CON13_TREG_SHIFT          2
#define CON13_TOPOFF_TIMER_MASK   0x03
#define CON13_TOPOFF_TIMER_SHIFT  0

//CON14
#define CON14_RFU_MASK         0x1f
#define CON14_RFU_SHIFT        3
#define CON14_NOBAT_STAT_MASK  0x01
#define CON14_NOBAT_STAT_SHIFT 2
#define CON14_Q1_FULLON_MASK   0x01
#define CON14_Q1_FULLON_SHIFT  1
#define CON14_ISHORT_SET_MASK  0x01
#define CON14_ISHORT_SET_SHIFT 0

#define ETA69631_CHG_STATUS_READY        1
#define ETA69631_CHG_STATUS_PROGRESS     2
#define ETA69631_CHG_STATUS_DONE         3
#define ETA69631_CHG_STATUS_NOT_CHARGING 0

#define ETA69631_CHRG_STAT_IDLE      0
#define ETA69631_CHRG_STAT_PRECHG    1
#define ETA69631_CHRG_STAT_FASTCHG   2
#define ETA69631_CHRG_STAT_CHGDONE   3

#define ETA69631_VBUS_TYPE_NONE    0
#define ETA69631_VBUS_TYPE_SDP     1
#define ETA69631_VBUS_TYPE_CDP     2
#define ETA69631_VBUS_TYPE_DCP     3
#define ETA69631_VBUS_TYPE_HVDCP   4
#define ETA69631_VBUS_TYPE_UNKNOWN 5
#define ETA69631_VBUS_TYPE_NON_STD 6
#define ETA69631_VBUS_TYPE_OTG     7

#endif
