/*
 * linux/arch/arm/mach-uniphier/include/mach/l2ca.c
 *
 * Copyright (C) 2011 Panasonic Corporation
 * All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */
#include <linux/init.h>
#include <linux/spinlock.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_address.h>

#include <asm/cacheflush.h>
#include "cache-mn-l2.h"

#define L2_CACHE_ADRS_MASK	(~((unsigned long)L2_CACHE_BYTES - 1UL))

#define	L2PCMD_INV		L2COPE_CM_INV
#define	L2PCMD_WB		L2COPE_CM_WB
#define	L2PCMD_WBINV		L2COPE_CM_WBINV
#define	L2PCMD_SYNC		L2COPE_CM_SYNC
#define	L2PCMD_PBFLUSH		L2COPE_CM_FLSH_PFBUF

#define	L2QCMD_INV		L2COQM_CM_INV
#define	L2QCMD_WB		L2COQM_CM_WB
#define	L2QCMD_WBINV		L2COQM_CM_WBINV
#define	L2QCMD_L2CPREFETCH	L2COQM_CM_PF_L2C
#define	L2QCMD_TOUCH		L2COQM_CM_TOUCH
#define	L2QCMD_TOUCH_ZERO	L2COQM_CM_TOUCH_ZERO
#define	L2QCMD_TOUCH_DIRTY	L2COQM_CM_TOUCH_DIRTY

#define	MAXSZPURGE_L2C		0x00100000

#define L2QCMD_THRESHOLD	0x00100000UL	/* 1MB */
#define L2QCMD_THRESHOLD_MASK	(~(L2QCMD_THRESHOLD - 1UL))

static void *l2ca_reg[3];
void *l2ca_uncached_addr;

#define L2C_ADDR(reg)	((unsigned char *)l2ca_reg[((reg) >> 16U) & 0xffffU] + ((reg) & 0xffffU))

static void l2ca_sync(void);
static void l2ca_flush_all(void);
static void l2ca_inv_all(void);
static void l2ca_clean_range(unsigned long start, unsigned long end);
static void l2ca_flush_range(unsigned long start, unsigned long end);
static void l2ca_inv_range(unsigned long start, unsigned long end);
static int l2ca_init(void);
#ifdef CONFIG_MN_L2CACHE_ENABLE
static void _set_l2cache_qcmd_size(unsigned long start, unsigned long size, unsigned int cmd);
static void __set_l2cache_qcmd_mask(unsigned long start, unsigned long mask, unsigned int cmd);
static void _set_l2cache_qcmd_mask(unsigned long start, unsigned long size, unsigned int cmd);
static void l2ca_qcmd(unsigned long start, unsigned long size, unsigned int cmd);
#endif /* CONFIG_MN_L2CACHE_ENABLE */

/**
 * Write to L2 cache control register
 *
 * @param val  Write value
 * @param reg  Register definition
 */
static inline void l2ca_writel(unsigned int val, unsigned int reg)
{
	__raw_writel(val, L2C_ADDR(reg));
}

/**
 * Read from L2 cache control register
 *
 * @param reg   Register definition
 * @return Register value
 */
static inline unsigned int l2ca_readl(unsigned int reg)
{
	return __raw_readl(L2C_ADDR(reg));
}

#define	sync_opt_ex_bus()	\
	do { u32 tmp; tmp = __raw_readl(l2ca_uncached_addr); } while (0)

#if MAXSZPURGE_L2C >= L2COQSZ_SIZE
#error MAXSZPURGE_L2C must be smaller than L2COQSZ_SIZE
#endif

#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
#define L2COQM_VALUE(cmd)	(L2COQM_CW_FLAG | ((cmd) & (L2COQM_CM | L2COQM_S)))

/**
 * Wait till all queue commands are completed
 *
 * @param l2coppqsef  L2COPPQSEF value
 */
static inline void l2ca_wait_command_complete(unsigned int l2coppqsef)
{
	unsigned int l2co_qnum = (l2coppqsef & L2COPPQSEF_QN) >> 8;
	while ((l2ca_readl(L2COQS(l2co_qnum)) & L2COQS_EF) == 0UL)
		;
	l2ca_writel(L2COQS_EF, L2COQS(l2co_qnum));
}

/**
 * L2 cache synchronization
 */
static void l2ca_sync(void)
{
	unsigned int dummy;

	dsb();

	/* L2Cache synchronization */
	l2ca_writel(L2COSYNC_CM, L2COSYNC);
	/* Dummy read for synchronization */
	dummy = l2ca_readl(L2COSYNC);

	/* Ivalidate the pre-fetch buffer */
	l2ca_writel(L2PCMD_PBFLUSH, L2COPE);
	/* Dummy read for synchronization */
	dummy = l2ca_readl(L2COPE);
}
#else /* !(CONFIG_MACH_GERDAC || CONFIG_MACH_GERDACDASH) */
#define L2COQM_VALUE(cmd)	(L2COQM_CE | L2COQM_CW_FLAG | ((cmd) & (L2COQM_CM | L2COQM_S)))

/**
 * Wait till all queue commands are completed
 *
 * @param l2coppqsef  L2COPPQSEF value
 */
static inline void l2ca_wait_command_complete(unsigned int l2coppqsef)
{
	while ((l2ca_readl(L2COLPQS) & L2COLPQS_QST) != 0UL)
		;
	l2ca_writel(L2COLPQS_EF, L2COLPQS);
}

/**
 * L2 cache synchronization
 */
static void l2ca_sync(void)
{
	unsigned long flags, l2cope;
	unsigned int dummy;

	l2cope = (unsigned long)L2C_ADDR(L2COPE);

	dsb();
	/* Set L2Cache primitive command */
	l2ca_writel(L2PCMD_PBFLUSH, L2COPE);
	/* Dummy read for synchronization */
	dummy = l2ca_readl(L2COPE);

	dsb();
	local_irq_save(flags);
	__asm__ __volatile__(
		"dmb\n"
		"str	%1, [%2]\n"
		"ldr	%0, [%2]\n"
		"dmb\n"
		: "=&r"(dummy)
		: "r"(L2PCMD_SYNC), "r"(l2cope)
		: "memory"
		);
	local_irq_restore(flags);
}
#endif /* !(CONFIG_MACH_GERDAC || CONFIG_MACH_GERDACDASH) */

#ifdef CONFIG_MN_L2CACHE_ENABLE
/**
 * Set a L2 cache queue command using size registers
 *
 * @param start  Start address
 * @param size   Size
 * @param cmd    Queue command
 */
static void _set_l2cache_qcmd_size(unsigned long start, unsigned long size, unsigned int cmd)
{
	unsigned long flags;
	unsigned long l2co_start, l2co_end, l2co_size;
	unsigned int l2coppqsef_val, tmp_size = 0U;

	pr_debug("qcmd_size: ===== 0x%08lx-0x%08lx (cmd=%d, size=0x%08lx) =====\n",
		 start, start + size, cmd, size);

	l2co_start = start & L2_CACHE_ADRS_MASK;
	l2co_end   = (start + size + (L2_CACHE_BYTES - 1)) & L2_CACHE_ADRS_MASK;
	l2co_size  = l2co_end - l2co_start;

	preempt_disable();
	/*sync_opt_ex_bus();*/
	__asm__ __volatile__("dsb" : : : "memory");

	if (unlikely(l2co_size == 0UL) &&
	    likely((cmd & L2COQM_S) == L2COQM_S_ADDRESS)) {
		goto skip_qcmd;
	}

do_qcmd:
	local_save_flags(flags);

	do {
		local_irq_restore(flags);

		/* Enter an local atomic section */
		local_irq_disable();

		/* Get a right to use L2-cache operation */
		l2ca_writel(L2COQM_VALUE(cmd), L2COQM);

		if (likely((cmd & L2COQM_S) == L2COQM_S_ADDRESS)) {
			/* Set address */
			l2ca_writel((unsigned int)l2co_start, L2COQAD);
			/* Set size */
			if (unlikely(l2co_size > L2COQSZ_SIZE)) {
				tmp_size = L2COQSZ_SIZE & L2_CACHE_ADRS_MASK;
			} else {
				tmp_size = (unsigned int)l2co_size;
			}
			l2ca_writel(tmp_size, L2COQSZ);
		}

		l2coppqsef_val = l2ca_readl(L2COPPQSEF);
	} while ((l2coppqsef_val & (L2COPPQSEF_FE | L2COPPQSEF_OE)) != 0U);

	local_irq_restore(flags);

	l2ca_wait_command_complete(l2coppqsef_val);

	if (likely((cmd & L2COQM_S) == L2COQM_S_ADDRESS)) {
		l2co_start += tmp_size;
		l2co_size -= tmp_size;
		if (unlikely(l2co_size > 0UL)) {
			goto do_qcmd;
		}
	}

skip_qcmd:
	l2ca_sync();
	sync_opt_ex_bus();
	preempt_enable();
}

/**
 * Set a L2 cache queue command using mask registers
 *
 * @param start  Start address
 * @param mask   Bit mask
 * @param cmd    Queue command
 */
static void __set_l2cache_qcmd_mask(unsigned long start, unsigned long mask, unsigned int cmd)
{
	unsigned long flags;
	unsigned int l2coppqsef_val;

	preempt_disable();
	local_save_flags(flags);

	do {
		local_irq_restore(flags);

		/* Enter an local atomic section */
		local_irq_disable();

		/* Get a right to use L2-cache operation */
		l2ca_writel(L2COQM_VALUE(cmd), L2COQM);

		/* Set address */
		l2ca_writel(start, L2COQAD);

		/* Set mask */
		l2ca_writel(mask, L2COQMASK);

		l2coppqsef_val = l2ca_readl(L2COPPQSEF);
	} while ((l2coppqsef_val & (L2COPPQSEF_FE | L2COPPQSEF_OE)) != 0U);

	local_irq_restore(flags);

	l2ca_wait_command_complete(l2coppqsef_val);

	l2ca_sync();
	preempt_enable();
}

/**
 * Set a L2 cache queue command using mask registers
 *
 * @param start  Start address
 * @param size   Size
 * @param cmd    Queue command
 */
static void _set_l2cache_qcmd_mask(unsigned long start, unsigned long size, unsigned int cmd)
{
	unsigned long end = start + size;
	unsigned long mid;
	unsigned long mask;
	int bit;

	if ((cmd & L2COQM_CM) == L2COQM_CM_INV) {
		cmd = L2COQM_CM_WBINV; /* for errata */
	} else {
		cmd &= L2COQM_CM;
	}

	if (start >= end)
		return;

	pr_debug("qcmd_mask: ===== 0x%08lx-0x%08lx (cmd=%d, size=0x%08lx) =====\n",
		 start, end, cmd, size);

	/*sync_opt_ex_bus();*/
	dsb();

	/*
	 * Find the last different bit between "start" and "end".
	 */
	bit = fls((int)(start ^ end)) - 1;
	mid = end & (~0UL << bit);

	while (start < mid) {
		bit = ffs((int)(start ^ mid)) - 1;
		mask = ~0UL << bit;
		pr_debug("qcmd_mask(1): 0x%08lx-0x%08lx (mask=0x%08lx)\n",
			 start, start + ~mask + 1, mask);
		__set_l2cache_qcmd_mask(start, mask, cmd);
		start += ~mask + 1UL;
	}

	BUG_ON(start != mid);

	while (start < end) {
		bit = fls((int)(start ^ end)) - 1;
		mask = ~0UL << bit;
		pr_debug("qcmd_mask(2): 0x%08lx-0x%08lx (mask=0x%08lx)\n",
			 start, start + ~mask + 1, mask);
		__set_l2cache_qcmd_mask(start, mask, cmd);
		start += ~mask + 1UL;
	}

	BUG_ON(start != end);

	sync_opt_ex_bus();
}

/**
 * Set a L2 cache queue command
 *
 * @param start  Start address
 * @param size   Size
 * @param cmd    Queue command
 */
static void l2ca_qcmd(unsigned long start, unsigned long size, unsigned int cmd)
{
	unsigned long tmp;

	if (start >= (start + size))
		return;

	if ((start & ~L2QCMD_THRESHOLD_MASK) != 0UL) {
		tmp = (start + ~L2QCMD_THRESHOLD_MASK) & L2QCMD_THRESHOLD_MASK;
		if ((tmp > (start + size)) || (tmp < L2QCMD_THRESHOLD))
			tmp = start + size;

		_set_l2cache_qcmd_size(start, tmp - start, cmd);

		size -= (tmp - start);
		start = tmp;

		if (size == 0UL)
			return;
	}

	if (((start + size) & ~L2QCMD_THRESHOLD_MASK) != 0UL) {
		tmp = (start + size) & L2QCMD_THRESHOLD_MASK;

		if (tmp < start)
			tmp = start;

		_set_l2cache_qcmd_size(tmp, (start + size) - tmp, cmd);

		size -= ((start + size) - tmp);

		if (size == 0UL)
			return;
	}

	_set_l2cache_qcmd_mask(start, size, cmd);
}
#endif /* CONFIG_MN_L2CACHE_ENABLE */

/**
 * L2 cache flush all
 */
static void l2ca_flush_all(void)
{
#ifdef CONFIG_MN_L2CACHE_ENABLE
	 _set_l2cache_qcmd_size(0UL, 0UL, L2QCMD_WBINV | L2COQM_S_ALL);
#else /* CONFIG_MN_L2CACHE_ENABLE */
	l2ca_sync();
#endif /* CONFIG_MN_L2CACHE_ENABLE */
}

/**
 * L2 cache invalidate all
 */
static void l2ca_inv_all(void)
{
#ifdef CONFIG_MN_L2CACHE_ENABLE
	_set_l2cache_qcmd_size(0UL, 0UL, L2QCMD_INV | L2COQM_S_ALL);
#else /* CONFIG_MN_L2CACHE_ENABLE */
	l2ca_sync();
#endif /* CONFIG_MN_L2CACHE_ENABLE */
}

/**
 * L2 cache clean range
 *
 * @param start  Start address
 * @param end    End address
 */
static void l2ca_clean_range(unsigned long start, unsigned long end)
{
	if (end > start) {
#ifdef CONFIG_MN_L2CACHE_ENABLE
		l2ca_qcmd(start, end - start, L2QCMD_WB | L2COQM_S_ADDRESS);
#else /* CONFIG_MN_L2CACHE_ENABLE */
		l2ca_sync();
#endif /* CONFIG_MN_L2CACHE_ENABLE */
	}
}

/**
 * L2 cache flush range
 *
 * @param start  Start address
 * @param end    End address
 */
static void l2ca_flush_range(unsigned long start, unsigned long end)
{
	if (end > start) {
#ifdef CONFIG_MN_L2CACHE_ENABLE
		l2ca_qcmd(start, end - start, L2QCMD_WBINV | L2COQM_S_ADDRESS);
#else /* CONFIG_MN_L2CACHE_ENABLE */
		l2ca_sync();
#endif /* CONFIG_MN_L2CACHE_ENABLE */
	}
}

/**
 * L2 cache invalidate range
 *
 * @param start  Start address
 * @param end    End address
 */
static void l2ca_inv_range(unsigned long start, unsigned long end)
{
	if (end > start) {
#ifdef CONFIG_MN_L2CACHE_ENABLE
		if ((start & ~L2_CACHE_ADRS_MASK) != 0UL) {
			start = start & L2_CACHE_ADRS_MASK;
			_set_l2cache_qcmd_size(start, L2_CACHE_BYTES,
						L2QCMD_WBINV | L2COQM_S_ADDRESS);
			start += L2_CACHE_BYTES;
			if ((end <= start) || (start == 0UL)) {
				l2ca_sync();
				return;
			}
		}
		if ((end & ~L2_CACHE_ADRS_MASK) != 0UL) {
			end = end & L2_CACHE_ADRS_MASK;
			_set_l2cache_qcmd_size(end, L2_CACHE_BYTES,
						L2QCMD_WBINV | L2COQM_S_ADDRESS);
			if (end <= start) {
				l2ca_sync();
				return;
			}
		}
		l2ca_qcmd(start, end - start, L2QCMD_INV | L2COQM_S_ADDRESS);
#else /* CONFIG_MN_L2CACHE_ENABLE */
		l2ca_sync();
#endif /* CONFIG_MN_L2CACHE_ENABLE */
	}
}

static const struct of_device_id l2ca_ids[] __initconst = {
	{ .compatible = "panasonic,l2-system-cache", },
	{},
};

/**
 * L2 cache initialize
 *
 * @retval 0		Success
 * @retval -ENODEV	Device not found
 * @retval -ENOENT	Setting is not sufficient
 * @retval -ENOMEM	Out of Memory
 */
static int __init l2ca_init(void)
{
#ifdef CONFIG_MN_L2CACHE_ENABLE
	unsigned int tmp;
#endif /* CONFIG_MN_L2CACHE_ENABLE */
	struct device_node *np;
	int ret;

	np = of_find_matching_node(NULL, l2ca_ids);
	if (np == NULL) {
		printk(KERN_ERR "l2ca_init: Not found Level2 cache node.\n");
		return -ENODEV;
	}

	if (l2ca_uncached_addr == NULL) {
		printk(KERN_ERR "l2ca_init: uncached address is not set.\n");
		return -ENOENT;
	}

	l2ca_reg[0] = of_iomap(np, 0);
	l2ca_reg[1] = of_iomap(np, 1);
	l2ca_reg[2] = of_iomap(np, 2);
	if ((l2ca_reg[0] == NULL) || (l2ca_reg[1] == NULL) || (l2ca_reg[2] == NULL)) {
		printk(KERN_ERR "l2ca_init: ioremap failed: %p %p %p.\n",
		       l2ca_reg[0], l2ca_reg[1], l2ca_reg[2]);
		ret = -ENOMEM;
		goto init_error;
	}

#ifdef CONFIG_MN_L2CACHE_ENABLE
	if ((l2ca_readl(L2CC) & L2CC_ON) != 0U) {
		goto l2ca_enable_end;
	}

	l2ca_inv_all();

	tmp = l2ca_readl(L2CC);
	tmp &= L2CC_MASK;
	tmp |= L2CC_SETTING;
	l2ca_writel(tmp, L2CC);
	tmp = l2ca_readl(L2CC);	/* dummy read */

l2ca_enable_end:
#endif /* CONFIG_MN_L2CACHE_ENABLE */
	outer_cache.inv_all = l2ca_inv_all;
	outer_cache.flush_all = l2ca_flush_all;
	outer_cache.sync = l2ca_sync;
	outer_cache.inv_range = l2ca_inv_range;
	outer_cache.clean_range = l2ca_clean_range;
	outer_cache.flush_range = l2ca_flush_range;

#ifdef CONFIG_MN_L2CACHE_ENABLE
	printk(KERN_INFO "Level2 cache controller enabled\n");
#endif /* CONFIG_MN_L2CACHE_ENABLE */

	return 0;

init_error:
	if (l2ca_reg[0] != NULL) {
		iounmap(l2ca_reg[0]);
	}
	if (l2ca_reg[1] != NULL) {
		iounmap(l2ca_reg[1]);
	}
	if (l2ca_reg[2] != NULL) {
		iounmap(l2ca_reg[2]);
	}
	return ret;
}
#ifdef CONFIG_MN_HAS_L2CA
early_initcall(l2ca_init);
#endif /* CONFIG_MN_HAS_L2CA */
