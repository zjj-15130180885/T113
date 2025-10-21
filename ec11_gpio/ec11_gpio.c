#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/sched.h>
#include <linux/pm.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/input.h>
#include <linux/gpio.h>
#include <linux/spinlock.h>

#include <linux/of_device.h>
extern int read_rjgt102(void);
struct gpio_ec11_t {
	struct device *dev;
	struct gpio_desc *a_port_gpio;
	struct gpio_desc *b_port_gpio;
	struct gpio_desc *key_enter_port;
	struct input_dev *input;
};

static const struct of_device_id gpio_ec11_of_match[] = {
	{ .compatible = "gpio-ec11", },
	{ },
};
MODULE_DEVICE_TABLE(of, gpio_ec11_of_match);

static int init_gpio(struct gpio_ec11_t *data)
{
	struct device *dev = data->dev;
	int ret  = 0;

	data->a_port_gpio = devm_gpiod_get_optional(dev, "a_port", GPIOD_IN);
	if (IS_ERR(data->a_port_gpio)) {
		ret = PTR_ERR(data->a_port_gpio);
		if (ret != -EPROBE_DEFER)
			dev_dbg(dev, "Failed to get a_port GPIO: %d\n",	ret);
		return ret;
	}

	data->b_port_gpio = devm_gpiod_get_optional(dev, "b_port", GPIOD_IN);
	if (IS_ERR(data->b_port_gpio)) {
		ret = PTR_ERR(data->b_port_gpio);
		if (ret != -EPROBE_DEFER)
			dev_dbg(dev, "Failed to get b_port GPIO: %d\n",	ret);
		return ret;
	}

	data->key_enter_port = devm_gpiod_get_optional(dev, "enter_port", GPIOD_IN);
	if (IS_ERR(data->key_enter_port)) {
		ret = PTR_ERR(data->key_enter_port);
		if (ret != -EPROBE_DEFER)
			dev_dbg(dev, "Failed to get key_enter_port GPIO: %d\n",	ret);
		return ret;
	}

	return 0;
}

static irqreturn_t gpio_ec11_irq_handler(int irq, void *dev_id)
{
	struct gpio_ec11_t *ddata = dev_id;
	static unsigned char a_flag = 0, b_flag = 0;
	unsigned char a_port_status = 0, b_port_status = 0, key_enter_status = 0;

	if (irq == gpiod_to_irq(ddata->a_port_gpio)) {
		a_port_status = gpiod_get_value(ddata->a_port_gpio);
		b_port_status = gpiod_get_value(ddata->b_port_gpio);

		if (a_port_status != b_port_status) {
			a_flag = !a_flag;
			input_report_key(ddata->input, KEY_UP, a_flag);
			input_sync(ddata->input);
		} 
		if (a_port_status == b_port_status) {
			b_flag = !b_flag;
			input_report_key(ddata->input, KEY_DOWN, b_flag);
			input_sync(ddata->input);
		}
	}

	if (irq == gpiod_to_irq(ddata->key_enter_port)) {
		key_enter_status = gpiod_get_value(ddata->key_enter_port);
		input_report_key(ddata->input, KEY_ENTER, key_enter_status);
		input_sync(ddata->input);
		//printk("******KEY Down******\n");
	}
	

	return IRQ_HANDLED;
}

static int gpio_ec11_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct gpio_ec11_t *ddata;
	struct input_dev *input;
	int ret = 0;
#if 0	
	ret =read_rjgt102();
	if (ret == 0)
	{
		printk("ec11_gpio driver Verification passed\n");
	}
	else
	{
		printk("ec11_gpio driver Verification error\n");
		return 0;

	}
#endif
	ddata = devm_kzalloc(dev, sizeof(struct gpio_ec11_t), GFP_KERNEL);
	if (!ddata) {
		dev_err(dev, "failed to allocate state\n");
		return -ENOMEM;
	}
	ddata->dev = dev;

	init_gpio(ddata);

	ret = gpiod_direction_input(ddata->a_port_gpio);
	if (ret)
		return ret;

	ret = gpiod_direction_input(ddata->b_port_gpio);
	if (ret)
		return ret;

	input = devm_input_allocate_device(dev);
	if (!input) {
		dev_err(dev, "failed to allocate input device\n");
		return -ENOMEM;
	}

	input->name = "EC11 GPIO";
	input->phys = "gpio-keys/input";
	input->dev.parent = dev;

	input_set_capability(input, EV_KEY, KEY_UP);
	input_set_capability(input, EV_KEY, KEY_DOWN);
	input_set_capability(input, EV_KEY, KEY_ENTER);

	ddata->input = input;

	ret = input_register_device(ddata->input);
	if (ret) {
		dev_err(dev, "Unable to register input device, error: %d\n",
			ret);
		return ret;
	}

	ret = devm_request_threaded_irq(dev, gpiod_to_irq(ddata->a_port_gpio),
					 NULL, gpio_ec11_irq_handler,
					 IRQ_TYPE_EDGE_BOTH | IRQF_ONESHOT, "ec11_a_irq", ddata);
	if (ret) {
		dev_err(dev, "request a_port failed: %d\n", ret);
		return ret;
	}

	ret = devm_request_threaded_irq(dev, gpiod_to_irq(ddata->key_enter_port),
					 NULL, gpio_ec11_irq_handler,
					 IRQ_TYPE_EDGE_BOTH | IRQF_ONESHOT, "ec11_enter_irq", ddata);
	if (ret) {
		dev_err(dev, "request enter_port failed: %d\n", ret);
		return ret;
	}	

	

	return 0;
}

static struct platform_driver gpio_ec11_device_driver = {
	.probe		= gpio_ec11_probe,
	//.shutdown	= gpio_keys_shutdown,
	.driver		= {
		.name	= "gpio-ec11",
		// .pm	= &gpio_keys_pm_ops,
		.of_match_table = gpio_ec11_of_match,
		// .dev_groups	= gpio_keys_groups,
	}
};

static int __init gpio_ec11_init(void)
{
	return platform_driver_register(&gpio_ec11_device_driver);
}

static void __exit gpio_ec11_exit(void)
{
	platform_driver_unregister(&gpio_ec11_device_driver);
}

module_init(gpio_ec11_init); 
module_exit(gpio_ec11_exit); 

MODULE_LICENSE("GPL");
MODULE_AUTHOR("farsight <liuzh_yf@hqyj.com>");
MODULE_DESCRIPTION("gpio ec11 driver for t113.");




