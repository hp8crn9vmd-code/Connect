/*
 * Copyright (C) 2017, Panasonic Corporation 
 */

#if defined(CONFIG_USB_PANASONIC_GERDAC_DASH)

/*_------------------------------------------------------------------------
    レジスタマクロ
------------------------------------------------------------------------_*/
#ifdef CONFIG_USB_PANASONIC_GPIO_FOR_VBUS
/*_  Vbus制御マクロ定義 _*/
#define USBH_RHP_VBUS_OFF            (0)
#define USBH_RHP_VBUS_ON             (1)
#define USBH_RHP_VBUS_SET(_flag)	usbh_rhp_vbus_set(_flag)

extern const unsigned long int _XHCI_REG_GPODATA[1][3];

static inline void usbh_rhp_vbus_set( int _flag )
{
	void __iomem *gpodata;
	unsigned long int val0;
	
	gpodata = ioremap_nocache( _XHCI_REG_GPODATA[0][0], 4 );
	val0 = readl(gpodata);
	val0 &= _XHCI_REG_GPODATA[0][1];
	
	if(_flag)
		val0 |= _XHCI_REG_GPODATA[0][2];

	writel( val0, gpodata);
	iounmap(gpodata);
}

#endif /* CONFIG_USB_PANASONIC_GPIO_FOR_VBUS */
/*_ Set USB-PHY _*/
#define USBH_PHY_CONFIG_REG			(0x6C320034)	/*_ Set PHY parameters regster _*/

static inline void xhci_phy_programability_set(void __iomem *vptr, unsigned long int addr, unsigned long int wdata)
{
	unsigned long int val;
	unsigned long int val1;
	unsigned long int val2;
	
	val = readl(vptr);
	val1 = ((val & 0xffff0000U) | (addr) | (wdata << 8U));
	val2 = ((val & 0xffff0000U) | (addr) | (wdata << 8U) | (0x1U << 6U));
	writel( val1, vptr);
	writel( val2, vptr);
	writel( val1, vptr);
}

#endif /* CONFIG_USB_PANASONIC_GERDAC */
