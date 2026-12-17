#ifndef _HCN_CHARGER_POLICY_H_
#define _HCN_CHARGER_POLICY_H_

struct charger_tcpc_data {
    struct tcpc_device *tcpc_dev;
    struct notifier_block pd_nb;
    int32_t mv;
    int32_t ma;
};

/*
 * struct hcn_charger_data
 *
 * @sc_input_current:
 * @sc_charger_current:
 * @chg1_input_current:
 * @chg2_input_current:
 * @chg1_charger_current:
 * @chg2_charger_current:
 * @chg1_charger_current_blank:
 * @chg2_charger_current_blank:
 * @lcm_off:
 * @support_fastchg:
 *
 */
struct hcn_charger_data {
	/* tcpc */
	struct charger_tcpc_data tcpc_data;

	/* single charger */
    int sc_input_current;
    int sc_charger_current;

	/* dual charger */
    int chg1_input_current;
    int chg2_input_current;
    int chg1_charger_current;
    int chg2_charger_current;
    int chg1_charger_current_blank;
    int chg2_charger_current_blank;
    int dual_charger_stop_soc;

	int vbus_uvp_vol;
	int vbus_uvp_current;
};

/*
 * struct hcn_chargers_policy
 *
 * @info: Pointer to struct mtk_charger object
 * @chgdet_psy: Pointer to psy is used to acquire chg_type
 * @fb_notifier: Drm panel notifier
 * @dwork: delayed work struct
 * @charger_data:
 *
 * @lcm_off:
 * @fast_charge_en:
 * @vbus_uvp_tripped:
 */
struct hcn_charger_policy {
    struct mtk_charger *info;
    struct power_supply *chgdet_psy;
    struct notifier_block fb_notifier;
    struct delayed_work dwork;
	struct hcn_charger_data charger_data;
	/* charger policy status */
    bool lcm_off;
    bool fast_charge_en;
	bool vbus_uvp_tripped; 
	int vbus_uvp_check_cnt;
};

extern int hcn_charger_plug_out(void);
extern int hcn_charger_do_policy(struct mtk_charger *info);
extern int hcn_charger_policy_setup(struct mtk_charger *info);

#endif
