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

#include <linux/regulator/consumer.h>
#include <linux/acpi.h>

struct board_power_t {
	struct device *dev;
	struct gpio_desc *power_gpio;
	struct regulator *vcc5v;
	struct regulator *power_4g;
	struct regulator *speaker_enable;
};

static unsigned long first_time;
extern int read_rjgt102(void);
int major = 0;
struct class* cls_create;
struct device* dev_create;
struct board_power_t *global_data;
#define DEVCNAME "board_power"

#define SOC_PWR_GPIO_ENABLE _IOW('A', 1, int)
#define SOC_PWR_GPIO_DISABLE _IOW('A', 0, int)
#define PWREN_4G_ENABLE _IOW('B', 1, int)
#define PWREN_4G_DISABLE _IOW('B', 0, int)
#define LCD_PWM_ENABLE _IOW('C', 1, int)
#define LCD_PWM_DISABLE _IOW('C', 0, int)
#define HP_PWREN_ENABLE _IOW('D', 1, int)
#define HP_PWREN_DISABLE _IOW('D', 0, int)

// extern void sunxi_lcd_backlight_enable(u32 screen_id);
extern s32 sunxi_lcd_pwm_enable(u32 screen_id);
// extern void sunxi_lcd_tcon_enable(u32 screen_id);
// extern s32 sunxi_lcd_pin_cfg(u32 screen_id, u32 bon);
// extern void sunxi_lcd_power_enable(u32 screen_id, u32 pwr_id);

// extern void sunxi_lcd_backlight_disable(u32 screen_id);
extern s32 sunxi_lcd_pwm_disable(u32 screen_id);
// extern void sunxi_lcd_tcon_disable(u32 screen_id);
// extern s32 sunxi_lcd_pin_cfg(u32 screen_id, u32 bon);
// extern void sunxi_lcd_power_disable(u32 screen_id, u32 pwr_id);

static const struct of_device_id board_power_of_match[] = {
	{ .compatible = "board-power", },
	{ },
};
MODULE_DEVICE_TABLE(of, board_power_of_match);

static int init_gpio(struct board_power_t *data)
{
	struct device *dev = data->dev;
	int ret  = 0;

	data->vcc5v = devm_regulator_get(dev, "vcc5v");
	if (IS_ERR(data->vcc5v)) {
		ret = PTR_ERR(data->vcc5v);
		if (ret != -EPROBE_DEFER)
			dev_err(dev, "Failed to get vcc5v regulator: %d\n", ret);

		return ret;
	}

	data->power_4g = devm_regulator_get(dev, "4g_module");
	if (IS_ERR(data->power_4g)) {
		ret = PTR_ERR(data->power_4g);
		if (ret != -EPROBE_DEFER)
			dev_err(dev, "Failed to get 4g_module regulator: %d\n", ret);

		return ret;
	}

	data->speaker_enable = devm_regulator_get(dev, "speaker_enable");
	if (IS_ERR(data->speaker_enable)) {
		ret = PTR_ERR(data->speaker_enable);
		if (ret != -EPROBE_DEFER)
			dev_err(dev, "Failed to get speaker_enable regulator: %d\n", ret);

		return ret;
	}

	ret = regulator_enable(data->vcc5v);
	if (ret) {
		dev_err(dev, "Failed to enable vcc5v regulator: %d\n", ret);
		return ret;
	}

	ret = regulator_enable(data->power_4g);
	if (ret) {
		dev_err(dev, "Failed to enable power_4g regulator: %d\n", ret);
		return ret;
	}

	ret = regulator_enable(data->speaker_enable);
	if (ret) {
		dev_err(dev, "Failed to enable speaker_enable regulator: %d\n", ret);
		return ret;
	}

	data->power_gpio = devm_gpiod_get_optional(dev, "power", GPIOD_IN);
	if (IS_ERR(data->power_gpio)) {
		ret = PTR_ERR(data->power_gpio);
		if (ret != -EPROBE_DEFER)
			dev_dbg(dev, "Failed to get power_gpio GPIO: %d\n",	ret);
		return ret;
	}

	return 0;
}

static irqreturn_t board_power_irq_handler(int irq, void *dev_id)
{
	struct board_power_t *ddata = dev_id;
	static unsigned char power_gpio_flag = 0;
	int data_retention  = 0;

	if (gpiod_get_value(ddata->power_gpio) == 1) {
		first_time = jiffies;
	} else {
		data_retention = jiffies_to_msecs(jiffies - first_time);
		if (data_retention > 2000) {
			regulator_disable(ddata->vcc5v);
			regulator_disable(ddata->power_4g);
			regulator_disable(ddata->speaker_enable);
			printk("****long down****\n");
		} else {
			if (power_gpio_flag != 0) {
				// sunxi_lcd_power_enable(0, 0);
				// sunxi_lcd_pin_cfg(0, 1);

				// sunxi_lcd_tcon_enable(0);

				sunxi_lcd_pwm_enable(0);
				// sunxi_lcd_backlight_enable(0);		
			} else {
				// sunxi_lcd_backlight_disable(0);
				sunxi_lcd_pwm_disable(0);

				// sunxi_lcd_tcon_disable(0);

				// sunxi_lcd_pin_cfg(0, 0);
				// /* config lcd_power pin to close lcd power0 */
				// sunxi_lcd_power_disable(0, 0);
			}
			printk("****short down: %d****\n", power_gpio_flag);
			power_gpio_flag = !power_gpio_flag;
		}
	}

	return IRQ_HANDLED;
}

int board_power_open(struct inode* inode, struct file* file)
{
    //printk("%s:%s:%d\n", __FILE__, __func__, __LINE__);
    return 0;
}
int board_power_close(struct inode* inode, struct file* file)
{
    //printk("%s:%s:%d\n", __FILE__, __func__, __LINE__);
    return 0;
}


long board_power_ioctl(struct file* file, unsigned int cmd, unsigned long args)
{
  int ret;
  struct device *dev = global_data->dev;
  switch (cmd) 
	{
		case SOC_PWR_GPIO_ENABLE:
    ret = regulator_enable(global_data->vcc5v);
	  if (ret) {
		  dev_err(dev, "Failed to enable vcc5v regulator: %d\n", ret);
		  return ret;
	  }
    break;
		case SOC_PWR_GPIO_DISABLE:
    ret = regulator_disable(global_data->vcc5v);
	  if (ret) {
		  dev_err(dev, "Failed to disable vcc5v regulator: %d\n", ret);
		  return ret;
	  }
		break;
    case PWREN_4G_ENABLE:
    ret = regulator_enable(global_data->power_4g);
	  if (ret) {
		  dev_err(dev, "Failed to enable power_4g regulator: %d\n", ret);
		  return ret;
	  }
    break;
		case PWREN_4G_DISABLE:
    ret = regulator_disable(global_data->power_4g);
	  if (ret) {
		  dev_err(dev, "Failed to disable power_4g regulator: %d\n", ret);
		  return ret;
	  }
    case LCD_PWM_ENABLE:
    ret = sunxi_lcd_pwm_enable(0);
    if (ret) {
		  dev_err(dev, "Failed to enable lcd_pwm regulator: %d\n", ret);
		  return ret;
	  }
    break;
		case LCD_PWM_DISABLE:
    sunxi_lcd_pwm_disable(0);
    if (ret) {
		  dev_err(dev, "Failed to disable lcd_pwm regulator: %d\n", ret);
		  return ret;
	  }
    case HP_PWREN_ENABLE:
    ret = regulator_enable(global_data->speaker_enable);
	  if (ret) {
		  dev_err(dev, "Failed to enable speaker_enable regulator: %d\n", ret);
		  return ret;
	  }
    break;
		case HP_PWREN_DISABLE:
    ret = regulator_disable(global_data->speaker_enable);
	  if (ret) {
		  dev_err(dev, "Failed to disable speaker_enable regulator: %d\n", ret);
		  return ret;
	  }
		break;    
	}
  return 0;
}
const struct file_operations fops = {
    .open = board_power_open,
	  .release = board_power_close,
    .unlocked_ioctl = board_power_ioctl, 
};

static int board_power_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct board_power_t *ddata;
	int ret = 0;

	ddata = devm_kzalloc(dev, sizeof(struct board_power_t), GFP_KERNEL);
	if (!ddata) {
		dev_err(dev, "failed to allocate state\n");
		return -ENOMEM;
	}

	ddata->dev = dev;

	init_gpio(ddata);


	ret = devm_request_threaded_irq(dev, gpiod_to_irq(ddata->power_gpio),
					 NULL, board_power_irq_handler,
					 IRQ_TYPE_EDGE_BOTH | IRQF_ONESHOT, "board_power_irq", ddata);
	if (ret) 
	{
		dev_err(dev, "request enter_port failed: %d\n", ret);
		return ret;
	}

	platform_set_drvdata(pdev, ddata);	
  
  	global_data = ddata;
  	major = register_chrdev(0, DEVCNAME, &fops);
 	if (major < 0) 
	{
 	   printk("register_chrdev error\n");
  	   ret = major;
 	   return ret;
	}
 	//printk("******%s: [%s %d] register char device success,major = %d******\n", __FILE__, __func__, __LINE__,major);
 	cls_create = class_create(THIS_MODULE,DEVCNAME);
 	if(IS_ERR(cls_create))
	{
  	  printk("class_create error\n");
  	  ret = PTR_ERR(cls_create);
  	  return ret;
	}
 	dev_create = device_create(cls_create,NULL,MKDEV(major,0),NULL,DEVCNAME);
 	if(IS_ERR(dev_create))
	{
  	  printk("device_create error\n");
  	  ret = PTR_ERR(dev_create);
 	  class_destroy(cls_create);
  	  return ret;
 	}
 
 	ret =read_rjgt102();
	if (ret == 0)
	{
		printk("board_power driver Verification passed\n");
	}
	else
	{
		printk("board_power driver Verification error\n");
		ret = regulator_disable(global_data->speaker_enable);
		if (ret)
		{
		  dev_err(dev, "Failed to disable speaker_enable regulator: %d\n", ret);
		}
		else
		{
			printk("board_power driver has been close speaker power\n");
		}

		sunxi_lcd_pwm_disable(0);
		printk("board_power driver has been close bcaklight power\n");

		ret = regulator_disable(global_data->power_4g);
		 if (ret)
		 {
		  dev_err(dev, "Failed to enable power_4g regulator: %d\n", ret);
		 }
		 else
		 {
			 printk("board_power driver has been close 4G power\n");
		 }

	}

	return 0;
}

static int board_power_remove(struct platform_device *pdev)
{
	// struct board_power_t *ddata = platform_get_drvdata(pdev);
	// regulator_disable(ddata->vcc5v);
	return 0;
}

static struct platform_driver board_power_device_driver = {
	.probe		= board_power_probe,
	.remove 	= board_power_remove,
	//.shutdown	= gpio_keys_shutdown,
	.driver		= {
		.name	= "board-power",
		// .pm	= &gpio_keys_pm_ops,
		.of_match_table = board_power_of_match,
		// .dev_groups	= gpio_keys_groups,
	}
};

static int __init board_power_init(void)
{
	return platform_driver_register(&board_power_device_driver);
}

static void __exit board_power_exit(void)
{
	platform_driver_unregister(&board_power_device_driver);
}

module_init(board_power_init); 
module_exit(board_power_exit); 

MODULE_LICENSE("GPL");
MODULE_AUTHOR("farsight <liuzh_yf@hqyj.com>");
MODULE_DESCRIPTION("gpio ec11 driver for t113.");




