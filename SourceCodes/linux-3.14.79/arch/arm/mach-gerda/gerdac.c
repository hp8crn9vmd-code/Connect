/*
 * Device Tree support for Gerda-C SoCs
 *
 * Copyright (C) 2014 Panasonic Corporation
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */

#include <linux/clocksource.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/io.h>
#include <linux/reboot.h>

#include <asm/mach/arch.h>
#include <asm/mach/map.h>
#include <asm/system_misc.h>
#include <asm/memory.h>
#include <asm/page.h>

#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <linux/i2c/i2c-mn.h>
#include "i2c-mn-unit.h"
#endif
#define GERDAC_GPIO_PERI1_REG_BASE		0x9C056000UL
#define GERDAC_GPIO_PERI1_REG_END		(GERDAC_GPIO_PERI1_REG_BASE + 0x9F)

#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)
#if defined(CONFIG_I2C_MN_CH0)
/* I2C channel 0 */
static struct i2c_mn_pdata i2c_mn_pdata_0 = {
	.base = I2C_MN_CH_BASE_PERI0(0),
	.irq  = I2C_MN_CH_IRQ_PERI0(0),
	.rate = CONFIG_I2C_MN_CH0_RATE,
};

static struct platform_device i2c_mn_pdev_0 = {
	.name = "i2c-mn",
	.id   = 0,
	.dev = {
		.platform_data = &i2c_mn_pdata_0,
	}
};
#endif /* CONFIG_I2C_MN_CH0 */

#if defined(CONFIG_I2C_MN_CH1)
/* I2C channel 1 */
static struct i2c_mn_pdata i2c_mn_pdata_1 = {
	.base = I2C_MN_CH_BASE_PERI0(1),
	.irq  = I2C_MN_CH_IRQ_PERI0(1),
	.rate = CONFIG_I2C_MN_CH1_RATE,
};

static struct platform_device i2c_mn_pdev_1 = {
	.name = "i2c-mn",
	.id   = 1,
	.dev = {
		.platform_data = &i2c_mn_pdata_1,
	}
};
#endif /* CONFIG_I2C_MN_CH1 */

#if defined(CONFIG_I2C_MN_CH2)
/* I2C channel 2 */
static struct i2c_mn_pdata i2c_mn_pdata_2 = {
	.base = I2C_MN_CH_BASE_PERI1(0),
	.irq  = I2C_MN_CH_IRQ_PERI1(0),
	.rate = CONFIG_I2C_MN_CH2_RATE,
};

static struct platform_device i2c_mn_pdev_2 = {
	.name = "i2c-mn",
	.id   = 2,
	.dev = {
		.platform_data = &i2c_mn_pdata_2,
	}
};
#endif /* CONFIG_I2C_MN_CH2 */

#if defined(CONFIG_I2C_MN_CH3)
/* I2C channel 3 */
static struct i2c_mn_pdata i2c_mn_pdata_3 = {
	.base = I2C_MN_CH_BASE_PERI1(1),
	.irq  = I2C_MN_CH_IRQ_PERI1(1),
	.rate = CONFIG_I2C_MN_CH3_RATE,
};

static struct platform_device i2c_mn_pdev_3 = {
	.name = "i2c-mn",
	.id   = 3,
	.dev = {
		.platform_data = &i2c_mn_pdata_3,
	}
};
#endif /* CONFIG_I2C_MN_CH3 */

static struct platform_device *unit_i2c_devices[] __initdata = {
#if defined(CONFIG_I2C_MN_CH0)
	&i2c_mn_pdev_0,
#endif /* CONFIG_I2C_MN_CH0 */
#if defined(CONFIG_I2C_MN_CH1)
	&i2c_mn_pdev_1,
#endif /* CONFIG_I2C_MN_CH1 */
#if defined(CONFIG_I2C_MN_CH2)
	&i2c_mn_pdev_2,
#endif /* CONFIG_I2C_MN_CH2 */
#if defined(CONFIG_I2C_MN_CH3)
	&i2c_mn_pdev_3,
#endif /* CONFIG_I2C_MN_CH3 */
};
#endif /* CONFIG_I2C_MN || CONFIG_I2C_MN_MODULE */

#define GERDA_UNCACHED_AREA_VIRT	0xfe000000U
#define GERDA_UNCACHED_AREA_PHYS	PHYS_OFFSET
#define GERDA_UNCACHED_AREA_SIZE	PAGE_SIZE

#ifdef CONFIG_MN_HAS_L2CA
extern void *l2ca_uncached_addr;
#endif

static void __init gerdac_map_io(void);
static void __init gerdac_init_machine(void);

static struct map_desc gerdac_io_desc[] __initdata = {
	{
		.virtual	= GERDA_UNCACHED_AREA_VIRT,
		.pfn		= 0UL, /* __phys_to_pfn(GERDA_UNCACHED_AREA_PHYS) */
		.length		= GERDA_UNCACHED_AREA_SIZE,
		.type		= MT_UNCACHED,
	},
};

static struct resource gerdac_gpio_resources[] = {
	[0] = {
		.start	= GERDAC_GPIO_PERI1_REG_BASE,
		.end	= GERDAC_GPIO_PERI1_REG_END,
		.name	= "gerdac-gpio-regs",
		.flags	= IORESOURCE_MEM,
	},
};

static struct platform_device gerdac_gpio_device = {
	.name		= "gerdac-gpio",
	.id		= 0,
	.num_resources	= ARRAY_SIZE(gerdac_gpio_resources),
	.resource	= gerdac_gpio_resources,
/*TODO
	.dev		= {
		.platform_data = &smsc911x_config,
	}
*/
};

/**
 * Gerda-C Kernel address mapping
 */
static void __init gerdac_map_io(void)
{
	/* Set the uncached area's pfn value.
	   This value is not determined in the static. */
	gerdac_io_desc[0].pfn =  __phys_to_pfn(GERDA_UNCACHED_AREA_PHYS);

	iotable_init(gerdac_io_desc, ARRAY_SIZE(gerdac_io_desc));

#ifdef CONFIG_MN_HAS_L2CA
	l2ca_uncached_addr = (void *)GERDA_UNCACHED_AREA_VIRT;
#endif /* CONFIG_MN_HAS_L2CA */
}

/**
 * Gerda-C Kernel initialize
 */
static void __init gerdac_init_machine(void)
{
#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)
	platform_add_devices(
		unit_i2c_devices, ARRAY_SIZE(unit_i2c_devices));
#endif
	platform_device_register(&gerdac_gpio_device);

	of_platform_populate(NULL, of_default_bus_match_table, NULL, NULL);
}

static const char * const gerdac_board_dt_compat[] = {
	"panasonic,gerdac-hwe",
	NULL,
};

DT_MACHINE_START(GERDAC_DT, "Panasonic GERDA-C (Device Tree)")
	.dt_compat	= gerdac_board_dt_compat,
	.map_io		= gerdac_map_io,
	.init_machine	= gerdac_init_machine,
MACHINE_END
