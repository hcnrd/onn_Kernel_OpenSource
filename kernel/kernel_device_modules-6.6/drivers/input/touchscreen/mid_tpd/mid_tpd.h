#ifndef __MID_TPD_H
#define __MID_TPD_H

extern void mid_tpd_rotate_90(int *x, int *y, int xmax, int ymax);
extern void mid_tpd_rotate_180(int *x, int *y, int xmax, int ymax);
extern void mid_tpd_rotate_270(int *x, int *y, int xmax, int ymax);

extern struct device_node *mid_tpd_get_panel_np(struct device_node *np);

extern int mid_tpd_check_panel(struct device_node *np);

extern int mid_tpd_set_smwp_en(int en);
extern bool mid_tpd_get_smwp_en(void);

#endif
