/**
 * dwc3-gerdacd.c - GerdaCdash Specific Glue layer
 *
 * Copyright (C) 2010-2013 Texas Instruments Incorporated - http://www.ti.com
 *
 * Author: WingMan Kwok <w-kwok2@ti.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2  of
 * the License as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#include <linux/clk.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/io.h>
#include <linux/of_platform.h>
#include <linux/moduleparam.h>

#include "dwc3-gerdacd.h"

/* CLOCK register setting MACRO */
#define	USB_RST_BASE						0x6C010000U
#define	USB_RST_RSTCTRL31					0x114U
#define	USB_RST_RSTCTRL31_USB3NRST			(0x1U << 0U)
#define	USB_RST_RSTCTRL36					0x128U
#define	USB_RST_RSTCTRL36_MCUUSBTNRST		(0x1U << 0U)
#define	USB_CLK_BASE						0x6C011000U
#define	USB_CLK_CGCTRL5						0xA0U
#define	USB_CLK_CGCTRL5_USB3SRAMCLKCG		(0x1U << 4U)
#define	USB_CLK_CGCTRL5_USB3LINKCLKCG		(0x1U << 3U)
#define	USB_CLK_CGCTRL5_USB3CLKCG			(0x1U << 2U)
#define	USB_CLK_CGCTRL5_USBPHYCLK2CG		(0x1U << 1U)
/* CLOCK register setting MACRO */

/* USB3.0 register setting MACRO */
#define	USB_TOP_BASE						0x6C320000U
/* OFFSET */
#define	USB30_RESET							0x0000U
#define		USB30_RESET_SOFT_RST_PHY		(0x1U << 4U)
#define		USB30_RESET_SOFT_RST_LINK		(0x1U << 0U)
#define	USB30_VBUS							0x0004U
#define		USB30_VBUS_VBUSVALID0_9			(0x1U << 9U)
#define		USB30_VBUS_VBUSVALID0_8			(0x1U << 8U)
#define		USB30_VBUS_VBUSVALID0_5			(0x1U << 5U)
#define		USB30_VBUS_VBUSVALID0_4			(0x1U << 4U)
#define	USB30_SYSTEM						0x0008U
#define	USB30_PHY_IF						0x000CU
#define	USB30_DEBUG1						0x0010U
#define	USB30_DEBUG2						0x0014U
#define	USB30_DEBUG3						0x0018U
#define	USB30_GPIO							0x001CU
#define	USB30_LINK_INFO1					0x0024U
#define	USB30_LINK_INFO2					0x0028U
#define	USB30_PHY_CONFIG					0x0034U
#define	USB30_MAC_IF						0x0038U
#define		USB30_MAC_IF_DPPULLDOWN0		(0x1U << 7U)
#define		USB30_MAC_IF_DMPULLDOWN0		(0x1U << 6U)
#define		USB30_MAC_IF_TXENABLEN0			(0x1U << 0U)
#define	USB30_PHY_BATTERY_CHARGING			0x0040U
#define	USB30_PHY_TEST						0x004CU
#define	USB30_SWICHSIG						0x0050U
#define	USB30_CHIPREV						0x0344U
#define		USB30_CHIPREV_ES1				0x0000U
#define		USB30_CHIPREV_MASK				0x0000000FU

#ifdef CONFIG_USB_DWC3_USB2_ONLY
#define	USB_LINK_INFO1						0x24U
#define	USB_LINK_INFO1_U3DISABLE			(0x1U << 21U)
#endif

/* USB3.0 register Function prototype  */
static void pdwc3_write32x1(void __iomem *a, u32 v);
static u32 pdwc3_read32x1(void __iomem *a);
static void pdwc3_and32x1(void __iomem *a, u32 v);
static void pdwc3_or32x1(void __iomem *a, u32 v);
static int pdwc3_remove_devices(struct device *dev, void *c);
static int pdwc3_probe(struct platform_device *pdev);
static int pdwc3_remove(struct platform_device *pdev);

/* Check Host mode or Device mode  */
bool dwc3_host = 1U;
module_param (dwc3_host, bool, S_IWUSR);
MODULE_PARM_DESC (dwc3_host, "dwc3_host");
static bool pdwc3_host = 1U;

static void pdwc3_write32x1(void __iomem *a, u32 v)
{
	writel(v,a);
}

static u32 pdwc3_read32x1(void __iomem *a)
{
	return readl(a);
}

static void pdwc3_and32x1(void __iomem *a, u32 v)
{
	pdwc3_write32x1((a), pdwc3_read32x1(a)&(v));
}

static void pdwc3_or32x1(void __iomem *a, u32 v)
{
	pdwc3_write32x1((a), pdwc3_read32x1(a)|(v));
}
/* USB3.0 register setting function */

static int pdwc3_remove_devices(struct device *dev, void *c)
{
	struct platform_device *pdev = to_platform_device(dev);

	platform_device_unregister(pdev);

	return 0;
}

bool pdwc3_check_host_mode(void)
{
	return pdwc3_host;
}
EXPORT_SYMBOL_GPL(pdwc3_check_host_mode);

#ifdef CONFIG_USB_DWC3_USB2_ONLY /* USB2.0 MODE */
#define	USB_LINK_INFO1					0x24U
#define	USB_LINK_INFO1_U3DISABLE			(0x1U << 21U)
#define USB_DWC3_IP_REG	0x6C300000U
#define USB_DWC3_IP_GUCTL1	0xC11CU
#define USB_DWC3_IP_GUCTL1_FORCE_20_CLK	 (0x1U << 26U)
#endif
static int pdwc3_probe(struct platform_device *pdev)
{
	struct device			*dev = &pdev->dev;
	struct device_node		*node = pdev->dev.of_node;
	int error;
	u32 chiprev_val;

	void __iomem *vptr;

	/* clock supply start */
	vptr = ioremap_nocache(USB_RST_BASE+USB_RST_RSTCTRL36 , 4U );
	pdwc3_or32x1(vptr,(USB_RST_RSTCTRL36_MCUUSBTNRST));
	iounmap(vptr);
	vptr = ioremap_nocache(USB_RST_BASE+USB_RST_RSTCTRL31 , 4U );
	pdwc3_or32x1(vptr,(USB_RST_RSTCTRL31_USB3NRST));
	iounmap(vptr);
	vptr = ioremap_nocache(USB_CLK_BASE+USB_CLK_CGCTRL5 , 4U );
	pdwc3_or32x1(vptr,(USB_CLK_CGCTRL5_USB3SRAMCLKCG | USB_CLK_CGCTRL5_USB3LINKCLKCG | USB_CLK_CGCTRL5_USB3CLKCG | USB_CLK_CGCTRL5_USBPHYCLK2CG));
	iounmap(vptr);

	/* DP/DN Pulldown ON (Host only) */
	pdwc3_host = dwc3_host;
	if(pdwc3_host){
		vptr = ioremap_nocache(USB_TOP_BASE+USB30_MAC_IF , 4U );
		pdwc3_write32x1(vptr,(USB30_MAC_IF_DPPULLDOWN0 | USB30_MAC_IF_DMPULLDOWN0 | USB30_MAC_IF_TXENABLEN0));
		iounmap(vptr);
	}

	/* Clear the USBTOP soft reset */
	vptr = ioremap_nocache(USB_TOP_BASE+USB30_RESET , 4U );
	pdwc3_write32x1(vptr,(USB30_RESET_SOFT_RST_PHY | USB30_RESET_SOFT_RST_LINK));
	iounmap(vptr);

#ifdef CONFIG_USB_DWC3_USB2_ONLY /* USB2.0 MODE */
	vptr = ioremap_nocache(USB_TOP_BASE+USB_LINK_INFO1 , 4U );
	pdwc3_or32x1(vptr,(USB_LINK_INFO1_U3DISABLE ));
	iounmap(vptr);
	vptr = ioremap_nocache( (USB_DWC3_IP_REG + USB_DWC3_IP_GUCTL1) , 4U );
	pdwc3_or32x1(vptr,(USB_DWC3_IP_GUCTL1_FORCE_20_CLK));
	iounmap(vptr);
#endif

	/* Set Vbus detection */
	vptr = ioremap_nocache(USB_TOP_BASE+USB30_VBUS , 4U );
	pdwc3_write32x1(vptr,(USB30_VBUS_VBUSVALID0_4 | USB30_VBUS_VBUSVALID0_5 | USB30_VBUS_VBUSVALID0_8 | USB30_VBUS_VBUSVALID0_9));
	iounmap(vptr);

	/* Ignore OverCurrent */
	vptr = ioremap_nocache(USB_RST_BASE+USB30_CHIPREV , 4U );
	chiprev_val = ioread32(vptr);
	iounmap(vptr);
	if((chiprev_val & USB30_CHIPREV_MASK ) == USB30_CHIPREV_ES1 ){
		vptr = ioremap_nocache(0x6c320050U , 4U );
		pdwc3_or32x1(vptr,(0x00000014U ));
		iounmap(vptr);
	}

	error = of_platform_populate(node, NULL, NULL, dev);
	if (error){
		dev_err(&pdev->dev, "failed to create dwc3 core\n");
	}

	return 0;
}

static int pdwc3_remove(struct platform_device *pdev)
{
	void __iomem *vptr;

	/* Reset Vbus detection */
	vptr = ioremap_nocache(USB_TOP_BASE+USB30_VBUS , 4U );
	pdwc3_write32x1(vptr,0U);
	iounmap(vptr);

	/* Set the USBTOP soft reset */
	vptr = ioremap_nocache(USB_TOP_BASE+USB30_RESET , 4U );
	pdwc3_write32x1(vptr,0U);
	iounmap(vptr);

	/* DP/DN Pulldown OFF (Host only) */
	if(pdwc3_host){
		vptr = ioremap_nocache(USB_TOP_BASE+USB30_MAC_IF , 4U );
		pdwc3_write32x1(vptr,0U);
		iounmap(vptr);
	}

	/* clock supply stop */
	vptr = ioremap_nocache(USB_CLK_BASE+USB_CLK_CGCTRL5 , 4U );
	pdwc3_and32x1(vptr,~(USB_CLK_CGCTRL5_USB3SRAMCLKCG | USB_CLK_CGCTRL5_USB3LINKCLKCG | USB_CLK_CGCTRL5_USB3CLKCG));
	iounmap(vptr);
	vptr = ioremap_nocache(USB_RST_BASE+USB_RST_RSTCTRL36 , 4U );
	pdwc3_and32x1(vptr,~(USB_RST_RSTCTRL36_MCUUSBTNRST));
	iounmap(vptr);

	device_for_each_child(&pdev->dev, NULL, pdwc3_remove_devices);

	return 0;
}

static const struct of_device_id pdwc3_of_match[] = {
	{ .compatible = "ti,gerdacd-dwc3", },
	{},
};
MODULE_DEVICE_TABLE(of, pdwc3_of_match);

static struct platform_driver pdwc3_driver = {
	.probe		= pdwc3_probe,
	.remove		= pdwc3_remove,
	.driver		= {
		.name	= "gerdacd-dwc3",
		.of_match_table	= pdwc3_of_match,
	},
};

module_platform_driver(pdwc3_driver);

MODULE_ALIAS("platform:gerdacd-dwc3");
MODULE_AUTHOR("Hirotaka Furuno <>");
MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Panasonic USB3 GerdaCdash Glue Layer");
