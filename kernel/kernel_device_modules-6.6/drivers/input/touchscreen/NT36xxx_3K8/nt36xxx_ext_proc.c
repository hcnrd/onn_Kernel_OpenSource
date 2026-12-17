/*
 * Copyright (C) 2024 Novatek, Inc.
 *
 * $Revision: 132694 $
 * $Date: 2024-01-16 08:16:46 +0800 (週二, 16 一月 2024) $
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 */


#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include "nt36xxx.h"

#if NVT_TOUCH_EXT_PROC
#define NVT_FW_VERSION "nvt_fw_version"
#define NVT_BASELINE "nvt_baseline"
#define NVT_RAW "nvt_raw"
#define NVT_DIFF "nvt_diff"
#define NVT_PEN_DIFF "nvt_pen_diff"
#if NVT_CUST_PROC_CMD
#define GLOVE_MODE "glovemode"
#define PENEL_DIRECTION "panel_direction"
#define GAME_MODE "game_mode"
#define EDGE_GRID_ZONE "edge_grid_zone"
#define SUPPORT_PEN "support_pen"
#define FW_PEN_STATE "fw_pen_state"
#define HAPTICS "haptics"
#define PEN_TYPE "pen_type"
#define HIGH_REPORT_RATE "HighReportRate"
#define REPORT_THRESHOLD "report_threshold"
#define GAME_EDGE "game_edge"
#define PEN_ATTACHED "pen_attached"
#if WAKEUP_GESTURE
#define GESTURE_MODE "gesture_control"
#endif
#define PEN_WAKEUP "pen_wakeup_mode"
#define PEN_WAKEUP_SWITCH "pen_wakeup_switch"

#define REPORT_THRESHOLD_CMD 0x75
#define HIGH_REPORT_RATE_CMD 0x76
#define GAME_MODE_PALM_CMD 0x79
#define HAPTICS_CMD 0x7C
#define SUPPORT_PEN_CMD 0x7B
#define PEN_WAKEUP_CMD 0x7D
#define PEN_ATTACHED_CMD 0x7E
#define NVT_EXT_CMD 0x7F

#define GAME_MODE_LEAVE 0x00
#define PEN_MODE 0x02
#define GAME_MODE_NORMAL  0x01
#define GAME_MODE_SENSITIVE 0x03
#define GAME_MODE_STABLE 0x04
#define GAME_MODE_SUPER_STABLE 0x05
#define GAME_MODE_DEFAULT 0x06
#define REPORT_TH_SENSITIVE 0x01
#define REPORT_TH_NORMAL 0x02
#define REPORT_TH_STABLE 0x03
#define REPORT_TH_LOWEST 0x04
#define NVT_EXT_CMD_EDGE_GRID_ZONE 0x01
#define NVT_EXT_CMD_GAME_EDGE 0x02
#define HAPTICS_STEP1 0x00
#define HAPTICS_STEP2 0x01
#define PEN_TYPE_CMD 0x04

#define GLOVE_ENABLE_CMD 0xB1
#define GLOVE_DISABLE_CND 0xB2
#define EDGE_REJECT_VERTICLE_CMD 0xBA
#define EDGE_REJECT_LEFT_UP 0xBB
#define EDGE_REJECT_RIGHT_UP 0xBC
#define EDGE_REJECT_VERTICLE_REVERSE_CMD 0xBD
#endif
#if NVT_REPORT_PEN_ID
#define NVT_GET_PEN_ID "Pen_ID"
#endif
#define NORMAL_MODE 0x00
#define TEST_MODE_2 0x22
#define HANDSHAKING_HOST_READY 0xBB

#define XDATA_SECTOR_SIZE   256

static uint8_t xdata_tmp[8192] = {0};
static int32_t xdata[4096] = {0};
static int32_t xdata_pen_tip_x[256] = {0};
static int32_t xdata_pen_tip_y[256] = {0};
static int32_t xdata_pen_ring_x[256] = {0};
static int32_t xdata_pen_ring_y[256] = {0};

static struct proc_dir_entry *NVT_proc_fw_version_entry;
static struct proc_dir_entry *NVT_proc_baseline_entry;
static struct proc_dir_entry *NVT_proc_raw_entry;
static struct proc_dir_entry *NVT_proc_diff_entry;
static struct proc_dir_entry *NVT_proc_pen_diff_entry;
#if WAKEUP_GESTURE
static struct proc_dir_entry *NVT_proc_gesture_mode_entry;
bool tp_doubleclick_wakeup_flag = false;
extern void __attribute__ ((weak)) set_csot_tp_doubleclick_wakeup_flag(bool flag);
extern void __attribute__ ((weak)) set_boe_tp_doubleclick_wakeup_flag(bool flag);
#endif
bool tp_pen_wakeup_flag = false;
extern void __attribute__ ((weak)) set_csot_tp_pen_wakeup_flag(bool flag);
extern void __attribute__ ((weak)) set_boe_tp_pen_wakeup_flag(bool flag);
#if NVT_CUST_PROC_CMD
static struct proc_dir_entry *NVT_proc_golve_mode_entry;
static struct proc_dir_entry *NVT_proc_edge_reject_entry;
static struct proc_dir_entry *NVT_proc_edge_grid_zone_entry;
static struct proc_dir_entry *NVT_proc_game_mode_entry;
static struct proc_dir_entry *NVT_proc_support_pen_entry;
static struct proc_dir_entry *NVT_proc_get_fw_pen_state;
static struct proc_dir_entry *NVT_proc_haptics;
static struct proc_dir_entry *NVT_proc_pen_type;
static struct proc_dir_entry *NVT_proc_pen_wakeup;
static struct proc_dir_entry *NVT_proc_pen_wakeup_switch_entry;
static struct proc_dir_entry *NVT_proc_high_report_rate;
static struct proc_dir_entry *NVT_proc_report_threshold;
static struct proc_dir_entry *NVT_proc_game_edge;
static struct proc_dir_entry *NVT_proc_pen_attached;
#endif
#if NVT_REPORT_PEN_ID
static struct proc_dir_entry *NVT_proc_get_pen_id;
#endif
/*******************************************************
Description:
	Novatek touchscreen change mode function.

return:
	n.a.
*******************************************************/
void nvt_change_mode(uint8_t mode)
{
	uint8_t buf[8] = {0};

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(ts->mmap->EVENT_BUF_ADDR | EVENT_MAP_HOST_CMD);

	//---set mode---
	buf[0] = EVENT_MAP_HOST_CMD;
	buf[1] = mode;
	CTP_SPI_WRITE(ts->client, buf, 2);

	if (mode == NORMAL_MODE) {
		usleep_range(20000, 20000);
		buf[0] = EVENT_MAP_HANDSHAKING_or_SUB_CMD_BYTE;
		buf[1] = HANDSHAKING_HOST_READY;
		CTP_SPI_WRITE(ts->client, buf, 2);
		usleep_range(20000, 20000);
	}
}

int32_t nvt_set_pen_inband_mode_1(uint8_t freq_idx, uint8_t x_term)
{
	uint8_t buf[8] = {0};
	int32_t i = 0;
	const int32_t retry = 5;

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(ts->mmap->EVENT_BUF_ADDR | EVENT_MAP_HOST_CMD);

	//---set mode---
	buf[0] = EVENT_MAP_HOST_CMD;
	buf[1] = 0xC1;
	buf[2] = 0x02;
	buf[3] = freq_idx;
	buf[4] = x_term;
	CTP_SPI_WRITE(ts->client, buf, 5);

	for (i = 0; i < retry; i++) {
		buf[0] = EVENT_MAP_HOST_CMD;
		buf[1] = 0xFF;
		CTP_SPI_READ(ts->client, buf, 2);

		if (buf[1] == 0x00)
			break;

		usleep_range(10000, 10000);
	}

	if (i >= retry) {
		NVT_ERR("failed, i=%d, buf[1]=0x%02X\n", i, buf[1]);
		return -1;
	} else {
		return 0;
	}
}

int32_t nvt_set_pen_normal_mode(void)
{
	uint8_t buf[8] = {0};
	int32_t i = 0;
	const int32_t retry = 5;

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(ts->mmap->EVENT_BUF_ADDR | EVENT_MAP_HOST_CMD);

	//---set mode---
	buf[0] = EVENT_MAP_HOST_CMD;
	buf[1] = 0xC1;
	buf[2] = 0x04;
	CTP_SPI_WRITE(ts->client, buf, 3);

	for (i = 0; i < retry; i++) {
		buf[0] = EVENT_MAP_HOST_CMD;
		buf[1] = 0xFF;
		CTP_SPI_READ(ts->client, buf, 2);

		if (buf[1] == 0x00)
			break;

		usleep_range(10000, 10000);
	}

	if (i >= retry) {
		NVT_ERR("failed, i=%d, buf[1]=0x%02X\n", i, buf[1]);
		return -1;
	} else {
		return 0;
	}
}

/*******************************************************
Description:
	Novatek touchscreen get firmware pipe function.

return:
	Executive outcomes. 0---pipe 0. 1---pipe 1.
*******************************************************/
uint8_t nvt_get_fw_pipe(void)
{
	uint8_t buf[8]= {0};

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(ts->mmap->EVENT_BUF_ADDR | EVENT_MAP_HANDSHAKING_or_SUB_CMD_BYTE);

	//---read fw status---
	buf[0] = EVENT_MAP_HANDSHAKING_or_SUB_CMD_BYTE;
	buf[1] = 0x00;
	CTP_SPI_READ(ts->client, buf, 2);

	//NVT_LOG("FW pipe=%d, buf[1]=0x%02X\n", (buf[1]&0x01), buf[1]);

	return (buf[1] & 0x01);
}

/*******************************************************
Description:
	Novatek touchscreen read meta data function.

return:
	n.a.
*******************************************************/
void nvt_read_mdata(uint32_t xdata_addr, uint32_t xdata_btn_addr)
{
	int32_t transfer_len = 0;
	int32_t i = 0;
	int32_t j = 0;
	int32_t k = 0;
	uint8_t buf[BUS_TRANSFER_LENGTH + 2] = {0};
	uint32_t head_addr = 0;
	int32_t dummy_len = 0;
	int32_t data_len = 0;
	int32_t residual_len = 0;

	if (BUS_TRANSFER_LENGTH <= XDATA_SECTOR_SIZE)
		transfer_len = BUS_TRANSFER_LENGTH;
	else
		transfer_len = XDATA_SECTOR_SIZE;

	//---set xdata sector address & length---
	head_addr = xdata_addr - (xdata_addr % XDATA_SECTOR_SIZE);
	dummy_len = xdata_addr - head_addr;
	data_len = ts->x_num * ts->y_num * 2;
	residual_len = (head_addr + dummy_len + data_len) % XDATA_SECTOR_SIZE;

	//printk("head_addr=0x%05X, dummy_len=0x%05X, data_len=0x%05X, residual_len=0x%05X\n", head_addr, dummy_len, data_len, residual_len);

	//read xdata : step 1
	for (i = 0; i < ((dummy_len + data_len) / XDATA_SECTOR_SIZE); i++) {
		//---change xdata index---
		nvt_set_page(head_addr + XDATA_SECTOR_SIZE * i);

		//---read xdata by transfer_len
		for (j = 0; j < (XDATA_SECTOR_SIZE / transfer_len); j++) {
			//---read data---
			buf[0] = transfer_len * j;
			CTP_SPI_READ(ts->client, buf, transfer_len + 1);

			//---copy buf to xdata_tmp---
			for (k = 0; k < transfer_len; k++) {
				xdata_tmp[XDATA_SECTOR_SIZE * i + transfer_len * j + k] = buf[k + 1];
				//printk("0x%02X, 0x%04X\n", buf[k+1], (XDATA_SECTOR_SIZE*i + transfer_len*j + k));
			}
		}
		//printk("addr=0x%05X\n", (head_addr+XDATA_SECTOR_SIZE*i));
	}

	//read xdata : step2
	if (residual_len != 0) {
		//---change xdata index---
		nvt_set_page(xdata_addr + data_len - residual_len);

		//---read xdata by transfer_len
		for (j = 0; j < (residual_len / transfer_len + 1); j++) {
			//---read data---
			buf[0] = transfer_len * j;
			CTP_SPI_READ(ts->client, buf, transfer_len + 1);

			//---copy buf to xdata_tmp---
			for (k = 0; k < transfer_len; k++) {
				xdata_tmp[(dummy_len + data_len - residual_len) + transfer_len * j + k] = buf[k + 1];
				//printk("0x%02X, 0x%04x\n", buf[k+1], ((dummy_len+data_len-residual_len) + transfer_len*j + k));
			}
		}
		//printk("addr=0x%05X\n", (xdata_addr+data_len-residual_len));
	}

	//---remove dummy data and 2bytes-to-1data---
	for (i = 0; i < (data_len / 2); i++) {
		xdata[i] = (int16_t)(xdata_tmp[dummy_len + i * 2] + 256 * xdata_tmp[dummy_len + i * 2 + 1]);
	}

#if TOUCH_KEY_NUM > 0
	//read button xdata : step3
	//---change xdata index---
	nvt_set_page(xdata_btn_addr);

	//---read data---
	buf[0] = (xdata_btn_addr & 0xFF);
	CTP_SPI_READ(ts->client, buf, (TOUCH_KEY_NUM * 2 + 1));

	//---2bytes-to-1data---
	for (i = 0; i < TOUCH_KEY_NUM; i++) {
		xdata[ts->x_num * ts->y_num + i] = (int16_t)(buf[1 + i * 2] + 256 * buf[1 + i * 2 + 1]);
	}
#endif

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(ts->mmap->EVENT_BUF_ADDR);
}

/*******************************************************
Description:
    Novatek touchscreen get meta data function.

return:
    n.a.
*******************************************************/
void nvt_get_mdata(int32_t *buf, uint8_t *m_x_num, uint8_t *m_y_num)
{
    *m_x_num = ts->x_num;
    *m_y_num = ts->y_num;
    memcpy(buf, xdata, ((ts->x_num * ts->y_num + TOUCH_KEY_NUM) * sizeof(int32_t)));
}

/*******************************************************
Description:
	Novatek touchscreen read and get number of meta data function.

return:
	n.a.
*******************************************************/
void nvt_read_get_num_mdata(uint32_t xdata_addr, int32_t *buffer, uint32_t num)
{
	int32_t transfer_len = 0;
	int32_t i = 0;
	int32_t j = 0;
	int32_t k = 0;
	uint8_t buf[BUS_TRANSFER_LENGTH + 2] = {0};
	uint32_t head_addr = 0;
	int32_t dummy_len = 0;
	int32_t data_len = 0;
	int32_t residual_len = 0;

	if (BUS_TRANSFER_LENGTH <= XDATA_SECTOR_SIZE)
		transfer_len = BUS_TRANSFER_LENGTH;
	else
		transfer_len = XDATA_SECTOR_SIZE;

	//---set xdata sector address & length---
	head_addr = xdata_addr - (xdata_addr % XDATA_SECTOR_SIZE);
	dummy_len = xdata_addr - head_addr;
	data_len = num * 2;
	residual_len = (head_addr + dummy_len + data_len) % XDATA_SECTOR_SIZE;

	//printk("head_addr=0x%05X, dummy_len=0x%05X, data_len=0x%05X, residual_len=0x%05X\n", head_addr, dummy_len, data_len, residual_len);

	//read xdata : step 1
	for (i = 0; i < ((dummy_len + data_len) / XDATA_SECTOR_SIZE); i++) {
		//---change xdata index---
		nvt_set_page(head_addr + XDATA_SECTOR_SIZE * i);

		//---read xdata by transfer_len
		for (j = 0; j < (XDATA_SECTOR_SIZE / transfer_len); j++) {
			//---read data---
			buf[0] = transfer_len * j;
			CTP_SPI_READ(ts->client, buf, transfer_len + 1);

			//---copy buf to xdata_tmp---
			for (k = 0; k < transfer_len; k++) {
				xdata_tmp[XDATA_SECTOR_SIZE * i + transfer_len * j + k] = buf[k + 1];
				//printk("0x%02X, 0x%04X\n", buf[k+1], (XDATA_SECTOR_SIZE*i + transfer_len*j + k));
			}
		}
		//printk("addr=0x%05X\n", (head_addr+XDATA_SECTOR_SIZE*i));
	}

	//read xdata : step2
	if (residual_len != 0) {
		//---change xdata index---
		nvt_set_page(xdata_addr + data_len - residual_len);

		//---read xdata by transfer_len
		for (j = 0; j < (residual_len / transfer_len + 1); j++) {
			//---read data---
			buf[0] = transfer_len * j;
			CTP_SPI_READ(ts->client, buf, transfer_len + 1);

			//---copy buf to xdata_tmp---
			for (k = 0; k < transfer_len; k++) {
				xdata_tmp[(dummy_len + data_len - residual_len) + transfer_len * j + k] = buf[k + 1];
				//printk("0x%02X, 0x%04x\n", buf[k+1], ((dummy_len+data_len-residual_len) + transfer_len*j + k));
			}
		}
		//printk("addr=0x%05X\n", (xdata_addr+data_len-residual_len));
	}

	//---remove dummy data and 2bytes-to-1data---
	for (i = 0; i < (data_len / 2); i++) {
		buffer[i] = (int16_t)(xdata_tmp[dummy_len + i * 2] + 256 * xdata_tmp[dummy_len + i * 2 + 1]);
	}

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(ts->mmap->EVENT_BUF_ADDR);
}

/*******************************************************
Description:
	Novatek touchscreen firmware version show function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t c_fw_version_show(struct seq_file *m, void *v)
{
	seq_printf(m, "fw_ver=%d, x_num=%d, y_num=%d, button_num=%d\n", ts->fw_ver, ts->x_num, ts->y_num, ts->max_button_num);
	return 0;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print show
	function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t c_show(struct seq_file *m, void *v)
{
	int32_t i = 0;
	int32_t j = 0;

	for (i = 0; i < ts->y_num; i++) {
		for (j = 0; j < ts->x_num; j++) {
			seq_printf(m, "%6d,", xdata[i * ts->x_num + j]);
		}
		seq_puts(m, "\n");
	}

#if TOUCH_KEY_NUM > 0
	for (i = 0; i < TOUCH_KEY_NUM; i++) {
		seq_printf(m, "%6d,", xdata[ts->x_num * ts->y_num + i]);
	}
	seq_puts(m, "\n");
#endif

	seq_printf(m, "\n\n");
	return 0;
}

/*******************************************************
Description:
	Novatek pen 1D diff xdata sequence print show
	function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t c_pen_1d_diff_show(struct seq_file *m, void *v)
{
	int32_t i = 0;

	seq_printf(m, "Tip X:\n");
	for (i = 0; i < ts->x_num; i++) {
		seq_printf(m, "%6d,", xdata_pen_tip_x[i]);
	}
	seq_puts(m, "\n");
	seq_printf(m, "Tip Y:\n");
	for (i = 0; i < ts->y_num; i++) {
		seq_printf(m, "%6d,", xdata_pen_tip_y[i]);
	}
	seq_puts(m, "\n");
	seq_printf(m, "Ring X:\n");
	for (i = 0; i < ts->x_num; i++) {
		seq_printf(m, "%6d,", xdata_pen_ring_x[i]);
	}
	seq_puts(m, "\n");
	seq_printf(m, "Ring Y:\n");
	for (i = 0; i < ts->y_num; i++) {
		seq_printf(m, "%6d,", xdata_pen_ring_y[i]);
	}
	seq_puts(m, "\n");

	seq_printf(m, "\n\n");
	return 0;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print start
	function.

return:
	Executive outcomes. 1---call next function.
	NULL---not call next function and sequence loop
	stop.
*******************************************************/
static void *c_start(struct seq_file *m, loff_t *pos)
{
	return *pos < 1 ? (void *)1 : NULL;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print next
	function.

return:
	Executive outcomes. NULL---no next and call sequence
	stop function.
*******************************************************/
static void *c_next(struct seq_file *m, void *v, loff_t *pos)
{
	++*pos;
	return NULL;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print stop
	function.

return:
	n.a.
*******************************************************/
static void c_stop(struct seq_file *m, void *v)
{
	return;
}

const struct seq_operations nvt_fw_version_seq_ops = {
	.start  = c_start,
	.next   = c_next,
	.stop   = c_stop,
	.show   = c_fw_version_show
};

const struct seq_operations nvt_seq_ops = {
	.start  = c_start,
	.next   = c_next,
	.stop   = c_stop,
	.show   = c_show
};

const struct seq_operations nvt_pen_diff_seq_ops = {
	.start  = c_start,
	.next   = c_next,
	.stop   = c_stop,
	.show   = c_pen_1d_diff_show
};

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_fw_version open
	function.

return:
	n.a.
*******************************************************/
static int32_t nvt_fw_version_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_fw_version_seq_ops);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_fw_version_fops = {
	.proc_open = nvt_fw_version_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_fw_version_fops = {
	.owner = THIS_MODULE,
	.open = nvt_fw_version_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_baseline open function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t nvt_baseline_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_read_mdata(ts->mmap->BASELINE_ADDR, ts->mmap->BASELINE_BTN_ADDR);

	nvt_change_mode(NORMAL_MODE);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_seq_ops);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_baseline_fops = {
	.proc_open = nvt_baseline_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_baseline_fops = {
	.owner = THIS_MODULE,
	.open = nvt_baseline_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_raw open function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t nvt_raw_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_pipe() == 0)
		nvt_read_mdata(ts->mmap->RAW_PIPE0_ADDR, ts->mmap->RAW_BTN_PIPE0_ADDR);
	else
		nvt_read_mdata(ts->mmap->RAW_PIPE1_ADDR, ts->mmap->RAW_BTN_PIPE1_ADDR);

	nvt_change_mode(NORMAL_MODE);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_seq_ops);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_raw_fops = {
	.proc_open = nvt_raw_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_raw_fops = {
	.owner = THIS_MODULE,
	.open = nvt_raw_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_diff open function.

return:
	Executive outcomes. 0---succeed. negative---failed.
*******************************************************/
static int32_t nvt_diff_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_pipe() == 0)
		nvt_read_mdata(ts->mmap->DIFF_PIPE0_ADDR, ts->mmap->DIFF_BTN_PIPE0_ADDR);
	else
		nvt_read_mdata(ts->mmap->DIFF_PIPE1_ADDR, ts->mmap->DIFF_BTN_PIPE1_ADDR);

	nvt_change_mode(NORMAL_MODE);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_seq_ops);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_diff_fops = {
	.proc_open = nvt_diff_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_diff_fops = {
	.owner = THIS_MODULE,
	.open = nvt_diff_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_pen_diff open function.

return:
	Executive outcomes. 0---succeed. negative---failed.
*******************************************************/
static int32_t nvt_pen_diff_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_set_pen_inband_mode_1(0xFF, 0x00)) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN)) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_read_get_num_mdata(ts->mmap->PEN_1D_DIFF_TIP_X_ADDR, xdata_pen_tip_x, ts->x_num);
	nvt_read_get_num_mdata(ts->mmap->PEN_1D_DIFF_TIP_Y_ADDR, xdata_pen_tip_y, ts->y_num);
	nvt_read_get_num_mdata(ts->mmap->PEN_1D_DIFF_RING_X_ADDR, xdata_pen_ring_x, ts->x_num);
	nvt_read_get_num_mdata(ts->mmap->PEN_1D_DIFF_RING_Y_ADDR, xdata_pen_ring_y, ts->y_num);

	nvt_change_mode(NORMAL_MODE);

	nvt_set_pen_normal_mode();

	nvt_check_fw_reset_state(RESET_STATE_NORMAL_RUN);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_pen_diff_seq_ops);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_pen_diff_fops = {
	.proc_open = nvt_pen_diff_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_pen_diff_fops = {
	.owner = THIS_MODULE,
	.open = nvt_pen_diff_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

#if WAKEUP_GESTURE
/*
 *	/proc/gesture_control
 *      [0], 0 : Disable gesture
 *			 1 : Enable gesture
 *
 */
static ssize_t nvt_gesture_mode_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("Gesture mode %d!\n", state);
	if (state == 0 ){
		tp_doubleclick_wakeup_flag = false;
	}else{
		tp_doubleclick_wakeup_flag = true;
	}
	set_csot_tp_doubleclick_wakeup_flag(tp_doubleclick_wakeup_flag);
	set_boe_tp_doubleclick_wakeup_flag(tp_doubleclick_wakeup_flag);

	return count;
}
static int nvt_gesture_mode_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "Gesture mode %d!\n", tp_doubleclick_wakeup_flag);
	return 0;
}
static int32_t nvt_gesture_mode_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_gesture_mode_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_gesture_mode_fops = {
	.proc_open = nvt_gesture_mode_open,
	.proc_read = seq_read,
	.proc_write = nvt_gesture_mode_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_gesture_mode_fops = {
	.owner = THIS_MODULE,
	.open = nvt_gesture_mode_open,
	.read = seq_read,
	.write = nvt_gesture_mode_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif
#endif

#if NVT_CUST_PROC_CMD
static int32_t nvt_cmd_store(uint8_t *cmdBuf, uint8_t cmdLen)
{
	uint8_t buf[16] = {0};
	uint8_t retry = 0;
	int8_t ret = 0;
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	if (((cmdLen+1) > sizeof(buf)) || (cmdLen == 0)) {
		NVT_LOG("cmdLen %d error, buffer size %ld\n", cmdLen, (unsigned long)sizeof(buf));
		ret = -1;
		mutex_unlock(&ts->lock);
		return ret;
	};

	memcpy(buf+1, cmdBuf, cmdLen);

	// if (cmdLen == 1)
	// 	NVT_LOG("command = 0x%02X\n", buf[1]);
	// else if (cmdLen == 2)
	// 	NVT_LOG("command = 0x%02X 0x%02X\n", buf[1], buf[2]);
	// else
	// 	NVT_LOG("command = 0x%02X 0x%02X 0x%02X\n", buf[1], buf[2], buf[3]);
	for (retry = 0; retry < 20; retry++) {
		buf[0] = EVENT_MAP_HOST_CMD;
		CTP_SPI_WRITE(ts->client, buf, cmdLen + 1);
		
		usleep_range(1000, 1000);

		buf[0] = EVENT_MAP_HOST_CMD;
		buf[1] = 0xFF;
		CTP_SPI_READ(ts->client, buf, 2);

		if (buf[1] == 0x00)
			break;
	}
	if (retry == 20) {
		NVT_ERR("customizeCmd 0x%02X failed, buf[1]=0x%02X\n", cmdBuf[0], buf[1]);
		ret = -1;
	}
	mutex_unlock(&ts->lock);

	return ret;
}

#if NVT_REPORT_PEN_ID
extern uint32_t pen_battery;
static int32_t nvt_get_pen_id_show(struct seq_file *m, void *v)
{

	seq_printf(m, "%d;%d;0x%02x;0x%02x;0x%03x\n",
			ts->penid.type,pen_battery,ts->penid.pid,ts->penid.vid,ts->penid.sn);
    	return 0;
}

static int32_t nvt_get_pen_id_open(struct inode *inode, struct file *file)
{
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 19, 0))
	return single_open(file, nvt_get_pen_id_show, pde_data(inode));
#else
	return single_open(file, nvt_get_pen_id_show, PDE_DATA(inode));
#endif
}

static ssize_t nvt_get_pen_id_write(struct file *filp, const char __user *buffer,
		size_t count, loff_t *ppos)
{
	unsigned int tmp = 0;
	uint8_t data_type = 0;
	int32_t ret = 0;
	char buf[128] = {0};
	uint8_t cmd[2];

	NVT_LOG("++\n");

	if(copy_from_user(buf, buffer, count)) {
		NVT_ERR("input value error\n");
		return -EINVAL;
	}

	if (kstrtouint(buf, 0, &tmp)) {
		NVT_ERR("kstrtouint error\n");
		return -EINVAL;
	}

	data_type = tmp;

	NVT_LOG("data_type is %d\n", data_type);
	cmd[0] = 0x7A;
	switch (data_type) {
		case 0: /* FW CMD Read PEN ID (Disable) */
			cmd[1] = 0x00;
			nvt_cmd_store(cmd, 2);
			break;
		case 1: /* FW CMD Read PEN ID (Enable) */
			memset(&ts->penid, 0, sizeof(struct penid_info));
			cmd[1]= 0x01;
			ret = nvt_cmd_store(cmd, 2);
			if (ret == 0) {
				ts->penid.results[0] = 0xFF;
				ts->penid.results[1] = 0xFF;
			} else {
				ts->penid.results[0] = 0x00;
				ts->penid.results[1] = 0x00;
			}
			break;
		default:
			NVT_ERR("%d error\n", data_type);
	}

	NVT_LOG("--\n");

	return count;
};

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_get_pen_id_fops = {
	.proc_open = nvt_get_pen_id_open,
	.proc_write = nvt_get_pen_id_write,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_get_pen_id_fops = {
	.owner = THIS_MODULE,
	.open = nvt_get_pen_id_open,
	.write = nvt_get_pen_id_write,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= seq_release,
};
#endif
#endif



int32_t nvt_glove_mode_set(int32_t status) {
	int ret = 0;
	uint8_t cmd;
	if(status == 0)
		cmd = GLOVE_DISABLE_CND;
	else if(status == 1)
		cmd = GLOVE_ENABLE_CMD;

	ret =  nvt_cmd_store(&cmd,1);

	return ret;
}
	
static ssize_t nvt_glove_mode_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	int res = 0;
	uint8_t state;
		
	res = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (res)
		return -EINVAL;

	res = kstrtou8(dbg, 16, &state);
	if (res < 0)
		return res;

	ts->glove_mode_state = state;
		
	nvt_glove_mode_set(ts->glove_mode_state);

	return count;
}
	
static int nvt_glove_mode_show(struct seq_file *sfile, void *v) {
	
	if(ts->glove_mode_state == 0)
		seq_printf(sfile, "Disable Glove\n");
	else if(ts->glove_mode_state == 1)
		seq_printf(sfile, "Enable Glove\n"); 
	else
		seq_printf(sfile, "Not Support!\n");

	return 0;
}

static int32_t nvt_glove_mode_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_glove_mode_show, NULL);
}
	
#ifdef HAVE_PROC_OPS
	static const struct proc_ops nvt_glove_mode_fops = {
		.proc_open = nvt_glove_mode_open,
		.proc_read = seq_read,
		.proc_write = nvt_glove_mode_store,
		.proc_lseek = seq_lseek,
		.proc_release = seq_release,
	};
#else
	static const struct file_operations nvt_glove_mode_fops = {
		.owner = THIS_MODULE,
		.open = nvt_glove_mode_open,
		.read = seq_read,
		.write = nvt_glove_mode_store,
		.llseek = seq_lseek,
		.release = seq_release,
	};
#endif


/*
 *	/proc/panel_angle cmd_param
 *      [0], 0 : panel rotate 0 degree
 *			 1 : panel rotate 90 degree
 *			 2 : panel rotate 180 degree
 *			 3 : panel rotate 270 degree
 *
 */
int32_t nvt_edge_reject_set(int32_t status) {
	int ret = 0;
	uint8_t cmd;
	if(status == 0)//rotate 0 degree
		cmd = EDGE_REJECT_VERTICLE_CMD;
	else if(status == 1) //rotate 90 degree
		cmd = EDGE_REJECT_RIGHT_UP;
	else if(status == 2) //rotate 180 degree
		cmd = EDGE_REJECT_VERTICLE_REVERSE_CMD;
	else if(status == 3) //rotate 270 degree
		cmd = EDGE_REJECT_LEFT_UP;

	ret =  nvt_cmd_store(&cmd,1);

	return ret;
}

static ssize_t nvt_edge_reject_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	int res = 0;
	uint8_t state;
	
	res = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (res)
		return -EINVAL;

	res = kstrtou8(dbg, 16, &state);
	if (res < 0)
		return res;

	ts->edge_reject_state = state;
		
	nvt_edge_reject_set(ts->edge_reject_state);

	return count;
}

static int nvt_edge_reject_show(struct seq_file *sfile, void *v) {
	
	if(ts->edge_reject_state == 0)
		seq_printf(sfile, "Vertical Direction!(0 degree)\n"); //rotate 0 degree
	else if(ts->edge_reject_state == 1)
		seq_printf(sfile, "Right Up Direction!(90 degree)\n"); //rotate 90 degree
	else if(ts->edge_reject_state == 2)
		seq_printf(sfile, "Vertical reverse Direction!(180 degree)\n"); //rotate 180 degree
	else if(ts->edge_reject_state == 3)
		seq_printf(sfile, "Left Up Direction!(270 degree)\n"); //rotate 270 degree
	else
		seq_printf(sfile, "Not Support!\n");

	return 0;
}

static int32_t nvt_edge_reject_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_edge_reject_show, NULL);
}


#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_edge_reject_fops = {
	.proc_open = nvt_edge_reject_open,
	.proc_read = seq_read,
	.proc_write = nvt_edge_reject_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};
#else
static const struct file_operations nvt_edge_reject_fops = {
	.owner = THIS_MODULE,
	.open = nvt_edge_reject_open,
	.read = seq_read,
	.write = nvt_edge_reject_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 *	/proc/edge_grid_zone cmd_param
 *      [0], 1 : panel rotate 0 degreee
 *			 2 : panel rotate 90 degree
 *			 3 : panel rotate 180 degree
 *			 4 : panel rotate 270 degree
 *
 *		[1], 1 : floating view at left side
 *		     2 : floating view at right side
 *
 *		[2], floating view start Y coordinate
 *
 *		[3], floating view end Y coordinate 
 *
 */
int32_t nvt_edge_grid_zone_set(uint8_t deg, uint8_t dir, uint16_t y1, uint16_t y2)
{
	int ret = 0;
	uint8_t cmd[8];

	cmd[0] = NVT_EXT_CMD;
	cmd[1] = NVT_EXT_CMD_EDGE_GRID_ZONE ;
	cmd[2] = deg;
	cmd[3] = dir;
	cmd[4] = (uint8_t) (y1 & 0xFF);
	cmd[5] = (uint8_t) ((y1 >> 8) & 0xFF);
	cmd[6] = (uint8_t) (y2 & 0xFF);
	cmd[7] = (uint8_t) ((y2 >> 8) & 0xFF);
	
	ret = nvt_cmd_store(cmd, 8);

	return ret;
}
static ssize_t nvt_edge_grid_zone_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
    int32_t tmp[4];
    uint8_t ret;
    char buf[16] = { 0 };

    ret = copy_from_user(buf, (uint8_t *) buffer, count);
    if (ret)
        return -EINVAL;

    NVT_LOG("buf=%s\n", buf);

    ret = sscanf(buf, "%d,%d,%d,%d",
        tmp, tmp+1, tmp+2, tmp+3);

    ts->edge_grid_zone_info.degree = (uint8_t) tmp[0];
    ts->edge_grid_zone_info.direction = (uint8_t) tmp[1];
    ts->edge_grid_zone_info.y1 = (uint16_t) tmp[2];
    ts->edge_grid_zone_info.y2 = (uint16_t) tmp[3];

    NVT_LOG("cmd_parm = %d,%d,%d,%d\n",
        ts->edge_grid_zone_info.degree,
        ts->edge_grid_zone_info.direction,
        ts->edge_grid_zone_info.y1,
        ts->edge_grid_zone_info.y2);

    nvt_edge_grid_zone_set(ts->edge_grid_zone_info.degree,
        ts->edge_grid_zone_info.direction,
        ts->edge_grid_zone_info.y1,
        ts->edge_grid_zone_info.y2);

	return count;
}
static int nvt_edge_grid_zone_show(struct seq_file *sfile, void *v) {
    seq_printf(sfile, "Edge Grid Zone %d,%d,%d,%d\n",
        ts->edge_grid_zone_info.degree,
        ts->edge_grid_zone_info.direction,
        ts->edge_grid_zone_info.y1,
        ts->edge_grid_zone_info.y2);
    return 0;
}
static int32_t nvt_edge_grid_zone_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_edge_grid_zone_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_edge_grid_zone_fops = {
	.proc_open = nvt_edge_grid_zone_open,
	.proc_read = seq_read,
	.proc_write = nvt_edge_grid_zone_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};
#else
static const struct file_operations nvt_edge_grid_zone_fops = {
	.owner = THIS_MODULE,
	.open = nvt_edge_grid_zone_open,
	.read = seq_read,
	.write = nvt_edge_grid_zone_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 *	/proc/game_mode cmd_param
 *      [0], 1 : pen mode(enhance palm reject)
 *			 2 : sensitive
 *			 3 : normal
 *			 4 : default
 *			 5 : stable
 *			 6 : super stable
 *
 */
int32_t nvt_game_mode_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[2];

	cmd[0] = GAME_MODE_PALM_CMD;
	if(status == 1)
		cmd[1] = PEN_MODE;
	else if(status == 2)
		cmd[1] = GAME_MODE_SENSITIVE;
	else if(status == 3)
		cmd[1] = GAME_MODE_NORMAL;
	else if(status == 4)
		cmd[1] = GAME_MODE_DEFAULT;
	else if(status == 5)
		cmd[1] = GAME_MODE_STABLE;
	else if(status == 6)
		cmd[1] = GAME_MODE_SUPER_STABLE;
	else //other mode
		cmd[1] = status;

	NVT_LOG("send cmd 0x%x!\n", cmd[1]);
	nvt_cmd_store(cmd, 2);

	return ret;
}
static ssize_t nvt_game_mode_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("moto_apk_state %d!\n", state);
	ts->game_mode_state = state;
	nvt_game_mode_set(ts->game_mode_state);

	return count;
}
static int nvt_game_mode_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "%d\n", ts->game_mode_state);
	return 0;
}
static int32_t nvt_game_mode_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_game_mode_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_game_mode_fops = {
	.proc_open = nvt_game_mode_open,
	.proc_read = seq_read,
	.proc_write = nvt_game_mode_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_game_mode_fops = {
	.owner = THIS_MODULE,
	.open = nvt_game_mode_open,
	.read = seq_read,
	.write = nvt_game_mode_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 *	/proc/support_pen cmd_param
 *      [0], 0 : not support pen
 *			 1 : support pen
 *			 2 : BLE pairing mode
 *			 3 : stop BLE pairing mode
 */
int32_t nvt_support_pen_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[2];

	cmd[0] = SUPPORT_PEN_CMD;
	if(status == 0)
		cmd[1] = 0x00;
	else if(status == 1)
		cmd[1] = 0x01;
	else if(status == 2)
		cmd[1] = 0x02;
	else if(status == 3)
		cmd[1] = 0x03;

	nvt_cmd_store(cmd, 2);

	return ret;
}
static ssize_t nvt_support_pen_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("support pen state %d!\n", state);
	ts->pen_state = state;
	nvt_support_pen_set(ts->pen_state);

	return count;
}
static int nvt_support_pen_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "Pen state %d!\n", ts->pen_state);
	return 0;
}
static int32_t nvt_support_pen_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_support_pen_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_support_pen_fops = {
	.proc_open = nvt_support_pen_open,
	.proc_read = seq_read,
	.proc_write = nvt_support_pen_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_support_pen_fops = {
	.owner = THIS_MODULE,
	.open = nvt_support_pen_open,
	.read = seq_read,
	.write = nvt_support_pen_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif
/*
 *	/proc/fw_pen_state 
 *      0 : finger mode
 *		1 : pen mode
 *
 */
static int32_t nvt_get_fw_pen_state_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%d\n", ts->fw_pen_state);
    return 0;
}

static int32_t nvt_get_fw_pen_state_open(struct inode *inode, struct file *file)
{
	return single_open(file, nvt_get_fw_pen_state_show, NULL);
}
#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_get_fw_pen_state_fops = {
	.proc_open = nvt_get_fw_pen_state_open,
};
#else
static const struct file_operations nvt_get_fw_pen_state_fops = {
	.owner = THIS_MODULE,
	.open  = nvt_get_fw_pen_state_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};
#endif

/*
 *	/proc/haptics cmd_param
 *      [0], 0 : pen uplink = 372us
 *             1 : pen uplink = 483us
 *
 */
int32_t nvt_haptics_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[2];

	cmd[0] = HAPTICS_CMD;
	if(status == 0)
		cmd[1]=HAPTICS_STEP1;
	else if(status == 1)
		cmd[1]=HAPTICS_STEP2;

	NVT_LOG("send cmd 0x%x!\n", cmd[1]);
	nvt_cmd_store(cmd, 2);

	return ret;
}
static ssize_t nvt_haptics_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("haptics state  %d!\n", state);
	nvt_pen_max_pressure_reconfig(state);
	ts->haptics_state = state;
	nvt_haptics_set(ts->haptics_state);

	return count;
}
static int nvt_haptics_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "%d\n", ts->haptics_state);
	return 0;
}
static int32_t nvt_haptics_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_haptics_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_haptics_mode_fops = {
	.proc_open = nvt_haptics_open,
	.proc_read = seq_read,
	.proc_write = nvt_haptics_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_haptics_mode_fops = {
	.owner = THIS_MODULE,
	.open = nvt_haptics_open,
	.read = seq_read,
	.write = nvt_haptics_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 * tp_doubleclick_wakeup_flag, tp_pen_wakeup_flag
 * 0 0: not send cmd
 * 1 0: send 0x7D 0x00
 * 0 1: send 0x7D 0x01
 * 1 1: send 0x7D 0x01
 */
int32_t nvt_gesture_wakeup_set(bool doubleclick, bool pentap) {
	int ret = 0;
	uint8_t cmd[2];

	cmd[0] = PEN_WAKEUP_CMD;
	if((doubleclick != 0) || (pentap != 0)) {
		if((doubleclick == 1) && (pentap == 0))
			cmd[1] = 0x00;
		else
			cmd[1] = 0x01;

		NVT_LOG("send cmd 0x%x!\n", cmd[1]);
		nvt_cmd_store(cmd, 2);
	}

	return ret;
}
EXPORT_SYMBOL_GPL(nvt_gesture_wakeup_set);

static ssize_t nvt_pen_wakeup_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("Pen wakeup state  %d!\n", state);
	if (state == 0 ){
		tp_pen_wakeup_flag = false;
	}else{
		tp_pen_wakeup_flag = true;
	}
	set_csot_tp_pen_wakeup_flag(tp_pen_wakeup_flag);
	set_boe_tp_pen_wakeup_flag(tp_pen_wakeup_flag);

	return count;
}
static int nvt_pen_wakeup_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "%d\n", tp_pen_wakeup_flag);
	return 0;
}
static int32_t nvt_pen_wakeup_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_pen_wakeup_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_pen_wakeup_mode_fops = {
	.proc_open = nvt_pen_wakeup_open,
	.proc_read = seq_read,
	.proc_write = nvt_pen_wakeup_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_pen_wakeup_mode_fops = {
	.owner = THIS_MODULE,
	.open = nvt_pen_wakeup_open,
	.read = seq_read,
	.write = nvt_pen_wakeup_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/* pen wakeup switch*/
/*
 *      /proc/pen_wakeup_switch
 *      [0], 0 : Power off
 *           1 : Power on
 *
 */
static ssize_t nvt_pen_wakeup_switch_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
    char dbg[10] = { 0 };
    uint8_t state;
    uint8_t ret;

    ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
    if (ret)
        return -EINVAL;

    ret = kstrtou8(dbg, 16, &state);
    if (ret < 0)
        return ret;

    NVT_LOG("Pen Wakeup control %d!\n", state);
    ts->pen_wakeup_state = state;
    return count;
}
static int nvt_pen_wakeup_switch_show(struct seq_file *sfile, void *v) {
    seq_printf(sfile, "%d\n", ts->pen_wakeup_state);
    return 0;
}
static int32_t nvt_pen_wakeup_switch_open(struct inode *inode, struct file *file) {
    return single_open(file, nvt_pen_wakeup_switch_show, NULL);
}

static const struct proc_ops nvt_pen_wakeup_switch_fops = {
    .proc_open = nvt_pen_wakeup_switch_open,
    .proc_read = seq_read,
    .proc_write = nvt_pen_wakeup_switch_store,
    .proc_lseek = seq_lseek,
    .proc_release = seq_release,
};

/*
 *	/proc/pen_type cmd_param
 *      [0], 0 : No BLE Pen
 * 	       1 : Sheaffer
 *	       2 : Picasso/PicassoCD
 *	       5 : Parker
 *	       6 : Omas
 */
int32_t nvt_pen_type_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[3];

	cmd[0] = SUPPORT_PEN_CMD;
	cmd[1] = PEN_TYPE_CMD;
	cmd[2] = status;

	NVT_LOG("send cmd 0x%x!\n", cmd[2]);
	ret = nvt_cmd_store(cmd, 3);


	return ret;
}
static ssize_t nvt_pen_type_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("Pen type state  %d!\n", state);
	ts->pen_type = state;
	nvt_pen_type_set(ts->pen_type);

	return count;
}
static int nvt_pen_type_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "%d\n", ts->pen_type);
	return 0;
}
static int32_t nvt_pen_type_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_pen_type_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_pen_type_mode_fops = {
	.proc_open = nvt_pen_type_open,
	.proc_read = seq_read,
	.proc_write = nvt_pen_type_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_pen_type_mode_fops = {
	.owner = THIS_MODULE,
	.open = nvt_pen_type_open,
	.read = seq_read,
	.write = nvt_pen_type_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 *	/proc/HighReportRate cmd_param
 *      [0], 0 : disable high report rate
 *           1 : enable higg report rate
 *
 */
int32_t nvt_high_report_rate_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[2];

	cmd[0] = HIGH_REPORT_RATE_CMD;
	cmd[1] = status;

	NVT_LOG("send cmd 0x%x!\n", cmd[1]);
	ret = nvt_cmd_store(cmd, 2);

	return ret;
}
static ssize_t nvt_high_report_rate_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("high report rate state  %d!\n", state);
	if(ts->high_report_rate_state  != state) {
		ts->high_report_rate_state = state;
		nvt_high_report_rate_set(ts->high_report_rate_state);
	}
	return count;
}
static int nvt_high_report_rate_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "High Report Rate state %d!\n", ts->high_report_rate_state);
	return 0;
}
static int32_t nvt_high_report_rate_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_high_report_rate_show, NULL);
}
#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_high_report_rate_fops = {
	.proc_open = nvt_high_report_rate_open,
	.proc_read = seq_read,
	.proc_write = nvt_high_report_rate_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_high_report_rate_fops = {
	.owner = THIS_MODULE,
	.open = nvt_high_report_rate_open,
	.read = seq_read,
	.write = nvt_high_report_rate_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
status threshold-level
range:1~21
*/
int32_t nvt_report_threshold_set(uint8_t status) {
	uint8_t cmd[2];
	cmd[0] = REPORT_THRESHOLD_CMD;
	cmd[1]=status;

	NVT_LOG("send cmd 0x%x!\n", cmd[1]);
	nvt_cmd_store(cmd, 2);

	return 0;
}
static ssize_t nvt_report_threshold_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;

	if (count == 0 || count > sizeof(dbg) - 1)
        return -EINVAL;

	ret = copy_from_user(dbg, (uint8_t *) buffer, count);
	if (ret)
		return -EINVAL;
	dbg[count] = '\0';

	ret = kstrtou8(dbg, 10, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("report threshold state  %d!\n", state);
	if(ts->report_threshld_state  != state) {
		ts->report_threshld_state = state;
		nvt_report_threshold_set(ts->report_threshld_state);
	}
	return count;
}
static int nvt_report_threshold_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "%d\n", ts->report_threshld_state);
	return 0;
}
static int32_t nvt_report_threshold_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_report_threshold_show, NULL);
}
#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_report_threshold_fops = {
	.proc_open = nvt_report_threshold_open,
	.proc_read = seq_read,
	.proc_write = nvt_report_threshold_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,
};

#else
static const struct file_operations nvt_report_threshold_fops = {
	.owner = THIS_MODULE,
	.open = nvt_report_threshold_open,
	.read = seq_read,
	.write = nvt_report_threshold_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 *	/proc/game_edge cmd_param
 *      [0], 1 : default
 *           2 : small
 *           2 : medium
 *           3 : large
 */
int32_t nvt_game_edge_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[4];

	cmd[0] = NVT_EXT_CMD;
	cmd[1] = NVT_EXT_CMD_GAME_EDGE;
	cmd[2] = status;

	NVT_LOG("send cmd 0x%x!\n", cmd[2]);
	ret = nvt_cmd_store(cmd, 3);

	return ret;
}
static ssize_t nvt_game_edge_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("game edge state  %d!\n", state);
	if(ts->game_edge_state  != state) {
		ts->game_edge_state = state;
		nvt_game_edge_set(ts->game_edge_state);
	}
	return count;
}
static int nvt_game_edge_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "%d\n", ts->game_edge_state);
	return 0;
}
static int32_t nvt_game_edge_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_game_edge_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_game_edge_fops = {
	.proc_open = nvt_game_edge_open,
	.proc_read = seq_read,
	.proc_write = nvt_game_edge_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_game_edge_fops = {
	.owner = THIS_MODULE,
	.open = nvt_game_edge_open,
	.read = seq_read,
	.write = nvt_game_edge_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif

/*
 *	/proc/pen_attached cmd_param
 *      [0], 0 : pen detached
 *		[1], 1 : pen attached
 */
int32_t nvt_pen_attached_set(uint8_t status) {
	int ret = 0;
	uint8_t cmd[4];

	cmd[0] = PEN_ATTACHED_CMD;
	cmd[1] = status ;
	
	ret = nvt_cmd_store(cmd, 2);

	return ret;
}
static ssize_t nvt_pen_attached_store(struct file *file, const char *buffer, size_t count, loff_t *pos) {
	char dbg[10] = { 0 };
	uint8_t state;
	uint8_t ret;
	
	ret = copy_from_user(dbg, (uint8_t *) buffer, sizeof(uint8_t));
	if (ret)
		return -EINVAL;

	ret = kstrtou8(dbg, 16, &state);
	if (ret < 0)
		return ret;

	NVT_LOG("pen attached state  %d!\n", state);
	if(ts->pen_attached_state != state) {
		ts->pen_attached_state = state;
		nvt_pen_attached_set(ts->pen_attached_state);
	}
	return count;
}
static int nvt_pen_attached_show(struct seq_file *sfile, void *v) {
	seq_printf(sfile, "Pen attached state %d!\n", ts->pen_attached_state);
	return 0;
}
static int32_t nvt_pen_attached_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_pen_attached_show, NULL);
}

#ifdef HAVE_PROC_OPS
static const struct proc_ops nvt_pen_attached_fops = {
	.proc_open = nvt_pen_attached_open,
	.proc_read = seq_read,
	.proc_write = nvt_pen_attached_store,
	.proc_lseek = seq_lseek,
	.proc_release = seq_release,

};

#else
static const struct file_operations nvt_pen_attached_fops = {
	.owner = THIS_MODULE,
	.open = nvt_pen_attached_open,
	.read = seq_read,
	.write = nvt_pen_attached_store,
	.llseek = seq_lseek,
	.release = seq_release,
};
#endif
#endif
/*******************************************************
Description:
	Novatek touchscreen extra function proc. file node
	initial function.

return:
	Executive outcomes. 0---succeed. -12---failed.
*******************************************************/
int32_t nvt_extra_proc_init(void)
{
	NVT_proc_fw_version_entry = proc_create(NVT_FW_VERSION, 0444, NULL,&nvt_fw_version_fops);
	if (NVT_proc_fw_version_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_FW_VERSION);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_FW_VERSION);
	}

	NVT_proc_baseline_entry = proc_create(NVT_BASELINE, 0444, NULL,&nvt_baseline_fops);
	if (NVT_proc_baseline_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_BASELINE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_BASELINE);
	}

	NVT_proc_raw_entry = proc_create(NVT_RAW, 0444, NULL,&nvt_raw_fops);
	if (NVT_proc_raw_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_RAW);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_RAW);
	}

	NVT_proc_diff_entry = proc_create(NVT_DIFF, 0444, NULL,&nvt_diff_fops);
	if (NVT_proc_diff_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_DIFF);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_DIFF);
	}

	if (ts->pen_support) {
		NVT_proc_pen_diff_entry = proc_create(NVT_PEN_DIFF, 0444, NULL,&nvt_pen_diff_fops);
		if (NVT_proc_pen_diff_entry == NULL) {
			NVT_ERR("create proc/%s Failed!\n", NVT_PEN_DIFF);
			return -ENOMEM;
		} else {
			NVT_LOG("create proc/%s Succeeded!\n", NVT_PEN_DIFF);
		}
	}
#if WAKEUP_GESTURE
	NVT_proc_gesture_mode_entry = proc_create(GESTURE_MODE, 0666, NULL, &nvt_gesture_mode_fops);
	if (NVT_proc_gesture_mode_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", GESTURE_MODE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", GESTURE_MODE);
	} 
#endif
#if NVT_CUST_PROC_CMD
	NVT_proc_golve_mode_entry =	proc_create(GLOVE_MODE, 0644, NULL, &nvt_glove_mode_fops);
	if (NVT_proc_golve_mode_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", GLOVE_MODE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", GLOVE_MODE);
	} 

	NVT_proc_edge_reject_entry = proc_create(PENEL_DIRECTION, 0644, NULL, &nvt_edge_reject_fops);
	if (NVT_proc_edge_reject_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", PENEL_DIRECTION);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", PENEL_DIRECTION);
	} 

	NVT_proc_edge_grid_zone_entry = proc_create(EDGE_GRID_ZONE, 0644, NULL, &nvt_edge_grid_zone_fops);
	if (NVT_proc_edge_grid_zone_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", EDGE_GRID_ZONE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", EDGE_GRID_ZONE);
	} 


	NVT_proc_game_mode_entry = proc_create(GAME_MODE, 0666, NULL, &nvt_game_mode_fops);
	if (NVT_proc_game_mode_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", GAME_MODE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", GAME_MODE);
	} 

	NVT_proc_support_pen_entry = proc_create(SUPPORT_PEN, 0666, NULL, &nvt_support_pen_fops);
	if (NVT_proc_support_pen_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", SUPPORT_PEN);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", SUPPORT_PEN);
	} 
	NVT_proc_get_fw_pen_state = proc_create(FW_PEN_STATE, 0444, NULL, &nvt_get_fw_pen_state_fops);
	if (NVT_proc_get_fw_pen_state == NULL) {
		NVT_ERR("create proc/%s Failed!\n", FW_PEN_STATE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", FW_PEN_STATE);
	}

	NVT_proc_haptics = proc_create(HAPTICS, 0644, NULL, &nvt_haptics_mode_fops);
	if (NVT_proc_haptics == NULL) {
		NVT_ERR("create proc/%s Failed!\n", HAPTICS);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", HAPTICS);
	}
	
	NVT_proc_pen_wakeup = proc_create(PEN_WAKEUP, 0644, NULL, &nvt_pen_wakeup_mode_fops);
	if (NVT_proc_haptics == NULL) {
		NVT_ERR("create proc/%s Failed!\n", PEN_WAKEUP);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", PEN_WAKEUP);
	}

	NVT_proc_pen_wakeup_switch_entry = proc_create(PEN_WAKEUP_SWITCH, 0666, NULL, &nvt_pen_wakeup_switch_fops);
    if (NVT_proc_pen_wakeup_switch_entry == NULL) {
        NVT_ERR("create proc/%s Failed!\n", PEN_WAKEUP_SWITCH);
        return -ENOMEM;
    } else {
        NVT_ERR("create proc/%s Succeeded!\n", PEN_WAKEUP_SWITCH);
    }

	NVT_proc_pen_type = proc_create(PEN_TYPE, 0644, NULL, &nvt_pen_type_mode_fops);
	if (NVT_proc_haptics == NULL) {
		NVT_ERR("create proc/%s Failed!\n", PEN_TYPE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", PEN_TYPE);
	}
	
	NVT_proc_high_report_rate = proc_create(HIGH_REPORT_RATE, 0644, NULL, &nvt_high_report_rate_fops);
	if (NVT_proc_high_report_rate == NULL) {
		NVT_ERR("create proc/%s Failed!\n", HIGH_REPORT_RATE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", HIGH_REPORT_RATE);
	}

	NVT_proc_report_threshold = proc_create(REPORT_THRESHOLD, 0644, NULL, &nvt_report_threshold_fops);
	if (NVT_proc_report_threshold == NULL) {
		NVT_ERR("create proc/%s Failed!\n", REPORT_THRESHOLD);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", REPORT_THRESHOLD);
	}

	NVT_proc_game_edge = proc_create(GAME_EDGE, 0644, NULL, &nvt_game_edge_fops);
	if (NVT_proc_game_edge == NULL) {
		NVT_ERR("create proc/%s Failed!\n", GAME_EDGE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", GAME_EDGE);
	}

	NVT_proc_pen_attached = proc_create(PEN_ATTACHED, 0644, NULL, &nvt_pen_attached_fops);
	if (NVT_proc_pen_attached == NULL) {
		NVT_ERR("create proc/%s Failed!\n", PEN_ATTACHED);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", PEN_ATTACHED);
	}
#endif
#if NVT_REPORT_PEN_ID
	NVT_proc_get_pen_id = proc_create(NVT_GET_PEN_ID, 0444, NULL, &nvt_get_pen_id_fops);
	if (NVT_proc_get_pen_id == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_GET_PEN_ID);
		return -ENOMEM;
	}
#endif
	return 0;
}

/*******************************************************
Description:
	Novatek touchscreen extra function proc. file node
	deinitial function.

return:
	n.a.
*******************************************************/
void nvt_extra_proc_deinit(void)
{
	if (NVT_proc_fw_version_entry != NULL) {
		remove_proc_entry(NVT_FW_VERSION, NULL);
		NVT_proc_fw_version_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_FW_VERSION);
	}

	if (NVT_proc_baseline_entry != NULL) {
		remove_proc_entry(NVT_BASELINE, NULL);
		NVT_proc_baseline_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_BASELINE);
	}

	if (NVT_proc_raw_entry != NULL) {
		remove_proc_entry(NVT_RAW, NULL);
		NVT_proc_raw_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_RAW);
	}

	if (NVT_proc_diff_entry != NULL) {
		remove_proc_entry(NVT_DIFF, NULL);
		NVT_proc_diff_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_DIFF);
	}

	if (ts->pen_support) {
		if (NVT_proc_pen_diff_entry != NULL) {
			remove_proc_entry(NVT_PEN_DIFF, NULL);
			NVT_proc_pen_diff_entry = NULL;
			NVT_LOG("Removed /proc/%s\n", NVT_PEN_DIFF);
		}
	}

#if WAKEUP_GESTURE
	if (NVT_proc_gesture_mode_entry != NULL) {
		remove_proc_entry(GESTURE_MODE, NULL);
		NVT_proc_gesture_mode_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", GESTURE_MODE);
	}
#endif

#if NVT_CUST_PROC_CMD
	if (NVT_proc_golve_mode_entry != NULL) {
		remove_proc_entry(GLOVE_MODE, NULL);
		NVT_proc_golve_mode_entry = NULL;
		NVT_LOG("Removed /proc/%s \n", GLOVE_MODE);
	}

	if (NVT_proc_edge_reject_entry != NULL) {
		remove_proc_entry(PENEL_DIRECTION, NULL);
		NVT_proc_edge_reject_entry = NULL;
		NVT_LOG("Removed /proc/%s \n", PENEL_DIRECTION);
	}

	if (NVT_proc_edge_grid_zone_entry != NULL) {
		remove_proc_entry(EDGE_GRID_ZONE, NULL);
		NVT_proc_edge_grid_zone_entry = NULL;
		NVT_LOG("Removed /proc/%s \n", EDGE_GRID_ZONE);
	}

	if (NVT_proc_game_mode_entry != NULL) {
		remove_proc_entry(GAME_MODE, NULL);
		NVT_proc_game_mode_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", GAME_MODE);
	}

	if (NVT_proc_support_pen_entry != NULL) {
		remove_proc_entry(SUPPORT_PEN, NULL);
		NVT_proc_support_pen_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", SUPPORT_PEN);
	}
	if (NVT_proc_get_fw_pen_state != NULL) {
		remove_proc_entry(FW_PEN_STATE, NULL);
		NVT_proc_get_fw_pen_state = NULL;
		NVT_LOG("Removed /proc/%s\n", FW_PEN_STATE);
	}

	if (NVT_proc_haptics != NULL) {
		remove_proc_entry(HAPTICS, NULL);
		NVT_proc_haptics = NULL;
		NVT_LOG("Removed /proc/%s\n", HAPTICS);
	}
	
	if (NVT_proc_pen_wakeup != NULL) {
		remove_proc_entry(PEN_WAKEUP, NULL);
		NVT_proc_pen_wakeup = NULL;
		NVT_LOG("Removed /proc/%s\n", PEN_WAKEUP);
	}	

	if (NVT_proc_pen_wakeup_switch_entry != NULL) {
        remove_proc_entry(PEN_WAKEUP_SWITCH, NULL);
        NVT_proc_pen_wakeup_switch_entry = NULL;
        NVT_LOG("Removed /proc/%s\n", PEN_WAKEUP_SWITCH);
    }


	if (NVT_proc_pen_type != NULL) {
		remove_proc_entry(PEN_TYPE, NULL);
		NVT_proc_pen_type = NULL;
		NVT_LOG("Removed /proc/%s\n", PEN_TYPE);
	}
	
	if (NVT_proc_high_report_rate != NULL) {
		remove_proc_entry(HIGH_REPORT_RATE, NULL);
		NVT_proc_high_report_rate = NULL;
		NVT_LOG("Removed /proc/%s\n", HIGH_REPORT_RATE);
	}

	if (NVT_proc_report_threshold != NULL) {
		remove_proc_entry(REPORT_THRESHOLD, NULL);
		NVT_proc_report_threshold = NULL;
		NVT_LOG("Removed /proc/%s\n", REPORT_THRESHOLD);
	}

	if (NVT_proc_game_edge != NULL) {
		remove_proc_entry(GAME_EDGE, NULL);
		NVT_proc_game_edge = NULL;
		NVT_LOG("Removed /proc/%s\n", GAME_EDGE);
	}

	if (NVT_proc_pen_attached != NULL) {
		remove_proc_entry(PEN_ATTACHED, NULL);
		NVT_proc_pen_attached = NULL;
		NVT_LOG("Removed /proc/%s\n", PEN_ATTACHED);
	}
#endif
#if NVT_REPORT_PEN_ID
	if (NVT_proc_get_pen_id != NULL) {
		remove_proc_entry(NVT_GET_PEN_ID, NULL);
		NVT_proc_get_pen_id = NULL;
		NVT_LOG("Removed /proc/%s \n", NVT_GET_PEN_ID);
	}
#endif
}
#endif
