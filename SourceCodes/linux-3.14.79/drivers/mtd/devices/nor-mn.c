/*
 * Panasonic SOCs NOR FLASH Driver
 *
 *  Copyright (C) 2015 Panasonic Corporation
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 * Derived from drivers/mtd/devices/m25p80.c
 */

#include <linux/init.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/mutex.h>
#include <linux/math64.h>
#include <linux/slab.h>
#include <linux/sched.h>
#include <linux/mod_devicetable.h>

#include <linux/mtd/cfi.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/partitions.h>
#include <linux/of_platform.h>
#include <linux/of_address.h>

#include <linux/spi/flash.h>


#define MN_NOR_USE_LOG_MESSAGE

#if 0   /* LOG */
#define mn_nor_log	pr_debug
#elif 0 /* RT3 */
#include <asm/rt3.h>
#define mn_nor_log(...)	_TRC_usr_log_ext(0, __LINE__)
#undef MN_NOR_USE_LOG_MESSAGE
#elif 0 /* FTRACE */
#define mn_nor_log	trace_printk
#else
#define mn_nor_log(...)	do { } while (0)
#undef MN_NOR_USE_LOG_MESSAGE
#endif

#define MAX_NUMCHIPS		2

/* Flash opcodes. */
#define OPCODE_WREN		0x06	/* Write enable */
#define OPCODE_RDSR		0x05	/* Read status register */
#define OPCODE_WRSR		0x01	/* Write status register 1 byte */
#define OPCODE_NORM_READ	0x03	/* Read data bytes (low frequency) */
#define OPCODE_FAST_READ	0x0b	/* Read data bytes (high frequency) */
#define OPCODE_QUAD_READ	0x6b	/* Read data bytes */
#define OPCODE_PP		0x02	/* Page program (up to 256 bytes) */
#define OPCODE_BE_4K		0x20	/* Erase 4KiB block */
#define OPCODE_BE_4K_PMC	0xd7	/* Erase 4KiB block on PMC chips */
#define OPCODE_BE_32K		0x52	/* Erase 32KiB block */
#define OPCODE_CHIP_ERASE	0xc7	/* Erase whole flash chip */
#define OPCODE_SE		0xd8	/* Sector erase (usually 64KiB) */
#define OPCODE_RDID		0x9f	/* Read JEDEC ID */
#define OPCODE_RDCR		0x35	/* Read configuration register */

/* 4-byte address opcodes - used on Spansion and some Macronix flashes. */
#define OPCODE_NORM_READ_4B	0x13	/* Read data bytes (low frequency) */
#define OPCODE_FAST_READ_4B	0x0c	/* Read data bytes (high frequency) */
#define OPCODE_QUAD_READ_4B	0x6c	/* Read data bytes */
#define OPCODE_PP_4B		0x12	/* Page program (up to 256 bytes) */
#define OPCODE_SE_4B		0xdc	/* Sector erase (usually 64KiB) */

/* Used for SST flashes only. */
#define OPCODE_BP		0x02	/* Byte program */
#define OPCODE_WRDI		0x04	/* Write disable */
#define OPCODE_AAI_WP		0xad	/* Auto address increment word program */

/* Used for Macronix and Winbond flashes. */
#define OPCODE_EN4B		0xb7	/* Enter 4-byte mode */
#define OPCODE_EX4B		0xe9	/* Exit 4-byte mode */

/* Used for Spansion flashes only. */
#define OPCODE_BRWR		0x17	/* Bank register write */

/* Used for Panasonic flashes only. */
#define OPCODE_AUTO_WREN	0x0100

/* Status Register bits. */
#define SR_WIP			1	/* Write in progress */
#define SR_WEL			2	/* Write enable latch */
/* meaning of other SR_* bits may differ between vendors */
#define SR_BP0			4	/* Block protect 0 */
#define SR_BP1			8	/* Block protect 1 */
#define SR_BP2			0x10	/* Block protect 2 */
#define SR_SRWD			0x80	/* SR write protect */

#define SR_QUAD_EN_MX		0x40	/* Macronix Quad I/O */

/* Configuration Register bits. */
#define CR_QUAD_EN_SPAN		0x2	/* Spansion Quad I/O */

#define MAX_CMD_SIZE		6

#define JEDEC_MFR(_jedec_id)	((_jedec_id) >> 16)

/* flm registers */
#define FLMm_BUS_MODE(m)	(0x0004 + 0x200 * (m))
#define FLMm_DEVICE_n(m, n)	(0x0008 + 0x200 * (m) + 0x04 * (n))
#define FLMm_CSn_CERASE(m, n)	(0x0014 + 0x200 * (m) + 0x04 * (n))
#define FLMm_CSn_SERASE(m, n)	(0x001c + 0x200 * (m) + 0x04 * (n))
#define FLMm_SECTOR_ADDR(m)	(0x0024 + 0x200 * (m))
#define FLMm_SFLASH_NUM(m)	(0x0030 + 0x200 * (m))
#define FLMm_SFLASH_CLK(m)	(0x0034 + 0x200 * (m))
#define FLMm_SFLASH_FAST(m)	(0x0038 + 0x200 * (m))
#define FLMm_SFLASH_DUMMY(m)	(0x003c + 0x200 * (m))
#define FLMm_FLASH_MONITOR(m)	(0x0050 + 0x200 * (m))
#define FLMm_FLASH_IOCTRL(m)	(0x0054 + 0x200 * (m))
#define FLMm_SFLASH_IOSEL(m)	(0x0058 + 0x200 * (m))
#define FLMm_SFLASH_WCLK(m)	(0x005c + 0x200 * (m))
#define FLMm_SFLASH_WRENCMD(m)	(0x009c + 0x200 * (m))
#define FLMm_REG_SET(m)		(0x00f0 + 0x200 * (m))
#define FLMm_SFLASH_MODE(m)	(0x0100 + 0x200 * (m))
#define FLMm_SFLASH_TYPE(m)	(0x0104 + 0x200 * (m))
#define FLMm_SFLASH_LNG(m)	(0x0108 + 0x200 * (m))
#define FLMm_SFLASH_CMD(m)	(0x010c + 0x200 * (m))
#define FLMm_SFLASH_WDT1(m)	(0x0118 + 0x200 * (m))
#define FLMm_SFLASH_RDT1(m)	(0x0120 + 0x200 * (m))
#define FLMm_SFLASH_CS(m)	(0x0128 + 0x200 * (m))
#define FLMm_FLASH_MODE(m)	(0x0130 + 0x200 * (m))
#define FLMm_SP_EMC_CTRL(m)	(0x0148 + 0x200 * (m))
#define FLMm_SP_REG_SET(m)	(0x014c + 0x200 * (m))

#define TYPE_CMDUSE		0x01
#define TYPE_RDTUSE		0x08
#define TYPE_WDTUSE		0x10
#define TYPE_CONTINUE		0x80

/* wss registers */
#define WSS_CMD_SET		0x0000
#define WSS_ADDR_SET		0x0008
#define WSS_CTL			0x000c
#define WSS_BWD(n)		(0x0100 + 0x04 * (n))		/* n = 0-127 */

/* sys registers */
#define NIC_WRFBDn_START(n)	(0x0170 + 0x08 * (n))		/* n = 0-2 */
#define NIC_ACCFBDn_START(n)	(0x0190 + 0x04 * (n))		/* n = 0-2 */

/* semaphore register value */
#define C1LOCKREG_OFF		0

/* semaphore registers */
#define CPU1LOCKn_START(n)	(0x6C010270 + 0x04 * (n))
#define CPU1LOCKn_SIZE		4

#define CPU1LOCK_REG0		0

/****************************************************************************/

enum read_type {
	MN_NOR_NORMAL = 0,
	MN_NOR_FAST,
	MN_NOR_QUAD,
};

struct mn_nor {
	struct device		*dev;
	struct mtd_info		mtd;
	phys_addr_t		phys_mem_base;
	void __iomem		*mem_base;
	void __iomem		*flm_base;
	void __iomem		*wss_base;
	void __iomem		*sys_base;
	void __iomem		*lock_base;
	u32			cs;
	u32			numchips;
	u32			modifier;
	u16			page_size;
};

#define MN_NOR_RX_QUAD		0x800	/* receive with 4 wires */

static inline struct mn_nor *mtd_to_mn_nor(struct mtd_info *mtd)
{
	return container_of(mtd, struct mn_nor, mtd);
}

/****************************************************************************/

static DEFINE_MUTEX(mn_nor_mutex);

/*
 * Internal helper functions
 */

#define flm_readl(flash, offset)	readl_relaxed((flash)->flm_base + (offset))
#define flm_writel(flash, val, offset)	writel_relaxed(val, (flash)->flm_base + (offset))

#define wss_readl(flash, offset)	readl_relaxed((flash)->wss_base + (offset))
#define wss_writel(flash, val, offset)	writel_relaxed(val, (flash)->wss_base + (offset))

#define sys_readl(flash, offset)	readl_relaxed((flash)->sys_base + (offset))
#define sys_writel(flash, val, offset)	writel_relaxed(val, (flash)->sys_base + (offset))

static inline void emc_bus_lock(struct mn_nor *flash)
{
	u32 cs = flash->cs;

	flm_writel(flash, 1, FLMm_SP_EMC_CTRL(cs >> 1));

	do {} while (!(flm_readl(flash, FLMm_SP_EMC_CTRL(cs >> 1)) & 0x10));
}

static inline void emc_bus_unlock(struct mn_nor *flash)
{
	u32 cs = flash->cs;

	flm_writel(flash, 0, FLMm_SP_EMC_CTRL(cs >> 1));
}

/* don't use read data bytes and page program */
static int mn_nor_write_then_read(struct mn_nor *flash,
				  const u16 *txbuf, unsigned int n_tx,
				  u8 *rwbuf, unsigned int n_rw)
{
	unsigned int write;
	unsigned int i, j;

	u32 cs = flash->cs;
	u32 numchips = flash->numchips;
	u32 cmd = txbuf[0];
	u32 n = n_tx + n_rw;
	u32 t, val = 0;
	u8 *ptr8 = (u8 *)&val;

	if (n_rw % numchips)
		return -EINVAL;

	emc_bus_lock(flash);

	write = cmd & OPCODE_AUTO_WREN;

	if (write) {
		flm_writel(flash, 6, FLMm_SFLASH_WRENCMD(cs >> 1));
		flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));
	}

	t = (n == 1) ? TYPE_CMDUSE : (TYPE_CONTINUE | TYPE_CMDUSE);
	flm_writel(flash, t, FLMm_SFLASH_TYPE(cs >> 1));
	flm_writel(flash, cmd, FLMm_SFLASH_CMD(cs >> 1));
	flm_writel(flash, cs & 1, FLMm_SFLASH_CS(cs >> 1));

	flm_writel(flash, 1, FLMm_SP_REG_SET(cs >> 1));
	do {} while (flm_readl(flash, FLMm_SP_REG_SET(cs >> 1)) & 0x10);

	flm_writel(flash, 0, FLMm_SFLASH_CMD(cs >> 1));
	flm_writel(flash, 0, FLMm_SFLASH_LNG(cs >> 1));

	t = (write) ? (TYPE_CONTINUE | TYPE_WDTUSE) : (TYPE_CONTINUE | TYPE_RDTUSE);

	for (i = 1; i < n_tx; i++) {
		if ((i == (n_tx - 1)) && !n_rw)
			t &= ~TYPE_CONTINUE;

		val = (txbuf[i] & 0xff) * flash->modifier;
		flm_writel(flash, t, FLMm_SFLASH_TYPE(cs >> 1));
		flm_writel(flash, val, FLMm_SFLASH_WDT1(cs >> 1));

		flm_writel(flash, 1, FLMm_SP_REG_SET(cs >> 1));
		do {} while (flm_readl(flash, FLMm_SP_REG_SET(cs >> 1)) & 0x10);
	}

	for (i = 0; i < n_rw; i += numchips) {
		if (i == (n_rw - numchips))
			t &= ~TYPE_CONTINUE;
		flm_writel(flash, t, FLMm_SFLASH_TYPE(cs >> 1));

		if (write) {
			for (j = 0; j < numchips; j++)
				ptr8[j] = rwbuf[i + j];
			flm_writel(flash, val, FLMm_SFLASH_WDT1(cs >> 1));
		}

		flm_writel(flash, 1, FLMm_SP_REG_SET(cs >> 1));
		do {} while (flm_readl(flash, FLMm_SP_REG_SET(cs >> 1)) & 0x10);

		if (!write) {
			val = flm_readl(flash, FLMm_SFLASH_RDT1(cs >> 1));
			for (j = 0; j < numchips; j++)
				rwbuf[i + j] = ptr8[j];
		}
	}

	if (write) {
		flm_writel(flash, 4, FLMm_SFLASH_WRENCMD(cs >> 1));
		flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));
	}

	emc_bus_unlock(flash);

	return 0;
}



static void wait_cond_adaptive(struct mn_nor *flash,
			       unsigned int uwait, unsigned int min_uwait,
			       loff_t offset, unsigned int val)
{
	unsigned int tmp_uwait;

	do {
		if (20 * USEC_PER_MSEC < uwait) {
			tmp_uwait = uwait / USEC_PER_MSEC;
			mn_nor_log("msleep(%u)\n", tmp_uwait);
			msleep(tmp_uwait);
		} else {
			tmp_uwait = uwait - (min_uwait / 2);
			mn_nor_log("usleep_range(%u, %u)\n", tmp_uwait, uwait);
			usleep_range(tmp_uwait, uwait);
		}

		tmp_uwait = uwait >> 1;
		if (min_uwait < tmp_uwait)
			uwait = tmp_uwait;
		else
			uwait = min_uwait;
	} while (flm_readl(flash, offset) != val);

	mn_nor_log("wait end\n");
}

/*
 * Erase the whole flash memory
 *
 * Returns 0 if successful, non-zero otherwise.
 */
static int erase_chip(struct mn_nor *flash)
{
	u32 cs = flash->cs;
	u32 size = flash->mtd.size >> (flash->numchips - 1);

	mn_nor_log("%s: %lldKiB\n", dev_name(flash->dev), (long long)(flash->mtd.size >> 10));

	flm_writel(flash, 6, FLMm_SFLASH_WRENCMD(cs >> 1));
	flm_writel(flash, 1, FLMm_CSn_CERASE(cs >> 1, cs & 1));
	flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));

	wait_cond_adaptive(flash, size / 4096 * 3 * USEC_PER_MSEC, USEC_PER_SEC / HZ,
			   FLMm_CSn_CERASE(cs >> 1, cs & 1), 0);

	flm_writel(flash, 4, FLMm_SFLASH_WRENCMD(cs >> 1));
	flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));

	return 0;
}

/*
 * Erase one sector of flash memory at offset ``offset'' which is any
 * address within the sector which should be erased.
 *
 * Returns 0 if successful, non-zero otherwise.
 */
static int erase_sector(struct mn_nor *flash, u32 offset)
{
	u32 cs = flash->cs;
	u32 addr;
	u32 size = flash->mtd.erasesize >> (flash->numchips - 1);

	addr = (offset & 0x1fffffff) >> (flash->numchips - 1);

	mn_nor_log("%s: %dKiB at 0x%08x(0x%08x)\n", dev_name(flash->dev),
		   flash->mtd.erasesize / 1024, addr, offset);

	flm_writel(flash, 6, FLMm_SFLASH_WRENCMD(cs >> 1));
	flm_writel(flash, addr, FLMm_SECTOR_ADDR(cs >> 1));
	flm_writel(flash, 1, FLMm_CSn_SERASE(cs >> 1, cs & 1));
	flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));

	wait_cond_adaptive(flash, size / 4096 * 3 * USEC_PER_MSEC, USEC_PER_SEC / HZ,
			   FLMm_CSn_SERASE(cs >> 1, cs & 1), 0);

	flm_writel(flash, 4, FLMm_SFLASH_WRENCMD(cs >> 1));
	flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));

	return 0;
}

/****************************************************************************/

/*
 * MTD implementation
 */

/*
 * Erase an address range on the flash chip.  The address range may extend
 * one or more erase sectors.  Return an error is there is a problem erasing.
 */
static int mn_nor_erase(struct mtd_info *mtd, struct erase_info *instr)
{
	struct mn_nor *flash = mtd_to_mn_nor(mtd);
	u32 addr, len;
	uint32_t rem;

	mn_nor_log("%s: at 0x%llx, len %lld\n", dev_name(flash->dev),
		   (long long)instr->addr, (long long)instr->len);

	div_u64_rem(instr->len, mtd->erasesize, &rem);
	if (rem)
		return -EINVAL;

	addr = instr->addr;
	len = instr->len;

	instr->state = MTD_ERASING;

	mutex_lock(&mn_nor_mutex);

	/* whole-chip erase? */
	if (len == flash->mtd.size) {
		if (erase_chip(flash)) {
			instr->state = MTD_ERASE_FAILED;
			mutex_unlock(&mn_nor_mutex);
			return -EIO;
		}

	/* REVISIT in some cases we could speed up erasing large regions
	 * by using OPCODE_SE instead of OPCODE_BE_4K.  We may have set up
	 * to use "small sector erase", but that's not always optimal.
	 */

	/* "sector"-at-a-time erase */
	} else {
		while (len) {
			if (erase_sector(flash, addr)) {
				instr->state = MTD_ERASE_FAILED;
				mutex_unlock(&mn_nor_mutex);
				return -EIO;
			}

			addr += mtd->erasesize;
			len -= mtd->erasesize;
		}
	}

	mutex_unlock(&mn_nor_mutex);

	instr->state = MTD_ERASE_DONE;
	mtd_erase_callback(instr);

	return 0;
}

/*
 * Read an address range from the flash chip.  The address range
 * may be any size provided it is within the physical boundaries.
 */
static int mn_nor_read(struct mtd_info *mtd, loff_t from, size_t len,
		       size_t *retlen, u_char *buf)
{
	struct mn_nor *flash = mtd_to_mn_nor(mtd);
	void __iomem *read_base;

	mn_nor_log("%s: from 0x%08x, len 0x%x\n", dev_name(flash->dev), (u32)from, (u32)len);

	mutex_lock(&mn_nor_mutex);

	read_base = from + flash->mem_base;
	memcpy(buf, read_base, len);

	*retlen = len;

	mutex_unlock(&mn_nor_mutex);

	return 0;
}

/*
 * Write an address range to the flash chip.  Data must be written in
 * FLASH_PAGESIZE chunks.  The address range may be any size provided
 * it is within the physical boundaries.
 */

#define BASE_WSS_UNIT_SIZE	8U
#define MIN_WSS_UNIT_SIZE	32U
#define MAX_WSS_UNIT_SIZE	512U

static int mn_nor_aligned_write(struct mn_nor *flash, loff_t to, size_t len,
				size_t *retlen, const u_char *buf)
{
	u32 cs = flash->cs;
	phys_addr_t addr = to + flash->phys_mem_base;
	u32 *data = (u32 *)buf;
	unsigned int unit; /* 512, 256, 128, 64, 32 */
	unsigned int order, i;

	while (MIN_WSS_UNIT_SIZE <= len) {
		/*
		 * find the best unit size to satisfy restrictions of
		 * dst(addr) alignment and src(len) size.
		 */
		order = min(__ffs(addr), __fls(len));
		unit = 1U << order;
		unit = min(unit, MAX_WSS_UNIT_SIZE);

		mn_nor_log("to 0x%08x, len 0x%x, unit %d\n", addr, (u32)len, unit);

		wss_writel(flash, (cs << 8) + ((unit >> 3) & 0x3f), WSS_CMD_SET);
		wss_writel(flash, addr, WSS_ADDR_SET);
		for (i = 0; i < (unit >> 2); i++)
			wss_writel(flash, *data++, WSS_BWD(i));
		wss_writel(flash, 1, WSS_CTL);

		addr += unit;
		len -= unit;
		*retlen += unit;

		do {
			cond_resched();
		} while (wss_readl(flash, WSS_CTL));

		do {
			cond_resched();
		} while ((flm_readl(flash, FLMm_FLASH_MONITOR(cs >> 1)) & 0x0f) != 0);
	}

	return 0;
}

static int mn_nor_unaligned_write(struct mn_nor *flash, loff_t to, size_t len,
				  size_t *retlen, const u_char *buf)
{
	u32 cs = flash->cs;
	phys_addr_t addr = to + flash->phys_mem_base;
	const unsigned int unit = BASE_WSS_UNIT_SIZE;
	unsigned int bytes;

	u64 tmp64;
	u32 *ptr32 = (u32 *)&tmp64;
	u8 *ptr8 = (u8 *)&tmp64;
	unsigned int front_size;

	unsigned int i;

#ifdef MN_NOR_USE_LOG_MESSAGE
	void __iomem *write_base = to + flash->mem_base;
#endif

	if ((addr & 0x03) || ((uintptr_t)buf & 0x03))
		mn_nor_log("[CAUTION] unaligned\n");

	while (len && ((addr & (MIN_WSS_UNIT_SIZE - 1)) ||
		       ((uintptr_t)buf & 0x03) ||
		       (len < MIN_WSS_UNIT_SIZE))) {
#ifdef MN_NOR_USE_LOG_MESSAGE
		volatile u64 *ptr64 = (volatile u64 *)((uintptr_t)write_base & ~((uintptr_t)(unit - 1)));
#endif
		mn_nor_log("to 0x%08x, len 0x%x, buf 0x%08x\n", addr, (u32)len, (u32)buf);

		front_size = addr & (unit - 1);
		bytes = unit - front_size;

		if (len < bytes)
			bytes = len;

		tmp64 = ~0ULL;
		memcpy(ptr8 + front_size, buf, bytes);

		mn_nor_log("data:   0x%016llx\n", __swab64(tmp64));
		mn_nor_log("before: 0x%016llx\n", __swab64(*ptr64));

		wss_writel(flash, (cs << 8) + ((unit >> 3) & 0x3f), WSS_CMD_SET);
		wss_writel(flash, addr & ~(unit - 1), WSS_ADDR_SET);
		for (i = 0; i < (unit >> 2); i++)
			wss_writel(flash, ptr32[i], WSS_BWD(i));
		wss_writel(flash, 1, WSS_CTL);

#ifdef MN_NOR_USE_LOG_MESSAGE
		write_base += bytes;
#endif
		buf += bytes;
		addr += bytes;
		len -= bytes;
		*retlen += bytes;

		do {
			cond_resched();
		} while (wss_readl(flash, WSS_CTL));

		do {
			cond_resched();
		} while ((flm_readl(flash, FLMm_FLASH_MONITOR(cs >> 1)) & 0x0f) != 0);

		mn_nor_log("after:  0x%016llx\n", __swab64(*ptr64));
	}

	return 0;
}

static int mn_nor_write(struct mtd_info *mtd, loff_t to, size_t len,
			size_t *retlen, const u_char *buf)
{
	struct mn_nor *flash = mtd_to_mn_nor(mtd);
	u32 cs = flash->cs;
	unsigned long int val0;

	mn_nor_log("%s: to 0x%08x, len 0x%x\n", dev_name(flash->dev), (u32)to, (u32)len);

	mutex_lock(&mn_nor_mutex);

	val0 = readl(flash->lock_base);
	if( val0 == C1LOCKREG_OFF ) {
		while (1) {
			val0 = readl(flash->lock_base);
			mn_nor_log("%s: cpu lock 0x%x\n", dev_name(flash->dev), val0);
			if (val0 != C1LOCKREG_OFF) {
				break;
			}
			if (!in_interrupt()) {
				msleep(1);
			}
		}
	}

	flm_writel(flash, 6, FLMm_SFLASH_WRENCMD(cs >> 1));
	flm_writel(flash, 1, FLMm_FLASH_MODE(cs >> 1));
	flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));

	mn_nor_unaligned_write(flash, to, len, retlen, buf);

	if (len - *retlen)
		mn_nor_aligned_write(flash, to + *retlen, len - *retlen, retlen, buf + *retlen);

	if (len - *retlen)
		mn_nor_unaligned_write(flash, to + *retlen, len - *retlen, retlen, buf + *retlen);

	flm_writel(flash, 4, FLMm_SFLASH_WRENCMD(cs >> 1));
	flm_writel(flash, 1, FLMm_REG_SET(cs >> 1));

	writel(C1LOCKREG_OFF, flash->lock_base);

	mutex_unlock(&mn_nor_mutex);

	mn_nor_log("%s: to 0x%08x, retlen 0x%x\n", dev_name(flash->dev), (u32)to, *retlen);

	return 0;
}

/****************************************************************************/

/*
 * device driver setup and teardown
 */

struct flash_info {
	/* JEDEC id zero means "no ID" (most older chips); otherwise it has
	 * a high byte of zero plus three data bytes: the manufacturer id,
	 * then a two byte device id.
	 */
	u32		jedec_id;
	u16		ext_id;

	/* The size listed here is what works with OPCODE_SE, which isn't
	 * necessarily called a "sector" by the vendor.
	 */
	unsigned	sector_size;
	u16		n_sectors;

	u16		page_size;
	u16		addr_width;

	u16		flags;
#define SECT_4K			0x01	/* OPCODE_BE_4K works uniformly */
#define MN_NOR_NO_ERASE		0x02	/* No erase command needed */
#define SST_WRITE		0x04	/* use SST byte programming */
#define MN_NOR_NO_FR		0x08	/* Can't do fastread */
#define SECT_4K_PMC		0x10	/* OPCODE_BE_4K_PMC works uniformly */
#define MN_NOR_QUAD_READ	0x20	/* Flash supports Quad Read */
};

#define MN_NOR_NAME_SIZE	32

struct mn_nor_device_id {
	char name[MN_NOR_NAME_SIZE];
	kernel_ulong_t driver_data;	/* Data private to the driver */
};

#define INFO(_jedec_id, _ext_id, _sector_size, _n_sectors, _flags)	\
	((kernel_ulong_t)&(struct flash_info) {				\
		.jedec_id = (_jedec_id),				\
		.ext_id = (_ext_id),					\
		.sector_size = (_sector_size),				\
		.n_sectors = (_n_sectors),				\
		.page_size = 256,					\
		.flags = (_flags),					\
	})

#define CAT25_INFO(_sector_size, _n_sectors, _page_size, _addr_width, _flags)	\
	((kernel_ulong_t)&(struct flash_info) {				\
		.sector_size = (_sector_size),				\
		.n_sectors = (_n_sectors),				\
		.page_size = (_page_size),				\
		.addr_width = (_addr_width),				\
		.flags = (_flags),					\
	})

/* NOTE: double check command sets and memory organization when you add
 * more flash chips.  This current list focusses on newer chips, which
 * have been converging on command sets which including JEDEC ID.
 */
static const struct mn_nor_device_id mn_nor_ids[] = {
	/* Macronix */
	{ "mx25l25635e", INFO(0xc22019, 0, 64 * 1024, 512, 0) },

	/* Spansion -- single (large) sector size only, at least
	 * for the chips listed here (without boot sectors).
	 */
	{ "s25fl256s0", INFO(0x010219, 0x4d00, 256 * 1024, 128, 0) },
	{ },
};
MODULE_DEVICE_TABLE(mn_nor, mn_nor_ids);

static const struct mn_nor_device_id *mn_nor_read_id(struct mn_nor *flash)
{
	int tmp;
	u16 code = OPCODE_RDID;
	u8 id[5 * MAX_NUMCHIPS];
	u32 jedec;
	u16 ext_jedec;
	struct flash_info *info;

	u32 numchips = flash->numchips;

	/* JEDEC also defines an optional "extended device information"
	 * string for after vendor-specific data, after the three bytes
	 * we use here.  Supporting some chips might require using it.
	 */
	tmp = mn_nor_write_then_read(flash, &code, 1, id, 5 * numchips);
	if (tmp < 0) {
		mn_nor_log("%s: error %d reading JEDEC ID\n", dev_name(flash->dev), tmp);
		return ERR_PTR(tmp);
	}

	/* don't check chips are same. get first only */
	jedec = id[0 * numchips];
	jedec = jedec << 8;
	jedec |= id[1 * numchips];
	jedec = jedec << 8;
	jedec |= id[2 * numchips];

	ext_jedec = id[3 * numchips] << 8 | id[4 * numchips];

	for (tmp = 0; tmp < ARRAY_SIZE(mn_nor_ids) - 1; tmp++) {
		info = (void *)mn_nor_ids[tmp].driver_data;
		if (info->jedec_id == jedec) {
			if (info->ext_id != 0 && info->ext_id != ext_jedec)
				continue;
			return &mn_nor_ids[tmp];
		}
	}
	dev_err(flash->dev, "unrecognized JEDEC id %06x\n", jedec);
	return ERR_PTR(-ENODEV);
}


static int mn_nor_probe(struct platform_device *pdev)
{
	const struct mn_nor_device_id *id = NULL, *tmp_id;
	struct mn_nor *flash;
	struct flash_info *info;
	unsigned int i;
	struct mtd_part_parser_data ppdata;
	struct device_node *np = pdev->dev.of_node;
	int ret;

	static const char *part_probe_types[] = { "ofpart", NULL };

	const char *name;
	struct resource *mem_regs;
	unsigned int cs;

	u32 clk = 0;	/* clock 0:100MHz, 1:50MHz, 2:25MHz */
	u32 rc = 0;	/* cmd   0:fast read, 1:normal read */
	u32 at = 7;	/* mode  0:Single, 5:Dual, 7:Quad */

	flash = devm_kzalloc(&pdev->dev, sizeof(*flash), GFP_KERNEL);
	if (!flash)
		return -ENOMEM;


	flash->dev = &pdev->dev;
	platform_set_drvdata(pdev, flash);

	if (of_property_read_u32(np, "num-cs", &cs))
		return -ENOENT;
	flash->cs = cs;

	mutex_lock(&mn_nor_mutex);

	/* devm_ioremap_resource() can't map the memory multiple times,
	 * so call of_iomap()
	 */
	flash->flm_base = of_iomap(np, 1);
	if (!flash->flm_base) {
		ret = -EIO;
		goto fail;
	}

	flash->wss_base = of_iomap(np, 2);
	if (!flash->wss_base) {
		ret = -EIO;
		goto fail;
	}

	flash->sys_base = of_iomap(np, 3);
	if (!flash->sys_base) {
		ret = -EIO;
		goto fail;
	}

	flash->lock_base = ioremap_nocache(CPU1LOCKn_START(CPU1LOCK_REG0), CPU1LOCKn_SIZE);
	if (!flash->lock_base) {
		ret = -EIO;
		goto fail;
	}


	flash->numchips = flm_readl(flash, FLMm_SFLASH_NUM(cs >> 1));
	flash->modifier = (flash->numchips == 2) ? 0x0101 : 0x0001;

	/* search nor flash chip */
	name = of_get_property(np, "type", NULL);
	if (!name) {
		ret = -ENOENT;
		goto fail;
	}

	for (i = 0; i < ARRAY_SIZE(mn_nor_ids) - 1; i++) {
		tmp_id = &mn_nor_ids[i];
		if (strcmp(name, tmp_id->name))
			continue;
		id = tmp_id;
		break;
	}

	if (!id) {
		ret = -ENOENT;
		goto fail;
	}

	info = (void *)id->driver_data;

	if (info->jedec_id) {
		const struct mn_nor_device_id *jid;

		jid = mn_nor_read_id(flash);
		if (IS_ERR(jid)) {
			ret = PTR_ERR(jid);
			goto fail;
		} else if (jid != id) {
			/*
			 * JEDEC knows better, so overwrite platform ID. We
			 * can't trust partitions any longer, but we'll let
			 * mtd apply them anyway, since some partitions may be
			 * marked read-only, and we don't want to lose that
			 * information, even if it's not 100% accurate.
			 */
			dev_err(&pdev->dev, "found %s, expected %s\n",
				jid->name, id->name);
			ret = -EINVAL;
			goto fail;
		}
	}

	flash->mtd.name = dev_name(&pdev->dev);
	flash->mtd.type = MTD_NORFLASH;
#if 1
	flash->mtd.writesize = 1;
	flash->mtd.flags = MTD_CAP_NORFLASH;
#else /* make jffs2 use w_buf */
	flash->mtd.writesize = info->page_size * flash->numchips;
	flash->mtd.flags = MTD_WRITEABLE;
#endif
	flash->mtd.size = info->sector_size * flash->numchips * info->n_sectors;
	flash->mtd._erase = mn_nor_erase;
	flash->mtd._read = mn_nor_read;
	flash->mtd._write = mn_nor_write;
	flash->mtd.erasesize = info->sector_size * flash->numchips;

	ppdata.of_node = pdev->dev.of_node;
	flash->mtd.dev.parent = &pdev->dev;
	flash->page_size = info->page_size * flash->numchips;
	/* FIXME: right? 512? ubi uses this. */
	flash->mtd.writebufsize = flash->page_size * flash->numchips;

	clk = flm_readl(flash, FLMm_SFLASH_CLK(cs >> 1));
	clk = (clk == 3) ? 2 : clk;
	rc = flm_readl(flash, FLMm_SFLASH_FAST(cs >> 1));
	at = flm_readl(flash, FLMm_SFLASH_MODE(cs >> 1));

#if 0
	/* FIXME: head.S or bootloader or uITRON or stay? */
	/* disable memory write */
	u32 tmp = sys_readl(flash, NIC_WRFBDn_START(cs));
	tmp &= ~0x80000000;
	sys_writel(flash, tmp, NIC_WRFBDn_START(cs));
#endif

	mem_regs = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!mem_regs) {
		ret = -ENOENT;
		goto fail;
	}
	flash->phys_mem_base = mem_regs->start;

	if (flash->mtd.size < resource_size(mem_regs)) {
		dev_err(&pdev->dev, "flash->mtd.size (0x%08x) < resource_size(mem_regs) (0x%08x)\n",
			(u32)flash->mtd.size, (u32)resource_size(mem_regs));
		ret = -EINVAL;
		goto fail;
	}
	if (flash->mtd.size != resource_size(mem_regs)) {
		dev_info(&pdev->dev, "flash->mtd.size (0x%08x) != resource_size(mem_regs) (0x%08x)\n",
			 (u32)flash->mtd.size, (u32)resource_size(mem_regs));
	}

	flash->mem_base = of_iomap(np, 0);
	if (!flash->mem_base) {
		ret = -EIO;
		goto fail;
	}

	mutex_unlock(&mn_nor_mutex);

	dev_info(&pdev->dev, "%s (%lld Kbytes), clk=%d, rc=%d, at=%d\n",
		 id->name, (long long)flash->mtd.size >> 10, clk, rc, at);

	pr_debug("mtd .name = %s, .size = 0x%llx (%lldMiB) "
			".erasesize = 0x%.8x (%uKiB) .numeraseregions = %d\n",
		flash->mtd.name,
		(long long)flash->mtd.size, (long long)(flash->mtd.size >> 20),
		flash->mtd.erasesize, flash->mtd.erasesize / 1024,
		flash->mtd.numeraseregions);

	if (flash->mtd.numeraseregions)
		for (i = 0; i < flash->mtd.numeraseregions; i++)
			pr_debug("mtd.eraseregions[%d] = { .offset = 0x%llx, "
				".erasesize = 0x%.8x (%uKiB), "
				".numblocks = %d }\n",
				i, (long long)flash->mtd.eraseregions[i].offset,
				flash->mtd.eraseregions[i].erasesize,
				flash->mtd.eraseregions[i].erasesize / 1024,
				flash->mtd.eraseregions[i].numblocks);


	/* partitions should match sector boundaries; and it may be good to
	 * use readonly partitions for writeprotected sectors (BP2..BP0).
	 */
	ret = mtd_device_parse_register(&flash->mtd, part_probe_types, &ppdata, NULL, 0);
	if (ret) {
		dev_err(&pdev->dev, "failed to add partitions with error %d\n", ret);
		goto fail_unlocked;
	}

	return 0;

fail:
	mutex_unlock(&mn_nor_mutex);

fail_unlocked:
	if (flash->mem_base)
		iounmap(flash->mem_base);

	if (flash->flm_base)
		iounmap(flash->flm_base);

	if (flash->wss_base)
		iounmap(flash->wss_base);

	if (flash->sys_base)
		iounmap(flash->sys_base);

	if (flash->lock_base)
		iounmap(flash->lock_base);

	return ret;
}


static int mn_nor_remove(struct platform_device *pdev)
{
	struct mn_nor	*flash = platform_get_drvdata(pdev);

	iounmap(flash->mem_base);
	iounmap(flash->flm_base);
	iounmap(flash->wss_base);
	iounmap(flash->sys_base);
	iounmap(flash->lock_base);

	/* Clean up MTD stuff. */
	return mtd_device_unregister(&flash->mtd);
}


static const struct of_device_id mn_nor_of_dt_ids[] = {
	{.compatible = "panasonic,mn-nor", },
	{},
};
MODULE_DEVICE_TABLE(of, mn_nor_of_dt_ids);

static struct platform_driver mn_nor_driver = {
	.driver = {
		.name	= "mn-nor",
		.of_match_table = mn_nor_of_dt_ids,
		.owner	= THIS_MODULE,
	},
	.probe	= mn_nor_probe,
	.remove	= mn_nor_remove,

	/* REVISIT: many of these chips have deep power-down modes, which
	 * should clearly be entered on suspend() to minimize power use.
	 * And also when they're otherwise idle...
	 */
};

module_platform_driver(mn_nor_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Panasonic Corporation");
MODULE_DESCRIPTION("Panasonic SOCs NOR FLASH Driver");
