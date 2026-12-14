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
	.base = I2C_MN_CH_BASE_PERI0(2),
	.irq  = I2C_MN_CH_IRQ_PERI0(2),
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
	.base = I2C_MN_CH_BASE_PERI1(0),
	.irq  = I2C_MN_CH_IRQ_PERI1(0),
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

#if defined(CONFIG_I2C_MN_CH4)
/* I2C channel 4 */
static struct i2c_mn_pdata i2c_mn_pdata_4 = {
	.base = I2C_MN_CH_BASE_PERI1(1),
	.irq  = I2C_MN_CH_IRQ_PERI1(1),
	.rate = CONFIG_I2C_MN_CH4_RATE,
};

static struct platform_device i2c_mn_pdev_4 = {
	.name = "i2c-mn",
	.id   = 4,
	.dev = {
		.platform_data = &i2c_mn_pdata_4,
	}
};
#endif /* CONFIG_I2C_MN_CH4 */

#if defined(CONFIG_I2C_MN_CH5)
/* I2C channel 5 */
static struct i2c_mn_pdata i2c_mn_pdata_5 = {
	.base = I2C_MN_CH_BASE_PERI1(2),
	.irq  = I2C_MN_CH_IRQ_PERI1(2),
	.rate = CONFIG_I2C_MN_CH5_RATE,
};

static struct platform_device i2c_mn_pdev_3 = {
	.name = "i2c-mn",
	.id   = 5,
	.dev = {
		.platform_data = &i2c_mn_pdata_5,
	}
};
#endif /* CONFIG_I2C_MN_CH5 */

#define BASE_START0          (0x6C158000)
#define BASE_START1          (0x6C15C000)
#define BASE_MAC_START      (0x0)
#define BASE_MAC_START1     (0x1200)
#define BASE_END            (0x0FFF)
#define BASE_END1           (0x1FFF)

#define DEV_NAME0 "cdsmac"
#define DEV_NAME1 "cdsmac-eth1"

static struct resource gem_gxl_resources0[] = {
     [0] = {
        .name   ="GEM_GXL CH0",
        .start  = BASE_START0,
        .end    = BASE_START0 + BASE_END,
        .flags  = IORESOURCE_MEM,
     },
     [1] = {
        .start  = 221,
        .end    = 223,
        .flags  = IORESOURCE_IRQ,
     },
};

static struct resource gem_gxl_resources1[] = {
     [0] = {
        .name   ="GEM_GXL CH1",
        .start  = BASE_START1 + BASE_MAC_START,
        .end    = BASE_START1 + BASE_END,
        .flags  = IORESOURCE_MEM,
     },
     [1] = {
        .start  = 224,
        .end    = 226,
        .flags  = IORESOURCE_IRQ,
     },
};

static struct platform_device gem_gxl_device0 = {
     .name       = DEV_NAME0,
     .id     = 0,
     .num_resources  = ARRAY_SIZE(gem_gxl_resources0),
     .resource   = gem_gxl_resources0,
};

static struct platform_device gem_gxl_device1 = {
     .name       = DEV_NAME1,
     .id     = 1,
     .num_resources  = ARRAY_SIZE(gem_gxl_resources1),
     .resource   = gem_gxl_resources1,
};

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
#if defined(CONFIG_I2C_MN_CH4)
	&i2c_mn_pdev_4,
#endif /* CONFIG_I2C_MN_CH4 */
#if defined(CONFIG_I2C_MN_CH5)
	&i2c_mn_pdev_5,
#endif /* CONFIG_I2C_MN_CH4 */
};
#endif /* CONFIG_I2C_MN || CONFIG_I2C_MN_MODULE */

#define GERDACDASH_GPIO_PERI0_REG_BASE		0x6C016000UL
#define GERDACDASH_GPIO_PERI0_REG_END		(GERDACDASH_GPIO_PERI1_REG_BASE + 0x9F)
#define GERDACDASH_GPIO_PERI1_REG_BASE		0x6C056000UL
#define GERDACDASH_GPIO_PERI1_REG_END		(GERDACDASH_GPIO_PERI1_REG_BASE + 0x9F)

static struct resource gerdacdash_gpio_resources[] = {
	[0] = {
		.start	= GERDACDASH_GPIO_PERI1_REG_BASE,
		.end	= GERDACDASH_GPIO_PERI1_REG_END,
		.name	= "gpio-peri1-regs",
		.flags	= IORESOURCE_MEM,
	},
#ifdef CONFIG_GPIO_GERDAC_ENABLE_REQUEST
	[1] = {
		.start	= GERDACDASH_GPIO_PERI0_REG_BASE,
		.end	= GERDACDASH_GPIO_PERI0_REG_END,
		.name	= "gpio-peri0-regs",
		.flags	= IORESOURCE_MEM,
	},
#endif
};

static struct platform_device gerdacdash_gpio_device = {
	.name		= "gerdac-gpio",
	.id		= 0,
	.num_resources	= ARRAY_SIZE(gerdacdash_gpio_resources),
	.resource	= gerdacdash_gpio_resources,
/*TODO
	.dev		= {
		.platform_data = &smsc911x_config,
	}
*/
};

#define GERDA_UNCACHED_AREA_VIRT	0xfe000000U
#define GERDA_UNCACHED_AREA_PHYS	PHYS_OFFSET
#define GERDA_UNCACHED_AREA_SIZE	PAGE_SIZE

#ifdef CONFIG_MN_HAS_L2CA
extern void *l2ca_uncached_addr;
#endif

static void __init gerdacdash_map_io(void);
static void __init gerdacdash_init_machine(void);

static struct map_desc gerdacdash_io_desc[] __initdata = {
	{
		.virtual	= GERDA_UNCACHED_AREA_VIRT,
		.pfn		= 0UL, /* __phys_to_pfn(GERDA_UNCACHED_AREA_PHYS) */
		.length		= GERDA_UNCACHED_AREA_SIZE,
		.type		= MT_UNCACHED,
	},
};

/**
 * Gerda-C Kernel address mapping
 */
static void __init gerdacdash_map_io(void)
{
	/* Set the uncached area's pfn value.
	   This value is not determined in the static. */
	gerdacdash_io_desc[0].pfn =  __phys_to_pfn(GERDA_UNCACHED_AREA_PHYS);

	iotable_init(gerdacdash_io_desc, ARRAY_SIZE(gerdacdash_io_desc));

#ifdef CONFIG_MN_HAS_L2CA
	l2ca_uncached_addr = (void *)GERDA_UNCACHED_AREA_VIRT;
#endif /* CONFIG_MN_HAS_L2CA */
}

/**
 * Gerda-C Kernel initialize
 */
static void __init gerdacdash_init_machine(void)
{
#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)
	platform_add_devices(
		unit_i2c_devices, ARRAY_SIZE(unit_i2c_devices));
#endif
	platform_device_register(&gerdacdash_gpio_device);

	if( platform_device_register(&gem_gxl_device0) != 0 ){
         printk(KERN_ERR "gem_gxl_register error\n");
    }

	if( platform_device_register(&gem_gxl_device1) != 0 ){
         printk(KERN_ERR "gem_gxl_register error\n");
    }

	of_platform_populate(NULL, of_default_bus_match_table, NULL, NULL);
}

static const char * const gerdacdash_board_dt_compat[] = {
	"panasonic,gerdacdash",
	NULL,
};

DT_MACHINE_START(GERDACDASH_DT, "Panasonic GERDA-Cdash (Device Tree)")
	.dt_compat	= gerdacdash_board_dt_compat,
	.map_io		= gerdacdash_map_io,
	.init_machine	= gerdacdash_init_machine,
MACHINE_END
