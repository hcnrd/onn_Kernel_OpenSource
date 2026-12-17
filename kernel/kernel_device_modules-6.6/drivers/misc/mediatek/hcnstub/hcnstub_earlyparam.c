
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include "hcnstub_earlyparam.h"

int32_t hcnstub_require_board_id(void);

struct hcnstub_earlyparam_data
{
	int32_t board_id;
	int32_t battery_id;
	bool battery_is_fastchg;
	char bootddr[64];
};
static struct hcnstub_earlyparam_data my_hcnstub_earlyparam = {
	.board_id = 0,
	.battery_id = 0,
	.battery_is_fastchg = true,
	.bootddr = "unknow",
};

/*
 * hcnstub_require_board_id - get hcn board id
 */
int32_t hcnstub_require_board_id(void)
{
	return my_hcnstub_earlyparam.board_id;
}
EXPORT_SYMBOL(hcnstub_require_board_id);

/*
 * hcnstub_require_battery_id
 */
int32_t hcnstub_require_battery_id(void)
{
	return my_hcnstub_earlyparam.battery_id;
}
EXPORT_SYMBOL(hcnstub_require_battery_id);

/*
 * hcnstub_require_battery_is_fastchg
 */
bool hcnstub_require_battery_is_fastchg(void)
{
	return my_hcnstub_earlyparam.battery_is_fastchg;
}
EXPORT_SYMBOL(hcnstub_require_battery_is_fastchg);

const char* hcnstub_require_bootddr(void)
{
	return my_hcnstub_earlyparam.bootddr;
}
EXPORT_SYMBOL(hcnstub_require_bootddr);

static char *strncpy_stop_sp(const char *src, char *dst, size_t dst_size)
{
	size_t i = 0;

	if (dst_size == 0)
		return dst;

	while (i + 1 < dst_size && src[i] != '\0' && src[i] != ' ') {
		dst[i] = src[i];
		++i;
	}
	dst[i] = '\0';

	return dst;
}

static int hcnstub_setup_cmdline(void)
{
	struct device_node * of_chosen = NULL;
	char *bootargs = NULL;
	char *str = NULL;
	int val, ret = 0;

	of_chosen = of_find_node_by_path("/chosen");
	if (of_chosen) {
		bootargs = (char *)of_get_property(of_chosen, "bootargs", NULL);
		if (!bootargs) {
			pr_err("%s: failed to get bootargs\n", __func__);
			ret = -ENODEV;
        } else {
			// Try "hcnstub:board_id="
			if ((str = strstr(bootargs, "hcnstub:board_id="))) {
				sscanf(str, "hcnstub:board_id=0x%08x", &val);
				my_hcnstub_earlyparam.board_id = val;
			}
			// Try "hcnstub:bootddr="
			if ((str = strstr(bootargs, "hcnstub:bootddr="))) {
				str += 16;
				strncpy_stop_sp(str, my_hcnstub_earlyparam.bootddr, 64);
			}
		}
	} else {
		pr_err("%s: failed to get /chosen \n", __func__);
		ret = -ENODEV;
	}

	return ret;
}

static int __init hcnstub_earlyparam_init(void)
{
	int ret = 0;

	ret = hcnstub_setup_cmdline();
	if (ret) {
		goto hcnstub_init_out;
	}

	// Setup battery data.
	if (my_hcnstub_earlyparam.board_id & HCNSTUB_BOARDID_BATZONE_VALID) {
		my_hcnstub_earlyparam.battery_id =
			(my_hcnstub_earlyparam.board_id & HCNSTUB_BOARDID_BATZONE_BIT) >> 1;

		my_hcnstub_earlyparam.battery_is_fastchg = !!my_hcnstub_earlyparam.battery_id;
	}

hcnstub_init_out:
	return 0;
}

static void __exit hcnstub_earlyparam_exit(void)
{
}

module_init(hcnstub_earlyparam_init);
module_exit(hcnstub_earlyparam_exit);

MODULE_DESCRIPTION("hcnstub bootup earlyparam solution");
MODULE_AUTHOR("hcn-drv");
MODULE_LICENSE("GPL v2");
