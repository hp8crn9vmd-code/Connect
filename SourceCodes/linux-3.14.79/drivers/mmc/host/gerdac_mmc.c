/*
 * linux/drivers/mmc/host/gerdac_mmc.c
 *
 * Copyright (C) 20XX-20XX XXX XXX, All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 */

#include <linux/device.h>
#include <linux/mfd/core.h>
#include <linux/module.h>
#include <linux/pagemap.h>
#include <linux/scatterlist.h>

#include <linux/mmc/gerdac.h>
#include <linux/mmc/host.h>

#include "gerdac_mmc.h"

#ifdef CONFIG_PM
static int gerdac_mmc_suspend(struct platform_device *dev, pm_message_t state)
{
	int ret;
	
	ret = gerdac_mmc_host_suspend(&dev->dev);
	
	return ret;
}

static int gerdac_mmc_resume(struct platform_device *dev)
{
	int ret = 0;
	
	ret = gerdac_mmc_host_resume(&dev->dev);
	
	return ret;
}
#else
#define gerdac_mmc_suspend NULL
#define gerdac_mmc_resume NULL
#endif

static int gerdac_mmc_probe(struct platform_device *pdev)
{
	struct gerdac_mmc_data *pdata;
	struct gerdac_mmc_host *host;
	struct resource *res;
	int ret = -EINVAL, irq;
	
	pdata = pdev->dev.platform_data;
	if( !pdata || !pdata->hclk ){
		pr_err(" ERROR:resource regist fail\n");
		goto out;
	}
	
	irq = platform_get_irq(pdev, 0);
	if( irq < 0 ){
		ret = irq;
		pr_err(" ERROR:resource regist fail\n");
		goto out;
	}
	
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if( !res ){
		pr_err(" ERROR:resource regist fail\n");
		return -EINVAL;
	}
	
	/* SD control register space size is 0x200, 0x400 for bus_shift=1 */
	pdata->bus_shift = resource_size(res) >> 10;

	ret = gerdac_mmc_host_probe(&host, pdev, pdata);
	if( ret ){
		pr_err(" ERROR:resource regist fail\n");
		goto out;
	}
	
	ret = request_irq(irq, gerdac_mmc_irq, IRQF_TRIGGER_HIGH, dev_name(&pdev->dev), host);
	if( ret ){
		pr_err(" ERROR:resource regist fail\n");
		goto host_remove;
	}
	
	gerdac_mmc_debug_log(host,GERDAC_MMC_SEQ,"\n");
	
	pr_info("MMC: %s at SDIF%d (irq %d, dma %s, hclk %dHz)\n", mmc_hostname(host->mmc), pdev->id, irq, pdata->use_dma?"enable":"disable", pdata->hclk);
	
	return 0;
	
host_remove:
	gerdac_mmc_host_remove(host);
	
out:
	return ret;
}

static int gerdac_mmc_remove(struct platform_device *pdev)
{
	struct mmc_host *mmc = platform_get_drvdata(pdev);
	
	if( mmc ){
		struct gerdac_mmc_host *host = mmc_priv(mmc);
		
		free_irq(platform_get_irq(pdev, 0), host);
		gerdac_mmc_host_remove(host);
	}
	
	return 0;
}

/* ------------------- device registration ----------------------- */

static struct platform_driver gerdac_mmc_driver = {
	.driver = {
		.name = "gerdac-mmc",
		.owner = THIS_MODULE,
	},
	.probe = gerdac_mmc_probe,
	.remove = gerdac_mmc_remove,
	.suspend = gerdac_mmc_suspend,
	.resume = gerdac_mmc_resume,
};

#define gic_spi(nr)		((nr) + 32)

#ifdef	CONFIG_MACH_GERDACDASH
//
// for GerdaCdash
//
static const struct resource sdif0_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x6C006000, 0x410, "sdif0_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x6C005000, 0x100, "sdif0_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x6C005380, 0x040, "sdif0_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x6C0053C0, 0x040, "sdif0_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(113), "sdif0" ),
};
static const struct resource sdif1_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x6C007000, 0x410, "sdif1_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x6C005000, 0x100, "sdif1_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x6C005400, 0x040, "sdif1_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x6C005440, 0x040, "sdif1_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(115), "sdif1" ),
};
static const struct resource sdif2_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x6C007800, 0x410, "sdif2_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x6C005000, 0x100, "sdif2_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x6C005480, 0x040, "sdif2_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x6C0054C0, 0x040, "sdif2_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(117), "sdif2" ),
};
static const struct resource *sdif_resources[3] = {
     sdif0_resources,
     sdif1_resources,
     sdif2_resources,
};
#ifdef	CONFIG_MMC_USE_SDIOSLOT
static struct gerdac_mmc_data  sdif0_platform_data = {
	.hclk = 100000000,
//	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED | MMC_CAP_SDIO_IRQ | MMC_CAP_UHS_SDR12 | MMC_CAP_UHS_SDR25 | MMC_CAP_UHS_SDR50,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED,
	.capabilities2 = 0,
//	.flags = GERDAC_MMC_SDIO_IRQ | GERDAC_MMC_WRPROTECT_DISABLE,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.use_dma = true,
	.dev = NULL,
	.set_pwr = NULL,		//★
	.set_clk_div = NULL,	//★
	.clk_enable = NULL,		//★
	.clk_disable = NULL,	//★
	.slave_id_rx = 10,
	.slave_id_tx = 11,
};
#endif	/* CONFIG_MMC_USE_SDIOSLOT */
#ifdef	CONFIG_MMC_USE_EMMCSLOT
static struct gerdac_mmc_data  sdif1_platform_data = {
#ifdef CONFIG_MMC_USE_HS200
	.hclk = 200000000,
#else
	.hclk = 100000000,
#endif
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_8_BIT_DATA | MMC_CAP_MMC_HIGHSPEED | MMC_CAP_SD_HIGHSPEED | MMC_CAP_NONREMOVABLE | MMC_CAP_1_8V_DDR,
//	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_8_BIT_DATA | MMC_CAP_MMC_HIGHSPEED | MMC_CAP_SD_HIGHSPEED | MMC_CAP_NONREMOVABLE,
#ifdef CONFIG_MMC_USE_HS200
	.capabilities2 = MMC_CAP2_HS200_1_8V_SDR,
#else
	.capabilities2 = 0,
#endif
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_165_195,
	.use_dma = true,
//	.use_dma = false,
	.dev = NULL,
	.set_pwr = NULL,		//★
	.set_clk_div = NULL,	//★
	.clk_enable = NULL,		//★
	.clk_disable = NULL,	//★
	.slave_id_rx = 12,
	.slave_id_tx = 13,
};
#endif	/* CONFIG_MMC_USE_EMMCSLOT */
#ifdef	CONFIG_MMC_USE_SDSLOT
static struct gerdac_mmc_data  sdif2_platform_data = {
	.hclk = 50000000,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED ,
	.capabilities2 = 0,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.use_dma = false,
	.dev = NULL,
	.set_pwr = NULL,		//★
	.set_clk_div = NULL,	//★
	.clk_enable = NULL,		//★
	.clk_disable = NULL,	//★
	.slave_id_rx = 14,
	.slave_id_tx = 15,
};
#endif	/* CONFIG_MMC_USE_SDSLOT */
#elif defined(CONFIG_MACH_GERDAC)
//
// for GerdaC
//
static const struct resource sdif0_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x9C006000, 0x410, "sdif0_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005000, 0x100, "sdif0_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005380, 0x040, "sdif0_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x9C0053C0, 0x040, "sdif0_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(122), "sdif0" ),
};
static const struct resource sdif1_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x9C007000, 0x410, "sdif1_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005000, 0x100, "sdif1_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005400, 0x040, "sdif1_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x9C005440, 0x040, "sdif1_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(124), "sdif1" ),
};
static const struct resource sdif2_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x9C007800, 0x410, "sdif2_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005000, 0x100, "sdif2_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005480, 0x040, "sdif2_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x9C0054C0, 0x040, "sdif2_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(126), "sdif2" ),
};
static const struct resource *sdif_resources[3] = {
     sdif0_resources,
     sdif1_resources,
     sdif2_resources,
};
#ifdef	CONFIG_MMC_USE_SDIOSLOT
static struct gerdac_mmc_data  sdif0_platform_data = {
	.hclk = 100000000,
//	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED | MMC_CAP_SDIO_IRQ | MMC_CAP_UHS_SDR12 | MMC_CAP_UHS_SDR25 | MMC_CAP_UHS_SDR50,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED,
	.capabilities2 = 0,
//	.flags = GERDAC_MMC_SDIO_IRQ | GERDAC_MMC_WRPROTECT_DISABLE,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.use_dma = true,
	.dev = NULL,
	.set_pwr = NULL,		//★
	.set_clk_div = NULL,	//★
	.clk_enable = NULL,		//★
	.clk_disable = NULL,	//★
	.slave_id_rx = 10,
	.slave_id_tx = 11,
};
#endif	/* CONFIG_MMC_USE_SDIOSLOT */
#ifdef	CONFIG_MMC_USE_EMMCSLOT
static struct gerdac_mmc_data  sdif1_platform_data = {
	.hclk = 100000000,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_8_BIT_DATA | MMC_CAP_MMC_HIGHSPEED | MMC_CAP_SD_HIGHSPEED | MMC_CAP_NONREMOVABLE | MMC_CAP_1_8V_DDR,
//	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_8_BIT_DATA | MMC_CAP_MMC_HIGHSPEED | MMC_CAP_SD_HIGHSPEED | MMC_CAP_NONREMOVABLE,
	.capabilities2 = 0,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.use_dma = true,
	.dev = NULL,
	.set_pwr = NULL,		//★
	.set_clk_div = NULL,	//★
	.clk_enable = NULL,		//★
	.clk_disable = NULL,	//★
	.slave_id_rx = 12,
	.slave_id_tx = 13,
};
#endif	/* CONFIG_MMC_USE_EMMCSLOT */
#ifdef	CONFIG_MMC_USE_SDSLOT
static struct gerdac_mmc_data  sdif2_platform_data = {
	.hclk = 50000000,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED ,
	.capabilities2 = 0,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.use_dma = false,
	.dev = NULL,
	.set_pwr = NULL,		//★
	.set_clk_div = NULL,	//★
	.clk_enable = NULL,		//★
	.clk_disable = NULL,	//★
	.slave_id_rx = 14,
	.slave_id_tx = 15,
};
#endif	/* CONFIG_MMC_USE_SDSLOT */
#else
//
// for Gerda3
//
static const struct resource sdif0_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x9C006000, 0x410, "sdif0_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005000, 0x100, "sdif0_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005300, 0x040, "sdif0_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x9C005340, 0x040, "sdif0_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(103), "sdif0" ),
};
static const struct resource sdif1_resources[] __initconst = {
     DEFINE_RES_MEM_NAMED( 0x9C007000, 0x410, "sdif1_sdip_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005000, 0x100, "sdif1_sdma_reg" ),
     DEFINE_RES_MEM_NAMED( 0x9C005380, 0x040, "sdif1_sdma_reg_rx" ),
     DEFINE_RES_MEM_NAMED( 0x9C0053C0, 0x040, "sdif1_sdma_reg_tx" ),
     DEFINE_RES_IRQ_NAMED( gic_spi(105), "sdif1" ),
};
static const struct resource *sdif_resources[2] = {
     sdif0_resources,
     sdif1_resources,
};
static struct gerdac_mmc_data  sdif0_platform_data = {
	.hclk = 50000000,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED,
	.capabilities2 = 0,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.dev = NULL,
	.set_pwr = NULL,
	.set_clk_div = NULL,
	.clk_enable = NULL,
	.clk_disable = NULL,
	.slave_id_rx = 8,
	.slave_id_tx = 9,
};
static struct gerdac_mmc_data  sdif1_platform_data = {
	.hclk = 50000000,
	.capabilities = MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED,
	.capabilities2 = 0,
	.flags = GERDAC_MMC_WRPROTECT_DISABLE,
	.bus_shift = 0,
	.ocr_mask = MMC_VDD_32_33 | MMC_VDD_33_34,
	.dev = NULL,
	.set_pwr = NULL,
	.set_clk_div = NULL,
	.clk_enable = NULL,
	.clk_disable = NULL,
	.slave_id_rx = 10,
	.slave_id_tx = 11,
};
#endif



void __init gerdac_system_initialize( void )
{
#if	defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
//
// for GerdaC / GerdaCdash
//
	
	void __iomem		*vaddr_base;
	volatile u32		utemp32;
	
	// eMMC_ONLY setting start
	//
	// 内部クロック供給
#ifdef	CONFIG_MACH_GERDACDASH
	vaddr_base = ioremap_nocache(0x6c011000, 0x100);
#else	/* CONFIG_MACH_GERDAC */
	vaddr_base = ioremap_nocache(0x9c011000, 0x100);
#endif
		/* SDCLKCTRL */
#ifdef	CONFIG_MACH_GERDACDASH
	*(volatile u32 *)(vaddr_base + 0x1C) = 0x00000011;	/* SD0:100MHz,SD1:100MHz,SD2:50MHz */
#else	/* CONFIG_MACH_GERDAC */
	*(volatile u32 *)(vaddr_base + 0x1C) = 0x00000005;	/* SD0:100MHz,SD1:100MHz,SD2:50MHz */
#endif

		/* CGCTRL2 */
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);
	utemp32 |= 0x00001000;								/* SD1:供給 */
	*(volatile u32 *)(vaddr_base + 0x10) = utemp32;
		/* CGCTRL3 */
	utemp32 = *(volatile u32 *)(vaddr_base + 0x14);
	utemp32 |= 0x00000040;								/* SD0:供給 */
	*(volatile u32 *)(vaddr_base + 0x14) = utemp32;
	iounmap(vaddr_base);
	
	// リセット解除
	// ITRON 側 boot/boot_gpio.c で実施済み */
	
	// SDIPの起動設定
	// ITRON 側 boot/boot_gpio.c で実施済み */
	
#ifdef CONFIG_MACH_GERDACDASH
#ifdef	CONFIG_MACH_GERDACDASH
	vaddr_base = ioremap_nocache(0x6C000000, 0x100);
#else	/* CONFIG_MACH_GERDAC */
	vaddr_base = ioremap_nocache(0x9C000000, 0x100);
#endif
		/* IOBSDCTRL1 */
	*(volatile u32 *)(vaddr_base + 0x1CU) = 0x00000000U;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x1CU);
		/* IOBSDCTRL2 */
	*(volatile u32 *)(vaddr_base + 0x24U) = 0x00000000U;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x24U);
	iounmap(vaddr_base);
#endif

	// SDMACの起動設定
	// ITRON 側 boot/boot_gpio.c で実施済み */

	// eMMC_ONLY setting end
	
#ifdef	CONFIG_MACH_GERDAC
	// gpio setting
#ifdef CONFIG_BTWIFI_15S_SETTING
	vaddr_base = ioremap_nocache(0x9C016000, 0x100);
	/* GPODATA4 (BT_EN GPIO 153 WL_EN: 128)*/
	utemp32 = *(volatile u32 *)(vaddr_base + 0x070);
	utemp32 |= 0x02000001;
	*(volatile u32 *)(vaddr_base + 0x070) = utemp32;
#else
#endif
#endif
#else
//
// for Gerda3
//
	void __iomem		*vaddr_base;
	volatile u32		utemp32;
	
	/* GPIO */
	vaddr_base = ioremap_nocache(0x9c016000, 0x100);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0xC0);	/* FSEL1 */
	utemp32 |= 0xCC0000CC;							/* gpio0:SDIF1WP,gpio1:SDIF1CD,gpio6:SDIF1DAT2,gpio7:SDIF1DAT3 */
	*(volatile u32 *)(vaddr_base + 0xC0) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0xC0);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0xC4);	/* FSEL2 */
	utemp32 |= 0x0000CCCC;							/* gpio8:SDIF1CMD,gpio9:SDIF1CLK,gpio10:SDIF1DAT0,gpio11:SDIF1DAT1 */
	*(volatile u32 *)(vaddr_base + 0xC4) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0xC4);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x00);	/* IECTRL1 */
	utemp32 |= 0x00000DC3;							/* 0,1,6,7,8,10,11:IN or IO */
	*(volatile u32 *)(vaddr_base + 0x00) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x00);
	
	iounmap(vaddr_base);
	
	/* all clock */
	vaddr_base = ioremap_nocache(0x9c011000, 0x100);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x14);	/* CGCTRL3 */
	utemp32 |= 0x000000C0;							/* sdsrcclk,srtmclk */
	*(volatile u32 *)(vaddr_base + 0x14) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x14);
	
	iounmap(vaddr_base);
	
	/* all reset */
	vaddr_base = ioremap_nocache(0x9c010000, 0x100);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x00);	/* RSTCTRL0 */
	utemp32 |= 0x00000001;							/* strmnrst */
	*(volatile u32 *)(vaddr_base + 0x00) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x00);
	
	iounmap(vaddr_base);
	
	/* blk clock/reset */
	vaddr_base = ioremap_nocache(0x9c000000, 0x100);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x04);	/* IOBRESET SDMACリセット解除 */
	utemp32 &= 0xFFFFFF7F;							/* [7]0 */
	*(volatile u32 *)(vaddr_base + 0x04) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x04);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);	/* IOBPERICLKSTOP SDIF＆検出用クロック供給 */
	utemp32 &= 0xFFF6FFF6;							/* [19]0,[16]0,[3]0,[0]0 */
	*(volatile u32 *)(vaddr_base + 0x10) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);	/* IOBPERICLKSTOP クロック供給 */
	utemp32 &= 0xFFEFFEEF;							/* [20]0,[8]0,[4]0 */
	*(volatile u32 *)(vaddr_base + 0x10) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);	/* IOBPERICLKSTOP クロック停止 */
	utemp32 |= 0x00100110;							/* [20]1,[8]1,[4]1 */
	*(volatile u32 *)(vaddr_base + 0x10) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x0C);	/* IOBPERIRESET 周辺IOブロックリセット解除*/
	utemp32 &= 0xFFFFFECF;							/* [8]0,[5]0,[4]0 */
	*(volatile u32 *)(vaddr_base + 0x0C) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x0C);
	
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);	/* IOBPERICLKSTOP クロック供給 */
	utemp32 &= 0xFFEFFEEF;							/* [20]0,[8]0,[4]0 */
	*(volatile u32 *)(vaddr_base + 0x10) = utemp32;
	utemp32 = *(volatile u32 *)(vaddr_base + 0x10);
	
	iounmap(vaddr_base);
#endif
}
void __init gerdac_add_sdif_device( struct gerdac_mmc_data *pdata, unsigned int index )
{
	struct platform_device_info info = {
		.name = "gerdac-mmc",
		.id = index,
		.data = pdata,
		.size_data = sizeof(*pdata),
		.num_res = ARRAY_SIZE(sdif0_resources),
	};
	
	if (index >= ARRAY_SIZE(sdif_resources))
		return;
	
	info.res = sdif_resources[index];
	
	platform_device_register_full(&info);
}

static int __init	gerdac_mmc_init(void)
{
	platform_driver_register(&gerdac_mmc_driver);

	/* sdmac/sdip/gpio */
	gerdac_system_initialize();
	
	/* sdif */
#if	defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
#ifdef	CONFIG_MMC_USE_EMMCSLOT
	gerdac_add_sdif_device(&sdif1_platform_data, 1);
#endif	/* CONFIG_MMC_USE_EMMCSLOT */
#ifdef	CONFIG_MMC_USE_SDIOSLOT
	gerdac_add_sdif_device(&sdif0_platform_data, 0);
#endif	/* CONFIG_MMC_USE_SDSLOT */
#ifdef	CONFIG_MMC_USE_SDSLOT
	gerdac_add_sdif_device(&sdif2_platform_data, 2);
#endif	/* CONFIG_MMC_USE_SDSLOT */
#else
//	gerdac_add_sdif_device(&sdif0_platform_data, 0);
	gerdac_add_sdif_device(&sdif1_platform_data, 1);
#endif
	
	return 0;
}
static void __exit gerdac_mmc_exit(void)
{
	platform_driver_unregister(&gerdac_mmc_driver);
}
subsys_initcall(gerdac_mmc_init);
module_exit(gerdac_mmc_exit);

MODULE_DESCRIPTION("Panasonic Gerda-C SD/MMC driver");
MODULE_AUTHOR("Xxxxxx <Yyyyy@zzzzz>");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:gerdac-mmc");
