/*
 * Copyright (C) 2011, Panasonic Corporation 
 */

#if defined(CONFIG_USB_PANASONIC_GERDAC) || defined(CONFIG_USB_PANASONIC_GERDAC_DASH)

/*_------------------------------------------------------------------------
    レジスタマクロ
------------------------------------------------------------------------_*/
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USBHD_RSTCTRL0_REG			(0x6C010000)	/*_ reset control register0 _*/
#define USBHD_RSTCTRL3_REG			(0x6C01000C)	/*_ reset control register3 _*/
#define USBHD_RSTCTRL14_REG			(0x6C010068)	/*_ reset control register14 _*/
#define USBHD_RSTCTRL20_REG			(0x6C010080)	/*_ reset control register20 _*/
#define USBHD_RSTCTRL31_REG			(0x6C010114)	/*_ reset control register31 _*/

#define USBHD_CGCTRL2_REG			(0x6C011010)	/*_ clock gating register2 _*/
#define USBHD_CGCTRL3_REG			(0x6C011014)	/*_ clock gating register3 _*/
#define USBHD_CGCTRL5_REG			(0x6C0110A0)	/*_ clock gating register5 _*/

/*GPIO24,25をVBUSとして使用*/
#define		USBHD_FSEL_REG					0x6C0160CC
#define			USBHD_B_FSEL_VBUS				0x00000088
#define		USBHD_GPONOE_REG				0x6C016060
#define			USBHD_B_GPONOE_ON				0x01000000
#define		USBHD_IECTRL_REG				0x6C016000
#define			USBHD_B_IECTRL_ON				0x02000000

#define			USBHD_B_HTC_VBUS_ACT			0x00000002		/*VBUS電源制御極性	LowActive(評価ボード) */
#else	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#define USBHD_RSTCTRL0_REG			(0x9C010000)	/*_ reset control register0 _*/
#define USBHD_RSTCTRL3_REG			(0x9C01000C)	/*_ reset control register3 _*/
#define USBHD_RSTCTRL14_REG			(0x9C010068)	/*_ reset control register14 _*/
#define USBHD_RSTCTRL20_REG			(0x9C010080)	/*_ reset control register20 _*/

#define USBHD_CGCTRL2_REG			(0x9C011010)	/*_ clock gating register2 _*/
#define USBHD_CGCTRL3_REG			(0x9C011014)	/*_ clock gating register3 _*/

/*GPIO24,25をVBUSとして使用*//*_ GerdaC 2015/1/13 _*/
#define		USBHD_FSEL_REG					0x9C0160CC
#define			USBHD_B_FSEL_VBUS				0x00000088
#define		USBHD_GPONOE_REG				0x9C016060
#define			USBHD_B_GPONOE_ON				0x01000000
#define		USBHD_IECTRL_REG				0x9C016000
#define			USBHD_B_IECTRL_ON				0x02000000

#define			USBHD_B_HTC_VBUS_ACT			0x00000002		/*VBUS電源制御極性	LowActive(評価ボード) */
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

/*_------------------------------------------------------------------------
    ストリーム関連マクロ
------------------------------------------------------------------------_*/
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define IOBRESET					(0x6C000004)	/*_ リセットレジスタ  _*/
#define IOBPERIRESET				(0x6C00000C)	/*_ 周辺デバイスリセット レジスタ _*/
#else	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#define IOBRESET					(0x9C000004)	/*_ リセットレジスタ  _*/
#define IOBPERIRESET				(0x9C00000C)	/*_ 周辺デバイスリセット レジスタ _*/
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

/*_------------------------------------------------------------------------
	EHCIホスト関連マクロ
------------------------------------------------------------------------_*/
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USBH_USBSEL_REG_0		(0x6C008000)	/* PHY USB Select register */
#define USBH_USBSEL_REG_1		(0x6C038000)	/* PHY USB Select register */

#define INTERNAL_EHCI_BASE_ADR_0	(0x6C00A000)	/*_  host #0 EHCI Base Address _*/
#define INTERNAL_EHCI_IRQ_NUM_0		(150)		/*_  host #0 EHCI IRQ NUM _*/

#define INTERNAL_EHCI_BASE_ADR_1	(0x6C03A000)	/*_  host #1 EHCI Base Address _*/
#define INTERNAL_EHCI_IRQ_NUM_1		(155)		/*_  host #1 EHCI IRQ NUM _*/

#define	USBH_PHY_PROGRAMABILITY_0	(0x6C008004)	/* PHY USB Debug register */
#define	USBH_PHY_PROGRAMABILITY_1	(0x6C038004)	/* PHY USB Debug register */
#else	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#define USBH_USBSEL_REG_0		(0x9C008000)	/* PHY USB Select register */
#define USBH_USBSEL_REG_1		(0x9C038000)	/* PHY USB Select register */

#define INTERNAL_EHCI_BASE_ADR_0	(0x9C00A000)	/*_  host #0 EHCI Base Address _*/
#define INTERNAL_EHCI_IRQ_NUM_0		(159)		/*_  host #0 EHCI IRQ NUM _*/

#define INTERNAL_EHCI_BASE_ADR_1	(0x9C03A000)	/*_  host #1 EHCI Base Address _*/
#define INTERNAL_EHCI_IRQ_NUM_1		(164)		/*_  host #1 EHCI IRQ NUM _*/
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

#define USBH_EHCI_BURSTSIZE         (0x00001010)    /*_  BURSTSIZE _*/
#define USBH_EHCI_TXFILLTUNING      TXFIFO_DEFAULT  /*_  TXFILLTUNING _*/
#define INTERNAL_EHCI_MEM_LEN       (0x200)         /*_  EHCI core region _*/
#define INTERNAL_EHCI_CAPS_BASE     (0x0100)        /*_  EHCI CAPS BASE _*/
#define INTERNAL_EHCI_REGS_BASE     (0x0140)        /*_  EHCI REGS BASE _*/
#define INTERNAL_EHCI_DBGR_BASE     (0x1000)		/*_  EHCI DEBUG_REG BASE _*/
#define USBH_IOBASEADDR       		(0x0)			/*_  IO Base Address _*/
/*_ @LINUXHOST:fx[13/04/19] Vbus安定待ち用処理 _*/
#ifdef CONFIG_USB_PANASONIC_VBUSWAIT
#define INTERNAL_EHCI_VBUSWAIT_TIME      (5)  		/*_ Vbus安定待ち時間 (ms) _*/
#endif	/* CONFIG_USB_PANASONIC_VBUSWAIT */

#define BIT0	(1<<0)
#define BIT1	(1<<1)
#define BIT2	(1<<2)
#define BIT3	(1<<3)
#define BIT4	(1<<4)
#define BIT5	(1<<5)
#define BIT6	(1<<6)
#define BIT7	(1<<7)
#define BIT8	(1<<8)
#define BIT9	(1<<9)
#define BIT10	(1<<10)
#define BIT11	(1<<11)
#define BIT12	(1<<12)
#define BIT13	(1<<13)
#define BIT14	(1<<14)
#define BIT15	(1<<15)

/*_ クロック起動 _*/
static inline void internal_host_peripheryhw_init( void )
{
	void __iomem *vptr;
	unsigned long int val0;

	/*_ 1-1. USB0用全体制御用リセットを解除 _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL3_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT6, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 1-2. USB1用全体制御用リセットを解除 _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL20_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT3, vptr);
	iounmap(vptr);
#endif

	/*_ 2. PHY用クロックをイネーブル _*/
	vptr = ioremap_nocache(USBHD_CGCTRL3_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT11, vptr);
	iounmap(vptr);

	/*_ 2-1. USB0 PHY用クロックをイネーブル _*/
	vptr = ioremap_nocache(USBHD_CGCTRL2_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT2, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 2-2. USB1 PHY用クロックをイネーブル _*/
	vptr = ioremap_nocache(USBHD_CGCTRL2_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT3, vptr);
	iounmap(vptr);
#endif

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	/*_ Release the USB 3.0 reset _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL31_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT0, vptr);
	iounmap(vptr);
	
	/*_ Enable the USB 3.0 clock _*/
	vptr = ioremap_nocache(USBHD_CGCTRL5_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT1 | BIT0, vptr);
	iounmap(vptr);
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
	
	/*_ 3-1. USB0用全体制御用クロックをイネーブル _*/
	vptr = ioremap_nocache(USBHD_CGCTRL2_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT0, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 3-2. USB1用全体制御用クロックをイネーブル _*/
	vptr = ioremap_nocache(USBHD_CGCTRL2_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT1, vptr);
	iounmap(vptr);
#endif

	/*_ 4-1. USB0用全体制御用レジスタでHostを設定 _*/
	vptr = ioremap_nocache(USBH_USBSEL_REG_0 , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT0, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 4-2. USB1用全体制御用レジスタでHostを設定 _*/
	vptr = ioremap_nocache(USBH_USBSEL_REG_1 , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT0, vptr);
	iounmap(vptr);
#endif

	/*_ 5-1. USB0-HOST用リセットを解除 _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL0_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT14, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 5-2. USB1-HOST用リセットを解除 _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL20_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT2, vptr);
	iounmap(vptr);
#endif

	/*_ 6-1. USB0-HOST用クロックを解除 _*/
	vptr = ioremap_nocache(USBHD_CGCTRL3_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT14, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 6-2. USB1-HOST用クロックを解除 _*/
	vptr = ioremap_nocache(USBHD_CGCTRL2_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT5, vptr);
	iounmap(vptr);
#endif

	/*_ 7. SDMACのリセットを解除 _*/
	/*_ ストリーム用リセットを解除 _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL0_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT0, vptr);
	iounmap(vptr);

	/*_ メモリコントローラ(STRM)用リセットを解除 _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL14_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT0, vptr);
	iounmap(vptr);

	/*_ ストリーム用クロックを解除 _*/
	vptr = ioremap_nocache(USBHD_CGCTRL3_REG , 4 );
	val0 = readl(vptr);
	writel( val0 | BIT7, vptr);
	iounmap(vptr);

	/*_ ストリーム全体制御のリセット解除 _*/
	vptr = ioremap_nocache(IOBRESET , 4 );
	val0 = readl(vptr);
	writel( val0 & ~(BIT7), vptr);
	iounmap(vptr);

	/*_ 周辺デバイスIF リセット解除 _*/
	vptr = ioremap_nocache(IOBPERIRESET , 4 );
	val0 = readl(vptr);
	writel( val0 & ~(BIT8), vptr);
	iounmap(vptr);

	/*_ 8. 1msウェイトします _*/
	msleep(1);

}

/*_ クロック停止 _*/
static inline void internal_host_peripheryhw_end( void )
{
	/*_ リセット _*/
	void __iomem *vptr;
	unsigned long int val0;

	/*_ 1-1. リスト処理を停止 _*/
	vptr = ioremap_nocache(INTERNAL_EHCI_BASE_ADR_0+INTERNAL_EHCI_REGS_BASE , 4 );
	val0 = readl(vptr);
	writel( val0 & ~(BIT4 | BIT5), vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 1-2. リスト処理を停止 _*/
	vptr = ioremap_nocache(INTERNAL_EHCI_BASE_ADR_1+INTERNAL_EHCI_REGS_BASE , 4 );
	val0 = readl(vptr);
	writel( val0 & ~(BIT4 | BIT5), vptr);
	iounmap(vptr);
#endif

	/*_ 2. 1msウェイトします _*/
	msleep(1);

	/*_ 3-1. USB0-HOSTをリセット _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL0_REG , 4 );
	val0 = readl(vptr);
	writel( val0 & ~BIT14, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 3-2. USB1-HOSTをリセット _*/
	vptr = ioremap_nocache(USBHD_RSTCTRL20_REG , 4 );
	val0 = readl(vptr);
	writel( val0 & ~BIT2, vptr);
	iounmap(vptr);
#endif

	/*_ 4-1. USB0-HOST用クロックを停止 _*/
	vptr = ioremap_nocache(USBHD_CGCTRL3_REG , 4 );
	val0 = readl(vptr);
	writel( val0 & ~BIT14, vptr);
	iounmap(vptr);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	/*_ 4-2. USB1-HOST用クロックを停止 _*/
	vptr = ioremap_nocache(USBHD_CGCTRL2_REG , 4 );
	val0 = readl(vptr);
	writel( val0 & ~BIT5, vptr);
	iounmap(vptr);
#endif

}


/*_ USBホスト リソース構造体 _*/
static const struct resource host_res[][2] = {
	{/*_  host #0 _*/
		{
			.start	= INTERNAL_EHCI_BASE_ADR_0,
			.end	= INTERNAL_EHCI_BASE_ADR_0 + INTERNAL_EHCI_MEM_LEN - 1,
			.flags	= IORESOURCE_MEM,
		}, {
			.start	= INTERNAL_EHCI_IRQ_NUM_0,
			.flags	= IORESOURCE_IRQ,
		},
	},
#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	{/*_  host #1 _*/
		{
			.start	= INTERNAL_EHCI_BASE_ADR_1,
			.end	= INTERNAL_EHCI_BASE_ADR_1 + INTERNAL_EHCI_MEM_LEN - 1,
			.flags	= IORESOURCE_MEM,
		}, {
			.start	= INTERNAL_EHCI_IRQ_NUM_1,
			.flags	= IORESOURCE_IRQ,
		},
	},
#endif
};



#ifdef CONFIG_USB_PANASONIC_HOST_INTRMEM	/*_ GerdaC 2015/1/6 _*/
/*_------------------------------------------------------------------------
	EHCI 内蔵メモリ定義
------------------------------------------------------------------------_*/
#define INTERMEM_SIZE	8192		/*_ 内蔵メモリで使用可能なメモリの量 _*/
#define INTERMEM_OFFSET	0x2000		/*_ EHCIのレジスタからのオフセット _*/

typedef struct _INTERMEM_CONFIG{	/*_ 内蔵メモリプール、一グループ分の設定 _*/
	int size;						/*_ ノードのサイズ _*/
	int num;						/*_ ノードの数 _*/
} INTERMEM_CONFIG;

static const INTERMEM_CONFIG intermem_configuration[]={
	{	1024,	1},					/*_ periodicで使用する。ページ境界に置かないと動作しない。DEFAULT_I_TDPS*4byte必要 _*/
	{	128,	56},				/*_ qh等で使用する _*/
};
#endif	/*_ CONFIG_USB_PANASONIC_HOST_INTRMEM _*/

/*_-------------------------------------------------------------------------
	GPIOによるUSBホスト(RootHub) Vbus制御 ※注意 複数ホスト未対応
--------------------------------------------------------------------------_*/
#ifdef CONFIG_USB_PANASONIC_GPIO_FOR_VBUS
#define USB_ADDR_TO_CH(adr)	((adr)==INTERNAL_EHCI_BASE_ADR_0 ? 0 : 1)

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
/*_  Vbus制御GPIO定義 GPIO121,123 _*/
unsigned long int _REG_GPODATA[2][3] ={
	/* addr        mask        write_data */
	{0x6C05606C, 0xFDFFFFFF, 0x02000000},
	{0x6C05606C, 0xF7FFFFFF, 0x08000000},
};
#else /* CONFIG_USB_PANASONIC_GERDAC */
/*_  Vbus制御GPIO定義 GPIO88,89 _*/
unsigned long int _REG_FSEL[2][3] ={
	/* addr        mask        write_data */
	{0x9C01614C, 0xFFFFFFF0, 0x00000000},
	{0x9C01614C, 0xFFFFFF0F, 0x00000000},
};
unsigned long int _REG_GPOOE[2][3] ={
	/* addr        mask        write_data */
	{0x9C016088, 0xFEFFFFFF, 0x01000000},
	{0x9C016088, 0xFDFFFFFF, 0x02000000},
};
unsigned long int _REG_GPODATA[2][3] ={
	/* addr        mask        write_data */
	{0x9C016068, 0xFEFFFFFF, 0x01000000},
	{0x9C016068, 0xFDFFFFFF, 0x02000000},
};
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */

/*_  Vbus制御GPIO初期化処理 _*/
/*_  use PORT88,89 to GPIO (FSEL11) _*/
/*_  init PORT88,89 (out port) _*/
#define USBH_RHP_VBUS_INIT()	usbh_rhp_vbus_init()

static inline void usbh_rhp_vbus_init( void )
{
#ifndef CONFIG_USB_PANASONIC_GERDAC_DASH
	void __iomem *fsel, *gpooe;
	unsigned long int val0;

	fsel = ioremap_nocache(_REG_FSEL[0][0], 4 );
	val0 = readl(fsel);
	val0 &= _REG_FSEL[0][1];
	val0 |= _REG_FSEL[0][2];
	writel( val0, fsel);
	iounmap(fsel);

	gpooe = ioremap_nocache(_REG_GPOOE[0][0], 4 );
	val0 = readl(gpooe);
	val0 &= _REG_GPOOE[0][1];
	val0 |= _REG_GPOOE[0][2];
	writel( val0, gpooe);
	iounmap(gpooe);

#ifndef CONFIG_USB_PANASONIC_SINGLE_HOST
	fsel = ioremap_nocache(_REG_FSEL[1][0], 4 );
	val0 = readl(fsel);
	val0 &= _REG_FSEL[1][1];
	val0 |= _REG_FSEL[1][2];
	writel( val0, fsel);
	iounmap(fsel);

	gpooe = ioremap_nocache(_REG_GPOOE[1][0], 4 );
	val0 = readl(gpooe);
	val0 &= _REG_GPOOE[1][1];
	val0 |= _REG_GPOOE[1][2];
	writel( val0, gpooe);
	iounmap(gpooe);
#endif
#endif
}

/*_  Vbus制御マクロ定義 _*/
#define USBH_RHP_VBUS_OFF            (0)
#define USBH_RHP_VBUS_ON             (1)
#define USBH_RHP_VBUS_SET(id, _flag)	usbh_rhp_vbus_set(id, _flag)

static inline void usbh_rhp_vbus_set( int id, int _flag )
{
	void __iomem *gpodata;
	unsigned long int val0;
	
	gpodata = ioremap_nocache( _REG_GPODATA[id][0], 4 );
	val0 = readl(gpodata);
	val0 &= _REG_GPODATA[id][1];
	
	if(_flag)
		val0 |= _REG_GPODATA[id][2];

	writel( val0, gpodata);
	iounmap(gpodata);
}


#endif /* CONFIG_USB_PANASONIC_GPIO_FOR_VBUS */

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
/*_------------------------------------------------------------------------
	EHCI PHY設定
------------------------------------------------------------------------_*/
static inline void ehci_phy_programability_set(void __iomem *vptr, unsigned long int addr, unsigned long int wdata)
{
	unsigned long int val;
	unsigned long int val1;
	unsigned long int val2;
	
	val = readl(vptr);
	val1 = ((val & 0xFFFFC000U) | (addr << 8U) | wdata);
	val2 = ((val & 0xFFFFC000U) | (addr << 8U) | wdata | BIT13);
	writel( val1, vptr);
	writel( val2, vptr);
	writel( val1, vptr);
}
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */

#endif /* CONFIG_USB_PANASONIC_GERDAC */

