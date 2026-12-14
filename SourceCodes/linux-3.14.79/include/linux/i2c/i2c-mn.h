/*
 *  i2c-mn.h i2c driver Hardware-specific common definition for Panasonic Gerda-C series
 *
 *  Copyright (C) 2014 Panasonic Corporation.
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */

#ifndef LINUX_I2C_MN__H__INCLUDED /* [ */
#define LINUX_I2C_MN__H__INCLUDED 1

#include <linux/types.h>


#ifdef __KERNEL__ /* [ */

/* Communication Control Data Structure of Each Chip */
struct i2c_mn_pdata {
	unsigned long		base;
	int		irq;
	int		rate;
};

#endif /* ] __KERNEL__ */

/* Request Parameter Structure of IOCTRL */
struct i2c_busreset_ioctl_data {
	__u16 interval;
	__u16 times;
};

#define I2C_BUSRESET		(0x0730)	/* Request Value of Bus Reset */
#define I2C_SET_BUSRATE		(0x0731)	/* Request Value of Setting Bus Rate */
#define I2C_GET_BUSRATE		(0x0732)	/* Request Value of Getting Bus Rate */

#endif /* ] LINUX_I2C_MN__H__INCLUDED */
