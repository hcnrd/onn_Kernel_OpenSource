#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/regmap.h>
#ifdef CONFIG_OF
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#endif

static struct regmap *regmap;
enum {
    VOP_VOL_REG = 0x0,
    VON_VOL_REG = 0x1,
    DIS_REG = 0x3,
    CON_REG = 0xff,
};
static bool lp62701_readable_reg(struct device *dev, unsigned int reg)
{
    switch (reg) {
        case VOP_VOL_REG:
        case VON_VOL_REG:
        case DIS_REG:
        case CON_REG:
            return true;

        default:
            return false;
    }
}
static bool lp62701_writeable_reg(struct device *dev, unsigned int reg)
{
    switch (reg) {
        case VOP_VOL_REG:
        case VON_VOL_REG:
        case DIS_REG:
            return true;

        default:
            return false;
    }
}

static const struct regmap_config lp62701_i2c_config = {
    .val_bits = 8,
    .reg_bits = 8,
    .max_register = 0xff,
    .readable_reg = lp62701_readable_reg,
    .writeable_reg = lp62701_writeable_reg,
};

static int lp62701_check_is_alive(struct i2c_client *client)
{
    int retry_times = 3;
    char wbuf[1] = {CON_REG};
    char rbuf[1] = {};
    int i, ret;
    struct i2c_msg msg[2] = {
        {
            .addr = client->addr,
            .flags = 0,
            .len = 1,
            .buf = wbuf,
        },
        {
            .addr = client->addr,
            .flags = I2C_M_RD,
            .len = 1,
            .buf = rbuf,
        },
    };

    for (i = 0; i < retry_times; i++) {
        ret = i2c_transfer(client->adapter, msg, 2);

        if (ret == 2) {
            break;
        }

        ret = -ENODEV;
    }

    return ret;
}

static int lp62701_probe(struct i2c_client *client)
{
    if (lp62701_check_is_alive(client) <= 0) {
        pr_err("[hcn-drv]%s() lp62701_check_is_alive failed!\n", __func__);
        return -ENODEV;
    }

    regmap = devm_regmap_init_i2c(client, &lp62701_i2c_config);

    if (IS_ERR(regmap)) {
        pr_err("[hcn-drv]%s() regmap_init failed!\n", __func__);
        return PTR_ERR(regmap);
    }

    pr_info("%s enter and exit\n", __func__);
    return 0;
}

const struct of_device_id lp62701_of_match[] = {
    { .compatible = "gateic,lp62701" },
    {},
};
MODULE_DEVICE_TABLE(of, lp62701_of_match);

static struct i2c_driver lp62701_driver = {
    .driver = {
        .name           = "lp62701_driver",
        .owner          = THIS_MODULE,
        .of_match_table = lp62701_of_match,
    },
    .probe              = lp62701_probe,
};

module_i2c_driver(lp62701_driver);

MODULE_AUTHOR("hcn-drv team");
MODULE_DESCRIPTION("LCD Panel GateIC LP62701 Driver");
MODULE_LICENSE("GPL v2");

