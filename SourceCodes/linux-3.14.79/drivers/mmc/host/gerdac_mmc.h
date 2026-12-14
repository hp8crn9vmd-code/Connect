/*
 * linux/drivers/mmc/host/gerdac_mmc.h
 *
 * Copyright (C) 20XX-20XX XXX XXX, All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 */

#ifndef GERDAC_MMC_H
#define GERDAC_MMC_H

#include <linux/highmem.h>
#include <linux/mmc/gerdac.h>
#include <linux/mutex.h>
#include <linux/pagemap.h>
#include <linux/scatterlist.h>
#include <linux/spinlock.h>

#include <asm/rt3.h>

/* Definitions for values the CTRL_SDIO_STATUS register can take. */
#define GERDAC_SDIO_STAT_IOIRQ		0x0001
#define GERDAC_SDIO_STAT_EXPUB52	0x4000
#define GERDAC_SDIO_STAT_EXWT		0x8000
#define GERDAC_SDIO_MASK_ALL		0xc007

/* Define some IRQ masks */
/* This is the mask used at reset by the chip */
#define GERDAC_MASK_ALL				0x837f031d
#define GERDAC_MASK_READOP			(GERDAC_STAT_RXRDY | GERDAC_STAT_DATAEND)
#define GERDAC_MASK_WRITEOP			(GERDAC_STAT_TXRQ | GERDAC_STAT_DATAEND)
#define GERDAC_MASK_CMD				(GERDAC_STAT_CMDRESPEND | GERDAC_STAT_CMDTIMEOUT | \
										GERDAC_STAT_CARD_REMOVE | GERDAC_STAT_CARD_INSERT)
#define GERDAC_MASK_IRQ				(GERDAC_MASK_READOP | GERDAC_MASK_WRITEOP | GERDAC_MASK_CMD)

struct gerdac_mmc_data;

/*
 * We differentiate between the following 3 power states:
 * 1. card slot powered off, controller stopped. This is used, when either there
 *    is no card in the slot, or the card really has to be powered down.
 * 2. card slot powered on, controller stopped. This is used, when a card is in
 *    the slot, but no activity is currently taking place. This is a power-
 *    saving mode with card-state preserved. This state can be entered, e.g.
 *    when MMC clock-gating is used.
 * 3. card slot powered on, controller running. This is the actual active state.
 */
enum gerdac_mmc_power {
	GERDAC_MMC_OFF_STOP,	/* card power off, controller stopped */
	GERDAC_MMC_ON_STOP,		/* card power on, controller stopped */
	GERDAC_MMC_ON_RUN,		/* card power on, controller running */
};

struct gerdac_mmc_host {
	void __iomem			*ctl;
	void __iomem			*sdma_ctl;
	void __iomem			*sdma_rxctl;
	void __iomem			*sdma_txctl;
	struct mmc_command      *cmd;
	struct mmc_request      *mrq;
	struct mmc_data         *data;
	struct mmc_host         *mmc;

	/* Controller and card power state */
	enum gerdac_mmc_power	power;

	/* Callbacks for clock / power control */
	void (*set_pwr)(struct platform_device *host, int state);
	void (*set_clk_div)(struct platform_device *host, int state);

	/* pio related stuff */
	struct scatterlist      *sg_ptr;
	struct scatterlist      *sg_orig;
	unsigned int            sg_len;
	unsigned int            sg_off;

	struct platform_device *pdev;
	struct gerdac_mmc_data *pdata;

	/* DMA support */
	bool					force_pio;

	/* Track lost interrupts */
	struct delayed_work		delayed_reset_work;
	struct work_struct		done;

	/* Cache IRQ mask */
	u32						sdcard_irq_mask;
	u32						sdio_irq_mask;

	spinlock_t				lock;		/* protect host private data */
	unsigned long			last_req_ts;
	struct mutex			ios_lock;	/* protect set_ios() context */
	bool					native_hotplug;
	bool					resuming;
};

int gerdac_mmc_host_probe(struct gerdac_mmc_host **host,
			struct platform_device *pdev,
			struct gerdac_mmc_data *pdata);
void gerdac_mmc_host_remove(struct gerdac_mmc_host *host);
void gerdac_mmc_do_data_irq(struct gerdac_mmc_host *host);

void gerdac_mmc_init_mmc_irqs(struct gerdac_mmc_host *host, u32 i);
void gerdac_mmc_enable_mmc_irqs(struct gerdac_mmc_host *host, u32 i);
void gerdac_mmc_disable_mmc_irqs(struct gerdac_mmc_host *host, u32 i);
irqreturn_t gerdac_mmc_irq(int irq, void *devid);
irqreturn_t gerdac_mmc_sdcard_irq(int irq, void *devid);
irqreturn_t gerdac_mmc_card_detect_irq(int irq, void *devid);
irqreturn_t gerdac_mmc_sdio_irq(int irq, void *devid);

static inline char *gerdac_mmc_kmap_atomic(struct scatterlist *sg,
					 unsigned long *flags)
{
	local_irq_save(*flags);
	return kmap_atomic(sg_page(sg)) + sg->offset;
}

static inline void gerdac_mmc_kunmap_atomic(struct scatterlist *sg,
					  unsigned long *flags, void *virt)
{
	kunmap_atomic(virt - sg->offset);
	local_irq_restore(*flags);
}

void gerdac_mmc_start_dma(struct gerdac_mmc_host *host, struct mmc_data *data);
void gerdac_mmc_enable_dma(struct gerdac_mmc_host *host, bool enable);
void gerdac_mmc_abort_dma(struct gerdac_mmc_host *host);
void gerdac_mmc_sdmac_kick( struct gerdac_mmc_host *host, u32 buf, u32 size, bool read );

#ifdef CONFIG_PM
int gerdac_mmc_host_suspend(struct device *dev);
int gerdac_mmc_host_resume(struct device *dev);
#else	/* CONFIG_PM */
#define gerdac_mmc_host_suspend NULL
#define gerdac_mmc_host_resume NULL
#endif	/* CONFIG_PM */

int gerdac_mmc_host_runtime_suspend(struct device *dev);
int gerdac_mmc_host_runtime_resume(struct device *dev);

//==============
// for debug
//==============
//	select
#define	GERDAC_MMC_LOG							// defined:on
#define	GERDAC_MMC_LOG_SDIO_ON		1			// Slot0 1:on 0:off
#define	GERDAC_MMC_LOG_EMMC_ON		1			// Slot1 1:on 0:off
#define	GERDAC_MMC_LOG_SD_ON		1			// Slot2 1:on 0:off
#define	GERDAC_MMC_LOG_LEVEL		KERN_INFO	// KERN_EMERG	:0
												// KERN_ALERT	:1
												// KERN_CRIT	:2
												// KERN_ERR		:3
												// KERN_WARNING	:4(default)
												// KERN_NOTICE	:5
												// KERN_INFO	:6
												// KERN_DEBUG	:7
#define	GERDAC_MMC_LOG_FUNCLINE		0			// 1:on 0:off

//#define	GERDAC_MMC_USE_RTT					// Real Time Trace(user log)
#define	GERDAC_MMC_MAX_REQ_SIZE		16			// * 4KB unit
//==============
#ifdef	GERDAC_MMC_LOG

enum{
	GERDAC_MMC_REG = 0,
	GERDAC_MMC_DMA,
	GERDAC_MMC_CMD,
	GERDAC_MMC_SEQ,
	GERDAC_MMC_ERR,
	GERDAC_MMC_PER,
};
#define	gerdac_mmc_debug_log(host,type,fmt,...)																			\
{																														\
	u32	id = host->pdev->id;																							\
	if( (id == 0 && GERDAC_MMC_LOG_SDIO_ON)																				\
		|| (id == 1 && GERDAC_MMC_LOG_EMMC_ON)																			\
			|| (id == 2 && GERDAC_MMC_LOG_SD_ON) ){																		\
		switch( type ){																									\
			case GERDAC_MMC_ERR:																						\
					if( GERDAC_MMC_LOG_FUNCLINE ){																		\
						printk(GERDAC_MMC_LOG_LEVEL"#sdif%d# %-32s:%4d: "fmt,id,__FUNCTION__,__LINE__,##__VA_ARGS__);	\
					}else{																								\
						printk(GERDAC_MMC_LOG_LEVEL"#sdif%d# : "fmt,id,##__VA_ARGS__);									\
					}																									\
				break;																									\
				case GERDAC_MMC_DMA:																					\
			case GERDAC_MMC_SEQ:																						\
			case GERDAC_MMC_CMD:																						\
				case GERDAC_MMC_PER:																					\
			case GERDAC_MMC_REG:																						\
			default:																									\
				break;																									\
		}																												\
	}																													\
}
#define	gerdac_mmc_debug_regdump(host)																																		\
{																																											\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"  == SDIP Register Dump ================================\n" );																		\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   CMD    =0x%08x, ARG    =0x%08x\n",sd_ctrl_read16(host,CTL_SD_CMD),sd_ctrl_read32(host,CTL_ARG_REG) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   STOP   =0x%08x, SECCNT =0x%08x\n",sd_ctrl_read16(host,CTL_STOP_INTERNAL_ACTION),sd_ctrl_read16(host,CTL_XFER_BLK_COUNT) );		\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   INFO1/2=0x%08x, MASK1/2=0x%08x\n",sd_ctrl_read32(host,CTL_STATUS),sd_ctrl_read32(host,CTL_IRQ_MASK) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   CLKCTRL=0x%08x, SIZE   =0x%08x\n",sd_ctrl_read16(host,CTL_SD_CARD_CLK_CTL),sd_ctrl_read16(host,CTL_SD_XFER_LEN) );				\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   OPTION =0x%08x, ERR1/2 =0x%08x\n",sd_ctrl_read16(host,CTL_SD_MEM_CARD_OPT),sd_ctrl_read32(host,CTL_SD_ERROR_DETAIL_STATUS) );	\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   IOMODE =0x%08x, IOINFO =0x%08x\n",sd_ctrl_read16(host,CTL_TRANSACTION_CTL),sd_ctrl_read16(host,CTL_SDIO_STATUS) );				\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   IOMASK =0x%08x, CC_EXT =0x%08x\n",sd_ctrl_read16(host,CTL_SDIO_IRQ_MASK),sd_ctrl_read16(host,CTL_DMA_ENABLE) );					\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   SFTRST =0x%08x, VERSION=0x%08x\n",sd_ctrl_read16(host,CTL_RESET_SD),sd_ctrl_read16(host,CTL_VERSION) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   HOST_MD=0x%08x, IF_MODE=0x%08x\n",sd_ctrl_read16(host,CTL_HOST_MODE),sd_ctrl_read16(host,CTL_SDIF_MODE) );						\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   UHS1_MD=0x%08x, MMC_MD =0x%08x\n",sd_ctrl_read16(host,CTL_UHS1MODE),sd_ctrl_read16(host,CTL_MMCMODE) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"  == SDMAC Register Dump ===============================\n" );																		\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx CTL1=0x%08x, Rx CTR1=0x%08x\n",sd_sdma_txctrl_read32(host, 0x00),sd_sdma_rxctrl_read32(host, 0x00) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx CTL2=0x%08x, Rx CTR2=0x%08x\n",sd_sdma_txctrl_read32(host, 0x04),sd_sdma_rxctrl_read32(host, 0x04) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx STAT=0x%08x, Rx STAT=0x%08x\n",sd_sdma_txctrl_read32(host, 0x10),sd_sdma_rxctrl_read32(host, 0x10) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx IR  =0x%08x, Rx IR  =0x%08x\n",sd_sdma_txctrl_read32(host, 0x14),sd_sdma_rxctrl_read32(host, 0x14) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx IE  =0x%08x, Rx IE  =0x%08x\n",sd_sdma_txctrl_read32(host, 0x18),sd_sdma_rxctrl_read32(host, 0x18) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx ID  =0x%08x, Rx ID  =0x%08x\n",sd_sdma_txctrl_read32(host, 0x1C),sd_sdma_rxctrl_read32(host, 0x1C) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx SRCM=0x%08x, Rx SRCM=0x%08x\n",sd_sdma_txctrl_read32(host, 0x20),sd_sdma_rxctrl_read32(host, 0x20) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx DSTM=0x%08x, Rx DSTM=0x%08x\n",sd_sdma_txctrl_read32(host, 0x24),sd_sdma_rxctrl_read32(host, 0x24) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx SRCA=0x%08x, Rx SRCA=0x%08x\n",sd_sdma_txctrl_read32(host, 0x28),sd_sdma_rxctrl_read32(host, 0x28) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx DSTA=0x%08x, Rx DSTA=0x%08x\n",sd_sdma_txctrl_read32(host, 0x2C),sd_sdma_rxctrl_read32(host, 0x2C) );							\
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"   Tx SIZE=0x%08x, Rx SIZE=0x%08x\n",sd_sdma_txctrl_read32(host, 0x30),sd_sdma_rxctrl_read32(host, 0x30) );							\
}
#else	/* GERDAC_MMC_LOG */
#define	gerdac_mmc_debug_log(host,type,fmt,...)
#define	gerdac_mmc_debug_regdump(host)
#endif	/* GERDAC_MMC_LOG */
//=======
#ifdef	GERDAC_MMC_USE_RTT
#define	gerdac_mmc_rtt_log(int)		\
{									\
	_TRC_usr_log(int);				\
}
#define	gerdac_mmc_rtt_log_start()	\
{									\
	_TRC_sta_log();					\
}
#define	gerdac_mmc_rtt_log_stop()	\
{									\
	_TRC_stp_log();					\
}
#else	/* GERDAC_MMC_USE_RTT */
#define	gerdac_mmc_rtt_log(int)
#define	gerdac_mmc_rtt_log_start()
#define	gerdac_mmc_rtt_log_stop()
#endif	/* GERDAC_MMC_USE_RTT */
//=======
static inline u16 sd_ctrl_read16(struct gerdac_mmc_host *host, int addr)
{
	u16 val;
	
	val = readw(host->ctl + (addr << host->pdata->bus_shift));
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDIP    REG R]0x%04x,0x%04x\n", (unsigned int)(addr << host->pdata->bus_shift),(unsigned int)val);
	
	return val;
}

static inline void sd_ctrl_read16_rep(struct gerdac_mmc_host *host, int addr, u16 *buf, int count)
{
	readsw(host->ctl + (addr << host->pdata->bus_shift), buf, count);
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDIP    REG R]0x%04x,0x%04x...\n", (unsigned int)(addr << host->pdata->bus_shift),(unsigned int)buf[0]);
}

static inline u32 sd_ctrl_read32(struct gerdac_mmc_host *host, int addr)
{
	u32 val;
	
	val = readw(host->ctl + (addr << host->pdata->bus_shift)) |
			readw(host->ctl + ((addr + 2) << host->pdata->bus_shift)) << 16;
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDIP    REG R]0x%04x,0x%08x\n", (unsigned int)(addr << host->pdata->bus_shift),(unsigned int)val);
	
	return val;
}

static inline void sd_ctrl_write16(struct gerdac_mmc_host *host, int addr, u16 val)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDIP    REG W]0x%04x,0x%04x\n", (unsigned int)(addr << host->pdata->bus_shift),(unsigned int)val);
	writew(val, host->ctl + (addr << host->pdata->bus_shift));
}

static inline void sd_ctrl_write16_rep(struct gerdac_mmc_host *host, int addr,
		u16 *buf, int count)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDIP    REG W]0x%04x,0x%04x...\n", (unsigned int)(addr << host->pdata->bus_shift),(unsigned int)buf[0]);
	writesw(host->ctl + (addr << host->pdata->bus_shift), buf, count);
}

static inline void sd_ctrl_write32(struct gerdac_mmc_host *host, int addr, u32 val)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDIP    REG W]0x%04x,0x%08x\n", (unsigned int)(addr << host->pdata->bus_shift),(unsigned int)val);
	writew(val, host->ctl + (addr << host->pdata->bus_shift));
	writew(val >> 16, host->ctl + ((addr + 2) << host->pdata->bus_shift));
}

//=======
static inline u32 sd_sdma_ctrl_read32(struct gerdac_mmc_host *host, int addr)
{
	u32 val;
	
	val = readl(host->sdma_ctl + addr);
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDMA    REG R]0x%04x,0x%08x\n", (unsigned int)(addr),(unsigned int)val);
	
	return val;
}
static inline void sd_sdma_ctrl_write32(struct gerdac_mmc_host *host, int addr, u32 val)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDMA    REG W]0x%04x,0x%08x\n", (unsigned int)(addr),(unsigned int)val);
	writel(val, host->sdma_ctl + addr);
}
static inline u32 sd_sdma_rxctrl_read32(struct gerdac_mmc_host *host, int addr)
{
	u32 val;
	
	val = readl(host->sdma_rxctl + addr);
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDMA-RX REG R]0x%04x,0x%08x\n", (unsigned int)(addr),(unsigned int)val);
	
	return val;
}
static inline void sd_sdma_rxctrl_write32(struct gerdac_mmc_host *host, int addr, u32 val)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDMA-RX REG W]0x%04x,0x%08x\n", (unsigned int)(addr),(unsigned int)val);
	writel(val, host->sdma_rxctl + addr);
}
static inline u32 sd_sdma_txctrl_read32(struct gerdac_mmc_host *host, int addr)
{
	u32 val;
	
	val = readl(host->sdma_txctl + addr);
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDMA-TX REG R]0x%04x,0x%08x\n", (unsigned int)(addr),(unsigned int)val);
	
	return val;
}
static inline void sd_sdma_txctrl_write32(struct gerdac_mmc_host *host, int addr, u32 val)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_REG,"  [SDMA-TX REG W]0x%04x,0x%08x\n", (unsigned int)(addr),(unsigned int)val);
	writel(val, host->sdma_txctl + addr);
}
//=======

#endif	/* GERDAC_MMC_H */
