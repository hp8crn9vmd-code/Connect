/* Specification for the SMSC911x NIC
 *
 * Copyright (C) 2006 Matsushita Electric Industrial Co., Ltd.
 * All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version
 * 2 of the License, or (at your option) any later version.
 */

#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/smsc911x.h>

/* FLASH2 control register base */
#if defined(CONFIG_MACH_GERDACDASH)
#define SMSC911X_IRQ		(103)	/* External interrupt 0 */
#define FLM2_BASE			(0x6C041804)
#elif defined(CONFIG_MACH_GERDAC)
#define SMSC911X_IRQ		(124)	/* External interrupt 4 */
#define FLM2_BASE			(0x9c041804)
#endif /* CONFIG_MACH_GERDAC */
#define FLM2_BASE_END		(FLM2_BASE + 0x14c)

static struct smsc911x_platform_config smsc911x_config = {
	.irq_polarity	= SMSC911X_IRQ_POLARITY_ACTIVE_HIGH,
	.irq_type	= SMSC911X_IRQ_TYPE_PUSH_PULL,
	.flags		= SMSC911X_USE_16BIT,
};

static struct resource smsc911x_resources[] = {
	[0] = {
		.start	= FLM2_BASE,
		.end	= FLM2_BASE_END,
		.name	= "smsc911x-memory",
		.flags	= IORESOURCE_MEM,
	},
	[1] = {
		.start	= SMSC911X_IRQ,
		.end	= SMSC911X_IRQ,
		.flags	= IORESOURCE_IRQ,
	},
};

static struct platform_device smsc911x_device = {
	.name		= "smsc911x",
	.id		= 0,
	.num_resources	= ARRAY_SIZE(smsc911x_resources),
	.resource	= smsc911x_resources,
	.dev		= {
		.platform_data = &smsc911x_config,
	}
};

/*
 * add platform devices
 */
static int __init unit_device_init(void)
{
	platform_device_register(&smsc911x_device);
	return 0;
}

device_initcall(unit_device_init);
