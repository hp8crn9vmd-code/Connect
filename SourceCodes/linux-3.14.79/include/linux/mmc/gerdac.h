/*
 * include/linux/mmc/gerdac.h
 *
 * Copyright (C) 20XX-20XX XXX XXX, All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 */

#ifndef LINUX_MMC_GERDAC_H
#define LINUX_MMC_GERDAC_H

#if     defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
#define CTL_SD_CMD						0x00		//Åöbus_shiftîpé~Ç©ÅH
#define CTL_PORTSEL						0x02
#define CTL_ARG_REG						0x04
#define CTL_STOP_INTERNAL_ACTION		0x08
#define CTL_XFER_BLK_COUNT				0x0a
#define CTL_RESPONSE					0x0c
#define CTL_STATUS						0x1c
#define CTL_STATUS2						0x1e
#define CTL_IRQ_MASK					0x20
#define CTL_IRQ_MASK2					0x22
#define CTL_SD_CARD_CLK_CTL				0x24
#define CTL_CLK_AND_WAIT_CTL			0x25
#define CTL_SD_XFER_LEN					0x26
#define CTL_SD_MEM_CARD_OPT				0x28
#define CTL_SD_ERROR_DETAIL_STATUS		0x2c
#define CTL_SD_ERROR_DETAIL_STATUS2		0x2e
#define CTL_SD_DATA_PORT				0x30
#define CTL_TRANSACTION_CTL				0x34
#define CTL_SDIO_STATUS					0x36
#define CTL_SDIO_IRQ_MASK				0x38
#define CTL_DMA_ENABLE					0xd8
#define CTL_RESET_SD					0xe0
//#define CTL_RESET_SDIO					0xe1
#define CTL_VERSION						0xe2
#define CTL_HOST_MODE					0xe4
#define CTL_SDIF_MODE					0xe6
#define CTL_BUS_MODE					0xf2
#define CTL_UHS1MODE					0x200
#define CTL_MMCMODE						0x202
#else	/* CONFIG_MMC_GERDAC */
#define CTL_SD_CMD						0x00
#define CTL_PORTSEL						0x02
#define CTL_ARG_REG						0x04
#define CTL_STOP_INTERNAL_ACTION		0x08
#define CTL_XFER_BLK_COUNT				0x0a
#define CTL_RESPONSE					0x0c
#define CTL_STATUS						0x1c
#define CTL_STATUS2						0x1e
#define CTL_IRQ_MASK					0x20
#define CTL_IRQ_MASK2					0x22
#define CTL_SD_CARD_CLK_CTL				0x24
#define CTL_CLK_AND_WAIT_CTL			0x25
#define CTL_SD_XFER_LEN					0x26
#define CTL_SD_MEM_CARD_OPT				0x28
#define CTL_SD_ERROR_DETAIL_STATUS		0x2c
#define CTL_SD_ERROR_DETAIL_STATUS2		0x2e
#define CTL_SD_DATA_PORT				0x30
#define CTL_TRANSACTION_CTL				0x34
#define CTL_SDIO_STATUS					0x36
#define CTL_SDIO_IRQ_MASK				0x38
#define CTL_DMA_ENABLE					0xd8
#define CTL_RESET_SD					0xe0
#define CTL_RESET_SDIO					0xe1
#define CTL_VERSION						0xe2
#define CTL_HOST_MODE					0xe4
#define CTL_SDIF_MODE					0xe6
#define CTL_UHS1MODE					0xf0
#define CTL_MMCMODE						0xf2
#endif

/* Definitions for values the CTRL_STATUS register can take. */
#define GERDAC_STAT_CMDRESPEND			0x00000001
#define GERDAC_STAT_DATAEND				0x00000004
#define GERDAC_STAT_CARD_REMOVE			0x00000008
#define GERDAC_STAT_CARD_INSERT			0x00000010
//#define GERDAC_STAT_SIGSTATE			0x00000020
#define GERDAC_STAT_WRPROTECT			0x00000080
#define GERDAC_STAT_CARD_REMOVE_A		0x00000100
#define GERDAC_STAT_CARD_INSERT_A		0x00000200
//#define GERDAC_STAT_SIGSTATE_A			0x00000400
#define GERDAC_STAT_CMD_IDX_ERR			0x00010000
#define GERDAC_STAT_CRCFAIL				0x00020000
#define GERDAC_STAT_STOPBIT_ERR			0x00040000
#define GERDAC_STAT_DATATIMEOUT			0x00080000
#define GERDAC_STAT_RXOVERFLOW			0x00100000
#define GERDAC_STAT_TXUNDERRUN			0x00200000
#define GERDAC_STAT_CMDTIMEOUT			0x00400000
#define GERDAC_STAT_SDDAT0				0x00800000
#define GERDAC_STAT_RXRDY				0x01000000
#define GERDAC_STAT_TXRQ				0x02000000
//#define GERDAC_STAT_ILL_FUNC			0x20000000
#define GERDAC_STAT_CLK_DIV_ENA			0x20000000
#define GERDAC_STAT_CMD_BUSY			0x40000000
#define GERDAC_STAT_ILL_ACCESS			0x80000000

/* gerdac MMC platform flags */
#define GERDAC_MMC_WRPROTECT_DISABLE	(1 << 0)
/*
 * Some controllers can support a 2-byte block size when the bus width
 * is configured in 4-bit mode.
 */
#define GERDAC_MMC_BLKSZ_2BYTES		(1 << 1)
/*
 * Some controllers can support SDIO IRQ signalling.
 */
#define GERDAC_MMC_SDIO_IRQ		(1 << 2)
/*
 * A GPIO is used for card hotplug detection. We need an extra flag for this,
 * because 0 is a valid GPIO number too, and requiring users to specify
 * cd_gpio < 0 to disable GPIO hotplug would break backwards compatibility.
 */
#define GERDAC_MMC_USE_GPIO_CD		(1 << 5)

/*
 * Some controllers doesn't have over 0x100 register.
 * it is used to checking accessibility of
 * CTL_SD_CARD_CLK_CTL / CTL_CLK_AND_WAIT_CTL
 */
#define GERDAC_MMC_HAVE_HIGH_REG		(1 << 6)

#include <linux/platform_device.h>
#include <linux/io.h>
#include <linux/of.h>
/*
 * data for the MMC controller
 */
struct gerdac_mmc_data {
	unsigned int			hclk;
	unsigned long			capabilities;
	unsigned long			capabilities2;
	unsigned long			flags;
	unsigned long			bus_shift;
	u32						ocr_mask;	/* available voltages */
	bool					use_dma;
	struct device			*dev;
	void (*set_pwr)(struct platform_device *host, int state);
	void (*set_clk_div)(struct platform_device *host, int state);
	/* clock management callbacks */
	int (*clk_enable)(struct platform_device *pdev, unsigned int *f);
	void (*clk_disable)(struct platform_device *pdev);

	int						slave_id_tx;
	int						slave_id_rx;
};

#endif /* LINUX_MMC_GERDAC_H */
