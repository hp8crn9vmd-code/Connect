/*
 * Device Tree support for Gerda-3 SoCs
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

#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)
#if defined(CONFIG_MN_I2C_CH0)
/* I2C channel 0 */
static struct i2c_mn_pdata i2c_mn_pdata_0 = {
	.base = I2C_MN_CH_BASE_PERI0(0),
	.irq  = I2C_MN_CH_IRQ_PERI0(0),
	.rate = CONFIG_MN_I2C_CH0_RATE,
};

static struct platform_device i2c_mn_pdev_0 = {
	.name = "i2c-mn",
	.id   = 0,
	.dev = {
		.platform_data = &i2c_mn_pdata_0,
	}
};
#endif /* CONFIG_MN_I2C_CH0 */

#if defined(CONFIG_MN_I2C_CH1)
/* I2C channel 1 */
static struct i2c_mn_pdata i2c_mn_pdata_1 = {
	.base = I2C_MN_CH_BASE_PERI0(1),
	.irq  = I2C_MN_CH_IRQ_PERI0(1),
	.rate = CONFIG_MN_I2C_CH1_RATE,
};

static struct platform_device i2c_mn_pdev_1 = {
	.name = "i2c-mn",
	.id   = 1,
	.dev = {
		.platform_data = &i2c_mn_pdata_1,
	}
};
#endif /* CONFIG_MN_I2C_CH1 */

static struct platform_device *unit_i2c_devices[] __initdata = {
#if defined(CONFIG_MN_I2C_CH0)
	&i2c_mn_pdev_0,
#endif /* CONFIG_MN_I2C_CH0 */
#if defined(CONFIG_MN_I2C_CH1)
	&i2c_mn_pdev_1,
#endif /* CONFIG_MN_I2C_CH1 */
};
#endif /* CONFIG_I2C_MN || CONFIG_I2C_MN_MODULE */

#define GERDA_UNCACHED_AREA_VIRT	0xfe000000U
#define GERDA_UNCACHED_AREA_PHYS	PHYS_OFFSET
#define GERDA_UNCACHED_AREA_SIZE	PAGE_SIZE

#ifdef CONFIG_MN_HAS_L2CA
extern void *l2ca_uncached_addr;
#endif

static void __init gerda3_map_io(void);
static void __init gerda3_init_machine(void);

static struct map_desc gerda3_io_desc[] __initdata = {
	{
		.virtual	= GERDA_UNCACHED_AREA_VIRT,
		.pfn		= 0UL, /* __phys_to_pfn(GERDA_UNCACHED_AREA_PHYS) */
		.length		= GERDA_UNCACHED_AREA_SIZE,
		.type		= MT_UNCACHED,
	},
};

/**
 * Gerda-3 Kernel address mapping
 */
static void __init gerda3_map_io(void)
{
	/* Set the uncached area's pfn value.
	   This value is not determined in the static. */
	gerda3_io_desc[0].pfn =  __phys_to_pfn(GERDA_UNCACHED_AREA_PHYS);

	iotable_init(gerda3_io_desc, ARRAY_SIZE(gerda3_io_desc));

#ifdef CONFIG_MN_HAS_L2CA
	l2ca_uncached_addr = (void *)GERDA_UNCACHED_AREA_VIRT;
#endif /* CONFIG_MN_HAS_L2CA */
}

/**
 * Gerda-3 Kernel initialize
 */
static void __init gerda3_init_machine(void)
{
#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)
	platform_add_devices(
		unit_i2c_devices, ARRAY_SIZE(unit_i2c_devices));
#endif

	of_platform_populate(NULL, of_default_bus_match_table, NULL, NULL);
}

static const char * const gerda3_board_dt_compat[] = {
	"panasonic,gerda3-dd",
	"panasonic,gerda3-dl",
	NULL,
};

DT_MACHINE_START(GERDA3_DT, "Panasonic GERDA 3 DL (Device Tree)")
	.dt_compat	= gerda3_board_dt_compat,
	.map_io		= gerda3_map_io,
	.init_machine	= gerda3_init_machine,
MACHINE_END
