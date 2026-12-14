/*
 * linux/drivers/usb/gadget/panasonic_udc.h
 * PANASONIC on-chip high/full speed USB device controllers
 *
 * Copyright (C) 2014 Panasonic
 *
 */

#ifndef __PANASONIC_UDC_H__
#define __PANASONIC_UDC_H__

/****************************************************************************/
/* config																	*/
/****************************************************************************/

#define ERROR_PRINT			printk
//#define REG_WRITE_PRINT	printk		/*_ レジスタへの書き込みをプリントアウトする。ただしFIFOは除く。 _*/
//#define FIFO_PRINT		printk		/*_ FIFOへの読み書きをプリントアウトする。 _*/
//#define DMA_PRINT 		printk		/*_ 2014/11/21 debug _*/
//#define QUEUE_LOG			printk

//#define IN_DATA_PRINT		printk
//#define OUT_DATA_PRINT	printk

//#define DEBUG_PRINT		printk
//#define DEBUG_EP0			printk
//#define DEBUG_SETUP		printk

/*_ 全消し _*/
//#define printk(args...)

/****************************************************************************/
#ifndef ERROR_PRINT
# define ERROR_PRINT(...)			do{}while(0)
#endif

#ifndef REG_WRITE_PRINT
# define REG_WRITE_PRINT(fmt,args...)	do{}while(0)
#endif
#ifndef FIFO_PRINT
# define FIFO_PRINT(fmt,args...)	do{}while(0)
#endif
#ifndef DMA_PRINT
# define DMA_PRINT(fmt,args...)		do{}while(0)
#endif

#ifndef QUEUE_LOG
# define QUEUE_LOG(fmt,args...)		do{}while(0)
#endif

#ifndef IN_DATA_PRINT
# define IN_DATA_PRINT(...)			do{}while(0)
#endif

#ifndef OUT_DATA_PRINT
# define OUT_DATA_PRINT(...)		do{}while(0)
#endif

#ifndef DEBUG_EP0
# define DEBUG_EP0(fmt,args...)		do{}while(0)
#endif
#ifndef DEBUG_SETUP
# define DEBUG_SETUP(fmt,args...)	do{}while(0)
#endif
#ifndef DEBUG_PRINT
# define NO_STATES
# define DEBUG_PRINT(fmt,args...)			do{}while(0)
#endif

/****************************************************************************/
/* register and IRQ															*/
/****************************************************************************/
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define IRQ_USBINTR_0			151		/*_ USB0IPの割込み番号 _*/
#define IRQ_SDMAC_RXINTR_0		166		/*_ SDMACのCh6（受信）の割り込み番号 _*/
#define IRQ_SDMAC_TXINTR_0		167		/*_ SDMACのCh7（送信）の割り込み番号 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define IRQ_SDMAC_TXINTR_0_BDI	169		/*_ SDMACのCh9（送信）の割り込み番号 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#define IRQ_USBINTR_1			156		/*_ USB1IPの割込み番号 _*/
#define IRQ_SDMAC_RXINTR_1		168		/*_ SDMACのCh8（受信）の割り込み番号 _*/
#define IRQ_SDMAC_TXINTR_1		169		/*_ SDMACのCh9（送信）の割り込み番号 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define IRQ_SDMAC_TXINTR_1_BDI	167		/*_ SDMACのCh7（送信）の割り込み番号 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#else	/* CONFIG_USB_PANASONIC_GERDAC */
#define IRQ_USBINTR_0			160		/*_ USB0IPの割込み番号 _*/
#define IRQ_SDMAC_RXINTR_0		175		/*_ SDMACのCh6（受信）の割り込み番号 _*/
#define IRQ_SDMAC_TXINTR_0		176		/*_ SDMACのCh7（送信）の割り込み番号 _*/
#define IRQ_USBINTR_1			165		/*_ USB1IPの割込み番号 _*/
#define IRQ_SDMAC_RXINTR_1		177		/*_ SDMACのCh8（受信）の割り込み番号 _*/
#define IRQ_SDMAC_TXINTR_1		178		/*_ SDMACのCh9（送信）の割り込み番号 _*/
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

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

//USBTOP register
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USB_TOP_BASE_0			0x6C008000
#define USB_TOP_BASE_1			0x6C038000
#else	/* CONFIG_USB_PANASONIC_GERDAC */
#define USB_TOP_BASE_0			0x9C008000
#define USB_TOP_BASE_1			0x9C038000
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define USB_TOP_BASE_SIZE		0x34
#else  /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#define USB_TOP_BASE_SIZE		0x30
#endif  /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USB_SDMAC_BRG_0			0x6C000014
#define USB_SDMAC_BRG_1			0x6C000018
#define USB_SDMAC_BRG_SIZE		0x04
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

#define USB_SEL					(0x00)
#define USBSEL					BIT0
#define DNPULLDOWN				BIT1
#define DPPULLDOWN				BIT2
#define USBH_PHY_PROGRAMABILITY			(0x04U)


//USBIP register
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USB_DEV_BASE_0			0x6C009000
#define USB_DEV_BASE_1			0x6C039000
#else	/* CONFIG_USB_PANASONIC_GERDAC */
#define USB_DEV_BASE_0			0x9C009000
#define USB_DEV_BASE_1			0x9C039000
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#define USB_DEV_BASE_SIZE		0x100

#define USB_CSR					(0x00)
#define IRQ_REG					(0x04)
#define IRQ_ENA_REG				(0x08)

#define USB_ADDR_REG			(0x10)
#define SOF_CNT_REG				(0x14)
#define EP0_CSR_REG				(0x18)
#define INDEX_REG				(0x1C)

#define EP_CONFIG_REG			(0x40)
#define EP_CONFIG2_REG			(0x44)
#define IN_CSR_REG				(0x48)
#define OUT_CSR_REG				(0x4C)
#define OUT_WRT_CNT_REG			(0x50)
#define DMA_COUNT_L				(0x54)
#define DMA_COUNT_H				(0x58)
#define FIFO_SIZE				(0x60)
#define FIFO_START				(0x64)

#define DMA_FIFO0_CNT			(0x80)
#define DMA_FIFO0_STATUS		(0x88)
#define DMA_FIFO0_READ			(0x8C)

#define DMA_FIFO1_CNT			(0x90)
#define DMA_FIFO1_STATUS		(0x98)
#define DMA_FIFO1_READ			(0x9C)

#define DMA_IF_CTR				(0xB8)

#define EP0_FIFO_REG			(0xC0)
#define EP1_FIFO_REG			(0xC4)
#define EP2_FIFO_REG			(0xC8)
#define EP3_FIFO_REG			(0xCC)
#define EP4_FIFO_REG			(0xD0)
#define EP5_FIFO_REG			(0xD4)
#define EP6_FIFO_REG			(0xD8)
#define EP7_FIFO_REG			(0xDC)
#define EP8_FIFO_REG			(0xE0)

//USB_CSR
#define USB_CSR_ENABLE_SUSPEND		BIT0
#define USB_CSR_SPEED			BIT5
#define USB_FORCE_FS			BIT7
#define FUNCTION_ENABLE			BIT8
#define USB_CSR_VBUS			BIT9
#define TEST_SE0_NAK_BIT		BIT12
#define TEST_J_BIT				BIT13
#define TEST_K_BIT				BIT14
#define TEST_PACKET_BIT			BIT15

//EP0_CSR_REG
#define EP0_OUT_PKT_RDY			BIT0
#define EP0_CLEAR_OPR			BIT1
#define EP0_IN_PKT_RDY			BIT2
#define EP0_ODD_IN_PKT			BIT3
#define EP0_IPR_CLEAR			BIT4
#define EP0_SEND_STALL			BIT5
#define EP0_SENT_STALL			BIT6
#define EP0_DATA_END			BIT7
#define EP0_DATA_END_CLR		BIT8
#define EP0_SETUP_END			BIT9
#define EP0_CLR_SETUP_END		BIT10
#define EP0_SETUP_TOKEN			BIT11

//IRQ_REG and IRQ_ENA_REG
#define EP0_INTERRUPT			BIT0
#define EP1_INTERRUPT			BIT1
#define EP2_INTERRUPT			BIT2
#define EP3_INTERRUPT			BIT3
#define EP4_INTERRUPT			BIT4
#define EP5_INTERRUPT			BIT5
#define EP6_INTERRUPT			BIT6
#define EP7_INTERRUPT			BIT7
#define EP8_INTERRUPT			BIT8
#define VBUS_INTERRUPT			BIT12
#define SUSPEND_INTERRUPT		BIT13
#define RESUME_INTERRUPT		BIT14
#define RESET_INTERRUPT			BIT15

//EP_CONFIG_REG
#define EP_DIRECTION			BIT0
//#define EP_MAXP				BIT4-BIT11
#define EP_SINGLE				BIT15

//IN_CSR_REG
#define MCU_IN_PKT_RDY			BIT0	/*_ FIFOに空きが無い _*/
#define USB_IN_PKT_RDY			BIT1	/*_ 一バイトでも入っているか _*/
#define ODD_IN_PKT				BIT2
#define IPR_CLEAR				BIT3	/*_パケットが送信されたか _*/
#define IN_SEND_STALL			BIT4
#define IN_SENT_STALL			BIT5
#define IN_RST_DATA_PID			BIT6
#define IN_FIFO_FLUSH			BIT11

//OUT_CSR_REG
#define MCU_OUT_PKT_RDY			BIT0	/*_ FIFOに1パケット以上のデータがある  _*/
#define USB_OUT_PKT_RDY			BIT1	/*_ FIFOに空きがない _*/
#define SHORT_PACKET			BIT2
#define FORCE_NAK				BIT3
#define OUT_SEND_STALL			BIT4
#define OUT_SENT_STALL			BIT5
#define OUT_RST_DATA_PID		BIT6
#define OUT_FIFO_FLUSH			BIT11

//DMA_IF_CTR
#define DMA_BURST_MODE			BIT1

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
//USBH_MESG
#define USBH_MESG				0x30
#define USBH_MESG_SIZE			0x4
#define EP3RETRY				(1<<28)
#endif  /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

//Stream Direct Memory Access (DMA) Controller register
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USB_SDMAC_BASE		0x6c005000
#else	/* CONFIG_USB_PANASONIC_GERDAC */
#define USB_SDMAC_BASE		0x9c005000
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#define USB_SDMAC_BASE_SIZE	0x300

#define USB_SDMAC_STRT				(0x000)					/*_ DMA起動・中止要求レジスタ	                _*/
#define USB_SDMAC_PERFCNFG			(0x008)					/*_ 性能設定レジスタ                            _*/
#define	USB_SDMAC_CAUSE				(0x010)					/*_ ソフト要因レジスタ                          _*/
#define	USB_SDMAC_STAT0				(0x020)					/*_ 複数チャネル状態レジスタ                    _*/
#define	USB_SDMAC_RBFLUSH0			(0x040)					/*_ リングバッファフラッシュレジスタ            _*/
#define	USB_SDMAC_PARTRESET0		(0x050)					/*_ パーシャルリセットレジスタ                  _*/
#define	USB_SDMAC_MONNUM			(0x058)					/*_ ハードウェア情報番号設定レジスタ            _*/
#define	USB_SDMAC_MONDAT			(0x05C)					/*_ ハードウェア情報データレジスタ              _*/
#define	USB_SDMAC_TEST				(0x0A0)					/*_ デバッグレジスタ                            _*/

#define	USB_SDMAC_CHnCTRL1(n)		(0x100+0x40*(n))		/* n=0-12 *//*_ チャネルn制御レジスタ1                      _*/
#define	USB_SDMAC_CHnCTRL2(n)		(0x104+0x40*(n))		/* n=0-12 *//*_ チャネルn制御レジスタ2                      _*/
#define	USB_SDMAC_CHnSTAT(n)		(0x110+0x40*(n))		/* n=0-12 *//*_ チャネルnステータスレジスタ                 _*/
#define	USB_SDMAC_CHnIR(n)			(0x114+0x40*(n))		/* n=0-12 *//*_ チャネルn割込み要求レジスタ                 _*/
#define	USB_SDMAC_CHnIE(n)			(0x118+0x40*(n))		/* n=0-12 *//*_ チャネルn割込みイネーブルレジスタ           _*/
#define	USB_SDMAC_CHnID(n)			(0x11C+0x40*(n))		/* n=0-12 *//*_ チャネルn割込み検出レジスタ                 _*/
#define	USB_SDMAC_CHnSRCAMODE(n)	(0x120+0x40*(n))		/* n=0-12 *//*_ チャネルn転送元アドレッシングモードレジスタ _*/
#define	USB_SDMAC_CHnDSTAMODE(n)	(0x124+0x40*(n))		/* n=0-12 *//*_ チャネルn転送先アドレッシングモードレジスタ _*/
#define	USB_SDMAC_CHnSRCSTRTADRS(n)	(0x128+0x40*(n))		/* n=0-12 *//*_ チャネルn転送元開始アドレスレジスタ         _*/
#define	USB_SDMAC_CHnDSTSTRTADRS(n)	(0x12C+0x40*(n))		/* n=0-12 *//*_ チャネルn転送先開始アドレスレジスタ         _*/
#define	USB_SDMAC_CHnSIZE(n)		(0x130+0x40*(n))		/* n=0-12 *//*_ チャネルn転送サイズレジスタ                 _*/


//Max packet size
#define EP0_PACKETSIZE			64

#define UDC_MAX_ENDPOINTS       9	/* EP0-EP8 */

//EP0 State
#define WAIT_FOR_SETUP          0
#define DATA_STATE_XMIT         1
#define DATA_STATE_NEED_ZLP     2
#define WAIT_FOR_OUT_STATUS     3
#define DATA_STATE_RECV         4
#define STATE_NAMES(X)	(((X)==0)?"WAIT_FOR_SETUP":((X)==1)?"DATA_STATE_XMIT":((X)==2)?"DATA_STATE_NEED_ZLP":((X)==3)?"WAIT_FOR_OUT_STATUS":"DATA_STATE_RECV")

//DMA Stete
#define UDC_DMA_STATE_IDLE		0x00	/*_ DMA転送を行っていない       _*/
#define UDC_DMA_STATE_IP_SDMA	0x10	/*_ USBIPとSDMACの両方がDMA状態 _*/
#define UDC_DMA_STATE_IP_ONLY	0x20	/*_ USBIPのみDMA状態(OUT ONLY)  _*/
#define UDC_DMA_EP_MASK			0x0f	/*_ dma_stateからのエンドポイント番号取り出し用 _*/

//SDMA
#define USB_SDMAC_CH6_RCV	6		/* ch6:USB0 Device ->RAM */
#define USB_SDMAC_CH7_SND	7		/* ch7:RAM->USB0 Device */
#define USB_SDMAC_CH8_RCV	8		/* ch8:USB1 Device ->RAM */
#define USB_SDMAC_CH9_SND	9		/* ch9:RAM->USB1 Device */

//src/dest Target ID
#define USB_SDMAC_ADR_USBDEVICE		0x10000000		/* USB_DEVICE */

typedef enum{							/* chanel priority _*/
	USB_SDMAC_PRI_LV4	 	 = 0x00000004,	/* 4(high) > 6(low) */
	USB_SDMAC_PRI_LV5	 	 = 0x00000005,
	USB_SDMAC_PRI_LV6	 	 = 0x00000006
}eSDMAC_PRILV;

typedef enum{							/* src endian */
	USB_SDMAC_ED_LITTLE		 = 0x00000000,	/* little endian */
	USB_SDMAC_ED_32BIG		 = 0x00010000,	/* 32bit-big endian */
	USB_SDMAC_ED_32HALF		 = 0x00020000,	/* 32bit-half big endian */
	USB_SDMAC_ED_16BIG		 = 0x00030000	/* 16bit-big endian */
}eSDMAC_ENDIAN;

typedef enum{							/* address update method selection */
	USB_SDMAC_ADR_INC		 = 0x00000000,	/* increment */
	USB_SDMAC_ADR_FIX		 = 0x00000020	/* fix */
}eSDMAC_ADDRESSING;

typedef enum{							/* IRQ factor */
	USB_SDMAC_IRQ_ALLOFF	 = 0x00000000,	/* All Disable */
	USB_SDMAC_IRQ_TRSIZE0	 = 0x00020000,	/* Error Interrupt(transfer size0) */
	USB_SDMAC_IRQ_WRITEDONE	 = 0x00000002,	/* Write Done Interrupt */
	USB_SDMAC_IRQ_TRSTART	 = 0x00000010,	/* Transfer Start Interrupt */
	USB_SDMAC_IRQ_TRSTOP	 = 0x00002000,	/* Transfer Cancel Interrupt */
	USB_SDMAC_IRQ_ALLON		 = 0x00022012	/* All Enable */
}eSDMAC_IRQTYPE;							/*_ 個別に許可するものは、OR"|"で並べる _*/

typedef enum{
	USB_SDMAC_TRTYPE_NORMAL	 = 0x00000000,	/* normal memory */
}eSDMAC_TRANS;

/*---------------------------------------------------------------------------*/

/****************************************************************************/
/* DRIVER DATA STRUCTURES and UTILITIES										*/
/****************************************************************************/
struct panasonic_ep {
	struct usb_ep ep;
	struct panasonic_udc *dev;
	unsigned long irqs;

	/* analogous to a host-side qh */
	struct list_head queue;
	const struct usb_endpoint_descriptor *desc;
	u32 csr;
	u32 fifo;
	unsigned num:8,
	         fifo_size:12,
	         stopped:1,
	         wedged:1,
	         is_in:1,
	         is_iso:1,
	         dma:1,
	         not_empty:1;
};

struct panasonic_udc {
	/* each device provides one gadget, several endpoints */
	struct usb_gadget gadget;
	struct device *dev;
	unsigned short dev_id;

	spinlock_t lock;
	int ep0state;
	struct panasonic_ep ep[UDC_MAX_ENDPOINTS];
	struct usb_gadget_driver *driver;
	unsigned char usb_address;
	unsigned protocol_stall:1,
	         softconnect:1,
	         is_selfpowered:1,
	         wakeup:1;

	unsigned int usb_irq;
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	unsigned int dma_out_ch;
	unsigned int dma_out_irq;
	unsigned int dma_in_ch;
	unsigned int dma_in_irq;
#endif

	unsigned int base_shift;
	void __iomem *base_addr;
	void __iomem *usbtop_base_addr;

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	void __iomem *sdmac_brg_addr;
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	void __iomem *usbtop_usbh_mesg0;
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	u8 dma_out_state;
	u8 dma_in_state;
	void __iomem *sdmac_base_addr;
#endif
};

struct panasonic_request {
	struct usb_request req;
	struct list_head queue;
};

struct sdma_setup{
	int					sdmaid;					/* SDMA ch */
	eSDMAC_PRILV		ePriLv;					/* chanel priority(Lv4〜6) */
	u32					pulSrc;					/* src(Transfer source) address */
	eSDMAC_ADDRESSING	eSrc_amode;				/* src(Transfer source) addressing mode  */
	eSDMAC_TRANS		eSrc_trtype;			/* src(Transfer source) type */
	u32					pulDis;					/* dest(Transfer destination) address */
	eSDMAC_ADDRESSING	eDis_amode;				/* dest(Transfer destination) addressing mode */
	eSDMAC_TRANS		eDis_trtype;			/* dest(Transfer destination) type */
	u32					ulSize;					/* Transfer size(0〜0x001FFFFF) */
};


/****************************************************************************/
/* Register access functions												*/
/*_ エンディアン注意 CPUとDeviceLinkIPのエンディアンが異なる場合修正が必要	_*/
/****************************************************************************/
#define USB_IP_REG(dev, port) (void __iomem *)((u32)(dev->base_addr)+(port))


/*_ レジスタに指定ビットをセットする _*/
static __inline__ void usb_ioset32(u32 val, void __iomem *add)
{
	u32 tmp;
	tmp = ioread32(add);
	iowrite32(tmp | val, add);
	REG_WRITE_PRINT( "0x%08x(0x%08x) |= 0x%08x\n", (u32)add, tmp, val );
}

/*_ レジスタの指定ビットを落とす _*/
static __inline__ void usb_ioclear32(u32 val, void __iomem *add)
{
	u32 tmp;
	tmp = ioread32(add);
	iowrite32(tmp & ~val, add);
	REG_WRITE_PRINT( "0x%08x(0x%08x) &= ~0x%08x\n", (u32)add, tmp, val );
}


/*_ USBIPレジスタを読み込む _*/
static __inline__ u32 usb_read( struct panasonic_udc *dev, u32 port )
{
	return ioread32(USB_IP_REG(dev, port));
}

/*_ USBIPレジスタにデータを書き込む _*/
static __inline__ void usb_write( struct panasonic_udc *dev, u32 val, u32 port )
{
	iowrite32(val, USB_IP_REG(dev, port));
	REG_WRITE_PRINT( "0x%08x < 0x%08x\n", (u32)USB_IP_REG(dev, port), val );
}

/*_ USBIPレジスタに指定ビットをセットする _*/
static __inline__ void usb_set( struct panasonic_udc *dev, u32 val, u32 port )
{
	usb_ioset32(val, USB_IP_REG(dev, port));
}

/*_ USBIPレジスタの指定ビットを落とす _*/
static __inline__ void usb_clear( struct panasonic_udc *dev, u32 val, u32 port )
{
	usb_ioclear32(val, USB_IP_REG(dev, port));
}


#define USB_TOP_REG(dev, port) (void __iomem *)((u32)(dev->usbtop_base_addr)+(port))

/*_ USBTOPレジスタを読み込む _*/
static __inline__ u32 usbtop_read( struct panasonic_udc *dev, u32 port )
{
	return ioread32(USB_TOP_REG(dev, port));
}

/*_ USBTOPレジスタにデータを書き込む _*/
static __inline__ void usbtop_write( struct panasonic_udc *dev, u32 val, u32 port )
{
	iowrite32(val, USB_TOP_REG(dev, port));
	REG_WRITE_PRINT( "0x%08x < 0x%08x\n", (u32)USB_TOP_REG(dev, port), val );
}

/*_ USBTOPレジスタに指定ビットをセットする _*/
static __inline__ void usbtop_set( struct panasonic_udc *dev, u32 val, u32 port )
{
	usb_ioset32(val, USB_TOP_REG(dev, port));
}

/*_ USBTOPレジスタの指定ビットを落とす _*/
static __inline__ void usbtop_clear( struct panasonic_udc *dev, u32 val, u32 port )
{
	usb_ioclear32(val, USB_TOP_REG(dev, port));
}


#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define USB_USBH_MESG_REG(dev) (void __iomem *)((u32)(dev->usbtop_usbh_mesg0))
/*_ USBH_MESGレジスタにEP3RETRYビットをセットする _*/
static __inline__ void usbmesg_ep3retry_set( struct panasonic_udc *dev)
{
	usb_ioset32(EP3RETRY, USB_USBH_MESG_REG(dev));
}
#endif

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA

#define USB_SDMAC_REG(dev, port) (void __iomem *)((u32)(dev->sdmac_base_addr)+(port))

/*_ SDMACレジスタを読み込む _*/
static __inline__ u32 sdmac_read( struct panasonic_udc *dev, u32 port )
{
	return ioread32(USB_SDMAC_REG(dev, port));
}

/*_ SDMACレジスタにデータを書き込む _*/
static __inline__ void sdmac_write( struct panasonic_udc *dev, u32 val, u32 port )
{
	iowrite32(val, USB_SDMAC_REG(dev, port));
	REG_WRITE_PRINT( "0x%08x < 0x%08x\n", (u32)USB_SDMAC_REG(dev, port), val );
}

/*_ SDMACレジスタに指定ビットをセットする _*/
static __inline__ void sdmac_set( struct panasonic_udc *dev, u32 val, u32 port )
{
	usb_ioset32(val, USB_SDMAC_REG(dev, port));
}

/*_ SDMACレジスタの指定ビットを落とす _*/
static __inline__ void sdmac_clear( struct panasonic_udc *dev, u32 val, u32 port )
{
	usb_ioclear32(val, USB_SDMAC_REG(dev, port));
}


#endif

/****************************************************************************/
/* Common inline function													*/
/****************************************************************************/
/*_ 操作対象のEPを切り替える _*/
static __inline__ void usb_set_index( struct panasonic_udc *dev, u32 ep )
{
	usb_write( dev, ep, INDEX_REG );
	DEBUG_PRINT( "usb_set_index(%d)\n", ep );
}

/*_ DMA FIFO0の内容を吸い出す。通常この関数は呼ばれない。DMAの異常終了等でFIFOにデータが残っている場合に呼ばれる _*/
static inline void flushOutDMAFIFO0( struct panasonic_udc *dev )
{
	int cnt;
	int i;
	cnt = usb_read(dev, DMA_FIFO0_STATUS) >> 8;
	cnt = (cnt+1)/2;

	for(i=0; i<cnt;i++){
		u16 t;
		t = usb_read( dev, DMA_FIFO0_READ );
		ERROR_PRINT("DMA_FIFO0_READ=0x%04x\n", t );
	}
}

/*_ DMA FIFO1の内容を吸い出す。通常この関数は呼ばれない。DMAの異常終了等でFIFOにデータが残っている場合に呼ばれる _*/
static inline void flushOutDMAFIFO1( struct panasonic_udc *dev )
{
	int cnt;
	int i;
	cnt = usb_read(dev, DMA_FIFO1_STATUS) >> 8;
	cnt = (cnt+1)/2;

	for(i=0; i<cnt;i++){
		u16 t;
		t = usb_read( dev, DMA_FIFO1_READ );
		ERROR_PRINT("DMA_FIFO1_READ=0x%04x\n", t );
	}
}

/*_ Enable EP interrupt _*/
static inline void pio_irq_enable( struct panasonic_udc *dev, int ep )
{
	DEBUG_PRINT( "%s: %d\n", __FUNCTION__, ep );
	
	switch( ep ){
		case 1:
			usb_set( dev, EP1_INTERRUPT, IRQ_ENA_REG );
			break;
		case 2:
			usb_set( dev, EP2_INTERRUPT, IRQ_ENA_REG );
			break;
		case 3:
			usb_set( dev, EP3_INTERRUPT, IRQ_ENA_REG );
			break;
		case 4:
			usb_set( dev, EP4_INTERRUPT, IRQ_ENA_REG );
			break;
		case 5:
			usb_set( dev, EP5_INTERRUPT, IRQ_ENA_REG );
			break;
		case 6:
			usb_set( dev, EP6_INTERRUPT, IRQ_ENA_REG );
			break;
		case 7:
			usb_set( dev, EP7_INTERRUPT, IRQ_ENA_REG );
			break;
		case 8:
			usb_set( dev, EP8_INTERRUPT, IRQ_ENA_REG );
			break;
		default:
			DEBUG_PRINT( "Unknown endpoint: %d\n", ep );
			break;
	}
}

/*_ Disable EP interrupt _*/
static inline void pio_irq_disable( struct panasonic_udc *dev, int ep )
{
	DEBUG_PRINT( "%s: %d\n", __FUNCTION__, ep );
	
	switch( ep ){
		case 1:
			usb_clear( dev, EP1_INTERRUPT, IRQ_ENA_REG );
			break;
		case 2:
			usb_clear( dev, EP2_INTERRUPT, IRQ_ENA_REG );
			break;
		case 3:
			usb_clear( dev, EP3_INTERRUPT, IRQ_ENA_REG );
			break;
		case 4:
			usb_clear( dev, EP4_INTERRUPT, IRQ_ENA_REG );
			break;
		case 5:
			usb_clear( dev, EP5_INTERRUPT, IRQ_ENA_REG );
			break;
		case 6:
			usb_clear( dev, EP6_INTERRUPT, IRQ_ENA_REG );
			break;
		case 7:
			usb_clear( dev, EP7_INTERRUPT, IRQ_ENA_REG );
			break;
		case 8:
			usb_clear( dev, EP8_INTERRUPT, IRQ_ENA_REG );
			break;
		default:
			ERROR_PRINT( "Unknown endpoint: %d\n", ep );
			break;
	}
}

/*_ Clear EP interrupt _*/
static inline void pio_irq_clear( struct panasonic_udc *dev, int ep )
{
	DEBUG_PRINT( "%s: %d\n", __FUNCTION__, ep );
	
	switch( ep ){
		case 1:
			usb_write( dev, EP1_INTERRUPT, IRQ_REG );
			break;
		case 2:
			usb_write( dev, EP2_INTERRUPT, IRQ_REG );
			break;
		case 3:
			usb_write( dev, EP3_INTERRUPT, IRQ_REG );
			break;
		case 4:
			usb_write( dev, EP4_INTERRUPT, IRQ_REG );
			break;
		case 5:
			usb_write( dev, EP5_INTERRUPT, IRQ_REG );
			break;
		case 6:
			usb_write( dev, EP6_INTERRUPT, IRQ_REG );
			break;
		case 7:
			usb_write( dev, EP7_INTERRUPT, IRQ_REG );
			break;
		case 8:
			usb_write( dev, EP8_INTERRUPT, IRQ_REG );
			break;
		default:
			ERROR_PRINT( "Unknown endpoint: %d\n", ep );
			break;
	}
}

/*_ PIOによるIN転送の実処理。DeviceLinkIPのFIFOレジスタにCPUから転送するデータを書き込む _*/
static __inline__ int panasonic_write_packet( struct panasonic_ep *ep, struct panasonic_request *req, int max )
{
	u8 *buf;
	int length, count;
	u32 fifo = ep->fifo;
	
	buf = req->req.buf + req->req.actual;
	prefetch( buf );
	
	length = req->req.length - req->req.actual;
	length = min(length, max);
	req->req.actual += length;
	
	DEBUG_PRINT( "Write %d (max %d), fifo %p\n", length, max, USB_IP_REG(ep->dev, fifo) );
	
	count = length;
	{
		u32 tmp;
		int isOdd;
		isOdd = count%2;
		for( count/=2 ; 0<count ; count-- ){
			tmp = *buf;
			buf++;
			tmp |= *buf<<8;
			buf++;
			usb_write(ep->dev, tmp, fifo);
			FIFO_PRINT("fifo<%04x\n",tmp);
		}
		if( isOdd ){
			usb_write(ep->dev, *buf, fifo);
			FIFO_PRINT("fifo<%04x\n",*buf);
		}
	}
	return length;
}

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
/*_ 指定EPのDMA転送状態を返す _*/
static __inline__ int get_dma_state_ep(struct panasonic_ep *ep)
{
	int ret;
	u8 dma_state;

	if(ep->is_in){
		dma_state = ep->dev->dma_in_state;
	}else{
		dma_state = ep->dev->dma_out_state;
	}

	if((dma_state & UDC_DMA_EP_MASK) != ep->num) {
		ret=UDC_DMA_STATE_IDLE;				/*_ 他EPがDMA使用中 or DMA IDLE _*/
	}else if((dma_state & UDC_DMA_STATE_IP_SDMA) == UDC_DMA_STATE_IP_SDMA) {
		ret=UDC_DMA_STATE_IP_SDMA;
	}else{
		ret=UDC_DMA_STATE_IP_ONLY;
	}

	DEBUG_PRINT( "%s:EP%d state=%d\n", __FUNCTION__, ep->num , ret);
	return ret;
}

/*_ 指定sdmaidの割り込み要因が転送中止かを返す _*/
static __inline int is_sdma_cancel(struct panasonic_udc *dev, int sdmaid)
{
	u32 tmp;

	tmp = sdmac_read(dev, USB_SDMAC_CHnID(sdmaid));
	if((tmp & USB_SDMAC_IRQ_TRSTOP) == USB_SDMAC_IRQ_TRSTOP){
		return 1;
	}else{
		return 0;
	}
}
#endif
/****************************************************************************/
/* USB Device Resource													    */
/****************************************************************************/
/* register resource number */
#define USB_RES_IP_MEM			0
#define USB_RES_USBTOP_MEM		1
#define USB_RES_SDMAC_MEM		2
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#define USB_RES_SDMAC_BRG_MEM	3
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define USB_RES_MESG0_MEM		4
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */

/* IRQ resource number */
#define USB_RES_DEVICE_IRQ		0
#define USB_RES_SDMAC_IRQ_RX	1
#define USB_RES_SDMAC_IRQ_TX	2
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define USB_RES_SDMAC_IRQ_TX_BDI	3
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

/*_ USB Device リソース構造体 _*/
#ifdef	CONFIG_USB_PANASONIC_SINGLE_DEVICE
static const struct resource device_res[][9]= {
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
static const struct resource device_res[][7]= {
#else
static const struct resource device_res[][6]= {
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	{ /* Device #0 */
		/* USB_RES_IP_MEM */
		[0] = {
			.start	= USB_DEV_BASE_0,
			.end	= USB_DEV_BASE_0 + USB_DEV_BASE_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		},
		/* USB_RES_USBTOP_MEM */
		[1] = {
			.start	= USB_TOP_BASE_0,
			.end	= USB_TOP_BASE_0 + USB_TOP_BASE_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
		/* USB_RES_SDMAC_MEM */
		[2] = {
			.start	= USB_SDMAC_BASE,
			.end	= USB_SDMAC_BASE + USB_SDMAC_BASE_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
		/* USB_RES_DEVICE_IRQ */
		[3] = {
			.start	= IRQ_USBINTR_0,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
		/* USB_RES_SDMAC_IRQ_RX */
		[4] = {
			.start	= IRQ_SDMAC_RXINTR_0,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
		/* USB_RES_SDMAC_IRQ_TX */
		[5] = {
			.start	= IRQ_SDMAC_TXINTR_0,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
		/* USB_RES_SDMAC_BRG_MEM */
		[6] = {
			.start	= USB_SDMAC_BRG_0,
			.end	= USB_SDMAC_BRG_0 + USB_SDMAC_BRG_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
		/* USB_RES_SDMAC_IRQ_TX_BDI */
		[7] = {
			.start	= IRQ_SDMAC_TXINTR_1,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
		/* USB_RES_MESG0_MEM */
		[8] = {
			.start	= USB_TOP_BASE_0 + USBH_MESG,
			.end	= USB_TOP_BASE_0 + USBH_MESG + USBH_MESG_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
	},
	{ /* Device #1 */
		/* USB_RES_IP_MEM */
		[0] = {
			.start	= USB_DEV_BASE_1,
			.end	= USB_DEV_BASE_1 + USB_DEV_BASE_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		},
		/* USB_RES_USBTOP_MEM */
		[1] = {
			.start	= USB_TOP_BASE_1,
			.end	= USB_TOP_BASE_1 + USB_TOP_BASE_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
		/* USB_RES_SDMAC_MEM */
		[2] = {
			.start	= USB_SDMAC_BASE,
			.end	= USB_SDMAC_BASE + USB_SDMAC_BASE_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
		/* USB_RES_DEVICE_IRQ */
		[3] = {
			.start	= IRQ_USBINTR_1,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
		/* USB_RES_SDMAC_IRQ_RX */
		[4] = {
			.start	= IRQ_SDMAC_RXINTR_1,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
		/* USB_RES_SDMAC_IRQ_TX */
		[5] = {
			.start	= IRQ_SDMAC_TXINTR_1,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
		/* USB_RES_SDMAC_BRG_MEM */
		[6] = {
			.start	= USB_SDMAC_BRG_1,
			.end	= USB_SDMAC_BRG_1 + USB_SDMAC_BRG_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
		/* USB_RES_SDMAC_IRQ_TX_BDI */
		[7] = {
			.start	= IRQ_SDMAC_TXINTR_0,
			.flags	= IORESOURCE_IRQ | IORESOURCE_IRQ_HIGHLEVEL,
		},
		/* USB_RES_MESG0_MEM */
		[8] = {
			.start	= USB_TOP_BASE_0 + USBH_MESG,
			.end	= USB_TOP_BASE_0 + USBH_MESG + USBH_MESG_SIZE - 1,
			.flags	= IORESOURCE_MEM,
		}, 
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
	},
};

/****************************************************************************/
/* Global Variable/function												    */
/****************************************************************************/
//panasonic_udc_main.c
extern const char ep0name[];		//EP0 name

void panasonic_done(struct panasonic_ep *ep, struct panasonic_request *req, int status);	/*_ 転送完了コールバックの呼び出し _*/
int panasonic_set_halt(struct usb_ep *_ep, int value);

//panasonic_udc_ep0.c
void panasonic_udc_ep0_kick( struct panasonic_udc *dev, struct panasonic_ep *ep );
void panasonic_udc_handle_ep0(struct panasonic_udc *dev, u32 intr);

#endif
