// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2019 MediaTek Inc.
 */

#include "kd_imgsensor.h"

#include "regulator/regulator.h"
#include "gpio/gpio.h"
/*#include "mt6306/mt6306.h"*/
#include "mclk/mclk.h"

#include "imgsensor_cfg_table.h"

enum IMGSENSOR_RETURN
	(*hw_open[IMGSENSOR_HW_ID_MAX_NUM])(struct IMGSENSOR_HW_DEVICE **) = {
	imgsensor_hw_regulator_open,
	imgsensor_hw_gpio_open,
	/*imgsensor_hw_mt6306_open,*/
	imgsensor_hw_mclk_open
};

struct IMGSENSOR_HW_CFG imgsensor_custom_config[] = {
	{
		IMGSENSOR_SENSOR_IDX_MAIN,
		IMGSENSOR_I2C_DEV_0,
		{
			{IMGSENSOR_HW_ID_MCLK, IMGSENSOR_HW_PIN_MCLK},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_AVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DOVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DVDD},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_PDN},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_RST},
			{IMGSENSOR_HW_ID_NONE, IMGSENSOR_HW_PIN_NONE},
		},
	},
	{
		IMGSENSOR_SENSOR_IDX_SUB,
		IMGSENSOR_I2C_DEV_1,
		{
			{IMGSENSOR_HW_ID_MCLK, IMGSENSOR_HW_PIN_MCLK},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_AVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DOVDD},
			#ifdef IMGSENSOR_TB8786P2
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DVDD},
			#else
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DVDD},
			#endif
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_PDN},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_RST},
			{IMGSENSOR_HW_ID_NONE, IMGSENSOR_HW_PIN_NONE},
		},
	},

	{IMGSENSOR_SENSOR_IDX_NONE}
};

#ifdef IMGSENSOR_TB8786P2
struct IMGSENSOR_HW_CFG imgsensor_mt8786_config[] = {
	{
		IMGSENSOR_SENSOR_IDX_MAIN,
		IMGSENSOR_I2C_DEV_0,
		{
			{IMGSENSOR_HW_ID_MCLK, IMGSENSOR_HW_PIN_MCLK},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_AVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DOVDD},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_DVDD},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_PDN},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_RST},
			{IMGSENSOR_HW_ID_NONE, IMGSENSOR_HW_PIN_NONE},
		},
	},
	{
		IMGSENSOR_SENSOR_IDX_SUB,
		IMGSENSOR_I2C_DEV_1,
		{
			{IMGSENSOR_HW_ID_MCLK, IMGSENSOR_HW_PIN_MCLK},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_AVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DOVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DVDD},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_PDN},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_RST},
			{IMGSENSOR_HW_ID_NONE, IMGSENSOR_HW_PIN_NONE},
		},
	},
	{IMGSENSOR_SENSOR_IDX_NONE}
};
#endif

#ifdef IMGSENSOR_ISP4_T_REF
struct IMGSENSOR_HW_CFG imgsensor_isp4_t_ref[] = {
	{
		IMGSENSOR_SENSOR_IDX_MAIN,
		IMGSENSOR_I2C_DEV_0,
		{
			{IMGSENSOR_HW_ID_MCLK, IMGSENSOR_HW_PIN_MCLK},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_AVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DOVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DVDD},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_PDN},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_RST},
			{IMGSENSOR_HW_ID_NONE, IMGSENSOR_HW_PIN_NONE},
		},
	},
	{
		IMGSENSOR_SENSOR_IDX_SUB,
		IMGSENSOR_I2C_DEV_1,
		{
			{IMGSENSOR_HW_ID_MCLK, IMGSENSOR_HW_PIN_MCLK},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_AVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DOVDD},
			{IMGSENSOR_HW_ID_REGULATOR, IMGSENSOR_HW_PIN_DVDD},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_PDN},
			{IMGSENSOR_HW_ID_GPIO, IMGSENSOR_HW_PIN_RST},
			{IMGSENSOR_HW_ID_NONE, IMGSENSOR_HW_PIN_NONE},
		},
	},
	{IMGSENSOR_SENSOR_IDX_NONE}
};
#endif

struct IMGSENSOR_HW_POWER_SEQ platform_power_sequence[] = {
#ifdef MIPI_SWITCH
	{
		PLATFORM_POWER_SEQ_NAME,
		{
			{
				IMGSENSOR_HW_PIN_MIPI_SWITCH_EN,
				IMGSENSOR_HW_PIN_STATE_LEVEL_0,
				0,
				IMGSENSOR_HW_PIN_STATE_LEVEL_HIGH,
				0
			},
			{
				IMGSENSOR_HW_PIN_MIPI_SWITCH_SEL,
				IMGSENSOR_HW_PIN_STATE_LEVEL_HIGH,
				0,
				IMGSENSOR_HW_PIN_STATE_LEVEL_0,
				0
			},
		},
		IMGSENSOR_SENSOR_IDX_SUB,
	},
	{
		PLATFORM_POWER_SEQ_NAME,
		{
			{
				IMGSENSOR_HW_PIN_MIPI_SWITCH_EN,
				IMGSENSOR_HW_PIN_STATE_LEVEL_0,
				0,
				IMGSENSOR_HW_PIN_STATE_LEVEL_HIGH,
				0
			},
			{
				IMGSENSOR_HW_PIN_MIPI_SWITCH_SEL,
				IMGSENSOR_HW_PIN_STATE_LEVEL_0,
				0,
				IMGSENSOR_HW_PIN_STATE_LEVEL_0,
				0
			},
		},
		IMGSENSOR_SENSOR_IDX_MAIN2,
	},
#endif

	{NULL}
};

/* Legacy design */
struct IMGSENSOR_HW_POWER_SEQ sensor_power_sequence[] = {

//hcn bsp group add begin
#if defined(BF2257_MAIN_CXT_MIPI_RAW)
        {
                SENSOR_DRVNAME_BF2257_MAIN_CXT_MIPI_RAW,
                {
                        {DOVDD, Vol_1800, 0},
                        {AVDD, Vol_2800, 0},
                        {SensorMCLK, Vol_High, 5},
                        {PDN, Vol_High, 5},
                },
        },
#endif
#if defined(BF2257_SUB_CXT_MIPI_RAW)
        {
                SENSOR_DRVNAME_BF2257_SUB_CXT_MIPI_RAW,
                {
                        {DOVDD, Vol_1800, 0},
                        {AVDD, Vol_2800, 0},
                        {SensorMCLK, Vol_High, 5},
                        {PDN, Vol_High, 5},
                },
        },
#endif
#if defined(BF2257_MAIN_KYT_MIPI_RAW)
        {
                SENSOR_DRVNAME_BF2257_MAIN_KYT_MIPI_RAW,
                {
                        {DOVDD, Vol_1800, 0},
                        {AVDD, Vol_2800, 0},
                        {SensorMCLK, Vol_High, 5},
                        {PDN, Vol_High, 5},
                },
        },
#endif
#if defined(BF2257_SUB_KYT_MIPI_RAW)
        {
                SENSOR_DRVNAME_BF2257_SUB_KYT_MIPI_RAW,
                {
                        {DOVDD, Vol_1800, 0},
                        {AVDD, Vol_2800, 0},
                        {SensorMCLK, Vol_High, 5},
                        {PDN, Vol_High, 5},
                },
        },
#endif
#if defined(GC02M1_MAIN_CXT_MIPI_RAW)
        {
                SENSOR_DRVNAME_GC02M1_MAIN_CXT_MIPI_RAW,
                {
                        {PDN, Vol_Low, 5},
                        {RST, Vol_Low, 5},
                        {DOVDD, Vol_1800, 1},
                        {DVDD, Vol_1800, 1},
                        {AVDD, Vol_2800, 1},
                        {PDN, Vol_High, 1},
                        {SensorMCLK, Vol_High, 1},
                },
        },
#endif
#if defined(GC02M1_SUB_CXT_MIPI_RAW)
        {
                SENSOR_DRVNAME_GC02M1_SUB_CXT_MIPI_RAW,
                {
                        {PDN, Vol_Low, 5},
                        {RST, Vol_Low, 5},
                        {DOVDD, Vol_1800, 1},
                        {DVDD, Vol_1800, 1},
                        {AVDD, Vol_2800, 1},
                        {PDN, Vol_High, 1},
                        {SensorMCLK, Vol_High, 1},
                },
        },
#endif
#if defined(GC02M1_MAIN_KYT_MIPI_RAW)
        {
                SENSOR_DRVNAME_GC02M1_MAIN_KYT_MIPI_RAW,
                {
                        {PDN, Vol_Low, 5},
                        {RST, Vol_Low, 5},
                        {DOVDD, Vol_1800, 1},
                        {DVDD, Vol_1800, 1},
                        {AVDD, Vol_2800, 1},
                        {PDN, Vol_High, 1},
                        {SensorMCLK, Vol_High, 1},
                },
        },
#endif
#if defined(GC02M1_SUB_KYT_MIPI_RAW)
        {
                SENSOR_DRVNAME_GC02M1_SUB_KYT_MIPI_RAW,
                {
                        {PDN, Vol_Low, 5},
                        {RST, Vol_Low, 5},
                        {DOVDD, Vol_1800, 1},
                        {DVDD, Vol_1800, 1},
                        {AVDD, Vol_2800, 1},
                        {PDN, Vol_High, 1},
                        {SensorMCLK, Vol_High, 1},
                },
        },
#endif
#if defined(C2599_MAIN_CXT_MIPI_RAW)
        {
                SENSOR_DRVNAME_C2599_MAIN_CXT_MIPI_RAW,
                {
                        {PDN, Vol_Low, 10},
                        {DOVDD, Vol_1800, 1},
                        {AVDD, Vol_1800, 1},
                        {DVDD, Vol_2800, 1},
                        {PDN, Vol_High, 1},
                        {SensorMCLK, Vol_High, 1},
                },
        },
#endif
//hcn bsp group add end

	/* add new sensor before this line */
	{NULL,},
};

