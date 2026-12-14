/* i2c-mn-unit.h: support for the I2C on gerda-c
 *
 *  Copyright (C) 2014 Panasonic Corporation.
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */
#ifndef _ASM_UNIT_I2C_MN_UNIT_H
#define _ASM_UNIT_I2C_MN_UNIT_H

#if defined(CONFIG_I2C_MN) || defined(CONFIG_I2C_MN_MODULE)

#if defined(CONFIG_MACH_GERDACDASH)
/*----- I2C Register Address -----*/
#define I2C_MN_REG_BASE_PERI0		0x6C019000UL
#define I2C_MN_REG_BASE_PERI1		0x6C059000UL

#define I2C_MN_OFFSET(n)		(0x100UL * (n))

#define I2C_MN_CH_BASE_PERI0(n) (I2C_MN_REG_BASE_PERI0 + I2C_MN_OFFSET(n))
#define I2C_MN_CH_BASE_PERI1(n) (I2C_MN_REG_BASE_PERI1 + I2C_MN_OFFSET(n))

/*----- I2C IRQ No. -----*/
#define I2C_MN_IRQ_OFFSET_PERI0 128
#define I2C_MN_IRQ_OFFSET_PERI1 131

#define I2C_MN_CH_IRQ_PERI0(n) (I2C_MN_IRQ_OFFSET_PERI0 + (n))
#define I2C_MN_CH_IRQ_PERI1(n) (I2C_MN_IRQ_OFFSET_PERI1 + (n))

#elif defined(CONFIG_MACH_GERDAC)
/*----- I2C Register Address -----*/
#define I2C_MN_REG_BASE_PERI0		0x9C019000UL
#define I2C_MN_REG_BASE_PERI1		0x9C059000UL

#define I2C_MN_OFFSET(n)		(0x100UL * (n))

#define I2C_MN_CH_BASE_PERI0(n) (I2C_MN_REG_BASE_PERI0 + I2C_MN_OFFSET(n))
#define I2C_MN_CH_BASE_PERI1(n) (I2C_MN_REG_BASE_PERI1 + I2C_MN_OFFSET(n))

/*----- I2C IRQ No. -----*/
#define I2C_MN_IRQ_OFFSET_PERI0 141
#define I2C_MN_IRQ_OFFSET_PERI1 143

#define I2C_MN_CH_IRQ_PERI0(n) (I2C_MN_IRQ_OFFSET_PERI0 + (n))
#define I2C_MN_CH_IRQ_PERI1(n) (I2C_MN_IRQ_OFFSET_PERI1 + (n))

#elif defined(CONFIG_MACH_GERDA3)
/*----- I2C Register Address -----*/
#define I2C_MN_REG_BASE_PERI0		0x9C019000UL

#define I2C_MN_OFFSET(n)		(0x100UL * (n))

#define I2C_MN_CH_BASE_PERI0(n) (I2C_MN_REG_BASE_PERI0 + I2C_MN_OFFSET(n))

/*----- I2C IRQ No. -----*/
#define I2C_MN_IRQ_OFFSET_PERI0 128

#define I2C_MN_CH_IRQ_PERI0(n) (I2C_MN_IRQ_OFFSET_PERI0 + (n))
#endif /* CONFIG_MACH_GERDA3 */

#endif /* (CONFIG_I2C_MN) || (CONFIG_I2C_MN_MODULE) */

#endif /* _ASM_UNIT_I2C_MN_UNIT_H */
