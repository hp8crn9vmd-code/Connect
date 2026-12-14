/*
 * linux/drivers/mmc/host/gerdac_mmc_dma.c
 *
 * Copyright (C) 20XX-20XX XXX XXX, All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 */

#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/dmaengine.h>
#include <linux/mmc/host.h>
#include <linux/mmc/gerdac.h>
#include <linux/module.h>
#include <linux/pagemap.h>
#include <linux/scatterlist.h>

#include "gerdac_mmc.h"

#define GERDAC_MMC_MIN_DMA_LEN		8

void gerdac_mmc_enable_dma(struct gerdac_mmc_host *host, bool enable)
{
//★DMA許可
}

void gerdac_mmc_abort_dma(struct gerdac_mmc_host *host)
{
	gerdac_mmc_enable_dma(host, false);
	
//★DMA強制停止
	
	gerdac_mmc_enable_dma(host, true);
}

static void gerdac_mmc_sdmac_init( struct gerdac_mmc_host *host )
{
	// DMAC全体設定(レート制御):CDGSD_PERFCNFG
	sd_sdma_ctrl_write32(host, 0x08, sd_sdma_ctrl_read32(host, 0x08) & ~0x00010000);
	// 各種資源のパラメータ設定(レート制御関連)
	;
	// 各種資源のパラメータ設定(リングバッファ関連)
	;
}

void gerdac_mmc_sdmac_kick( struct gerdac_mmc_host *host, u32 buf, u32 size, bool read )
{
	u16	id;
	
	if( read ){
		id = host->pdata->slave_id_rx;
		// チャネル状態確認			:CDGSD_CHnSTAT.bit4
		if( sd_sdma_rxctrl_read32(host, 0x10) & 0x00000010 ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_ERR," ----------------->DMA Rx kick over!!\n");
//			return -EINVAL;
		}
		
		// チャネル制御				:CDGSD_CHnCTRL1 and CDGSD_CHnCTRL2
//		sd_sdma_rxctrl_write32(host, 0x00, 0x00000080);	/* default */
//		sd_sdma_rxctrl_write32(host, 0x04, 0x00000006);	/* default(優先度レベル6低) */
		
		// アドレッシングモード設定	:CDGSD_CHnSRCAMODE and CDGSD_CHnDSTAMODE
		sd_sdma_rxctrl_write32(host, 0x20, 0x00000020);
//		sd_sdma_rxctrl_write32(host, 0x20, 0x70000020);	/* TUNIT=64byte */
		sd_sdma_rxctrl_write32(host, 0x24, 0x00000000);
		
		// 開始アドレス設定			:CDGSD_CHnSRCSTRTADRS and CDGSD_CHnDSTSTRTADRS
		sd_sdma_rxctrl_write32(host, 0x28, 0x00000000);		/* src */
		sd_sdma_rxctrl_write32(host, 0x2C, (u32)buf);		/* dst */
		
		// 転送サイズ設定			:CDGSD_CHnSIZE
		sd_sdma_rxctrl_write32(host, 0x30, size);
		
		// 割込み要因クリア			:CDGSD_CHnIR
		sd_sdma_rxctrl_write32(host, 0x14, sd_sdma_rxctrl_read32(host, 0x14));
		
		// 割込み許可				:CDGSD_CHnIE
		sd_sdma_rxctrl_write32(host, 0x18, 0x00022012);
	
	}else{
		id = host->pdata->slave_id_tx;
		// チャネル状態確認			:CDGSD_CHnSTAT.bit4
		if( sd_sdma_txctrl_read32(host, 0x10) & 0x00000010 ){
			gerdac_mmc_debug_log(host,GERDAC_MMC_ERR," ----------------->DMA Tx kick over!!\n");
//			return -EINVAL;
		}
		
		// チャネル制御				:CDGSD_CHnCTRL1 and CDGSD_CHnCTRL2
//		sd_sdma_txctrl_write32(host, 0x00, 0x00000080);	/* default */
//		sd_sdma_txctrl_write32(host, 0x04, 0x00000006);	/* default(優先度レベル6低) */
		
		// アドレッシングモード設定	:CDGSD_CHnSRCAMODE and CDGSD_CHnDSTAMODE
		sd_sdma_txctrl_write32(host, 0x20, 0x00000000);
		sd_sdma_txctrl_write32(host, 0x24, 0x00000020);
//		sd_sdma_txctrl_write32(host, 0x24, 0x70000020);	/* TUNIT=64byte */
		
		// 開始アドレス設定			:CDGSD_CHnSRCSTRTADRS and CDGSD_CHnDSTSTRTADRS
		sd_sdma_txctrl_write32(host, 0x28, (u32)buf);		/* src */
		sd_sdma_txctrl_write32(host, 0x2C, 0x00000000);		/* dst */
		
		// 転送サイズ設定			:CDGSD_CHnSIZE
		sd_sdma_txctrl_write32(host, 0x30, size);
		
		// 割込み要因クリア			:CDGSD_CHnIR
		sd_sdma_txctrl_write32(host, 0x14, sd_sdma_txctrl_read32(host, 0x14));
		
		// 割込み許可				:CDGSD_CHnIE
		sd_sdma_txctrl_write32(host, 0x18, 0x00022012);
	}
	
#if 0
	gerdac_mmc_debug_regdump( host );
#endif
	
	// 転送要求
	gerdac_mmc_rtt_log(2);
	sd_sdma_ctrl_write32(host, 0x00, (1 << id));
}

void gerdac_mmc_start_dma(struct gerdac_mmc_host *host, struct mmc_data *data)
{
	struct scatterlist *sg = host->sg_ptr;
	
	if( host->pdata->use_dma ){
	host->force_pio = false;
	}else{
		host->force_pio = true;
	}
	
	gerdac_mmc_disable_mmc_irqs(host, GERDAC_STAT_TXRQ|GERDAC_STAT_RXRDY);
	
	if( (host->sg_len > 1) || (sg->length > (GERDAC_MMC_MAX_REQ_SIZE*PAGE_CACHE_SIZE)) ){
		host->force_pio = true;
	}
	
	if( sg->length < GERDAC_MMC_MIN_DMA_LEN ){
		host->force_pio = true;
	}
	
	if ( !host->force_pio ){
		if( data->flags & MMC_DATA_READ ){
			dma_map_sg(&host->pdev->dev, sg, host->sg_len, DMA_FROM_DEVICE);
		}else{
			dma_map_sg(&host->pdev->dev, sg, host->sg_len, DMA_TO_DEVICE);
		}
		if( (host->sg_ptr->dma_address + host->sg_off) & 0x1FF ){	// 128byte alignment check
			host->force_pio = true;
			if( data->flags & MMC_DATA_READ ){
				dma_unmap_sg(&host->pdev->dev, host->sg_ptr, host->sg_len, DMA_FROM_DEVICE);
			}else{
				dma_unmap_sg(&host->pdev->dev, host->sg_ptr, host->sg_len, DMA_TO_DEVICE);
			}
		}
	}
	
	if ( host->force_pio ){
		/* PIO */
//		gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ," PIO start\n");
		sd_ctrl_write16(host, CTL_DMA_ENABLE, sd_ctrl_read16(host, CTL_DMA_ENABLE) & ~0x0020);	/* CC_EXT_MODE.SDRWEN clr */
		sd_ctrl_write16(host, CTL_DMA_ENABLE, sd_ctrl_read16(host, CTL_DMA_ENABLE) & ~0x0002);	/* CC_EXT_MODE.DMASDRW clr */
		sd_ctrl_write16(host, CTL_HOST_MODE, sd_ctrl_read16(host, CTL_HOST_MODE) | 0x0001);		/* HOST_MODE.WMODE set */
	}else{
		/* DMA */
//		gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ," DMA start\n");
		sd_ctrl_write16(host, CTL_DMA_ENABLE, sd_ctrl_read16(host, CTL_DMA_ENABLE) & ~0x0020);	/* CC_EXT_MODE.SDRWEN clr */
		sd_ctrl_write16(host, CTL_DMA_ENABLE, sd_ctrl_read16(host, CTL_DMA_ENABLE) | 0x0002);	/* CC_EXT_MODE.DMASDRW set */
		sd_ctrl_write16(host, CTL_HOST_MODE, sd_ctrl_read16(host, CTL_HOST_MODE) & ~0x0001);	/* HOST_MODE.WMODE clr */
		
		
		gerdac_mmc_sdmac_init(host);
		
		if( data->flags & MMC_DATA_READ ){
			gerdac_mmc_sdmac_kick(host, (u32)host->sg_ptr->dma_address + host->sg_off, host->sg_ptr->length, true);
		}else{
			gerdac_mmc_sdmac_kick(host, (u32)host->sg_ptr->dma_address + host->sg_off, host->sg_ptr->length, false);
		}
	}
}
