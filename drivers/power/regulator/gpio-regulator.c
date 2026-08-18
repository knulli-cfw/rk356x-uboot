/*
 * (C) Copyright 2016 Texas Instruments Incorporated, <www.ti.com>
 * Keerthy <j-keerthy@ti.com>
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */

#include <common.h>
#include <fdtdec.h>
#include <errno.h>
#include <dm.h>
#include <i2c.h>
#include <asm/gpio.h>
#include <power/pmic.h>
#include <power/regulator.h>

#define GPIO_REGULATOR_MAX_STATES	2

DECLARE_GLOBAL_DATA_PTR;

struct gpio_regulator_platdata {
	struct gpio_desc gpio; /* GPIO for regulator voltage control */
	struct gpio_desc enable_gpio; /* GPIO for regulator enable control */
	int states[GPIO_REGULATOR_MAX_STATES];
	int voltages[GPIO_REGULATOR_MAX_STATES];
};

static int gpio_regulator_ofdata_to_platdata(struct udevice *dev)
{
	struct dm_regulator_uclass_platdata *uc_pdata;
	struct gpio_regulator_platdata *dev_pdata;
	struct gpio_desc *gpio;
	int ret, len, i, j;
	u32 states_array[8];

	dev_pdata = dev_get_platdata(dev);
	uc_pdata = dev_get_uclass_platdata(dev);
	if (!uc_pdata)
		return -ENXIO;

	/* Set type to gpio */
	uc_pdata->type = REGULATOR_TYPE_GPIO;

	/*
	 * Get gpio regulator gpio desc
	 * Assuming one GPIO per regulator.
	 * Can be extended later to multiple GPIOs
	 * per gpio-regulator. As of now no instance with multiple
	 * gpios is presnt
	 */
	gpio = &dev_pdata->gpio;
	ret = gpio_request_by_name(dev, "gpios", 0, gpio, GPIOD_IS_OUT);
	if (ret)
		debug("regulator gpio - not found! Error: %d", ret);

	/*
	 * Optional enable GPIO. Linux describes the enable line either as
	 * "enable-gpios" (current binding) or the legacy "enable-gpio"
	 * (singular). Polarity comes from the GPIO flags cell (e.g.
	 * GPIO_ACTIVE_LOW) honoured by dm_gpio_set_value(), mirroring the
	 * fixed-regulator driver. Without this the regulator core cannot
	 * enable the rail (e.g. vcc_sd on miniloong/rg-ds), which makes
	 * mmc_power_init() fail with -ENOSYS once the supply binds.
	 *
	 * Request it as GPIOD_IS_OUT_ACTIVE so probing this regulator leaves
	 * the rail ENABLED. This is critical: vcc_sd is the SD card VCC and
	 * has neither regulator-boot-on nor always-on, so regulators_enable_
	 * boot_on() probes it but never enables it. Requesting the pin with a
	 * default (inactive) output would drive it to the OFF level at probe
	 * (for the active-low vcc_sd: logical 0 -> physical HIGH -> disabled),
	 * cutting power to the very SD card we booted from -> "cmd 16 ret -5".
	 * POR leaves the rail on; keep it on and let set_enable() adjust it.
	 */
	ret = gpio_request_by_name(dev, "enable-gpios", 0,
				   &dev_pdata->enable_gpio,
				   GPIOD_IS_OUT | GPIOD_IS_OUT_ACTIVE);
	if (ret)
		ret = gpio_request_by_name(dev, "enable-gpio", 0,
					   &dev_pdata->enable_gpio,
					   GPIOD_IS_OUT | GPIOD_IS_OUT_ACTIVE);
	if (ret && ret != -ENOENT)
		debug("regulator enable gpio - error: %d\n", ret);

	len = dev_read_size(dev, "states");
	if (len < 0)
		return len;

	len /= sizeof(fdt32_t);

	ret = dev_read_u32_array(dev, "states", states_array, len);
	if (ret)
		return -EINVAL;

	for (i = 0, j = 0; i < len; i += 2) {
		dev_pdata->voltages[j] = states_array[i];
		dev_pdata->states[j] = states_array[i + 1];
		j++;
	}

	return 0;
}

static int gpio_regulator_get_value(struct udevice *dev)
{
	struct dm_regulator_uclass_platdata *uc_pdata;
	struct gpio_regulator_platdata *dev_pdata = dev_get_platdata(dev);
	int enable;

	if (!dev_pdata->gpio.dev)
		return -ENOSYS;

	uc_pdata = dev_get_uclass_platdata(dev);
	if (uc_pdata->min_uV > uc_pdata->max_uV) {
		debug("Invalid constraints for: %s\n", uc_pdata->name);
		return -EINVAL;
	}

	enable = dm_gpio_get_value(&dev_pdata->gpio);
	if (enable == dev_pdata->states[0])
		return dev_pdata->voltages[0];
	else
		return dev_pdata->voltages[1];
}

static int gpio_regulator_set_value(struct udevice *dev, int uV)
{
	struct gpio_regulator_platdata *dev_pdata = dev_get_platdata(dev);
	int ret;
	bool enable;

	if (!dev_pdata->gpio.dev)
		return -ENOSYS;

	if (uV == dev_pdata->voltages[0])
		enable = dev_pdata->states[0];
	else if (uV == dev_pdata->voltages[1])
		enable = dev_pdata->states[1];
	else
		return -EINVAL;

	ret = dm_gpio_set_value(&dev_pdata->gpio, enable);
	if (ret) {
		pr_err("Can't set regulator : %s gpio to: %d\n", dev->name,
		      enable);
		return ret;
	}

	return 0;
}

static int gpio_regulator_get_enable(struct udevice *dev)
{
	struct gpio_regulator_platdata *dev_pdata = dev_get_platdata(dev);

	/* Enable GPIO is optional */
	if (!dm_gpio_is_valid(&dev_pdata->enable_gpio))
		return true;

	return dm_gpio_get_value(&dev_pdata->enable_gpio);
}

static int gpio_regulator_set_enable(struct udevice *dev, bool enable)
{
	struct gpio_regulator_platdata *dev_pdata = dev_get_platdata(dev);
	int ret;

	/* Enable GPIO is optional */
	if (!dm_gpio_is_valid(&dev_pdata->enable_gpio)) {
		if (!enable)
			return -ENOSYS;
		return 0;
	}

	ret = dm_gpio_set_value(&dev_pdata->enable_gpio, enable);
	if (ret) {
		pr_err("Can't set regulator : %s enable gpio to: %d\n",
		       dev->name, enable);
		return ret;
	}

	return 0;
}

static const struct dm_regulator_ops gpio_regulator_ops = {
	.get_value	= gpio_regulator_get_value,
	.set_value	= gpio_regulator_set_value,
	.get_enable	= gpio_regulator_get_enable,
	.set_enable	= gpio_regulator_set_enable,
};

static const struct udevice_id gpio_regulator_ids[] = {
	{ .compatible = "regulator-gpio" },
	{ },
};

U_BOOT_DRIVER(gpio_regulator) = {
	.name = "gpio regulator",
	.id = UCLASS_REGULATOR,
	.ops = &gpio_regulator_ops,
	.of_match = gpio_regulator_ids,
	.ofdata_to_platdata = gpio_regulator_ofdata_to_platdata,
	.platdata_auto_alloc_size = sizeof(struct gpio_regulator_platdata),
};
