/*
 * I2C client/driver for the Maxim/Dallas DS2782 Stand-Alone Fuel Gauge IC
 *
 * Copyright (C) 2009 Bluewater Systems Ltd
 *
 * Author: Ryan Mallon
 *
 * DS2786 added by Yulia Vilensky <vilensky@compulab.co.il>
 *
 * UEvent sending added by Evgeny Romanov <romanov@neurosoft.ru>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/errno.h>
#include <linux/swab.h>
//#include <linux/i2c.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/idr.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/ds2782_battery.h>

#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_gpio.h>
//#include <linux/sys_config.h>
#include <linux/sunxi-gpio.h>
#include <linux/slab.h>
#include <linux/interrupt.h>
#include <linux/sched.h>
#include "../../../input/sensor/sunxi_gpadc.h"

#define DS2782_REG_RARC		0x06	/* Remaining active relative capacity */

#define DS278x_REG_VOLT_MSB	0x0c
#define DS278x_REG_TEMP_MSB	0x0a
#define DS278x_REG_CURRENT_MSB	0x0e

/* EEPROM Block */
#define DS2782_REG_RSNSP	0x69	/* Sense resistor value */

/* Current unit measurement in uA for a 1 milli-ohm sense resistor */
#define DS2782_CURRENT_UNITS	1563

#define DS2786_REG_RARC		0x02	/* Remaining active relative capacity */

#define DS2786_CURRENT_UNITS	25

#define DS278x_DELAY		1000
//#define DS278x_DELAY		3000

struct ds278x_info;
extern int read_rjgt102(void);
extern unsigned int get_irq_from_pcf857x(int number);

struct ds278x_battery_ops {
	int (*get_battery_current)(struct ds278x_info *info, int *current_uA);
	int (*get_battery_voltage)(struct ds278x_info *info, int *voltage_uV);
	int (*get_battery_capacity)(struct ds278x_info *info, int *capacity);
};

//#define to_ds278x_info(x) container_of(x, struct ds278x_info, battery)
#define to_ds278x_info(x) power_supply_get_drvdata(x)

struct ds278x_info {
	struct platform_device	*platform;
	struct power_supply	*battery;
  struct power_supply_desc	battery_desc;
	struct ds278x_battery_ops  *ops;
	struct delayed_work	bat_work;
  struct delayed_work	ac_work;
	int			id;
	int                     rsns;
	int			capacity;
	int			status;		/* State Of Charge */
	/* Benny add */
	struct power_supply *ac;
  struct power_supply_desc	ac_desc;
	unsigned int stat_1;
	unsigned int stat_2;
};

static DEFINE_IDR(battery_id);
static DEFINE_MUTEX(battery_lock);
static DEFINE_MUTEX(ac_valid_lock);

static char *supply_list[] = {
	"battery",
};

static unsigned int gpio_irq_stat_1;
static unsigned int gpio_irq_stat_2;
static unsigned int gpio_stat_1;
static unsigned int gpio_stat_2;

static int ds2782_get_capacity(struct ds278x_info *info, int *capacity)
{
  int ret;
  ret = sunxi_gpadc_read_channel_data(0);
  if (info->stat_1 == 1 && info->stat_2 == 0)
  {
    *capacity = 100;
  }
  else if (ret == 0)
  {
    *capacity = 0;
  } 
  else if (ret > 0 )
  {
    *capacity = (ret * 100)/1580;
  } 
  else
  {
    *capacity = -1;
  }
	return 0;
}


static int ds278x_get_status(struct ds278x_info *info, int *status)
{
	int err;
	int ac_online_stat_1 = info->stat_1;
	int ac_online_stat_2 = info->stat_2;
	int capacity;

#if 0
	err = info->ops->get_battery_current(info, &current_uA);
	if (err)
		return err;
#endif
	err = info->ops->get_battery_capacity(info,&capacity);
	if (err)
		return err;

	info->capacity = capacity;

#if 0
	if (current_uA > 0)
		*status = POWER_SUPPLY_STATUS_CHARGING;	
	else if (current_uA < 0)
		*status = POWER_SUPPLY_STATUS_DISCHARGING;
	else if (current_uA == 0)
		*status = POWER_SUPPLY_STATUS_NOT_CHARGING;
	else if (capacity == 100)
		*status = POWER_SUPPLY_STATUS_FULL;
	else  
		*status = POWER_SUPPLY_STATUS_UNKNOWN;
#else
	if (ac_online_stat_1 == 0 && ac_online_stat_2 == 1)
  {
		*status = POWER_SUPPLY_STATUS_CHARGING;	
  }
	else if (ac_online_stat_1 == 0 && ac_online_stat_2 == 0)
  {
		*status = POWER_SUPPLY_STATUS_DISCHARGING;
  }
	else if (ac_online_stat_1 == 1 && ac_online_stat_2 == 0)
  {
		*status = POWER_SUPPLY_STATUS_FULL;
  }
	else  
		*status = POWER_SUPPLY_STATUS_UNKNOWN;

#endif

	return 0;
}

static s32 ds278x_ac_get_property(struct power_supply *psy,
				enum power_supply_property psp,
				union power_supply_propval *val)
{
	//struct ds278x_info *charger = container_of(psy, struct ds278x_info,ac);
  struct ds278x_info *charger = to_ds278x_info(psy);
	s32 ret = 0;

	// printk("ac_valid: %d\n", charger->ac_valid);
	switch (psp) {
	case POWER_SUPPLY_PROP_MODEL_NAME:
		val->strval = charger->ac_desc.name; break;
	case POWER_SUPPLY_PROP_PRESENT:
		// val->intval = gpio_get_value(gpio); break;
		mutex_lock(&ac_valid_lock);
    if (charger->stat_1 == 0 && charger->stat_2 == 0)
    {
      val->intval = 0;
    }
    else
    {
      val->intval = 1;
    }
		mutex_unlock(&ac_valid_lock);
		break;
	case POWER_SUPPLY_PROP_ONLINE:
		// val->intval = gpio_get_value(gpio); break;
		mutex_lock(&ac_valid_lock);
		if (charger->stat_1 == 0 && charger->stat_2 == 0)
    {
      val->intval = 0;
    }
    else
    {
      val->intval = 1;
    }
		mutex_unlock(&ac_valid_lock);
		break;
#if 0
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		val->intval = charger->vac * 1000; break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		val->intval = charger->iac * 1000; break;
#endif
	default:
		ret = -EINVAL; break;
	}
	return ret;
}

static int ds278x_battery_get_property(struct power_supply *psy,
				       enum power_supply_property prop,
				       union power_supply_propval *val)
{
	struct ds278x_info *info = to_ds278x_info(psy);
	int ret;

	switch (prop) {
	case POWER_SUPPLY_PROP_STATUS:
		ret = ds278x_get_status(info, &val->intval);
		break;

	case POWER_SUPPLY_PROP_CAPACITY:
		ret = info->ops->get_battery_capacity(info, &val->intval);
		break;

#if 0
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		ret = info->ops->get_battery_voltage(info, &val->intval);
		break;

	case POWER_SUPPLY_PROP_CURRENT_NOW:
		ret = info->ops->get_battery_current(info, &val->intval);
		break;
	case POWER_SUPPLY_PROP_TEMP:
		ret = ds278x_get_temp(info, &val->intval);
		break;
#endif
	default:
		ret = -EINVAL;
	}

	return ret;
}

#if 0
static void ds278x_bat_update(struct ds278x_info *info)
{
	int old_status = info->status;
	int old_capacity = info->capacity;
	int temp = 0;
	static int count = 0;

	ds278x_get_status(info, &info->status);

	// old_capacity - info->capacity > 0 ? temp = old_capacity - info->capacity : temp = info->capacity - old_capacity;
	if (old_capacity - info->capacity > 0) {
		temp = old_capacity - info->capacity;
	} else {
		temp = info->capacity - old_capacity;
	}

	printk("******%s: [%s %d] old_capacity==>%d******\n", __FILE__, __func__, __LINE__, temp);
	printk("******%s: [%s %d] count==>%d******\n", __FILE__, __func__, __LINE__, count);
	if (temp > 10 && count < 30) {
		printk("******%s: [%s %d] discard capacity: %d******\n", __FILE__, __func__, __LINE__, info->capacity);
		info->capacity = old_capacity;
		count++;
	}
		

	// if ((old_status != info->status) || (old_capacity != info->capacity)) {
	if ((old_status != info->status) || (old_capacity != info->capacity)) {
		count = 0;
		power_supply_changed(&info->battery);
		printk("******%s: [%s %d] power_supply_changed update capacity: %d******\n", __FILE__, __func__, __LINE__, info->capacity);
	}
}
#else 
static void ds278x_bat_update(struct ds278x_info *info)
{
	int old_status = info->status;
	int old_capacity = info->capacity;

	ds278x_get_status(info, &info->status);

	if ((old_status != info->status) || (old_capacity != info->capacity))
		power_supply_changed(info->battery);
}

#endif

static void ds278x_bat_work(struct work_struct *work)
{
	struct ds278x_info *info;

	info = container_of(work, struct ds278x_info, bat_work.work);
	ds278x_bat_update(info);

	schedule_delayed_work(&info->bat_work, DS278x_DELAY);
}

static enum power_supply_property ds278x_ac_props[] = {
	POWER_SUPPLY_PROP_MODEL_NAME,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_ONLINE,
#if 0
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
#endif
};

static enum power_supply_property ds278x_battery_props[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_CAPACITY,
#if 0
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_TEMP,
#endif
};

static void ds278x_power_supply_init(struct power_supply_desc *battery)
{
	battery->type			= POWER_SUPPLY_TYPE_BATTERY;
	battery->properties		= ds278x_battery_props;
	battery->num_properties		= ARRAY_SIZE(ds278x_battery_props);
	battery->get_property		= ds278x_battery_get_property;
	battery->external_power_changed	= NULL;
}

static void ds278x_power_supply_ac_init(struct power_supply_desc *ac_desc)
{
	ac_desc->type			= POWER_SUPPLY_TYPE_MAINS;
	ac_desc->properties		= ds278x_ac_props;
	ac_desc->num_properties		= ARRAY_SIZE(ds278x_ac_props);
	ac_desc->get_property		= ds278x_ac_get_property;
}

static int ds278x_battery_remove(struct platform_device* pdev)
{
	struct ds278x_info *info = dev_get_drvdata(&pdev->dev);

	power_supply_unregister(info->battery);
	power_supply_unregister(info->ac);
	kfree(info->battery_desc.name);
	kfree(info->ac_desc.name);

	mutex_lock(&battery_lock);
	idr_remove(&battery_id, info->id);
	mutex_unlock(&battery_lock);

	cancel_delayed_work(&info->bat_work);

	kfree(info);
	free_irq(gpio_irq_stat_1, NULL);
  free_irq(gpio_irq_stat_2, NULL);
	gpio_free(gpio_stat_1);
	gpio_free(gpio_stat_2);

	return 0;
}

#ifdef CONFIG_PM_SLEEP

static int ds278x_suspend(struct device *dev)
{
	//struct platform_device* pdev = to_platform_device(dev);
	struct ds278x_info *info = dev_get_drvdata(dev);

	cancel_delayed_work(&info->bat_work);
	return 0;
}

static int ds278x_resume(struct device *dev)
{
	//struct platform_device* pdev = to_platform_device(dev);
	struct ds278x_info *info = dev_get_drvdata(dev);

	schedule_delayed_work(&info->bat_work, DS278x_DELAY);
	return 0;
}

static SIMPLE_DEV_PM_OPS(ds278x_battery_pm_ops, ds278x_suspend, ds278x_resume);
#define DS278X_BATTERY_PM_OPS (&ds278x_battery_pm_ops)

#else
#define DS278X_BATTERY_PM_OPS NULL
#endif /* CONFIG_PM_SLEEP */

enum ds278x_num_id {
	DS2782 = 0,
	DS2786,
};

static struct ds278x_battery_ops ds278x_ops[] = {
	[DS2782] = {
#if 0
		.get_battery_current  = ds2782_get_current,
		.get_battery_voltage  = ds2782_get_voltage,
#endif
		.get_battery_capacity = ds2782_get_capacity,
	},
#if 0
	[DS2786] = {
		.get_battery_current  = ds2786_get_current,
		.get_battery_voltage  = ds2786_get_voltage,
		.get_battery_capacity = ds2786_get_capacity,
	}
#endif
};

static irqreturn_t ac_handler_stat_1(int irq , void *dev)
{
	//tasklet_schedule(&task);
  printk("******%s: [%s %d] enter ******\n", __FILE__, __func__, __LINE__);
	return IRQ_HANDLED;
}

void ds278x_ac_work(struct work_struct *work) 
{
  struct ds278x_info *changed;
  
  if (!gpio_is_valid(gpio_stat_2) || !gpio_is_valid(gpio_stat_2)) {
		printk("******%s: [%s %d] gpio1 ==>%d  gpio2 ==>%d******\n", __FILE__, __func__, __LINE__, gpio_stat_1,gpio_stat_2);
  }
	changed = container_of(work, struct ds278x_info, ac_work.work);
	mutex_lock(&ac_valid_lock);
	if (gpio_get_value_cansleep(gpio_stat_1)) {
		changed->stat_1 = 1;
	} else {
		changed->stat_1 = 0;
	}
	if (gpio_get_value_cansleep(gpio_stat_2)) {
		changed->stat_2 = 1;
	} else {
		changed->stat_2 = 0;
	}
	mutex_unlock(&ac_valid_lock);
//  printk("******%s: [%s %d] changed->stat_1==>%d   changed->stat_2==>%d******\n", __FILE__, __func__, __LINE__, changed->stat_1,changed->stat_2);
	power_supply_changed(changed->ac);
  schedule_delayed_work(&changed->ac_work, DS278x_DELAY);
}

static int ds278x_battery_probe(struct platform_device *pdev)
{
	// struct ds278x_platform_data *pdata = client->dev.platform_data;
	struct gpio_config config;
	struct device_node *node;
	struct ds278x_info *info;
  struct power_supply_config battery_psy_cfg = {};
  struct power_supply_config ac_psy_cfg = {};
	int ret;
	int num;
	/*
	 * ds2786 should have the sense resistor value set
	 * in the platform data
	 */
#if 0
	if (id->driver_data == DS2786 && !pdata) {
		dev_err(&client->dev, "missing platform data for ds2786\n");
		return -EINVAL;
	}
#endif
    ret =read_rjgt102(); 
	if (ret == 0)
	{
		printk("ds278x driver Verification passed\n");
	}
	else
	{
		printk("ds278x driver Verification error\n");
		return 0;
	
	}
	/* Get an ID for this battery */
	mutex_lock(&battery_lock);
	ret = idr_alloc(&battery_id, pdev, 0, 0, GFP_KERNEL);
	mutex_unlock(&battery_lock);
	if (ret < 0)
		goto fail_id;
	num = ret;

	info = kzalloc(sizeof(*info), GFP_KERNEL);
	if (!info) {
		ret = -ENOMEM;
		goto fail_info;
	}

	info->battery_desc.name = "battery";
	if (!info->battery_desc.name) {
		ret = -ENOMEM;
		goto fail_batt_name;
	}

	/* Benny add */
	info->ac_desc.name = "ac";
	if (!info->ac_desc.name) {
		ret = -ENOMEM;
		goto fail_ac_name;
	}
  
	node = of_find_node_by_name(NULL, "ds2782_battery_platform");
	if (!node) {
		printk("******%s: [%s %d]******\n", __FILE__, __func__, __LINE__);
		ret = -EINVAL;
		goto fail_find_node;
	}
	//stat_1 request
	gpio_stat_1 = of_get_named_gpio_flags(node, "stat1-gpios", 0, (enum of_gpio_flags *)&config);
	if (!gpio_is_valid(gpio_stat_1)) {
		printk("******%s: [%s %d] gpio ==>%d******\n", __FILE__, __func__, __LINE__, gpio_stat_1);
		ret = -EINVAL;
		goto fail_find_node;
	}
//	printk("******%s: [%s %d] STAT_1: %d******\n", __FILE__, __func__, __LINE__, gpio_stat_1);
 
	ret = gpio_request(gpio_stat_1, NULL);
	if(ret != 0){ 
    printk("******%s: [%s %d] fail request gpio:%d******\n", __FILE__, __func__, __LINE__, gpio_stat_1);
		goto fail_find_node;
	} 
	
	//stat_2 request
	gpio_stat_2 = of_get_named_gpio_flags(node, "stat2-gpios", 0, (enum of_gpio_flags *)&config);
	if (!gpio_is_valid(gpio_stat_2)) {
		printk("******%s: [%s %d] gpio ==>%d******\n", __FILE__, __func__, __LINE__, gpio_stat_2);
		ret = -EINVAL;
		goto fail_find_node;
	}
//	printk("******%s: [%s %d] STAT_2: %d******\n", __FILE__, __func__, __LINE__, gpio_stat_2);
	
	ret = gpio_request(gpio_stat_2, NULL);
	if(ret != 0){ 
		printk("******%s: [%s %d] fail request gpio:%d******\n", __FILE__, __func__, __LINE__, gpio_stat_1);
		goto fail_find_node;
	}
  if (gpio_direction_input(gpio_stat_1) < 0) {
        printk(KERN_ERR "Failed to set gpio_stat_1 as input\n");
  }
  if (gpio_direction_input(gpio_stat_2) < 0) {
        printk(KERN_ERR "Failed to set gpio_stat_2 as input\n");
  }
  mutex_lock(&ac_valid_lock);  
	if (gpio_get_value_cansleep(gpio_stat_1)) {
		info->stat_1 = 1;
	} else {
		info->stat_1 = 0;
	}  
	if (gpio_get_value_cansleep(gpio_stat_2)) {
		info->stat_2 = 1;
	} else {
		info->stat_2 = 0;
	}
	mutex_unlock(&ac_valid_lock); 

#if 1
  gpio_irq_stat_1 = gpio_to_irq(gpio_stat_1);
	if (IS_ERR_VALUE(gpio_irq_stat_1)) {
		printk("fail gpio to irq:%d\n", gpio_stat_1);
		ret = -ENODEV;
		goto fail_to_irq;
	}
	printk("******%s: [%s %d] gpio_to_irq init gpio_irq(%d) is ok!!******\n", __FILE__, __func__, __LINE__, gpio_irq_stat_1);	
#else
  gpio_irq_stat_1 = get_irq_from_pcf857x(3);
  printk("******%s: [%s %d] get_irq_from_pcf857x ret = %u!!******\n", __FILE__, __func__, __LINE__, gpio_irq_stat_1);
#endif
	//init ds278x_info struct
	dev_set_drvdata(&pdev->dev, info);
	info->platform = pdev;
	info->id = num;
	info->ops  = &ds278x_ops[0];
	ds278x_power_supply_init(&info->battery_desc);
  battery_psy_cfg.drv_data = info;
	ds278x_power_supply_ac_init(&info->ac_desc);
  ac_psy_cfg.drv_data = info;

	info->capacity = 100;
	info->status = POWER_SUPPLY_STATUS_FULL;

	INIT_DELAYED_WORK(&info->bat_work, ds278x_bat_work);
  INIT_DELAYED_WORK(&info->ac_work,  ds278x_ac_work);

 
	info->battery  = power_supply_register(&pdev->dev, &info->battery_desc,&battery_psy_cfg);
	if (IS_ERR(info->battery)) {
		dev_err(&pdev->dev, "failed to register battery\n");
    ret = PTR_ERR(info->battery);
		goto fail_batt_register;
	} 
  else 
  {
		schedule_delayed_work(&info->bat_work, DS278x_DELAY);
	}

	info->ac = power_supply_register(&pdev->dev, &info->ac_desc,&ac_psy_cfg);
	if (IS_ERR(info->ac)) {
		dev_err(&pdev->dev, "failed to register ac\n");
    ret = PTR_ERR(info->ac);
		goto fail_ac_register;
	} 
  else
  {
    schedule_delayed_work(&info->ac_work, DS278x_DELAY);
  }
	// power_supply_changed(&info->ac);
  info->ac->supplied_to = supply_list; 

  //request_irq
  ret = request_irq(gpio_irq_stat_1, ac_handler_stat_1, IRQF_TRIGGER_FALLING|IRQF_SHARED, "power_ac", info);
	if(ret)
  {
		printk("******%s: [%s %d] gpio_irq request_irq failed ret = %d\n", __FILE__, __func__, __LINE__,ret);
		return 0;
	}


 
	return 0;

fail_irq:
	power_supply_unregister(info->ac);
fail_ac_register:
	power_supply_unregister(info->battery);
fail_batt_register:
fail_to_irq:
	gpio_free(gpio_stat_1);
fail_find_node:
	kfree(info->ac_desc.name);
fail_ac_name:
  kfree(info->battery_desc.name);
fail_batt_name:
	kfree(info);
fail_info:
	mutex_lock(&battery_lock);
	idr_remove(&battery_id, num);
	mutex_unlock(&battery_lock);
fail_id:
	return ret;
}

static const struct of_device_id ds278x_battery_match[] = {
	{ .compatible = "allwinner,sun50i-ds2782-para", },
	{},
};
static const struct platform_device_id ds278x_id[] = {
	{"ds2782", DS2782},
	{"ds2786", DS2786},
	{},
};
MODULE_DEVICE_TABLE(platform, ds278x_id);

static struct platform_driver ds278x_battery_driver = {
	.driver 	= {
		.name	= "ds2782",
		.pm	= DS278X_BATTERY_PM_OPS,
		.of_match_table = ds278x_battery_match,
	},
	.probe		= ds278x_battery_probe,
	.remove		= ds278x_battery_remove,
	.id_table	= ds278x_id,
};

static int __init ds278x_battery_init(void)
{
	return platform_driver_register(&ds278x_battery_driver);
}

static void __exit ds278x_battery_exit(void)
{
	platform_driver_unregister(&ds278x_battery_driver);
}

module_init(ds278x_battery_init);
module_exit(ds278x_battery_exit);


MODULE_AUTHOR("Ryan Mallon");
MODULE_DESCRIPTION("Maxim/Dallas DS2782 Stand-Alone Fuel Gauage IC driver");
MODULE_LICENSE("GPL");
