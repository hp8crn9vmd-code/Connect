/*
 * GerdaC GPIO driver
 *
 * Copyright (C) 2015 Panasonic Corporation.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */
#include <linux/bitops.h>
#include <linux/init.h>
#include <linux/errno.h>
#include <linux/module.h>
#include <linux/io.h>
#include <linux/gpio.h>
#include <linux/slab.h>
#include <linux/platform_device.h>

/* Register Offset Definitions */
#define GERDAC_GPIDATA_OFFSET   (0x40)	/* Data Input register  */
#define GERDAC_GPODATA_OFFSET   (0x60)	/* Data Output register  */
#define GERDAC_IECTRL_OFFSET    (0x0)	/* Input control register  */
#define GERDAC_GPOOE_OFFSET    (0x80)	/* Output control register  */
#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
#define GERDAC_FSEL_OFFSET    (0x120U)	/* Offset FSEL register  */
#define GERDAC_FSEL_MASK    (0x0000000FU)	/* Mask value of FSEL register  */
#ifdef CONFIG_MACH_GERDACDASH
#define GERDAC_FSEL_VAL    (0x00000009U)	/* Value of FSEL register  */
#elif defined(CONFIG_MACH_GERDAC)
#define GERDAC_FSEL_VAL    (0x0000000CU)	/* Value of FSEL register  */
#endif
#endif

/* Register Access Macro */
#define GERDAC_GPIO_REG(base,n)		((base)+(((n)/32)*4))
#define GERDAC_GPIO_BIT(n)			BIT(n%32)
#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
#define GERDAC_GPIO_FSEL_REG(base,n)	((base)+(((n)/8U)*4U))
#define GERDAC_GPIO_FSEL_VAL(val,n)	(((val)>>(((n)%8U)*4U)) & GERDAC_FSEL_MASK)
#endif

/* Register Signal Number Definition */
#define GERDAC_GPIO_NUM_BASE	0
#define GERDAC_GPIO_NUM_MAX		194

/* Read/Write access to the GPIO registers */
#define gerdac_gpio_readreg(offset)		readl(offset)
#define gerdac_gpio_writereg(offset, val)	writel(val, offset)

/**
 * struct gerdac_gpio_instance - Stores information about GPIO device
 * struct gpio_chip mmchip: GPIO chip
 * iomem: top address for regs
 * gpio_lock: Lock used for synchronization
 */
struct gerdac_gpio_instance {
	struct gpio_chip mmchip;
	void __iomem  *regs;
	spinlock_t gpio_lock;
#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
	resource_size_t fsel_base;
	resource_size_t fsel_size;
#endif
};

/**
 * gerdac_gpio_set_bit - set bit for register
 * @reg: top address as each function of registers
 * @gpio: GPIO signal number.
 * @on_off: value to set.
 *
 * this funtion set bit to register
 */
static inline void gerdac_gpio_set_bit(void __iomem *reg, unsigned int gpio, int on_off)
{
	u32	reg_val;

	reg_val = gerdac_gpio_readreg(GERDAC_GPIO_REG(reg, gpio));

	if (on_off)
		reg_val |= GERDAC_GPIO_BIT(gpio);
	else
		reg_val &= ~GERDAC_GPIO_BIT(gpio);

	gerdac_gpio_writereg(GERDAC_GPIO_REG(reg, gpio), reg_val);
}

/**
 * gerdac_gpio_get - Read the specified signal of the GPIO device.
 * @gc:     Pointer to gpio_chip device structure.
 * @gpio:   GPIO signal number.
 *
 * This function reads the specified signal of the GPIO device. It returns 0 if
 * the signal clear, 1 if signal is set or negative value on error.
 */
static int gerdac_gpio_get(struct gpio_chip *gc, unsigned int gpio)
{
	struct gerdac_gpio_instance *chip =
		container_of(gc, struct gerdac_gpio_instance, mmchip);
	void __iomem *regs = chip->regs;

	if (gerdac_gpio_readreg(GERDAC_GPIO_REG(regs + GERDAC_GPOOE_OFFSET, gpio)) & GERDAC_GPIO_BIT(gpio)) {
		return !!(gerdac_gpio_readreg(GERDAC_GPIO_REG(regs + GERDAC_GPODATA_OFFSET, gpio)) &
							GERDAC_GPIO_BIT(gpio));
	} else {
		return !!(gerdac_gpio_readreg(GERDAC_GPIO_REG(regs + GERDAC_GPIDATA_OFFSET, gpio)) &
							GERDAC_GPIO_BIT(gpio));
	}
}

/**
 * gerdac_gpio_set - Write the specified signal of the GPIO device.
 * @gc:     Pointer to gpio_chip device structure.
 * @gpio:   GPIO signal number.
 * @val:    Value to be written to specified signal.
 *
 * This function writes the specified value in to the specified signal of the
 * GPIO device.
 */
static void gerdac_gpio_set(struct gpio_chip *gc, unsigned int gpio, int val)
{
	unsigned long flags;
	struct gerdac_gpio_instance *chip =
		container_of(gc, struct gerdac_gpio_instance, mmchip);
	void __iomem *regs = chip->regs;

	spin_lock_irqsave(&chip->gpio_lock, flags);

	/* Write to GPIO signal and set its direction to output */
	gerdac_gpio_set_bit(regs + GERDAC_GPODATA_OFFSET, gpio, val);

	spin_unlock_irqrestore(&chip->gpio_lock, flags);
}

/**
 * gerdac_gpio_dir_in - Set the direction of the specified GPIO signal as input.
 * @gc:     Pointer to gpio_chip device structure.
 * @gpio:   GPIO signal number.
 *
 * This function sets the direction of specified GPIO signal as input.
 * It returns 0 if direction of GPIO signals is set as input otherwise it
 * returns negative error value.
 */
static int gerdac_gpio_dir_in(struct gpio_chip *gc, unsigned int gpio)
{
	unsigned long flags;
	struct gerdac_gpio_instance *chip =
		container_of(gc, struct gerdac_gpio_instance, mmchip);
	void __iomem *regs = chip->regs;

	spin_lock_irqsave(&chip->gpio_lock, flags);

	/* Set the GPIO bit in shadow register and set direction as input */
	gerdac_gpio_set_bit(regs + GERDAC_GPOOE_OFFSET, gpio, 0);
	gerdac_gpio_set_bit(regs + GERDAC_IECTRL_OFFSET, gpio, 1);
	
	spin_unlock_irqrestore(&chip->gpio_lock, flags);

	return 0;
}

/**
 * gerdac_gpio_dir_out - Set the direction of the specified GPIO signal as output.
 * @gc:     Pointer to gpio_chip device structure.
 * @gpio:   GPIO signal number.
 * @val:    not used..
 *
 * This function sets the direction of specified GPIO signal as output. If all
 * GPIO signals of GPIO chip is configured as input then it returns
 * error otherwise it returns 0.
 */
static int gerdac_gpio_dir_out(struct gpio_chip *gc, unsigned int gpio, int val)
{
	unsigned long flags;
	struct gerdac_gpio_instance *chip =
	    container_of(gc, struct gerdac_gpio_instance, mmchip);
	void __iomem *regs = chip->regs;

	spin_lock_irqsave(&chip->gpio_lock, flags);

	gerdac_gpio_set_bit(regs + GERDAC_IECTRL_OFFSET, gpio, 0);
	gerdac_gpio_set_bit(regs + GERDAC_GPOOE_OFFSET, gpio, 1);

	spin_unlock_irqrestore(&chip->gpio_lock, flags);

	return 0;
}

/**
 * gerdac_gpio_get_direction - Get the direction of the specified GPIO signal.
 * @gc:     Pointer to gpio_chip device structure.
 * @gpio:   GPIO signal number.
 *
 * This function gets the direction of specified GPIO signal.
 * this function check only output mode.(not check input enabled)
 */
static int gerdac_gpio_get_direction(struct gpio_chip *gc, unsigned gpio)
{
	struct gerdac_gpio_instance *chip =
		container_of(gc, struct gerdac_gpio_instance, mmchip);
	void __iomem *regs = chip->regs;

	return !(gerdac_gpio_readreg(GERDAC_GPIO_REG(regs + GERDAC_GPOOE_OFFSET, gpio)) &
							GERDAC_GPIO_BIT(gpio));
}

#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
/**
 * gerdac_gpio_request
 * @gc:     Pointer to gpio_chip device structure.
 * @gpio:   GPIO signal number.
 *
 */
static int gerdac_gpio_request(struct gpio_chip *gc, unsigned gpio)
{
	struct gerdac_gpio_instance  *fsel_gpio_add;
	void __iomem *fsel_regs;
	unsigned fsel_val;

	fsel_gpio_add = container_of(gc, struct gerdac_gpio_instance, mmchip);
	fsel_regs = ioremap(GERDAC_GPIO_FSEL_REG((fsel_gpio_add->fsel_base + GERDAC_FSEL_OFFSET), gpio), 4U);
	if (!fsel_regs){
		return -EINVAL;
	}

	/* Read value of FSEL register. */
	fsel_val = gerdac_gpio_readreg(fsel_regs);
	iounmap(fsel_regs);

	if(GERDAC_GPIO_FSEL_VAL(fsel_val, gpio) != GERDAC_FSEL_VAL) {
		pr_err("Operation of fsel_gpio%d is not permitted: %x != %x\n",
		       gpio, GERDAC_GPIO_FSEL_VAL(fsel_val, gpio), GERDAC_FSEL_VAL);
		return -EPERM;
	} else {
		return 0;
	}
}
#endif

/**
 * gerdac_gpio_probe - Probe method for the GPIO device.
 * @pdev: pointer to device
 *
 * This function probes the GPIO device, and adds to GPIOLIB. It initializes the
 * driver data structure. It returns 0, if the driver is bound to the GPIO
 * device, or a negative value if there is an error.
 */
static int gerdac_gpio_probe(struct platform_device *pdev)
{
	struct resource  *res;
	void __iomem *gpio_reg_base;
	struct gerdac_gpio_instance *chip;

	chip = kzalloc(sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res)
		return -EINVAL;

	gpio_reg_base = ioremap(res->start, resource_size(res));
	if (!gpio_reg_base)
		return -EINVAL;

#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
	res = platform_get_resource(pdev, IORESOURCE_MEM, 1U);
	if (!res){
		return -EINVAL;
	}

	chip->fsel_base = res->start;
	chip->fsel_size = resource_size(res);
#endif

	/* By default assume full GPIO controller */
	chip->mmchip.base = GERDAC_GPIO_NUM_BASE;
	chip->mmchip.ngpio = GERDAC_GPIO_NUM_MAX+1;
	chip->mmchip.label = "gerdac-gpio";

	spin_lock_init(&chip->gpio_lock);

	chip->mmchip.direction_input = gerdac_gpio_dir_in;
	chip->mmchip.direction_output = gerdac_gpio_dir_out;
	chip->mmchip.get_direction = gerdac_gpio_get_direction;
	chip->mmchip.get = gerdac_gpio_get;
	chip->mmchip.set = gerdac_gpio_set;
#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
	chip->mmchip.request = gerdac_gpio_request;
#endif
	chip->regs = gpio_reg_base;

	/* Call the OF gpio helper to setup and register the GPIO device */
	gpiochip_add(&(chip->mmchip));

	platform_set_drvdata(pdev, chip);

	pr_info("gerdac gpio: registered, base is %p\n", chip->regs);

	return 0;
}

/**
 * gerdac_gpio_remove - remove device driver for the GPIO device.
 * @pdev: pointer to device
 *
 * This function removes the GPIO device from GPIOLIB.
 * It returns 0, if the driver is bound to the GPIO
 * device, or a negative value if there is an error.
 */
static int gerdac_gpio_remove(struct platform_device *pdev)
{
	struct gerdac_gpio_instance *chip = platform_get_drvdata(pdev);
	int  ret;

	ret = gpiochip_remove(&(chip->mmchip));
	if (ret < 0) {
		dev_err(&pdev->dev,
			"unable to remove gpiochip: %d\n", ret);
		return ret;
	}

	kfree(chip);

	return 0;
}

static struct platform_driver gerdac_gpio_driver = {
	.probe		= gerdac_gpio_probe,
	.remove		= gerdac_gpio_remove,
	.driver.owner	= THIS_MODULE,
	.driver		= {
		.name	= "gerdac-gpio",
	},
};

static int __init gerdac_gpio_init(void)
{
	return platform_driver_register(&gerdac_gpio_driver);
}
subsys_initcall(gerdac_gpio_init);

static void __exit gerdac_gpio_exit(void)
{
	platform_driver_unregister(&gerdac_gpio_driver);
}
module_exit(gerdac_gpio_exit);

MODULE_DESCRIPTION("GerdaC GPIO driver");
MODULE_LICENSE("GPL");

