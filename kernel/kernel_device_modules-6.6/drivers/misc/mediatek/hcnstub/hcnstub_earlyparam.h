#ifndef __HCNSTUB_EARLYPARAM_H_
#define __HCNSTUB_EARLYPARAM_H_

#include <linux/types.h>
#include <linux/version.h>
#include <linux/device.h>
#include <linux/of.h>
#include <linux/of_device.h>

#define HCNSTUB_BOARDID_BATZONE_SHIFT   0
#define HCNSTUB_BOARDID_BATZONE_VALID   (0x1 << HCNSTUB_BOARDID_BATZONE_SHIFT)
#define HCNSTUB_BOARDID_BATZONE_BIT     (0x2 << HCNSTUB_BOARDID_BATZONE_SHIFT)
#define HCNSTUB_BOARDID_BATZONE_MASK    (0x3 << HCNSTUB_BOARDID_BATZONE_SHIFT)

extern int32_t hcnstub_require_board_id(void);
extern int32_t hcnstub_require_battery_id(void);
extern bool hcnstub_require_battery_is_fastchg(void);
extern const char* hcnstub_require_bootddr(void);

#endif
