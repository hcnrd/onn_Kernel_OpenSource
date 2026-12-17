#include <linux/string.h>
#include <linux/wait.h>
#include <linux/platform_device.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/kthread.h>
#include <linux/gpio.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>

#ifdef CONFIG_OF
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/of_gpio.h>
#include <linux/regulator/consumer.h>
#include <linux/pinctrl/consumer.h>
#include <linux/clk.h>
#endif

static DECLARE_WAIT_QUEUE_HEAD(waiter);
struct hall_desc {
    bool update;
    int cur_state;
    int gpio;
    int irq;
    struct input_dev *input_dev;
    struct pinctrl *pinctrl;
    struct pinctrl_state *eint_as_int;
    struct task_struct *thread;
};
static struct hall_desc my_hall = {0x0};
static struct hall_desc *ptr_my_hall = &my_hall;

static const struct of_device_id hall_of_ids[] = {
    {.compatible = "mediatek,hall_common",},
    {}
};

static int hall_event_handler_POLL(void *unused)
{
    pr_info("%s: Enter!\n", __func__);

    do {
        int new_state = 0;

        wait_event_interruptible_timeout(waiter, ptr_my_hall->update,
                msecs_to_jiffies(500));
        ptr_my_hall->update = false;
        new_state = gpio_get_value(ptr_my_hall->gpio);

        // If hall-sensor has changed and update!
        if (new_state != ptr_my_hall->cur_state) {
            pr_info("cur_state:%d, new_state:%d\n",
                ptr_my_hall->cur_state, new_state);
            ptr_my_hall->cur_state = new_state;

            if (ptr_my_hall->cur_state == 1) {
                pr_notice("hall open\n");
                input_report_key(ptr_my_hall->input_dev, KEY_WAKEUP, 1);
                input_report_key(ptr_my_hall->input_dev, KEY_WAKEUP, 0);
                input_sync(ptr_my_hall->input_dev);
            } else {
                pr_notice("hall close\n");
                input_report_key(ptr_my_hall->input_dev, KEY_SLEEP, 1);
                input_report_key(ptr_my_hall->input_dev, KEY_SLEEP, 0);
                input_sync(ptr_my_hall->input_dev);
            }
        }
    } while (!kthread_should_stop());

    return 0;
}

static irqreturn_t hall_interrupt_handler(int irq, void *dev_id)
{
    pr_notice("hall interrupt has been triggered\n");

    ptr_my_hall->update = true;
    wake_up_interruptible(&waiter);

    return IRQ_HANDLED;
}

static int hall_event_handler(void *unused)
{
    pr_info("%s: Enter!\n", __func__);

    do {
        wait_event_interruptible(waiter, ptr_my_hall->update);
        ptr_my_hall->update = false;

        if (gpio_get_value(ptr_my_hall->gpio) == 1) {
            pr_notice("hall open\n");
            input_report_key(ptr_my_hall->input_dev, KEY_WAKEUP, 1);
            input_report_key(ptr_my_hall->input_dev, KEY_WAKEUP, 0);
            input_sync(ptr_my_hall->input_dev);
        } else {
            pr_notice("hall close\n");
            input_report_key(ptr_my_hall->input_dev, KEY_SLEEP, 1);
            input_report_key(ptr_my_hall->input_dev, KEY_SLEEP, 0);
            input_sync(ptr_my_hall->input_dev);
        }
    } while (!kthread_should_stop());

    return 0;
}

static int hall_get_dts_info(struct device *dev)
{
    int ret;
    struct device_node *node = NULL;

    pr_info("%s: Enter!\n", __func__);

    ptr_my_hall->pinctrl = devm_pinctrl_get(dev);
    if (IS_ERR(ptr_my_hall->pinctrl)) {
        ret = PTR_ERR(ptr_my_hall->pinctrl);
        pr_err("Cannot find hall pinctrl!\n");
        return ret;
    }

    ptr_my_hall->eint_as_int = pinctrl_lookup_state(ptr_my_hall->pinctrl, "state_eint_as_int");
    if (IS_ERR(ptr_my_hall->eint_as_int)) {
        ret = PTR_ERR(ptr_my_hall->eint_as_int);
        pr_err("Cannot find hall pinctrl state_eint_as_int!\n");
        return ret;
    }

    pinctrl_select_state(ptr_my_hall->pinctrl, ptr_my_hall->eint_as_int);

    node = of_find_compatible_node(NULL, NULL, "mediatek,hall_common");
    if (!node) {
        pr_err("Can not find hall device node!");
        return -ENXIO;
    }

    ptr_my_hall->gpio = of_get_named_gpio(node, "eint-gpio", 0);
    ptr_my_hall->irq = gpio_to_irq(ptr_my_hall->gpio);
    ret = gpio_request_one(ptr_my_hall->gpio, GPIOF_IN, "eint-gpio");
    if (ret < 0) {
        ptr_my_hall->gpio = -1;
        pr_err("Unable to request gpio eint_pin\n");
        return ret;
    }
    disable_irq(ptr_my_hall->irq);

    pr_info("hall_irq = %d, eint_gpio_num = %d\n", ptr_my_hall->irq, ptr_my_hall->gpio);

    return 0;
}

static int hall_probe(struct platform_device *pdev)
{
    int ret;
    struct device *dev = &pdev->dev;
    //struct device_node *node = dev->of_node;

    pr_info("%s: Enter!\n", __func__);

    /* register input event */
    ptr_my_hall->input_dev = input_allocate_device();
    ptr_my_hall->input_dev->name = "Hall";
    set_bit(EV_KEY, ptr_my_hall->input_dev->evbit);
    set_bit(EV_SYN, ptr_my_hall->input_dev->evbit);
    set_bit(KEY_SLEEP, ptr_my_hall->input_dev->keybit);
    set_bit(KEY_WAKEUP, ptr_my_hall->input_dev->keybit);
    if (input_register_device(ptr_my_hall->input_dev)) {
        pr_err("input_register_device failed.(hall)\n");
        return -ENOMEM;
    }

    /* get dts info */
    //ret = hall_get_dts_info(dev, node);
    ret = hall_get_dts_info(dev);
    if (ret < 0) {
        input_unregister_device(ptr_my_hall->input_dev);
        return ret;
    }
    ptr_my_hall->update = false;
    ptr_my_hall->cur_state = 1;

    /* register interrupt */
    if (ptr_my_hall->irq <= 0) {
        pr_err("Unable to parse irq, use polling mode.\n");
        ptr_my_hall->thread = kthread_run(hall_event_handler_POLL, 0, "Hall-Poll");
        if (IS_ERR(ptr_my_hall->thread)) {
            ret = PTR_ERR(ptr_my_hall->thread);
            pr_err("failed to create kernel thread: %d\n", ret);
            return ret;
        }
    } else {
        ret = request_irq(ptr_my_hall->irq, (irq_handler_t)hall_interrupt_handler,
                IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING | IRQF_ONESHOT, "Hall", NULL);
        if (ret > 0) {
            pr_err("hall request_irq IRQ LINE NOT AVAILABLE!.");
            return -1;
        }

        ptr_my_hall->thread = kthread_run(hall_event_handler, 0, "Hall-IRQ");
        if (IS_ERR(ptr_my_hall->thread)) {
            ret = PTR_ERR(ptr_my_hall->thread);
            pr_err("failed to create kernel thread: %d\n", ret);
            return ret;
        }
        enable_irq_wake(ptr_my_hall->irq);
    }

    return 0;
}

static int hall_suspend(struct device *dev)
{
    dev_dbg(dev, "%s\n", __func__);

    return 0;
}

static int hall_resume(struct device *dev)
{
    dev_dbg(dev, "%s\n", __func__);

    return 0;
}

static SIMPLE_DEV_PM_OPS(hall_pm_ops, hall_suspend, hall_resume);
static struct platform_driver hall_driver = {
    .probe = hall_probe,
    .driver = {
        .name = "hall",
        .owner = THIS_MODULE,
#ifdef CONFIG_OF
        .of_match_table = of_match_ptr(hall_of_ids),
#endif
        .pm = &hall_pm_ops,
    },
};

module_platform_driver(hall_driver);

MODULE_AUTHOR("hcn-drv team");
MODULE_DESCRIPTION("hcn hall sensor Driver");
MODULE_LICENSE("GPL");


