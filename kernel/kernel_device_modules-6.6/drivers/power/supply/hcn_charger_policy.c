// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2019 MediaTek Inc.
 */

/*
 *
 * Filename:
 * ---------
 *    mtk_basic_charger.c
 *
 * Project:
 * --------
 *   Android_Software
 *
 * Description:
 * ------------
 *   This Module defines functions of Battery charging
 *
 * Author:
 * -------
 * Wy Chuang
 *
 */
#include <linux/power_supply.h>

#include <tcpm.h>
#include "mtk_charger.h"
#include "mtk_chg_type_det.h"
#include "hcn_charger_policy.h"

#if IS_ENABLED(CONFIG_DRM_MEDIATEK_V2)
#include <mtk_disp_notify.h>
#endif
#if IS_ENABLED(CONFIG_HCNSTUB_SUPPORT)
#include <hcnstub_earlyparam.h>
#endif

// golbal struct data
static struct hcn_charger_policy local_policy = {0};
static struct hcn_charger_policy *my_policy = &local_policy;

static int __maybe_unused _uA_to_mA(int uA)
{
	if (uA == -1)
		return -1;
	else
		return uA / 1000;
}
static int __maybe_unused _mA_to_uA(int mA)
{
	if (mA == -1)
		return -1;
	else
		return mA * 1000;
}

/*
 * check_pdchg_attach - check pd charger is attached
 *
 * Return: true means pd charger is attached; false otherwise.
 */
static bool check_pdchg_attach(void)
{
	struct hcn_charger_policy *policy = my_policy;
	struct mtk_charger *info = policy->info;
	union power_supply_propval online = {0};
	bool pd_attached = false;
	int ret = 0;

	// Workaround for tcpc attach notifier solution.
	if (IS_ERR_OR_NULL(info->chg_psy)) {
		// FIXME:
		info->chg_psy = power_supply_get_by_name("primary_chg");
		if (IS_ERR_OR_NULL(info->chg_psy)) {
			chr_err("%s: get psy failed!\n", __func__);
			info->chg_psy = NULL;
			goto check_pdchg_attach_out;
		}
	}
	ret = power_supply_get_property(info->chg_psy,
			POWER_SUPPLY_PROP_ONLINE, &online);
	if (ret < 0) {
		goto check_pdchg_attach_out;
	}
	pd_attached = (online.intval > ATTACH_TYPE_PD)? true: false;

check_pdchg_attach_out:
	return pd_attached;
}

static bool lcm_is_off(void)
{
	return my_policy->lcm_off;
}

/*
 * check_hvchg_attach - check charger high voltage attached
 *
 * Return: true means high voltage charger is attached;
 * false otherwise.
 */
static bool check_hvchg_attach(void)
{
	struct hcn_charger_policy *policy = my_policy;
	int vbus = get_vbus(policy->info);
	bool hvchg_attached = false;

#define TCPM_CAP_HVCHG_THRESHOLD	(8000)  //8000mV
	if (policy->info->data.max_charger_voltage < TCPM_CAP_HVCHG_THRESHOLD) {
		goto check_hvchg_attach_out;
	}

	if (vbus > TCPM_CAP_HVCHG_THRESHOLD) {
		hvchg_attached = true;
	}

check_hvchg_attach_out:
	return hvchg_attached;
}

/*
 * charger_policy_fb_notifier_callback - drm panel event notifier callback
 */
static int charger_policy_fb_notifier_callback(struct notifier_block *self,
		unsigned long event, void *v)
{
	struct hcn_charger_policy *policy = my_policy;
	struct mtk_charger *info = policy->info;
	int *data = (int *)v;
	bool need_wakeup = false;
	bool hvchg_attached = check_hvchg_attach();

	if (event == MTK_DISP_EVENT_BLANK) {
		if (*data == MTK_DISP_BLANK_UNBLANK) {
			policy->lcm_off = false;
			need_wakeup = true;
		}
	} else if (event == MTK_DISP_EARLY_EVENT_BLANK) {
		if (*data == MTK_DISP_BLANK_POWERDOWN) {
			policy->lcm_off = true;
			need_wakeup = true;
		}
	}

	// Wakeup charger_thread immediately.
	if (need_wakeup &&
		hvchg_attached &&
		mutex_trylock(&info->charger_lock)) {
		info->algo.do_algorithm(info);
		mutex_unlock(&info->charger_lock);
	}

	return NOTIFY_OK;
}

/*
 * charger_policy_disable_chg - clear chgdev current
 */
static int charger_policy_disable_chg(struct charger_data *pdata)
{
	pdata->input_current_limit = 0;
	pdata->charging_current_limit = 0;

	return 0;
}

/*
 * charger_policy_select_tcpc_limit
 *
 * TODO:
 */
static int charger_policy_select_tcpc_limit(struct charger_data *pdata,
		struct charger_data *pdata2)
{
	struct hcn_charger_policy *policy = my_policy;
	struct charger_tcpc_data *tcpc_ddata = &policy->charger_data.tcpc_data;
	int input_current_limit_total =
		pdata->input_current_limit + pdata2->input_current_limit;

	if (check_pdchg_attach() && tcpc_ddata->mv > 0) {
		if (input_current_limit_total > _mA_to_uA(tcpc_ddata->ma)) {
			chr_err("%s: chg1:%d, chg2:%d, pd_limit:%d\n", __func__,
					_uA_to_mA(pdata->input_current_limit),
					_uA_to_mA(pdata2->input_current_limit),
					tcpc_ddata->ma);
			if (pdata->input_current_limit >= _mA_to_uA(tcpc_ddata->ma)) {
				pdata->input_current_limit = _mA_to_uA(tcpc_ddata->ma);
				charger_policy_disable_chg(pdata2);
			} else {
				pdata2->input_current_limit =
					_mA_to_uA(tcpc_ddata->ma) - pdata->input_current_limit;
			}
		}
	}

	return 0;
}

/*
 * charger_policy_tcpc_notifier_call - tcpc event notifier callback
 */
static int charger_policy_tcpc_notifier_call(struct notifier_block *pnb,
		unsigned long event, void *data)
{
	struct tcp_notify *noti = data;
	struct hcn_charger_policy *policy = my_policy;
	struct charger_tcpc_data *tcpc_ddata = &policy->charger_data.tcpc_data;

	switch (event) {
		case TCP_NOTIFY_TYPEC_STATE:
			if ((noti->typec_state.old_state == TYPEC_ATTACHED_SNK ||
				noti->typec_state.old_state == TYPEC_ATTACHED_CUSTOM_SRC ||
				noti->typec_state.old_state == TYPEC_ATTACHED_NORP_SRC ||
				noti->typec_state.old_state == TYPEC_ATTACHED_AUDIO)
				&& noti->typec_state.new_state == TYPEC_UNATTACHED) {
				tcpc_ddata->mv = 0;
				tcpc_ddata->ma = 0;
			}
			break;
		case TCP_NOTIFY_SINK_VBUS:
			tcpc_ddata->mv = noti->vbus_state.mv;
			tcpc_ddata->ma = noti->vbus_state.ma;
			chr_info("%s: cap:%dmV@%dmA\n", __func__,
					tcpc_ddata->mv, tcpc_ddata->ma);
			break;
		default:
			break;
	}

	return NOTIFY_OK;
}

static void charger_policy_late_setup(struct work_struct *work)
{
	struct hcn_charger_policy *policy = my_policy;
	struct charger_tcpc_data *tcpc_ddata = &policy->charger_data.tcpc_data;
	int ret = 0;

	// use fb_notifier to dynamic adjuesting charging current.
	policy->lcm_off = false;
	policy->fb_notifier.notifier_call = charger_policy_fb_notifier_callback;
	if (mtk_disp_notifier_register("chg", &policy->fb_notifier)) {
		chr_err("%s: register fb_notifier fail!!\n", __func__);
	}

	// register tcpc evt
	tcpc_ddata->tcpc_dev = tcpc_dev_get_by_name("type_c_port0");
	if (tcpc_ddata->tcpc_dev) {
		tcpc_ddata->pd_nb.notifier_call = charger_policy_tcpc_notifier_call;
		ret = register_tcp_dev_notifier(tcpc_ddata->tcpc_dev, &tcpc_ddata->pd_nb,
			TCP_NOTIFY_TYPE_USB | TCP_NOTIFY_TYPE_VBUS | TCP_NOTIFY_TYPE_MISC);
		if (ret < 0) {
			chr_err("%s, register_tcpc_dev_notifier failed!\n", __func__);
		} else {
		    chr_info("%s, init tcpc_evt success!\n", __func__);
		}
	} else {
		chr_err("%s, get_tcpc_dev failed!\n", __func__);
	}
}

/*
 * hcn_charger_plug_out
 */
int hcn_charger_plug_out(void)
{
	struct hcn_charger_policy *policy = my_policy;
	int ret = 0;

	policy->vbus_uvp_check_cnt = 0;
	policy->vbus_uvp_tripped = false;

	return ret;
}

/*
 * hcn_charger_do_policy
 */
int hcn_charger_do_policy(struct mtk_charger *info)
{
	struct hcn_charger_policy *policy = my_policy;
	struct hcn_charger_data *ddata = &my_policy->charger_data;
	struct charger_data *pdata, *pdata2;
	bool enable_dualchg = false;
	bool hvchg_attached = check_hvchg_attach();
	int ret = 0;
	int vbus = get_vbus(info);

	pdata = &info->chg_data[CHG1_SETTING];
	pdata2 = &info->chg_data[CHG2_SETTING];

	// Enable dual-charger with USB_CDP/USB_DCP.
	if (info->chr_type == POWER_SUPPLY_TYPE_USB_CDP ||
		info->chr_type == POWER_SUPPLY_TYPE_USB_DCP) {
		if (info->config == DUAL_CHARGERS_IN_PARALLEL && info->chg2_dev) {
			enable_dualchg = true;
		}

		// Check battery/board support fast charge.
		if (!policy->fast_charge_en) {
			enable_dualchg = false;
		}

		/* Check vbus under voltage during vbus_uvp_check_cnt*10s loop cycle. */
		if (policy->vbus_uvp_tripped) {
			pdata->input_current_limit = min(pdata->input_current_limit,
					_mA_to_uA(ddata->vbus_uvp_current));
			goto hcn_charger_do_policy_out;
		} else if (vbus < ddata->vbus_uvp_vol) {
			chr_err("[hcn-drv] vbus=%d, check_cnt=%d!\n", vbus, policy->vbus_uvp_check_cnt);
			if (policy->vbus_uvp_check_cnt++ >= 1) {
				chr_err("[hcn-drv] vbus has tripped uvp!\n");
				policy->vbus_uvp_tripped = true;
				pdata->input_current_limit = min(pdata->input_current_limit,
						_mA_to_uA(ddata->vbus_uvp_current));
				goto hcn_charger_do_policy_out;
			}
		} else {
			// Clear vbus_uvp_check_cnt val.
			policy->vbus_uvp_check_cnt = 0;
			policy->vbus_uvp_tripped = false;
		}

		// When uisoc exceeds dual_charger_stop_soc,
		// we only enable primary_chg to perform Trickle-Charge.
		if (get_uisoc(info) >= ddata->dual_charger_stop_soc) {
			enable_dualchg = false;
		}

		// Single charger on going.
		if (info->config == SINGLE_CHARGER || !enable_dualchg) {
			// High voltage charger policy.
			if (hvchg_attached) {
				pdata->input_current_limit = ddata->sc_input_current;
				pdata->charging_current_limit = ddata->sc_charger_current;
			}
			charger_policy_disable_chg(pdata2);
		// Dual charger on going.
		} else if (info->config == DUAL_CHARGERS_IN_PARALLEL && enable_dualchg) {
			pdata2->thermal_input_current_limit = pdata->thermal_input_current_limit;
			pdata2->thermal_charging_current_limit = pdata->thermal_charging_current_limit;

			pdata->input_current_limit = ddata->chg1_input_current;
			pdata2->input_current_limit = ddata->chg2_input_current;
			pdata->charging_current_limit = ddata->chg1_charger_current;
			pdata2->charging_current_limit = ddata->chg2_charger_current;
			// High voltage charger policy.
			if (hvchg_attached && lcm_is_off()) {
				pdata->charging_current_limit = ddata->chg1_charger_current_blank;
				pdata2->charging_current_limit = ddata->chg2_charger_current_blank;
			}
		}

		// tcpc cap limit.
		charger_policy_select_tcpc_limit(pdata, pdata2);

		chr_err("[hcn-drv] hvchg:%d vbus_uvp:%d chg1:%d,%d chg2:%d,%d\n",
				hvchg_attached, policy->vbus_uvp_tripped,
				_uA_to_mA(pdata->input_current_limit),
				_uA_to_mA(pdata->charging_current_limit),
				_uA_to_mA(pdata2->input_current_limit),
				_uA_to_mA(pdata2->charging_current_limit));
	} else {
		charger_policy_disable_chg(pdata2);
	}

hcn_charger_do_policy_out:
	return ret;
}

int hcn_charger_policy_setup(struct mtk_charger *info)
{
	int ret = 0;
	u32 val = 0;
	struct device_node *np = info->pdev->dev.of_node;
	struct charger_data *pdata = &info->chg_data[CHG1_SETTING];
	struct hcn_charger_policy *policy = my_policy;
	struct hcn_charger_data *ddata = &my_policy->charger_data;

	policy->info = info;

	if (of_property_read_u32(np, "sc_input_current", &val) >= 0) {
		ddata->sc_input_current = val;
	} else {
		ddata->sc_input_current = _mA_to_uA(1000);
	}
	if (of_property_read_u32(np, "sc_charger_current", &val) >= 0) {
		ddata->sc_charger_current = val;
	} else {
		ddata->sc_charger_current = _mA_to_uA(2000);
	}

	if (of_property_read_u32(np, "dual_charger_stop_soc", &val) >= 0) {
		ddata->dual_charger_stop_soc = val;
	} else {
		ddata->dual_charger_stop_soc = 95;
	}
	if (of_property_read_u32(np, "chg1_input_current", &val) >= 0) {
		ddata->chg1_input_current = val;
	} else {
		ddata->chg1_input_current = pdata->input_current_limit / 2;
	}
	if (of_property_read_u32(np, "chg2_input_current", &val) >= 0) {
		ddata->chg2_input_current = val;
	} else {
		ddata->chg2_input_current = pdata->input_current_limit / 2;
	}
	if (of_property_read_u32(np, "chg1_charger_current", &val) >= 0) {
		ddata->chg1_charger_current = val;
	} else {
		ddata->chg1_charger_current = pdata->charging_current_limit / 2;
	}
	if (of_property_read_u32(np, "chg2_charger_current", &val) >= 0) {
		ddata->chg2_charger_current = val;
	} else {
		ddata->chg2_charger_current = pdata->charging_current_limit / 2;
	}
	if (of_property_read_u32(np, "chg1_charger_current_blank", &val) >= 0) {
		ddata->chg1_charger_current_blank = val;
	} else {
		ddata->chg1_charger_current_blank = pdata->charging_current_limit;
	}
	if (of_property_read_u32(np, "chg2_charger_current_blank", &val) >= 0) {
		ddata->chg2_charger_current_blank = val;
	} else {
		ddata->chg2_charger_current_blank = pdata->charging_current_limit;
	}
	if (of_property_read_u32(np, "vbus_uvp_vol", &val) >= 0) {
		ddata->vbus_uvp_vol = val;
	} else {
		ddata->vbus_uvp_vol = 4500; //4500mV
	}
	if (of_property_read_u32(np, "vbus_uvp_current", &val) >= 0) {
		ddata->vbus_uvp_current = val;
	} else {
		ddata->vbus_uvp_current = 800; //800mA
	}

#if IS_ENABLED(CONFIG_HCNSTUB_SUPPORT)
	policy->fast_charge_en = hcnstub_require_battery_is_fastchg();
#else
	policy->fast_charge_en = true;
#endif

	chr_err("%s: chg1:%d,%d,%d\n", __func__,
			ddata->chg1_input_current,
			ddata->chg1_charger_current,
			ddata->chg1_charger_current_blank);
	chr_err("%s: chg2:%d,%d,%d\n", __func__,
			ddata->chg2_input_current,
			ddata->chg2_charger_current,
			ddata->chg2_charger_current_blank);
	chr_err("%s: vbus_uvp_vol=%d, vbus_uvp_current=%d\n",
			__func__, ddata->vbus_uvp_vol, ddata->vbus_uvp_current);

	INIT_DELAYED_WORK(&policy->dwork, charger_policy_late_setup);
	schedule_delayed_work(&policy->dwork, msecs_to_jiffies(1000));

	return ret;
}
