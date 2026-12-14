/***************************************************************************
File Name   : ext_exirq.h
Description : Extend External Interrupt Handrer Header File
Remark      :
Date        : 2017/06/22
Copyright   : Panasonic Semiconductor Solutions Co.,Ltd. 2017
***************************************************************************/

#ifndef _EXT_EXIRQ_H
#define _EXT_EXIRQ_H

/****************************************************************************/
/*	Include																	*/
/****************************************************************************/
#include <linux/io.h>
#include <linux/extirq.h>
#include <linux/kernel.h>

/****************************************************************************/
/*	Define																	*/
/****************************************************************************/
/* Interrupt ID Number of Extend External Interrupt */
#define		INT_ID_EXT_EXIRQ_PERI0	(109)										/* Extend External Interrupt PERI0 */
#define		INT_ID_EXT_EXIRQ_PERI1	(110)										/* Extend External Interrupt PERI1 */

/* GPIO Registers */
#define		__GPIO_P0_BASE		(0x6C016000)
#define		__GPIO_P1_BASE		(0x6C056000)
#define		GPIO32POSNEG		(__GPIO_P0_BASE + (0x314))
#define		GPIO32_IR			(__GPIO_P0_BASE + (0x318))
#define		GPIO32_IE			(__GPIO_P0_BASE + (0x31C))
#define		GPIO32_ID			(__GPIO_P0_BASE + (0x320))
#define		GPIO32POSNEG_P1		(__GPIO_P1_BASE + (0x314))
#define		GPIO32_IR_P1		(__GPIO_P1_BASE + (0x318))
#define		GPIO32_IE_P1		(__GPIO_P1_BASE + (0x31C))
#define		GPIO32_ID_P1		(__GPIO_P1_BASE + (0x320))



/****************************************************************************/
/*	Structure 																*/
/****************************************************************************/

/****************************************************************************/
/*	Variables 																*/
/****************************************************************************/
extern unsigned long extirq_p0_base;
extern unsigned long extirq_p1_base;

static inline void __iomem *__extirq_io(unsigned long addr)
{
	switch (addr) {
	case __GPIO_P0_BASE ... (__GPIO_P0_BASE + 0x1000 - 1):
		return (void __iomem *)(addr - __GPIO_P0_BASE + extirq_p0_base);
	case __GPIO_P1_BASE ... (__GPIO_P1_BASE + 0x1000 - 1):
		return (void __iomem *)(addr - __GPIO_P1_BASE + extirq_p1_base);
	default:
		printk(KERN_ERR "__extirq_io: Unmapped address(%08lx)\n", addr);
		BUG();
	}
}

static inline unsigned long __INL(unsigned long addr)
{
	return readl(__extirq_io(addr));
}

static inline void __OUTL(unsigned long b, unsigned long addr)
{
	writel(b, __extirq_io(addr));
}

/****************************************************************************/
/*	Function																*/
/****************************************************************************/
#endif	/* _EXT_EXIRQ_H */
