/*
 * linux/drivers/mmc/host/gerdac_mmc_pio.c
 *
 * Copyright (C) 20XX-20XX XXX XXX, All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/highmem.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/dma-mapping.h>
#include <linux/dmaengine.h>
#include <linux/mmc/host.h>
#include <linux/mmc/mmc.h>
#include <linux/mmc/slot-gpio.h>
#include <linux/mmc/gerdac.h>
#include <linux/module.h>
#include <linux/pagemap.h>
#include <linux/platform_device.h>
#include <linux/pm_qos.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/scatterlist.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>

#include "gerdac_mmc.h"

#ifdef CONFIG_MMC_USE_HS200
#define EMMC_IOBPERICLKSTOP		0x6C000010U
#define EMMC_IOBSDCTRL1			0x6C00001CU
#define EMMC_IOBSDCTRL2			0x6C000024U
#define EMMC_IOBSDCTRL2_SDDIV		( 0x3U )
#define GERDAC_DASH_EMMC_BASE		0x6C011000U
#define EMMC_CGCTRL2			( GERDAC_DASH_EMMC_BASE + 0x010U )
#define EMMC_CGCTRL3			( GERDAC_DASH_EMMC_BASE + 0x014U )
#define EMMC_SDCLKCTRL			( GERDAC_DASH_EMMC_BASE + 0x01CU )
#define EMMC_SDCLKCTRL_SDDIVSEL_800MHz	( 0x07U )
#endif	/* CONFIG_MMC_USE_HS200 */

void gerdac_mmc_init_mmc_irqs(struct gerdac_mmc_host *host, u32 i)
{
	host->sdcard_irq_mask = i;
	sd_ctrl_write32(host, CTL_IRQ_MASK, host->sdcard_irq_mask);
}

void gerdac_mmc_enable_mmc_irqs(struct gerdac_mmc_host *host, u32 i)
{
	host->sdcard_irq_mask &= ~(i & GERDAC_MASK_IRQ);
	sd_ctrl_write32(host, CTL_IRQ_MASK, host->sdcard_irq_mask);
}

void gerdac_mmc_disable_mmc_irqs(struct gerdac_mmc_host *host, u32 i)
{
	host->sdcard_irq_mask |= (i & GERDAC_MASK_IRQ);
	sd_ctrl_write32(host, CTL_IRQ_MASK, host->sdcard_irq_mask);
}

static void gerdac_mmc_ack_mmc_irqs(struct gerdac_mmc_host *host, u32 i)
{
	sd_ctrl_write32(host, CTL_STATUS, ~i);
}

static void gerdac_mmc_init_sg(struct gerdac_mmc_host *host, struct mmc_data *data)
{
	host->sg_len = data->sg_len;
	host->sg_ptr = data->sg;
	host->sg_orig = data->sg;
	host->sg_off = 0;
}

static int gerdac_mmc_next_sg(struct gerdac_mmc_host *host)
{
	host->sg_ptr = sg_next(host->sg_ptr);
	host->sg_off = 0;
	
	return --host->sg_len;
}

static void gerdac_mmc_enable_sdio_irq(struct mmc_host *mmc, int enable)
{
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	
	if( enable ){
		host->sdio_irq_mask = GERDAC_SDIO_MASK_ALL & ~GERDAC_SDIO_STAT_IOIRQ;
		sd_ctrl_write16(host, CTL_TRANSACTION_CTL, 0x0001);
		sd_ctrl_write16(host, CTL_SDIO_IRQ_MASK, host->sdio_irq_mask);
	}else{
		host->sdio_irq_mask = GERDAC_SDIO_MASK_ALL;
		sd_ctrl_write16(host, CTL_SDIO_IRQ_MASK, host->sdio_irq_mask);
		sd_ctrl_write16(host, CTL_TRANSACTION_CTL, 0x0000);
	}
}

static void gerdac_mmc_set_clock(struct gerdac_mmc_host *host, int new_clock)
{
	u32 clk = 0, clock;
	
#ifdef CONFIG_MMC_USE_HS200
	void __iomem		*vaddr;
	u32 clkdiv;
	if( new_clock == 200000000 ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"new_clock=%d\n",new_clock);
		sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL,  sd_ctrl_read16(host, CTL_SD_CARD_CLK_CTL) & ~0x0100U);

		vaddr = ioremap_nocache(EMMC_IOBPERICLKSTOP, 0x4U);
		clkdiv = *(volatile u32 *)vaddr;
		if(host->pdev->id == 0){
			clkdiv = (clkdiv & (u32)~0x00000218UL) | (u32)0x00000200UL;
		}else if(host->pdev->id == 1){
			clkdiv = (clkdiv & (u32)~0x02300000UL) | (u32)0x02000000UL;
		}else if(host->pdev->id == 2){
			clkdiv = (clkdiv & (u32)~0x0000B000UL) | (u32)0x00008000UL;
		} else{
			return;
		}
		*(volatile u32 *)vaddr = clkdiv;
		iounmap(vaddr);

		vaddr = ioremap_nocache(EMMC_SDCLKCTRL, 0x4U);
		clkdiv = *(volatile u32 *)vaddr;
		clkdiv = ( clkdiv & (u32)~((u32)0x7U << ((u32)4U * host->pdev->id)) ) | (u32)( (u32)0x07U << ((u32)4U * host->pdev->id ) );
		*(volatile u32 *)vaddr = clkdiv;
		iounmap(vaddr);

		vaddr = ioremap_nocache(EMMC_IOBSDCTRL2, 0x4U);
		clkdiv = *(volatile u32 *)vaddr;
		clkdiv = ( clkdiv & (u32)~((u32)0x7fU << ((u32)8U * host->pdev->id)) ) | (u32)( (u32)0x83U << ((u32)8U * host->pdev->id ) );
		*(volatile u32 *)vaddr = clkdiv;
		iounmap(vaddr);

		sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL, 0x0500U);
	}else{
		// sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL,  sd_ctrl_read16(host, CTL_SD_CARD_CLK_CTL) & ~0x0100);

		if( new_clock ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"new_clock=%d\n",new_clock);
			for( clock = host->mmc->f_min, clk = 0x80000080; new_clock >= (clock<<1); clk >>= 1 ){
				clock <<= 1;
			}
	//		clk |= 0x100;
		}

		if( (clk>>22) & 1 ){
			clk |= 0x0400;
		}else{
			;
		}

		sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL, clk & 0x7ff);
	}
#else	/* CONFIG_MMC_USE_HS200 */
	if( new_clock ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"new_clock=%d\n",new_clock);
		for( clock = host->mmc->f_min, clk = 0x80000080; new_clock >= (clock<<1); clk >>= 1 ){
			clock <<= 1;
		}
//		clk |= 0x100;
	}
	
	if( (clk>>22) & 1 ){
		clk |= 0x0400;
	}else{
		;
	}
	
	sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL, clk & 0x7ff);
#endif	/* CONFIG_MMC_USE_HS200 */
	
	msleep(10);
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"new_clock(REG)=0x%04x\n",sd_ctrl_read16(host, CTL_SD_CARD_CLK_CTL));
}

static void gerdac_mmc_clk_stop(struct gerdac_mmc_host *host)
{
	sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL, ~0x0100 & sd_ctrl_read16(host, CTL_SD_CARD_CLK_CTL));
	
	msleep(10);
}

static void gerdac_mmc_clk_start(struct gerdac_mmc_host *host)
{
	sd_ctrl_write16(host, CTL_SD_CARD_CLK_CTL, 0x0100 | sd_ctrl_read16(host, CTL_SD_CARD_CLK_CTL));
	
	msleep(10);
}

static void gerdac_mmc_reset(struct gerdac_mmc_host *host)
{
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"enter.\n" );

	sd_ctrl_write16(host, CTL_RESET_SD, 0x0000);
	msleep(10);
	
	sd_ctrl_write16(host, CTL_RESET_SD, 0x0001);
	msleep(10);
}

static void gerdac_mmc_reset_work(struct work_struct *work)
{
	struct gerdac_mmc_host *host = container_of(work, struct gerdac_mmc_host, delayed_reset_work.work);
	struct mmc_request *mrq;
	unsigned long flags;
	
	spin_lock_irqsave(&host->lock, flags);
	mrq = host->mrq;
	
	/*
	 * is request already finished? Since we use a non-blocking
	 * cancel_delayed_work(), it can happen, that a .set_ios() call preempts
	 * us, so, have to check for IS_ERR(host->mrq)
	 */
	if( IS_ERR_OR_NULL(mrq) || time_is_after_jiffies(host->last_req_ts + msecs_to_jiffies(2000)) ){
//	if( IS_ERR_OR_NULL(mrq) || time_is_after_jiffies(host->last_req_ts + msecs_to_jiffies(5000)) ){
		spin_unlock_irqrestore(&host->lock, flags);
		return;
	}
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"timeout waiting for hardware interrupt (CMD%u)\n",mrq->cmd->opcode);
	gerdac_mmc_debug_regdump( host );
#if 1
pr_err(" ****** %s : timeout ******\n", mmc_hostname(host->mmc));
//while(1);
#endif
	
	if( host->data ){
		host->data->error = -ETIMEDOUT;
	}else if( host->cmd ){
		host->cmd->error = -ETIMEDOUT;
	}else{
		mrq->cmd->error = -ETIMEDOUT;
	}
	
	host->cmd = NULL;
	host->data = NULL;
	host->force_pio = false;
	
	spin_unlock_irqrestore(&host->lock, flags);
	
	gerdac_mmc_reset(host);
	
	/* Ready for new calls */
	host->mrq = NULL;
	
	gerdac_mmc_abort_dma(host);
	mmc_request_done(host->mmc, mrq);
}

/* called with host->lock held, interrupts disabled */
static void gerdac_mmc_finish_request(struct gerdac_mmc_host *host)
{
	struct mmc_request *mrq;
	unsigned long flags;
	
//	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ," done(CMD%u)\n",host->mrq->cmd->opcode);
	
	spin_lock_irqsave(&host->lock, flags);
	
	mrq = host->mrq;
	
	if( IS_ERR_OR_NULL(mrq) ){
		spin_unlock_irqrestore(&host->lock, flags);
		return;
	}
	
	host->cmd = NULL;
	host->data = NULL;
	host->force_pio = false;
	
	cancel_delayed_work(&host->delayed_reset_work);
	
	host->mrq = NULL;
	spin_unlock_irqrestore(&host->lock, flags);
	
	if( mrq->cmd->error || (mrq->data && mrq->data->error) ){
		gerdac_mmc_abort_dma(host);
	}
	
	if( mrq->data ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_PER,"     >>> done\n");
	}
	gerdac_mmc_rtt_log(7);
	
	mmc_request_done(host->mmc, mrq);
}

static void gerdac_mmc_done_work(struct work_struct *work)
{
	struct gerdac_mmc_host *host = container_of(work, struct gerdac_mmc_host, done);
	
	gerdac_mmc_finish_request(host);
}

//★コメント注意！！
/* These are the bitmasks the tmio chip requires to implement the MMC response
 * types. Note that R1 and R6 are the same in this scheme. */
#define APP_CMD        0x0040
#define RESP_NONE      0x0300
#define RESP_R1        0x0400
#define RESP_R1B       0x0500
#define RESP_R2        0x0600
#define RESP_R3        0x0700
#define DATA_PRESENT   0x0800
#define TRANSFER_READ  0x1000
#define TRANSFER_MULTI 0x2000
#define SECURITY_CMD   0x4000

static int gerdac_mmc_start_command(struct gerdac_mmc_host *host, struct mmc_command *cmd)
{
	struct mmc_data *data = host->data;
	int c = cmd->opcode;
	u32 irq_mask = GERDAC_MASK_CMD;
	
	if( !data ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_CMD,"<<CMD%02u ARG %08x                                        >>\n",cmd->opcode, cmd->arg);
	}else{
		gerdac_mmc_debug_log(host,GERDAC_MMC_CMD,"<<CMD%02u ARG %08x LEN %08x                           >>\n",cmd->opcode, cmd->arg, data->blocks*data->blksz);
	}
	
	/* CMD12 is handled by hardware */
	if( cmd->opcode == MMC_STOP_TRANSMISSION && !cmd->arg ){
		sd_ctrl_write16(host, CTL_STOP_INTERNAL_ACTION, 0x001);
		return 0;
	}
	
	switch( mmc_resp_type(cmd) ){
		case MMC_RSP_NONE:	c |= RESP_NONE;	break;
		case MMC_RSP_R1:	c |= RESP_R1;	break;
		case MMC_RSP_R1B:	c |= RESP_R1B;	break;
		case MMC_RSP_R2:	c |= RESP_R2;	break;
		case MMC_RSP_R3:	c |= RESP_R3;	break;
		default:
			gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"Unknown response type 0x%04x(flag=0x%04x)\n",mmc_resp_type(cmd),cmd->flags);
//			return -EINVAL;		★
	}
	
	host->cmd = cmd;
	
	if( cmd->opcode == 53 ){
		c |= SECURITY_CMD;
	}
	if( data ){
		c |= DATA_PRESENT;
		if( data->blocks > 1 ){
			sd_ctrl_write16(host, CTL_STOP_INTERNAL_ACTION, 0x100);
			c |= TRANSFER_MULTI;
		}
		if( data->flags & MMC_DATA_READ ){
			c |= TRANSFER_READ;
		}
	}
	
	if( !host->native_hotplug ){
		irq_mask &= ~(GERDAC_STAT_CARD_REMOVE | GERDAC_STAT_CARD_INSERT);
	}
	gerdac_mmc_enable_mmc_irqs(host, irq_mask);
	
	/* Fire off the command */
	sd_ctrl_write32(host, CTL_ARG_REG, cmd->arg);
	sd_ctrl_write16(host, CTL_SD_CMD, c);
	gerdac_mmc_rtt_log(3);
	
	return 0;
}

//★コメント注意
/*
 * This chip always returns (at least?) as much data as you ask for.
 * I'm unsure what happens if you ask for less than a block. This should be
 * looked into to ensure that a funny length read doesn't hose the controller.
 */
static void gerdac_mmc_pio_irq(struct gerdac_mmc_host *host)
{
	struct mmc_data *data = host->data;
	void *sg_virt;
	unsigned short *buf;
	unsigned int count;
	unsigned long flags;
	
	if( !host->force_pio ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"PIO IRQ in DMA mode!\n");
		return;
	}else if( !data ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"Spurious PIO IRQ\n");
		return;
	}
	
	sg_virt = gerdac_mmc_kmap_atomic(host->sg_ptr, &flags);
	buf = (unsigned short *)(sg_virt + host->sg_off);
	
	count = host->sg_ptr->length - host->sg_off;
	if( count > data->blksz ){
		count = data->blksz;
	}
	
//	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"count: %08x offset: %08x flags %08x\n",count, host->sg_off, data->flags);
	
	/* Transfer the data */
	if( data->flags & MMC_DATA_READ ){
		sd_ctrl_read16_rep(host, CTL_SD_DATA_PORT, buf, count >> 1);
		if( host->sg_off == 0 ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_DMA," Rx(PIO) >>> cmd=%2d,arg=0x%08x(%s F%x A:%05x),blk=0x%04x,cnt=0x%04x,buf=----------,dat=%04x %04x %04x %04x  %04x %04x %04x %04x\n", host->mrq->cmd->opcode, host->mrq->cmd->arg, ((host->mrq->cmd->arg & 0x80000000)?"W":"R"),((host->mrq->cmd->arg)>>28)&0x7, ((host->mrq->cmd->arg)>>9)&0x1ffff ,data->blksz, data->blocks, buf[0],buf[1],buf[2],buf[3],buf[4],buf[5],buf[6],buf[7] );
		}
	}else{
		sd_ctrl_write16_rep(host, CTL_SD_DATA_PORT, buf, count >> 1);
		if( host->sg_off == 0 ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_DMA," Tx(PIO) >>> cmd=%2d,arg=0x%08x(%s F%x A:%05x),blk=0x%04x,cnt=0x%04x,buf=----------,dat=%04x %04x %04x %04x  %04x %04x %04x %04x\n", host->mrq->cmd->opcode, host->mrq->cmd->arg, ((host->mrq->cmd->arg & 0x80000000)?"W":"R"),((host->mrq->cmd->arg)>>28)&0x7, ((host->mrq->cmd->arg)>>9)&0x1ffff ,data->blksz, data->blocks, buf[0],buf[1],buf[2],buf[3],buf[4],buf[5],buf[6],buf[7] );
		}
	}
	
	host->sg_off += count;
	
	gerdac_mmc_kunmap_atomic(host->sg_ptr, &flags, sg_virt);
	
	if( host->sg_off == host->sg_ptr->length ){
		gerdac_mmc_next_sg(host);
	}
	
	return;
}

/* needs to be called with host->lock held */
void gerdac_mmc_do_data_irq(struct gerdac_mmc_host *host)
{
	struct mmc_data *data = host->data;
	struct mmc_command *stop;
	
	host->data = NULL;
	
	if( !data ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"Spurious data end IRQ\n");
		return;
	}
	stop = data->stop;
	
	if( !host->force_pio ){
		unsigned long flags;
		void *sg_virt;
		unsigned short *buf;
		sg_virt = gerdac_mmc_kmap_atomic(host->sg_ptr, &flags);
		buf = (unsigned short *)(sg_virt + host->sg_off);
		if( data->flags & MMC_DATA_READ ){
			while( (sd_sdma_rxctrl_read32(host, 0x14) & 0x00000002) == 0 );
			gerdac_mmc_debug_log(host,GERDAC_MMC_DMA," Rx(DMA) >>> cmd=%2d,arg=0x%08x(%s F%x A:%05x),blk=0x%04x,cnt=0x%04x,buf=0x%08x,dat=%04x %04x %04x %04x  %04x %04x %04x %04x\n", host->mrq->cmd->opcode, host->mrq->cmd->arg, ((host->mrq->cmd->arg & 0x80000000)?"W":"R"),((host->mrq->cmd->arg)>>28)&0x7, ((host->mrq->cmd->arg)>>9)&0x1ffff ,data->blksz, data->blocks, host->sg_ptr->dma_address,buf[0],buf[1],buf[2],buf[3],buf[4],buf[5],buf[6],buf[7] );
			dma_unmap_sg(&host->pdev->dev, host->sg_ptr, host->sg_len, DMA_FROM_DEVICE);
		}else{
			while( (sd_sdma_txctrl_read32(host, 0x14) & 0x00000002) == 0 );
			gerdac_mmc_debug_log(host,GERDAC_MMC_DMA," Tx(DMA) >>> cmd=%2d,arg=0x%08x(%s F%x A:%05x),blk=0x%04x,cnt=0x%04x,buf=0x%08x,dat=%04x %04x %04x %04x  %04x %04x %04x %04x\n", host->mrq->cmd->opcode, host->mrq->cmd->arg, ((host->mrq->cmd->arg & 0x80000000)?"W":"R"),((host->mrq->cmd->arg)>>28)&0x7, ((host->mrq->cmd->arg)>>9)&0x1ffff ,data->blksz, data->blocks, host->sg_ptr->dma_address,buf[0],buf[1],buf[2],buf[3],buf[4],buf[5],buf[6],buf[7] );
			dma_unmap_sg(&host->pdev->dev, host->sg_ptr, host->sg_len, DMA_TO_DEVICE);
		}
		gerdac_mmc_kunmap_atomic(host->sg_ptr, &flags, sg_virt);
//
	}
	
	/* FIXME - return correct transfer count on errors */
	if( !data->error ){
		data->bytes_xfered = data->blocks * data->blksz;
	}else{
		data->bytes_xfered = 0;
	}
	
//★コメント注意
	/*
	 * FIXME: other drivers allow an optional stop command of any given type
	 *        which we dont do, as the chip can auto generate them.
	 *        Perhaps we can be smarter about when to use auto CMD12 and
	 *        only issue the auto request when we know this is the desired
	 *        stop command, allowing fallback to the stop command the
	 *        upper layers expect. For now, we do what works.
	 */
	
	if( stop ){
		if( stop->opcode == MMC_STOP_TRANSMISSION && !stop->arg ){
			sd_ctrl_write16(host, CTL_STOP_INTERNAL_ACTION, 0x000);
		}else{
			BUG();
		}
	}
	
	schedule_work(&host->done);
}

#ifdef CONFIG_MACH_GERDACDASH
static void gerdac_mmc_data_irq(struct gerdac_mmc_host *host, unsigned int stat)
#else
static void gerdac_mmc_data_irq(struct gerdac_mmc_host *host)
#endif
{
	struct mmc_data *data;
	
	spin_lock(&host->lock);
	
	data = host->data;
	if( !data ){
		goto out;
	}
	
#ifdef CONFIG_MACH_GERDACDASH
	/* see commit: 96e0b2ba00ee5dacb12bed6585145ce784ec9153 */
	if (stat & GERDAC_STAT_CRCFAIL || stat & GERDAC_STAT_STOPBIT_ERR ||
	    stat & GERDAC_STAT_TXUNDERRUN) {
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR," -> crc failed %04x %04x stat=%08x\n",
				     sd_ctrl_read16(host, CTL_SD_ERROR_DETAIL_STATUS),
				     sd_ctrl_read16(host, CTL_SD_ERROR_DETAIL_STATUS2),stat);
		data->error = -EILSEQ;
	}
#endif

	gerdac_mmc_do_data_irq(host);
	gerdac_mmc_disable_mmc_irqs(host, GERDAC_MASK_READOP | GERDAC_MASK_WRITEOP);
	
out:
	spin_unlock(&host->lock);
}

static void gerdac_mmc_cmd_irq(struct gerdac_mmc_host *host, unsigned int stat)
{
	struct mmc_command *cmd = host->cmd;
	int i, addr;
	
	spin_lock(&host->lock);
	
	if( !host->cmd ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"Spurious CMD IRQ\n");
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"info=0x%x, mask=0x%x, stat=0x%x, err=0x%x\n",sd_ctrl_read32(host, CTL_STATUS),sd_ctrl_read32(host, CTL_IRQ_MASK),stat,sd_ctrl_read32(host, CTL_SD_ERROR_DETAIL_STATUS));
		goto out;
	}
	
	host->cmd = NULL;
	
//★コメント注意
	/* This controller is sicker than the PXA one. Not only do we need to
	 * drop the top 8 bits of the first response word, we also need to
	 * modify the order of the response for short response command types.
	 */
	
	for( i = 3, addr = CTL_RESPONSE ; i >= 0 ; i--, addr += 4 ){
		cmd->resp[i] = sd_ctrl_read32(host, addr);
	}
	
	if( cmd->flags &  MMC_RSP_136 ){
		cmd->resp[0] = (cmd->resp[0] << 8) | (cmd->resp[1] >> 24);
		cmd->resp[1] = (cmd->resp[1] << 8) | (cmd->resp[2] >> 24);
		cmd->resp[2] = (cmd->resp[2] << 8) | (cmd->resp[3] >> 24);
		cmd->resp[3] <<= 8;
	}else if( cmd->flags & MMC_RSP_R3 ){
		cmd->resp[0] = cmd->resp[3];
	}
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_CMD,"<<                   RES %08x %08x %08x %08x>>\n",cmd->resp[0],cmd->resp[1],cmd->resp[2],cmd->resp[3]);
	
	if( stat & GERDAC_STAT_CMDTIMEOUT ){
//		if( host->pdev->id == 1 )
		gerdac_mmc_debug_log(host,GERDAC_MMC_CMD," -> respense timeout(CMD%02u)\n",cmd->opcode);
		gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_CMDTIMEOUT);
		cmd->error = -ETIMEDOUT;
	}else if( stat & GERDAC_STAT_CRCFAIL && cmd->flags & MMC_RSP_CRC ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"<<CMD%02u ARG %08x -> %s, F%x, adrs:%05x, cnt:%03x%s     >>\n",cmd->opcode, cmd->arg, (cmd->arg&0x80000000?"W":"R"),((cmd->arg)>>28)&0x7, ((cmd->arg)>>9)&0x1ffff,(cmd->arg)&0x1ff,(cmd->arg&0x08000000?"block":"bytes"));
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"<<                   RES %08x %08x %08x %08x>>\n",cmd->resp[0],cmd->resp[1],cmd->resp[2],cmd->resp[3]);
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR," -> crc failed(CMD%02u) %04x %04x stat=%08x\n",cmd->opcode, sd_ctrl_read16(host, CTL_SD_ERROR_DETAIL_STATUS), sd_ctrl_read16(host, CTL_SD_ERROR_DETAIL_STATUS2),stat);
//		gerdac_mmc_debug_regdump( host );
		gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_CRCFAIL);
		cmd->error = -EILSEQ;
	}
	
//★コメント注意
	/* If there is data to handle we enable data IRQs here, and
	 * we will ultimatley finish the request in the data_end handler.
	 * If theres no data or we encountered an error, finish now.
	 */
	if( host->data && !cmd->error ){
		if( host->force_pio ){
			if( host->data->flags & MMC_DATA_READ ){
				gerdac_mmc_enable_mmc_irqs(host, GERDAC_MASK_READOP);
			}else{
				gerdac_mmc_enable_mmc_irqs(host, GERDAC_MASK_WRITEOP);
			}
		}else{
			gerdac_mmc_enable_mmc_irqs(host, GERDAC_STAT_DATAEND);
		}
	}else{
		schedule_work(&host->done);
	}
	
out:
	spin_unlock(&host->lock);
}

static void gerdac_mmc_card_irq_status(struct gerdac_mmc_host *host, int *ireg, int *status)
{
	*status = sd_ctrl_read32(host, CTL_STATUS);
	*ireg = *status & GERDAC_MASK_IRQ & ~host->sdcard_irq_mask;
}

static bool __gerdac_mmc_card_detect_irq(struct gerdac_mmc_host *host, int ireg, int status)
{
	struct mmc_host *mmc = host->mmc;
	
	/* Card insert / remove attempts */
	if( ireg & (GERDAC_STAT_CARD_INSERT | GERDAC_STAT_CARD_REMOVE) ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ," **** Slot:%d detect or remove ****\n", host->pdev->id );
		gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_CARD_INSERT | GERDAC_STAT_CARD_REMOVE);
		if( (((ireg & GERDAC_STAT_CARD_REMOVE) && mmc->card) ||
		     ((ireg & GERDAC_STAT_CARD_INSERT) && !mmc->card)) &&
		    !work_pending(&mmc->detect.work) ){
			mmc_detect_change(host->mmc, msecs_to_jiffies(100));
		}
		
		return true;
	}
	
	return false;
}

irqreturn_t gerdac_mmc_card_detect_irq(int irq, void *devid)
{
	unsigned int ireg, status;
	struct gerdac_mmc_host *host = devid;
	
	gerdac_mmc_card_irq_status(host, &ireg, &status);
	__gerdac_mmc_card_detect_irq(host, ireg, status);
	
	return IRQ_HANDLED;
}
EXPORT_SYMBOL(gerdac_mmc_card_detect_irq);

static bool __gerdac_mmc_sdcard_irq(struct gerdac_mmc_host *host, int ireg, int status)
{
	/* Command completion */
	if( ireg & (GERDAC_STAT_CMDRESPEND | GERDAC_STAT_CMDTIMEOUT) ){
		gerdac_mmc_rtt_log(4);
		gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_CMDRESPEND | GERDAC_STAT_CMDTIMEOUT);
		gerdac_mmc_cmd_irq(host, status);
		return true;
	}
	
	/* Data transfer */
	if( ireg & (GERDAC_STAT_RXRDY | GERDAC_STAT_TXRQ) ){
		gerdac_mmc_rtt_log(5);
		gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_RXRDY | GERDAC_STAT_TXRQ);
		gerdac_mmc_pio_irq(host);
		return true;
	}
	
	/* Data transfer completion */
	if( ireg & GERDAC_STAT_DATAEND ){
		gerdac_mmc_rtt_log(6);
		gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_DATAEND);
#ifdef CONFIG_MACH_GERDACDASH
		gerdac_mmc_data_irq(host, status);
#else
		gerdac_mmc_data_irq(host);
#endif
		return true;
	}
	
	return false;
}

irqreturn_t gerdac_mmc_sdcard_irq(int irq, void *devid)
{
	unsigned int ireg, status;
	struct gerdac_mmc_host *host = devid;
	
	gerdac_mmc_card_irq_status(host, &ireg, &status);
	__gerdac_mmc_sdcard_irq(host, ireg, status);
	
	return IRQ_HANDLED;
}
EXPORT_SYMBOL(gerdac_mmc_sdcard_irq);

irqreturn_t gerdac_mmc_sdio_irq(int irq, void *devid)
{
	struct gerdac_mmc_host *host = devid;
	struct mmc_host *mmc = host->mmc;
	struct gerdac_mmc_data *pdata = host->pdata;
	unsigned int ireg, status;
	
	if( !(pdata->flags & GERDAC_MMC_SDIO_IRQ) ){
		return IRQ_HANDLED;
	}
	
	status = sd_ctrl_read16(host, CTL_SDIO_STATUS);
	ireg = status & GERDAC_SDIO_MASK_ALL & ~host->sdcard_irq_mask;
	
	sd_ctrl_write16(host, CTL_SDIO_STATUS, status & ~GERDAC_SDIO_MASK_ALL);
	
	if( mmc->caps & MMC_CAP_SDIO_IRQ && ireg & GERDAC_SDIO_STAT_IOIRQ ){
		mmc_signal_sdio_irq(mmc);
	}
	
	return IRQ_HANDLED;
}
EXPORT_SYMBOL(gerdac_mmc_sdio_irq);

irqreturn_t gerdac_mmc_irq(int irq, void *devid)
{
	struct gerdac_mmc_host *host = devid;
	unsigned int ireg, status;
	
//	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ," IRQ start\n");
	
	gerdac_mmc_card_irq_status(host, &ireg, &status);
	if( __gerdac_mmc_card_detect_irq(host, ireg, status) ){
		return IRQ_HANDLED;
	}
	
	if( __gerdac_mmc_sdcard_irq(host, ireg, status) ){
		return IRQ_HANDLED;
	}
	
	gerdac_mmc_sdio_irq(irq, devid);
	
	return IRQ_HANDLED;
}
EXPORT_SYMBOL(gerdac_mmc_irq);

static int gerdac_mmc_start_data(struct gerdac_mmc_host *host, struct mmc_data *data)
{
	struct gerdac_mmc_data *pdata = host->pdata;
	
//	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ," setup data transfer: blocksize %08x  nr_blocks %d\n",data->blksz, data->blocks);
	
	/* Some hardware cannot perform 2 byte requests in 4 bit mode */
	if( host->mmc->ios.bus_width == MMC_BUS_WIDTH_4 ){
		int blksz_2bytes = pdata->flags & GERDAC_MMC_BLKSZ_2BYTES;
		
		if( data->blksz < 2 || (data->blksz < 4 && !blksz_2bytes) ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"%s: %d byte block unsupported in 4 bit mode\n", mmc_hostname(host->mmc), data->blksz);
			return -EINVAL;
		}
	}
	
	gerdac_mmc_init_sg(host, data);
	host->data = data;

	/* Set transfer length / blocksize */
	sd_ctrl_write16(host, CTL_SD_XFER_LEN, data->blksz);
	sd_ctrl_write16(host, CTL_XFER_BLK_COUNT, data->blocks);
	
	gerdac_mmc_start_dma(host, data);
	
	return 0;
}

/* Process requests from the MMC layer */
static void gerdac_mmc_request(struct mmc_host *mmc, struct mmc_request *mrq)
{
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	unsigned long flags;
	int ret;
	
	gerdac_mmc_rtt_log(1);
	if( mrq->data ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_PER," REQ >>> cmd=%d, arg=0x%08x, blksz=0x%04x, blocks=0x%04x\n", mrq->cmd->opcode, mrq->cmd->arg, mrq->data->blksz, mrq->data->blocks);
	}
	
	spin_lock_irqsave(&host->lock, flags);
	
	if( host->mrq ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"request not null\n");
		if( IS_ERR(host->mrq) ){
			spin_unlock_irqrestore(&host->lock, flags);
			mrq->cmd->error = -EAGAIN;
			mmc_request_done(mmc, mrq);
			return;
		}
	}
	
	host->last_req_ts = jiffies;
	wmb();
	host->mrq = mrq;
	
	spin_unlock_irqrestore(&host->lock, flags);
	
	gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_CMD_IDX_ERR|GERDAC_STAT_CRCFAIL|GERDAC_STAT_STOPBIT_ERR
								|GERDAC_STAT_DATATIMEOUT|GERDAC_STAT_RXOVERFLOW|GERDAC_STAT_TXUNDERRUN|GERDAC_STAT_CMDTIMEOUT|GERDAC_STAT_ILL_ACCESS);
	gerdac_mmc_ack_mmc_irqs(host, GERDAC_STAT_CMDRESPEND|GERDAC_STAT_DATAEND|GERDAC_STAT_RXRDY|GERDAC_STAT_TXRQ);
	
	if( mrq->data ){
		ret = gerdac_mmc_start_data(host, mrq->data);
		if( ret ){
			goto fail;
		}
	}
	
	ret = gerdac_mmc_start_command(host, mrq->cmd);
	if( !ret ){
		schedule_delayed_work(&host->delayed_reset_work, msecs_to_jiffies(2000));
//		schedule_delayed_work(&host->delayed_reset_work, msecs_to_jiffies(5000));
		return;
	}
	
fail:
	host->force_pio = false;
	host->mrq = NULL;
	mrq->cmd->error = ret;
	mmc_request_done(mmc, mrq);
}

static int gerdac_mmc_clk_update(struct mmc_host *mmc)
{
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	struct gerdac_mmc_data *pdata = host->pdata;
	int ret;
	
	if( !pdata->clk_enable ){
		return -ENOTSUPP;
	}
	
	ret = pdata->clk_enable(host->pdev, &mmc->f_max);
	if( !ret ){
		mmc->f_min = mmc->f_max / 512;
	}
	
	return ret;
}

static void gerdac_mmc_power_on(struct gerdac_mmc_host *host, unsigned short vdd)
{
#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
	// PowerON 3.3V	★最初から1.8V必要か？
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"power_on=1.8V\n");
//	sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & 0xFFFC) | 0x0001);	// 3.3V
	sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & 0xFFFC) | 0x0002);	// 1.8V
#endif
}

static void gerdac_mmc_power_off(struct gerdac_mmc_host *host)
{
#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
	//PowerOFF 0V
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"power_off\n");
	sd_ctrl_write16(host, CTL_BUS_MODE, sd_ctrl_read16(host, CTL_BUS_MODE) & 0xFFFC);
#endif
}

/* Set MMC clock / power. */
static void gerdac_mmc_set_ios(struct mmc_host *mmc, struct mmc_ios *ios)
{
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	unsigned long flags;
	
	mutex_lock(&host->ios_lock);
	
	spin_lock_irqsave(&host->lock, flags);
	if( host->mrq ){
		if( IS_ERR(host->mrq) ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"%s.%d: concurrent .set_ios(), clk %u, mode %u\n", current->comm, task_pid_nr(current), ios->clock, ios->power_mode);
			host->mrq = ERR_PTR(-EINTR);
		}else{
			gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"%s.%d: CMD%u active since %lu, now %lu!\n", current->comm, task_pid_nr(current), host->mrq->cmd->opcode, host->last_req_ts, jiffies);
		}
		spin_unlock_irqrestore(&host->lock, flags);
		
		mutex_unlock(&host->ios_lock);
		return;
	}
	
	host->mrq = ERR_PTR(-EBUSY);
	
	spin_unlock_irqrestore(&host->lock, flags);
	
//★コメント注意
	/*
	 * host->power toggles between false and true in both cases - either
	 * or not the controller can be runtime-suspended during inactivity.
	 * But if the controller has to be kept on, the runtime-pm usage_count
	 * is kept positive, so no suspending actually takes place.
	 */
	if( ios->power_mode == MMC_POWER_ON && ios->clock ){
		if( host->power != GERDAC_MMC_ON_RUN ){
			gerdac_mmc_clk_update(mmc);
		}
		if( host->power == GERDAC_MMC_OFF_STOP ){
			gerdac_mmc_reset(host);
		}
		gerdac_mmc_set_clock(host, ios->clock);
		if( host->power == GERDAC_MMC_OFF_STOP ){
			/* power up SD card and the bus */
			gerdac_mmc_power_on(host, ios->vdd);
		}
		host->power = GERDAC_MMC_ON_RUN;
		/* start bus clock */
		gerdac_mmc_clk_start(host);
	}else if( ios->power_mode != MMC_POWER_UP ){
		unsigned int old_power = host->power;
		
		if( old_power != GERDAC_MMC_OFF_STOP ){
			if( ios->power_mode == MMC_POWER_OFF ){
				gerdac_mmc_power_off(host);
				host->power = GERDAC_MMC_OFF_STOP;
			}else{
				host->power = GERDAC_MMC_ON_STOP;
			}
		}
		
		if( old_power == GERDAC_MMC_ON_RUN ){
			gerdac_mmc_clk_stop(host);
		}
	}
	
	if( host->power != GERDAC_MMC_OFF_STOP ){
		switch( ios->bus_width ){
			case MMC_BUS_WIDTH_1:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"bus_width=1\n");
				sd_ctrl_write16(host, CTL_SD_MEM_CARD_OPT, 0x80e0);
				break;
			case MMC_BUS_WIDTH_4:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"bus_width=4\n");
				sd_ctrl_write16(host, CTL_SD_MEM_CARD_OPT, 0x00e0);
				break;
			case MMC_BUS_WIDTH_8:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"bus_width=8\n");
				sd_ctrl_write16(host, CTL_SD_MEM_CARD_OPT, 0x20e0);
				break;
			default:
				break;
		}
#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
		switch( ios->timing ){
			case MMC_TIMING_LEGACY:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=LEGACY\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) & ~0x0001);			// DDR=0
				sd_ctrl_write16(host, CTL_BUS_MODE, sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0700);				// ACSMODE=0
				sd_ctrl_write16(host, CTL_UHS1MODE, sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003);				// UHS1MODE=0,SDRSEL=0
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) & ~0x0001);				// MMCMODE=0
				break;
			case MMC_TIMING_MMC_HS:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=MMC HS\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) & ~0x0001);			// DDR=0
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0700) | 0x0100);	// ACSMODE=1
				sd_ctrl_write16(host, CTL_UHS1MODE, sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003);				// UHS1MODE=0,SDRSEL=0
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) | 0x0001);					// MMCMODE=1
				break;
			case MMC_TIMING_SD_HS:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=SD HS\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) & ~0x0001);			// DDR=0
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0700) | 0x0100);	// ACSMODE=1
				sd_ctrl_write16(host, CTL_UHS1MODE, sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003);				// UHS1MODE=0,SDRSEL=0
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) & ~0x0001);				// MMCMODE=0
				break;
			case MMC_TIMING_UHS_SDR12:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=UHS SDR12\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) & ~0x0001);			// DDR=0
				sd_ctrl_write16(host, CTL_BUS_MODE, sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0700);				// ACSMODE=0
				sd_ctrl_write16(host, CTL_UHS1MODE, (sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003) | 0x0002);	// UHS1MODE=1,SDRSEL=0
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) & ~0x0001);				// MMCMODE=0
				break;
			case MMC_TIMING_UHS_SDR50:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=UHS SDR50\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) & ~0x0001);			// DDR=0
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0700) | 0x0200);	// ACSMODE=2
				sd_ctrl_write16(host, CTL_UHS1MODE, (sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003) | 0x0003);	// UHS1MODE=1,SDRSEL=1
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) & ~0x0001);				// MMCMODE=0
				break;
			case MMC_TIMING_UHS_DDR50:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=DDR50\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) | 0x0001);				// DDR=1
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0700) | 0x0400);	// ACSMODE=4
				sd_ctrl_write16(host, CTL_UHS1MODE, sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003);				// UHS1MODE=0,SDRSEL=0
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) | 0x0003);					// MMCMODE=3
				break;
#ifdef CONFIG_MMC_USE_HS200
			case MMC_TIMING_MMC_HS200:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"ac_timing=HS200\n");
				sd_ctrl_write16(host, CTL_SDIF_MODE, sd_ctrl_read16(host, CTL_SDIF_MODE) & ~0x0001U);			// DDR=0
				sd_ctrl_write16(host, CTL_UHS1MODE, sd_ctrl_read16(host, CTL_UHS1MODE) & ~0x0003U);				// UHS1MODE=0,SDRSEL=0
				sd_ctrl_write16(host, CTL_MMCMODE, sd_ctrl_read16(host, CTL_MMCMODE) | 0x0001U);					// MMCMODE=1
				break;
#endif	/* CONFIG_MMC_USE_HS200 */
			default:
				break;
		}
		switch( ios->drv_type ){
			case MMC_SET_DRIVER_TYPE_B:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"driver_type=B\n");
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0030) | 0x0000);	// TypeB
				break;
			case MMC_SET_DRIVER_TYPE_A:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"driver_type=A\n");
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0030) | 0x0010);	// TypeA
				break;
			case MMC_SET_DRIVER_TYPE_C:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"driver_type=C\n");
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0030) | 0x0020);	// TypeC
				break;
			case MMC_SET_DRIVER_TYPE_D:
				gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"driver_type=D\n");
				sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & ~0x0030) | 0x0030);	// TypeD
				break;
			default:
				break;
		}
#else
#endif
	}
	
//★コメント注意
	/* Let things settle. delay taken from winCE driver */
	udelay(140);
	if( PTR_ERR(host->mrq) == -EINTR ){
		gerdac_mmc_debug_log(host,GERDAC_MMC_ERR,"%s.%d: IOS interrupted: clk %u, mode %u\n", current->comm, task_pid_nr(current), ios->clock, ios->power_mode);
	}
	host->mrq = NULL;
	
	mutex_unlock(&host->ios_lock);
}

static int gerdac_mmc_get_ro(struct mmc_host *mmc)
{
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	struct gerdac_mmc_data *pdata = host->pdata;
	int ret = mmc_gpio_get_ro(mmc);
	
	if( ret >= 0 ){
		return ret;
	}
	
	return !((pdata->flags & GERDAC_MMC_WRPROTECT_DISABLE) ||
		 (sd_ctrl_read32(host, CTL_STATUS) & GERDAC_STAT_WRPROTECT));
}

static int gerdac_mmc_start_signal_voltage_switch(struct mmc_host *mmc, struct mmc_ios *ios)
{
#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	
	switch (ios->signal_voltage) {
		case MMC_SIGNAL_VOLTAGE_330:
			sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & 0xFFFC) | 0x0001);
			break;
		case MMC_SIGNAL_VOLTAGE_180:
			sd_ctrl_write16(host, CTL_BUS_MODE, (sd_ctrl_read16(host, CTL_BUS_MODE) & 0xFFFC) | 0x0002);
			break;
		case MMC_SIGNAL_VOLTAGE_120:
			/* not support */
			break;
		default:
			/* No signal voltage switch required */
			break;
	}
#endif
	
	return 0;
}

#ifdef CONFIG_MMC_USE_HS200
/*
 * v3.14.79 doesn't have re-tune facility.
 * see commit:
 * bd11e8bd03cae9e0499c34f67c55408566f6a089
 * 031277d4d33d33f0174fbb569ca8f68238175617
 * dfa13ebbe3340e538b988f5608efd9ff2ca7fc35
 * 7ff2760999a86e4d2b1af93dcf0f0d336c309571
 * 4f11997773b6b452b5a0d620c5ac5050e75c227e
 * 90a81489b0a9d7b56df2dcf68498fd3a03deb354
 */

static inline void gerdac_mmc_set_clksmpl(struct gerdac_mmc_host *host, u32 sample)
{
	u32 clksel;
	void __iomem *vaddr;
	void __iomem *cgctrl_vaddr;
	u32 clksel_shift = 0U;

	/* CGCTRL2 */
	if( host->pdev->id == 1 ){			// SD1 CGCTRL2[12]=0
		cgctrl_vaddr = ioremap_nocache(EMMC_CGCTRL2, 0x4U);
		clksel_shift = 12U;
	} else if( host->pdev->id == 2 ){	// SD2 CGCTRL2[13]=0
		cgctrl_vaddr = ioremap_nocache(EMMC_CGCTRL2, 0x4U);
		clksel_shift = 13U;
	/* CGCTRL3 */
	} else if( host->pdev->id == 0 ){	// SD0 CGCTRL3[6]=0
		cgctrl_vaddr = ioremap_nocache(EMMC_CGCTRL3, 0x4U);
		clksel_shift = 6U;
	} else{
		return;
	}
	clksel = *(volatile u32 *)cgctrl_vaddr;
	clksel = clksel & (u32)~( 1UL << clksel_shift );
	*(volatile u32 *)cgctrl_vaddr = clksel;
	iounmap(cgctrl_vaddr);

	/* IOBSDCTRL1 */	// SD0[7-0] / SD1[15-8] / SD2[23-16]
	vaddr = ioremap_nocache(EMMC_IOBSDCTRL1, 0x4U);
	clksel = *(volatile u32 *)vaddr;
	clksel = (clksel & (u32)~(0x7UL << (8UL * host->pdev->id))) | (u32)((sample & 0x7UL) << (8UL * host->pdev->id));
	*(volatile u32 *)vaddr = clksel;
	iounmap(vaddr);

	/* CGCTRL2 */
	if( host->pdev->id == 1 ){			// SD1 CGCTRL2[12]=0
		cgctrl_vaddr = ioremap_nocache(EMMC_CGCTRL2, 0x4U);
		clksel_shift = 12U;
	} else if( host->pdev->id == 2 ){	// SD2 CGCTRL2[13]=0
		cgctrl_vaddr = ioremap_nocache(EMMC_CGCTRL2, 0x4U);
		clksel_shift = 13U;
	/* CGCTRL3 */
	} else if( host->pdev->id == 0 ){	// SD0 CGCTRL3[6]=0
		cgctrl_vaddr = ioremap_nocache(EMMC_CGCTRL3, 0x4U);
		clksel_shift = 6U;
	} else{
		return;
	}
	clksel = *(volatile u32 *)cgctrl_vaddr;
	clksel = clksel | (u32)((u32)1U << clksel_shift);		// SD1 CGCTRL2[12]=1 /  SD2 CGCTRL2[13]=1 /  SD0 CGCTRL3[6]=1
	*(volatile u32 *)cgctrl_vaddr = clksel;
	iounmap(cgctrl_vaddr);

	/* SD_CLK_CTRL */
	clksel = sd_ctrl_read16(host, CTL_SD_CARD_CLK_CTL);
	clksel = ( clksel | (u32)(1UL << 10UL) ) | (u32)~(0xffUL);	// [10][0]=1
	sd_ctrl_write32(host, CTL_SD_CARD_CLK_CTL, clksel);
}

static u32 gerdac_mmc_get_best_clksmpl(struct gerdac_mmc_host *host)
{
	u32 phaseinfo2clksel[4] = {0U, 2U, 6U, 4U};
	u32 phaseinfo = sd_ctrl_read16(host, CTL_UHS1MODE) >> 8;

	return phaseinfo2clksel[phaseinfo];
}

static int gerdac_mmc_execute_tuning(struct mmc_host *mmc, u32 opcode)
{
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	u32 blk_test_buf[128U / sizeof(u32)];
	u8 *blk_test = (u8 *)blk_test_buf;
	u32 blk_size;
	u32 found;
	int ret = 0;

	struct mmc_request mrq = {NULL};
	struct mmc_command cmd = {0};
	struct mmc_command stop = {0};
	struct mmc_data data = {0};
	struct scatterlist sg;

	if( (opcode == MMC_SEND_TUNING_BLOCK_HS200) && (host->pdev->id == 1) ) {
		if( mmc->ios.bus_width == MMC_BUS_WIDTH_8 ) {
			blk_size = 128U;
		} else if( mmc->ios.bus_width == MMC_BUS_WIDTH_4 ) {
			blk_size = 64U;
		} else {
			return -EINVAL;
		}
	} else if( opcode == MMC_SEND_TUNING_BLOCK ) {
		blk_size = 64U;
	} else {
		dev_err(mmc_dev(mmc),
			"Undefined command(%d) for tuning\n", opcode);
		return -EINVAL;
	}

	cmd.opcode = opcode;
	cmd.arg = 0U;
	cmd.flags = MMC_RSP_R1 | MMC_CMD_ADTC;

	stop.opcode = MMC_STOP_TRANSMISSION;
	stop.arg = 0U;
	stop.flags = MMC_RSP_R1B | MMC_CMD_AC;

	data.blksz = blk_size;
	data.blocks = 1U;
	data.flags = MMC_DATA_READ;

	/*
	 * According to the tuning specs, Tuning process
	 * is normally shorter 40 executions of CMD19,
	 * and timeout value should be shorter than 150 ms
	 */
	data.timeout_ns = 150 * NSEC_PER_MSEC;

	data.sg = &sg;
	data.sg_len = 1U;

	sg_init_one(&sg, blk_test, blk_size);
	mrq.cmd = &cmd;
	mrq.stop = &stop;
	mrq.data = &data;
	host->mrq = &mrq;

	found = 4U;
	gerdac_mmc_set_clksmpl(host, found);

	mmc_wait_for_req(mmc, &mrq);

    /* CMDレスポンスエラーであれば100ms待つ	*/
	if( cmd.error != 0UL ) {
		/* LOG	*/
		mdelay(100);
	}

	found = gerdac_mmc_get_best_clksmpl(host);
	gerdac_mmc_set_clksmpl(host, found);
	
	/* Check Commands */
	mmc_wait_for_req(mmc, &mrq);
	
	if( ( cmd.error != 0UL ) || ( data.error != 0UL) ) {
		dev_err(mmc_dev(mmc), "Tuning error: cmd.error:%d, data.error:%d\n",
			cmd.error, data.error);
		ret = -EIO;
	}

	return ret;
}
#endif	/* CONFIG_MMC_USE_HS200 */

static const struct mmc_host_ops gerdac_mmc_ops = {
	.request			= gerdac_mmc_request,
	.set_ios			= gerdac_mmc_set_ios,
	.get_ro				= gerdac_mmc_get_ro,
	.get_cd				= mmc_gpio_get_cd,
	.enable_sdio_irq	= gerdac_mmc_enable_sdio_irq,
	.start_signal_voltage_switch = gerdac_mmc_start_signal_voltage_switch,
#ifdef CONFIG_MMC_USE_HS200
	.execute_tuning 	= gerdac_mmc_execute_tuning,
#endif	/* CONFIG_MMC_USE_HS200 */
};

static int gerdac_mmc_init_ocr(struct gerdac_mmc_host *host)
{
	struct gerdac_mmc_data *pdata = host->pdata;
	struct mmc_host *mmc = host->mmc;
	
	mmc_regulator_get_supply(mmc);
	
	/* use ocr_mask if no regulator */
	if( !mmc->ocr_avail ){
		mmc->ocr_avail =  pdata->ocr_mask;
	}
	
	/*
	 * try again.
	 * There is possibility that regulator has not been probed
	 */
	if( !mmc->ocr_avail ){
		return -EPROBE_DEFER;
	}
	
	return 0;
}

static void gerdac_mmc_of_parse(struct platform_device *pdev, struct gerdac_mmc_data *pdata)
{
	const struct device_node *np = pdev->dev.of_node;
	if( !np ){
		return;
	}
	if( of_get_property(np, "toshiba,mmc-wrprotect-disable", NULL) ){		// ★
		pdata->flags |= GERDAC_MMC_WRPROTECT_DISABLE;
	}
}

int gerdac_mmc_host_probe(struct gerdac_mmc_host **host,
				  struct platform_device *pdev,
				  struct gerdac_mmc_data *pdata)
{
	struct gerdac_mmc_host *_host;
	struct mmc_host *mmc;
	struct resource *res_ctl, *res_sdma_ctl, *res_sdma_rxctl, * res_sdma_txctl;
	int ret;
	u32 irq_mask = GERDAC_MASK_CMD;
	
	gerdac_mmc_of_parse(pdev, pdata);
	
	res_ctl = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	res_sdma_ctl = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	res_sdma_rxctl = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	res_sdma_txctl = platform_get_resource(pdev, IORESOURCE_MEM, 3);
	if( !res_ctl || !res_sdma_ctl || !res_sdma_rxctl || !res_sdma_txctl ){
		return -EINVAL;
	}
	
	mmc = mmc_alloc_host(sizeof(struct gerdac_mmc_host), &pdev->dev);
	if( !mmc ){
		return -ENOMEM;
	}
	
	ret = mmc_of_parse(mmc);
	if( ret < 0 ){
		goto host_free;
	}
	
	pdata->dev = &pdev->dev;
	_host = mmc_priv(mmc);
	_host->pdata = pdata;
	_host->mmc = mmc;
	_host->pdev = pdev;
	platform_set_drvdata(pdev, mmc);
	
	_host->set_pwr = pdata->set_pwr;
	_host->set_clk_div = pdata->set_clk_div;
	
	ret = gerdac_mmc_init_ocr(_host);
	if( ret < 0 ){
		goto host_free;
	}
	
	_host->ctl = ioremap_nocache(res_ctl->start, resource_size(res_ctl));
	_host->sdma_ctl = ioremap_nocache(res_sdma_ctl->start, resource_size(res_sdma_ctl));
	_host->sdma_rxctl = ioremap_nocache(res_sdma_rxctl->start, resource_size(res_sdma_rxctl));
	_host->sdma_txctl = ioremap_nocache(res_sdma_txctl->start, resource_size(res_sdma_txctl));
	if( !_host->ctl || !_host->sdma_ctl || !_host->sdma_rxctl || !_host->sdma_txctl ){
		ret = -ENOMEM;
		goto host_free;
	}

#ifdef	CONFIG_MACH_GERDAC
	{
		void __iomem		*vaddr_base;
		volatile u32		utemp32;
		vaddr_base = ioremap_nocache(0x9C010344, 4);
		utemp32 = *(volatile u32 *)(vaddr_base + 0x0000);
		iounmap(vaddr_base);
		if( _host->pdata->use_dma && (utemp32 == 0x0000) ){
			_host->pdata->use_dma = false;	/* ES1 DMA Disable */
		}
	}
#endif
	
	mmc->ops = &gerdac_mmc_ops;
	mmc->caps |= MMC_CAP_4_BIT_DATA | pdata->capabilities;
	mmc->caps2 |= pdata->capabilities2;
	mmc->max_segs = 1;
	mmc->max_blk_size = 512;
	mmc->max_blk_count = GERDAC_MMC_MAX_REQ_SIZE * (PAGE_CACHE_SIZE / mmc->max_blk_size) * mmc->max_segs;
	mmc->max_req_size = mmc->max_blk_size * mmc->max_blk_count;
	mmc->max_seg_size = mmc->max_req_size;
	
	_host->native_hotplug = !(pdata->flags & GERDAC_MMC_USE_GPIO_CD ||
				  mmc->caps & MMC_CAP_NEEDS_POLL ||
				  mmc->caps & MMC_CAP_NONREMOVABLE ||
				  mmc->slot.cd_irq >= 0);

	_host->power = GERDAC_MMC_OFF_STOP;
	pm_runtime_enable(&pdev->dev);
	ret = pm_runtime_resume(&pdev->dev);
	if( ret < 0 ){
		goto pm_disable;
	}
	
	if( gerdac_mmc_clk_update(mmc) < 0 ){
		mmc->f_max = pdata->hclk;
		mmc->f_min = mmc->f_max / 512;
	}
	
//★コメント注意！！
	/*
	 * There are 4 different scenarios for the card detection:
	 *  1) an external gpio irq handles the cd (best for power savings)
	 *  2) internal sdhi irq handles the cd
	 *  3) a worker thread polls the sdhi - indicated by MMC_CAP_NEEDS_POLL
	 *  4) the medium is non-removable - indicated by MMC_CAP_NONREMOVABLE
	 *
	 *  While we increment the runtime PM counter for all scenarios when
	 *  the mmc core activates us by calling an appropriate set_ios(), we
	 *  must additionally ensure that in case 2) the tmio mmc hardware stays
	 *  powered on during runtime for the card detection to work.
	 */
	if( _host->native_hotplug ){
		pm_runtime_get_noresume(&pdev->dev);
	}
	
	gerdac_mmc_clk_stop(_host);
	gerdac_mmc_reset(_host);
	
	_host->sdcard_irq_mask = sd_ctrl_read32(_host, CTL_IRQ_MASK);
	gerdac_mmc_init_mmc_irqs(_host, GERDAC_MASK_ALL);
	
	/* Unmask the IRQs we want to know about */
	irq_mask |= GERDAC_MASK_READOP;
	irq_mask |= GERDAC_MASK_WRITEOP;
	if( !_host->native_hotplug ){
		irq_mask &= ~(GERDAC_STAT_CARD_REMOVE | GERDAC_STAT_CARD_INSERT);
	}
	
	_host->sdcard_irq_mask &= ~irq_mask;
	
	if( pdata->flags & GERDAC_MMC_SDIO_IRQ ){
		gerdac_mmc_enable_sdio_irq(mmc, 0);
	}
	
	spin_lock_init(&_host->lock);
	mutex_init(&_host->ios_lock);
	
	/* Init delayed work for request timeouts */
	INIT_DELAYED_WORK(&_host->delayed_reset_work, gerdac_mmc_reset_work);
	INIT_WORK(&_host->done, gerdac_mmc_done_work);
	
	ret = mmc_add_host(mmc);
	if( pdata->clk_disable ){
		pdata->clk_disable(pdev);
	}
	if( ret < 0 ){
		gerdac_mmc_host_remove(_host);
		return ret;
	}
	
	dev_pm_qos_expose_latency_limit(&pdev->dev, 100);
	
	*host = _host;
	
	return 0;
	
pm_disable:
	pm_runtime_disable(&pdev->dev);
	iounmap(_host->ctl);
host_free:
	mmc_free_host(mmc);
	
	return ret;
}
EXPORT_SYMBOL(gerdac_mmc_host_probe);

void gerdac_mmc_host_remove(struct gerdac_mmc_host *host)
{
	struct platform_device *pdev = host->pdev;
	struct mmc_host *mmc = host->mmc;
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"enter.\n" );
	
	if( !host->native_hotplug ){
		pm_runtime_get_sync(&pdev->dev);
	}
	
	dev_pm_qos_hide_latency_limit(&pdev->dev);
	
	mmc_remove_host(mmc);
	cancel_work_sync(&host->done);
	cancel_delayed_work_sync(&host->delayed_reset_work);
	
	pm_runtime_put_sync(&pdev->dev);
	pm_runtime_disable(&pdev->dev);
	
	iounmap(host->ctl);
	iounmap(host->sdma_ctl);
	mmc_free_host(mmc);
}
EXPORT_SYMBOL(gerdac_mmc_host_remove);

#ifdef CONFIG_PM
int gerdac_mmc_host_suspend(struct device *dev)
{
	struct mmc_host *mmc = dev_get_drvdata(dev);
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"enter.\n" );
	
	gerdac_mmc_init_mmc_irqs(host, GERDAC_MASK_ALL);
	
	return 0;
}
EXPORT_SYMBOL(gerdac_mmc_host_suspend);

int gerdac_mmc_host_resume(struct device *dev)
{
	struct mmc_host *mmc = dev_get_drvdata(dev);
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"enter.\n" );
	
	gerdac_mmc_enable_dma(host, true);
	
	/* The MMC core will perform the complete set up */
	host->resuming = true;
	
	return 0;
}
EXPORT_SYMBOL(gerdac_mmc_host_resume);

#endif	/* CONFIG_PM */

int gerdac_mmc_host_runtime_suspend(struct device *dev)
{
	struct mmc_host *mmc = dev_get_drvdata(dev);
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"enter.\n" );
	
	return 0;
}
EXPORT_SYMBOL(gerdac_mmc_host_runtime_suspend);

int gerdac_mmc_host_runtime_resume(struct device *dev)
{
	struct mmc_host *mmc = dev_get_drvdata(dev);
	struct gerdac_mmc_host *host = mmc_priv(mmc);
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"enter.\n" );
	
	gerdac_mmc_enable_dma(host, true);
	
	return 0;
}
EXPORT_SYMBOL(gerdac_mmc_host_runtime_resume);

MODULE_LICENSE("GPL v2");
