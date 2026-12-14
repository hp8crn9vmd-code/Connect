/*
 * linux/drivers/usb/gadget/panasonic_udc_main.c
 * PANASONIC on-chip high/full speed USB device controllers
 *
 * Copyright (C) 2014 Panasonic
 *
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/platform_device.h>
#include <linux/prefetch.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/timer.h>
#include <linux/usb.h>
#include <linux/usb/ch9.h>
#include <linux/usb/gadget.h>

#include <asm/byteorder.h>
#include <asm/unaligned.h>

#include "panasonic_udc.h"

//conversion from ch-number to the IRQ-number
#define SDMAC_CHTOIRQ(dev, ch)		((ch) == SDMAC_DIR(ch) ? dev->dma_out_irq : dev->dma_in_irq)
#define SDMAC_DIR(ch)	((((ch) == USB_SDMAC_CH6_RCV) ||((ch) == USB_SDMAC_CH8_RCV) ) ? 1 : 0)
#define SDMAC_RX_CH(id)	(((id) == 0 ) ? USB_SDMAC_CH6_RCV : USB_SDMAC_CH8_RCV)

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
#define SDMAC_TX_CH(id)	(((id) == 0 ) ? USB_SDMAC_CH7_SND : USB_SDMAC_CH9_SND)
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define SDMAC_TX_CH_BDI(id)	(((id) == 0 ) ? USB_SDMAC_CH9_SND : USB_SDMAC_CH7_SND)
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_ENABLE_DMA */

#define DRIVER_DESC "Panasonic USB Peripheral Controller"

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
#define USB_CHIPREV_MASK 0x0000000FU
#define USB_CHIPREV_ES3  0x00000002U
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

static const char driver_name[] = "panasonic_udc";
static const char driver_vers[] = "2014 October";
static const char driver_desc[] = DRIVER_DESC;

static const char dummy_name[] = "zero";

const char ep0name[] = "ep0";
static const char * const ep_name[] = {
	ep0name,
	"ep1", "ep2", "ep3", "ep4", "ep5", "ep6", "ep7", "ep8"
};

static const u32 ep_fifo[] = {
	EP0_FIFO_REG,
	EP1_FIFO_REG, EP2_FIFO_REG, EP3_FIFO_REG, EP4_FIFO_REG,
	EP5_FIFO_REG, EP6_FIFO_REG, EP7_FIFO_REG, EP8_FIFO_REG
};

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
/*
 * use_dma: the Panasonic can use an  SDMA controller.
 * Note that since there is no generic DMA api, some functions,
 * notably request_dma, start_dma, and cancel_dma will need to be
 * modified for your platform's particular dma controller.
 *
 * If use_dma is disabled, pio will be used instead.
 */
static bool use_dma = 1;
module_param(use_dma, bool, 0644);

/*
 * dma_ep: selects the endpoint for use with dma
 * The Panasonic can use only one endpoint when the revision is ES1 or GERDAC.
 * The Panasonic can use two endpoints when the revision is ES2.
 * 0x02 = ep1
 * 0x04 = ep2
 * 0x08 = ep3
 * .......
 * 0x100 = ep8
 * eg) ep1 and ep4 -> dma_ep = 0x12
 *
 */
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
static ushort dma_ep = 0x18U;

/*
 * usb_port_num: select the number of USB.
*/
static ushort usb_port_num = 0x0U;
module_param(usb_port_num, ushort, 0644);

/*
 * use_bidirect_dma: For CarPlay Set this to 1.
 */
static ushort use_bidirect_dma = 0x0U;
module_param(use_bidirect_dma, ushort, 0644);

/*
 * bdi_dma: Variable for determining bidirectional DMA operation.
 */
ushort bdi_dma = 0U;
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
static ushort dma_ep = 0x10;
module_param(dma_ep, ushort, 0644);
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

#else
#define use_dma 0
#define dma_ep 1
#endif

/*
 * fifo_mode: panasonic buffer configuration:
 *      mode 0 == ep-{a,b,c,d} 1024(512*2)byte each
 */
static ushort fifo_mode = 0;
module_param(fifo_mode, ushort, 0644);

#define MAX_FIFO_MODE 0

/*
 * enable_suspend: When enabled, the driver will respond to
 * USB suspend requests by powering down the Panasonic.  Otherwise,
 * USB suspend requests will be ignored.  This is acceptible for
 * self-powered devices.  For bus powered devices set this to 1.
 */
static ushort enable_suspend = 0;
module_param(enable_suspend, ushort, 0644);

#define PIPEDIR(bAddress) (usb_pipein(bAddress) ? "in" : "out")

#define IS_SDMAC_STARTSTATE(dev, sdmaid) ((sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)) & BIT4 ) == BIT4 )

static char *type_string(u8 bmAttributes)
{
	switch ((bmAttributes) & USB_ENDPOINT_XFERTYPE_MASK) {
	case USB_ENDPOINT_XFER_BULK: return "bulk";
	case USB_ENDPOINT_XFER_ISOC: return "iso";
	case USB_ENDPOINT_XFER_INT:  return "intr";
	default:                     return "control";
	}
}

#if 0	/*_  2014/10/16 T.B.D registers_show用。一旦削除 _*/
static char *buf_state_string(unsigned state)
{
	DEBUG_PRINT( "%s \n", __FUNCTION__ );

	switch (state) {
	case BUFF_FREE:  return "free";
	case BUFF_VALID: return "valid";
	case BUFF_LCL:   return "local";
	case BUFF_USB:   return "usb";
	default:         return "unknown";
	}
}
#endif

static void panasonic_dequeue_all(struct panasonic_ep *);
static int panasonic_kick_dma(struct panasonic_ep *, struct panasonic_request *);
static int panasonic_fifo_status(struct usb_ep *);
static struct usb_ep_ops panasonic_ep_ops;


/*---------------------------------------------------------------------------*/

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
static int
panasonic_sdmac_init(struct panasonic_udc *dev, int sdmaid, u8 pri, eSDMAC_IRQTYPE fact)
{
	u8			ret = 0;
	u32			tmp = 0;

	DEBUG_PRINT( "%s: panasonic_udc = %p sdmaid = %d\n", __FUNCTION__, dev ,sdmaid);

	/*_ 初期化中は割込み禁止 _*/
	disable_irq(SDMAC_CHTOIRQ(dev, sdmaid));
	
	if(IS_SDMAC_STARTSTATE(dev, sdmaid) == 0){	/*_ 転送停止ならば処理する _*/
		/*_ レート制御 _*/
		sdmac_write(dev, 0, USB_SDMAC_PERFCNFG);				/*_ レート制御ディスイネーブル _*/

		/*_ チャネル制御レジスタ1 _*/
		tmp = sdmac_read(dev, USB_SDMAC_CHnCTRL1(sdmaid));
		tmp &= 0xFFFFFC7F;									/*_ 今から書込むビットだけ0クリア _*/
		tmp |= 0x00000080;									/*_ [9-7]:001 ライトDONEを表示 _*/
		sdmac_write(dev, tmp, USB_SDMAC_CHnCTRL1(sdmaid));	/*_ レジスタに反映 _*/

		/*_ チャネル制御レジスタ2 _*/
		tmp = sdmac_read(dev, USB_SDMAC_CHnCTRL2(sdmaid));	/*_ 現在値を読出し _*/
		tmp &= 0x000F0000;									/*_ 今から書込むビットだけ0クリア _*/
		tmp |= ((pri & 0x07) | USB_SDMAC_PRI_LV4);			/*_ チャネル優先度 _*/
		sdmac_write(dev, tmp, USB_SDMAC_CHnCTRL2(sdmaid));	/*_ レジスタに反映 _*/
		
		/*_ チャネル割込み要求レジスタ _*/
		sdmac_write(dev, 0xFFFFFFFF, USB_SDMAC_CHnIR(sdmaid));	/*_ 割込みクリア _*/
		
		/*_ チャネル割込みイネーブルレジスタ _*/
		sdmac_write(dev, fact & USB_SDMAC_IRQ_ALLON, USB_SDMAC_CHnIE(sdmaid));	/*_ 割込み許可する要因をセット _*/
	}
	else{													/*_ 転送停止状態以外 _*/
		ERROR_PRINT( "\nSDMAC could not be initialized. SDMAC is Running(%x)!\n", sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)));
		ret = 1;
	}

	enable_irq(SDMAC_CHTOIRQ(dev, sdmaid));

	return ret;
}

/* returns 0 on success, else returns 1 if it fail */
static int
panasonic_sdmac_start(struct panasonic_udc *dev, struct sdma_setup *setup)
{
	u8		ret = 0;				/*_ 戻り値 _*/
	u32		bakup = 0;				/*_ レジスタ保管用 _*/
	u32		tmp = 0;				/*_ レジスタ編集用 _*/
	int		sdmaid = setup->sdmaid;

	DMA_PRINT( "%s: panasonic_udc = %p sdmaid = %d\n", __FUNCTION__, dev , sdmaid);

	if(IS_SDMAC_STARTSTATE(dev, sdmaid) == 0){	/*_ 転送停止ならば処理する _*/
		/*_ 割込みを一旦禁止する _*/
		bakup = sdmac_read(dev, USB_SDMAC_CHnIE(sdmaid));			/*_ 現在値を一時保管 _*/
		sdmac_write(dev, USB_SDMAC_IRQ_ALLOFF, USB_SDMAC_CHnIE(sdmaid));				/*_ 全割込みディセーブル _*/
		
		/*_ 転送元アドレッシングモードを指定 _*/
		tmp = sdmac_read(dev, USB_SDMAC_CHnSRCAMODE(sdmaid));		/*_ 現在値読出し _*/
		tmp &= 0xFFFFFFCB;											/*_ 今から書込むビットだけ0クリア _*/
		tmp |= (u32)setup->eSrc_amode;								/*_ アドレッシングモード _*/
		tmp |= (u32)setup->eSrc_trtype;								/*_ 転送元の型選択 _*/
		sdmac_write(dev, tmp, USB_SDMAC_CHnSRCAMODE(sdmaid));		/*_ レジスタに反映 _*/
		
		/*_ 転送先アドレッシングモードを指定 _*/
		tmp = sdmac_read(dev, USB_SDMAC_CHnDSTAMODE(sdmaid));		/*_ 現在値読出し _*/
		tmp &= 0xFFFFFFCB;											/*_ 今から書込むビットだけ0クリア _*/
		tmp |= (u32)setup->eDis_amode;								/*_ アドレッシングモード _*/
		tmp |= (u32)setup->eDis_trtype;								/*_ 転送先の型選択 _*/
		sdmac_write(dev, tmp, USB_SDMAC_CHnDSTAMODE(sdmaid));		/*_ レジスタに反映 _*/
		
		/*_ 転送先アドレスを指定 _*/
		sdmac_write(dev, (u32)setup->pulDis, USB_SDMAC_CHnDSTSTRTADRS(sdmaid));	/*_ ディスティネーションアドレス _*/
		
		/*_ 割込み要求クリア _*/
		sdmac_write(dev, 0xFFFFFFFF, USB_SDMAC_CHnIR(sdmaid));				/*_ 要求フラグクリア _*/
		
		/*_ (一旦禁止していた)割込みを許可 _*/
		sdmac_write(dev, bakup, USB_SDMAC_CHnIE(sdmaid));			/*_ 許可フラグを元に戻す _*/
		
		/*_ 転送サイズを指定 _*/
		sdmac_write(dev, (u32)setup->ulSize, USB_SDMAC_CHnSIZE(sdmaid));		/*_ 転送語数 _*/
		
		/*_ 転送元アドレスを指定 _*/
		sdmac_write(dev, (u32)setup->pulSrc, USB_SDMAC_CHnSRCSTRTADRS(sdmaid));	/*_ ソースアドレス _*/
		
		/*_ 起動要求を発行 _*/
		tmp = 0x00000000;
		tmp |= 0x00000000;								/*_ [31]=0:起動要求 _*/
		tmp |= (u32)(0x1 << sdmaid);					/*_ 要求を出すチャネルに対応するビットをセット _*/
		sdmac_write(dev, tmp, USB_SDMAC_STRT);			/*_ レジスタに反映 _*/
	}
	else{												/*_ 転送停止状態以外 _*/
		/*_ 事前に停止状態であることを確認済み。ここに来ることはありえない _*/
		ERROR_PRINT( "\nSDMAC could not start request. SDMAC ch%d is Running(%x)! dma_state = %x\n", 
				sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)), sdmaid, SDMAC_DIR(sdmaid) ? dev->dma_out_state : dev->dma_in_state );
		ret = 1;
	}

#if 0	/* debug */
	DMA_PRINT("SDMAC_CHnSTAT         :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnSTAT(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)));
	DMA_PRINT("SDMAC_CHnIE           :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnIE(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnIE(sdmaid)));
	DMA_PRINT("SDMAC_CHnSRCAMODE     :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnSRCAMODE(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnSRCAMODE(sdmaid)));
	DMA_PRINT("SDMAC_CHnDSTAMODE     :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnDSTAMODE(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnDSTAMODE(sdmaid)));
	DMA_PRINT("SDMAC_CHnDSTSTRTADRS  :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnDSTSTRTADRS(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnDSTSTRTADRS(sdmaid)));
	DMA_PRINT("SDMAC_CHnID           :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnID(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnID(sdmaid)));
	DMA_PRINT("SDMAC_CHnSIZE         :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnSIZE(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnSIZE(sdmaid)));
	DMA_PRINT("SDMAC_CHnSRCSTRTADRS  :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_CHnSRCSTRTADRS(sdmaid)), sdmac_read(dev, USB_SDMAC_CHnSRCSTRTADRS(sdmaid)));
	DMA_PRINT("SDMAC_STRT            :[%08x] %08x\n", (u32)USB_SDMAC_REG(dev, USB_SDMAC_STRT), sdmac_read(dev, USB_SDMAC_STRT));
#endif

	return ret;

}

/* returns 0 on success, else returns 1 if it fail */
static int
panasonic_sdmac_cancel(struct panasonic_udc *dev, int sdmaid)
{
	int ret;

	DMA_PRINT( "%s: panasonic_udc = %p sdmaid = %d\n", __FUNCTION__, dev , sdmaid);

	if(IS_SDMAC_STARTSTATE(dev, sdmaid) == 0){											/*_ 転送停止ならば中止不要 _*/
		ret = 1;
	}else{
		sdmac_write(dev, 0x80000000 | (1 << sdmaid), USB_SDMAC_STRT);					/*_ [31]=1:中止要求 _*/
		ret = 0;
	}
	
	return ret;
}

/* returns 0 on success, else negative errno */
static int
panasonic_request_write_dma(struct panasonic_ep *ep, u32 buf, unsigned len, unsigned zero)
{
	u32 csr;
	struct sdma_setup setup;
	struct panasonic_udc *dev = ep->dev;
	unsigned int sdmaid;
	int ret;
	u32 tmp;

	DMA_PRINT("%s ep %d buf %08x len %d\n",
		__FUNCTION__, ep->num, buf, len);

	if(dev->dma_in_state != UDC_DMA_STATE_IDLE){
		return -EBUSY;							/*_ USBIPDMA&SDMAが起動中 _*/
	}

	sdmaid = dev->dma_in_ch;

	if(unlikely((IS_SDMAC_STARTSTATE(dev, sdmaid)) != 0)){
		ERROR_PRINT( "\n SDMAC ch%d is abnormal state(%x)! dma_state = %x\n", 
				sdmaid, sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)) ,dev->dma_in_state );
		return -EBUSY;							/*_ sdmaが転送起動状態中 _*/
	}
	
	usb_set_index(dev, ep->num);
	csr = usb_read(dev, ep->csr);
	
#if 0	/*_  2014/10/28 T.B.D FIFOが一杯のときにDMA起動したら問題となる？ 一旦保留 _*/
		/*_ INのPIOモードでは送信する前にdone及びqueue削除を行うため、DMA起動時にFIFOが一杯のことはありうる _*/
		/*_ FIFO一杯のままDMAを起動し、割り込み許可すると、PIO用のデータがDMAに流れこむかも？ _*/
		/*_ DMAを起動しないでキューイングすると、IPR割り込みでqueueが拾われてPIO転送されてしまう _*/
		/*_ DMAの後は送信完了で割り込みしているので、DMA->DMAは問題ない _*/
	if( (csr & USB_IN_PKT_RDY) ){	/*_ MCU_IN_PKT_RDYでも良いのか？要件等。_*/
		printk( "USB_IN_PKT_RDY:csr=%x\n", csr );
		DEBUG( "Hmm.. %d ep FIFO is not empty!\n", ep_index(ep) );
		return 0;	/*_ FIFOにまだ以前のデータが残っている。 _*/
	}
#endif

	/*_ 2.  DMAFIFOnControl レジスタ設定  _*/
	tmp = ep->num|BIT4|BIT5;								/*_ EP番号、Init、16bitを設定 _*/
	if(zero){
		tmp |= BIT15;										/*_ AddNullPacketを設定 _*/
	}
	usb_write( dev, tmp, DMA_FIFO1_CNT );

#if 0	/*_ GerdaC 2015/1/14 IPRを更新しないように0を書き込む _*/
	usb_clear( dev, IPR_CLEAR, ep->csr );					/*_ 転送完了ビットを落とす _*/
#else
	usb_clear( dev, IPR_CLEAR|MCU_IN_PKT_RDY, ep->csr );	/*_ 転送完了ビットを落とす _*/
#endif

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(bdi_dma){
		usbmesg_ep3retry_set(dev);				/*_ EP3RETRYビットのセット(fale safe) _*/
	}
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	/*_ 3.  Endpoint configuraiton2 レジスタ設定 _*/
	//BIT0 Enable DMA
	//BIT5 DATA_END_INT_SEL		/*_ DATA_END_INを入力したパケット時に割込みを発生させるか _*/
	usb_write( dev, BIT0|BIT5, EP_CONFIG2_REG );			/*_ DMA開始 終了時に割り込みを発生させる。IN_CSRにIPR_CLEARが立って、割り込みが発生する。 _*/
	DMA_PRINT( "begin dma in dma=0x%08x, len=%d CSR=%x IPR=%d\n", buf, len , csr, csr & USB_IN_PKT_RDY);

	/*_ 4.  SDMACを起動 _*/
	setup.sdmaid = sdmaid;
	setup.pulSrc = buf;												/*_ 転送元アドレス=任意アドレス _*/
	setup.eSrc_amode = USB_SDMAC_ADR_INC;							/*_ 転送元アドレッシング=インクリメント _*/
	setup.eSrc_trtype = USB_SDMAC_TRTYPE_NORMAL;					/*_ 転送元の型選択=通常メモリ _*/
	setup.pulDis = USB_SDMAC_ADR_USBDEVICE;							/*_ 転送先アドレス=USB DEVICE IF _*/
	setup.eDis_amode = USB_SDMAC_ADR_FIX;							/*_ 転送先アドレッシング=固定 _*/
	setup.eDis_trtype = USB_SDMAC_TRTYPE_NORMAL;					/*_ 転送先の型選択=通常メモリ _*/
	setup.ulSize = len;												/*_ 転送サイズ _*/

	ret = panasonic_sdmac_start(dev, &setup);
	if(ret != 0){
		usb_write(dev, 0, EP_CONFIG2_REG );						/*_ DMA終了 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
		if(bdi_dma){
			usbmesg_ep3retry_set(dev);							/*_ EP3RETRYビットのセット _*/
			usb_write(dev, (u32)ep->num, DMA_FIFO1_CNT );		/*_ DMA終了 _*/
		}else{
			usb_write(dev, 0, DMA_FIFO1_CNT );					/*_ DMA終了 _*/
		}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
		usb_write(dev, 0 , DMA_FIFO1_CNT );						/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
		ERROR_PRINT( "sdma busy -> pio mode \n" );
		return -EBUSY;
	}

	dev->dma_in_state = UDC_DMA_STATE_IP_SDMA | ep->num;

	return 0;
}

/* returns 0 on success, else negative errno */
static int
panasonic_request_read_dma(struct panasonic_ep *ep, u32 buf, unsigned len)
{
	u32 csr;
	struct sdma_setup setup;
	struct panasonic_udc *dev = ep->dev;
	unsigned int sdmaid;
	int ret;

	DMA_PRINT("%s ep %d buf %08x len %d\n",
		__FUNCTION__, ep->num, buf, len);

	if(dev->dma_out_state != UDC_DMA_STATE_IDLE){
		if((dev->dma_out_state & ep->num) != ep->num										/*_ 他EPがDMA中？ _*/
			|| (dev->dma_out_state & UDC_DMA_STATE_IP_SDMA) == UDC_DMA_STATE_IP_SDMA){		/*_ USBIPDMA&SDMAが起動中？ _*/
			return -EBUSY;
		}
	}

	sdmaid = dev->dma_out_ch;

	if(unlikely((IS_SDMAC_STARTSTATE(dev, sdmaid)) != 0)){
		ERROR_PRINT( "\n SDMAC ch%d is abnormal state(%x)! dma_state = %x\n", 
				sdmaid, sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)) ,dev->dma_out_state );
		return -EBUSY;							/*_ sdmaが転送起動状態中 _*/
	}

	usb_set_index(dev, ep->num);
	csr = usb_read(dev, ep->csr);

#if 0	/*_ GerdaC 2014/12/26 ここでusb_clearしてしまうと、OPRを消去してしまうことがある _*/
	usb_clear( dev, SHORT_PACKET, ep->csr );		/*_ SHORT_PACKETビットを落とす。転送完了をSHORT_PACKETで判断する。 _*/
#else
	csr &= ~SHORT_PACKET;
	usb_write(dev, (csr | MCU_OUT_PKT_RDY), ep->csr);
#endif

	usb_set(dev, DMA_BURST_MODE, DMA_IF_CTR);	//burst mode on

	if(dev->dma_out_state == UDC_DMA_STATE_IDLE) {
		dev_vdbg(dev->dev, "starting dma ep=%d\n", ep->num);
		/*_ 2.  DMAFIFOnControl レジスタ設定 _*/
		usb_write( dev, ep->num|BIT4|BIT5 , DMA_FIFO0_CNT );	/*_ ep, init, 16bitだけセットする _*/

		/*_ 3.  Endpoint configuraiton2 レジスタ設定 _*/
		/*_ BIT0 Enable DMA _*/
		/*_ BIT1 ショートパケット転送後にDMA転送を止める _*/
		/*_ BIT3 ※BIT4は0 DATA_END_OUTを出す条件。ショートパケットの後のみ。 _*/
		/*_ BIT4 ※BIT3は0 DATA_END_OUTを出す条件。パケット毎。 _*/
		usb_write( dev, BIT0|BIT1|BIT4, EP_CONFIG2_REG );
	}

	/*_ 4.  SDMACを起動 _*/
	setup.sdmaid = sdmaid;
	setup.pulSrc = USB_SDMAC_ADR_USBDEVICE;							/*_ 転送元アドレス=USB DEVICE IF _*/
	setup.eSrc_amode = USB_SDMAC_ADR_FIX;							/*_ 転送元アドレッシング=固定 _*/
	setup.eSrc_trtype = USB_SDMAC_TRTYPE_NORMAL;					/*_ 転送元の型選択=通常メモリ _*/
	setup.pulDis = buf;												/*_ 転送先アドレス=任意アドレス _*/
	setup.eDis_amode = USB_SDMAC_ADR_INC;							/*_ 転送先アドレッシング=インクリメント _*/
	setup.eDis_trtype = USB_SDMAC_TRTYPE_NORMAL;					/*_ 転送先の型選択=通常メモリ _*/
	setup.ulSize = len;												/*_ 転送サイズ _*/

	ret = panasonic_sdmac_start(dev, &setup);
	if(ret != 0){
		usb_write(dev, 0, EP_CONFIG2_REG );					/*_ DMA終了 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
		if(bdi_dma){
			usb_write(dev, (u32)ep->num, DMA_FIFO0_CNT );	/*_ DMA終了 _*/
		}else{
			usb_write(dev, 0, DMA_FIFO0_CNT );				/*_ DMA終了 _*/
		}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
		usb_write(dev, 0 , DMA_FIFO0_CNT );					/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

		ERROR_PRINT( "sdma busy -> pio mode \n" );
		return -EBUSY;
	}
	DMA_PRINT( "begin dma&sdma out\n" );

	dev->dma_out_state = UDC_DMA_STATE_IP_SDMA | ep->num;

	return 0;
}


#endif	/* CONFIG_USB_PANASONIC_ENABLE_DMA */

/*---------------------------------------------------------------------------*/

static int
panasonic_enable(struct usb_ep *_ep, const struct usb_endpoint_descriptor *desc)
{
	struct panasonic_udc *dev;
	struct panasonic_ep *ep;
	u32 max;
	u16 tmp;
	unsigned long flags;
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	u32 channel_num;
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */


	DEBUG_PRINT("%s: %s\n", __FUNCTION__, _ep->name);

	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || !desc || ep->desc || _ep->name == ep0name
			|| desc->bDescriptorType != USB_DT_ENDPOINT)
		return -EINVAL;
	dev = ep->dev;
	if (!dev->driver || dev->gadget.speed == USB_SPEED_UNKNOWN)
		return -ESHUTDOWN;

	max = usb_endpoint_maxp(desc) & 0x1fff;

	spin_lock_irqsave(&dev->lock, flags);
	
	usb_set_index(dev, ep->num);

	_ep->maxpacket = max & 0x7fff;
	ep->desc = desc;
	ep->is_in = usb_endpoint_dir_in(desc);

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(bdi_dma == 0U){
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	if(ep->dma == 1){
		if (!ep->is_in){
			channel_num = dev->dma_out_ch;
		}
		else{
			channel_num = dev->dma_in_ch;
		}

		if((channel_num == USB_SDMAC_CH6_RCV) || (channel_num == USB_SDMAC_CH8_RCV)){
			usb_ioset32(0x00000003U, (void __iomem*)((u32)dev->sdmac_brg_addr));	/*_ USBBRGMODEレジスタのビット0、ビット1に1をセット _*/
		}
		else{
			usb_ioclear32(0x00000003U, (void __iomem*)((u32)dev->sdmac_brg_addr));	/*_ USBBRGMODEレジスタのビット0、ビット1から1をクリア _*/
		}
	}
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	}
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */
	/* panasonic_ep_reset() has already been called */
	ep->stopped = 0;
	ep->wedged = 0;

	if (usb_endpoint_xfer_bulk(desc)) {
		/* catch some particularly blatant driver bugs */
		if ((dev->gadget.speed == USB_SPEED_HIGH && max != 512) ||
		    (dev->gadget.speed == USB_SPEED_FULL && max > 64)) {
			spin_unlock_irqrestore(&dev->lock, flags);
			return -ERANGE;
		}
	}

	tmp = 0;
	/* set direction, type, max packet */
	tmp = !ep->is_in;
	ep->is_iso = usb_endpoint_xfer_isoc(desc) ? 1 : 0;
	if(ep->is_iso == 1){
		tmp |= BIT2;	/*_ ISO転送(通常)モード _*/
	}
	tmp |= ((max/8) << 4);

	usb_write(dev, tmp, EP_CONFIG_REG);

	if(ep->is_in == 1){
		ep->csr = IN_CSR_REG;
		usb_set(dev, IN_FIFO_FLUSH, ep->csr );
		usb_set(dev, IN_FIFO_FLUSH, ep->csr );
	}else{
		ep->csr = OUT_CSR_REG;
		usb_set(dev, OUT_FIFO_FLUSH, ep->csr );
		usb_set(dev, OUT_FIFO_FLUSH, ep->csr );
	}

	dev_dbg(dev->dev, "enabled %s (ep%d%s-%s) max %04x cfg %04x\n",
		_ep->name, desc->bEndpointAddress & 0x0f, PIPEDIR(desc->bEndpointAddress),
		type_string(desc->bmAttributes), max,
		usb_read(dev, EP_CONFIG_REG));

	spin_unlock_irqrestore(&dev->lock, flags);

	DEBUG_PRINT( "%s: enabled %s\n", __FUNCTION__, _ep->name );

	return 0;
}

static void panasonic_ep_reset(struct panasonic_ep *ep)
{
	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	ep->desc = NULL;
	INIT_LIST_HEAD(&ep->queue);

	usb_ep_set_maxpacket_limit(&ep->ep, ~0);
	ep->ep.ops = &panasonic_ep_ops;
	
	if(ep->num != 0){
		/* disable irqs, endpoint */
		pio_irq_disable(ep->dev, ep->num);

		usb_set_index(ep->dev, ep->num);

		usb_write(ep->dev, 0, EP_CONFIG2_REG );
	}

}

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
static void
panasonic_dma_stop(struct panasonic_ep *ep)
{
	struct panasonic_udc *dev = ep->dev;

	switch(get_dma_state_ep(ep))
	{
		case UDC_DMA_STATE_IP_ONLY:
			dev_vdbg(dev->dev, "%s[%d]:stop dma ep=%d, dma_state = %x\n", __FUNCTION__, __LINE__,ep->num, dev->dma_out_state);

			usb_set_index(dev, ep->num);
			usb_write(dev, 0, EP_CONFIG2_REG );				/*_ DMA終了 _*/

			if(ep->is_in){
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
				if(bdi_dma){
					usbmesg_ep3retry_set(dev);		/*_ EP3RETRYビットのセット _*/
					usb_write(dev, (u32)ep->num, DMA_FIFO1_CNT );	/*_ DMA終了 _*/
				}else{
					usb_write(dev, 0, DMA_FIFO1_CNT );				/*_ DMA終了 _*/
				}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
				usb_write(dev, 0 , DMA_FIFO1_CNT );			/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
				dev->dma_in_state = UDC_DMA_STATE_IDLE;
			}else{
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
				if(bdi_dma){
					usb_write(dev, (u32)ep->num, DMA_FIFO0_CNT );	/*_ DMA終了 _*/
				}else{
					usb_write(dev, 0, DMA_FIFO0_CNT );
				}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
				usb_write(dev, 0 , DMA_FIFO0_CNT );			/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
				dev->dma_out_state = UDC_DMA_STATE_IDLE;
			}
			break;

		case UDC_DMA_STATE_IP_SDMA:
			{
				int sdmaid;
				int ret;

				if(ep->is_in){
					sdmaid = dev->dma_in_ch;
				}else{
					sdmaid = dev->dma_out_ch;
				}
				ret = panasonic_sdmac_cancel(dev, sdmaid);
				if(ret != 0){
					ERROR_PRINT( "%s:Odd State!! dam_state = %x, CHnSTAT = %x\n",__FUNCTION__
						, ep->is_in ? dev->dma_in_state : dev->dma_out_state, sdmac_read(dev, USB_SDMAC_CHnSTAT(sdmaid)) );
					/* フラグ初期化 */
					/* エラー要因が「DMAが既に停止していた」しかないためここで初期化 */
					if(ep->is_in)
					{
						dev->dma_in_state = UDC_DMA_STATE_IDLE;
					}
					else
					{
						/* USBIPも停止するためIDLEに設定 */
						dev->dma_out_state = UDC_DMA_STATE_IDLE;
					}
				}
			}
			break;

		case UDC_DMA_STATE_IDLE:
		default:
			break;
	}
}
#endif

static int panasonic_disable(struct usb_ep *_ep)
{
	struct panasonic_ep *ep;
	unsigned long flags;

	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );

	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || !ep->desc || _ep->name == ep0name)
		return -EINVAL;

	spin_lock_irqsave(&ep->dev->lock, flags);
	panasonic_dequeue_all(ep);
	panasonic_ep_reset(ep);

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	panasonic_dma_stop(ep);
#endif
	dev_vdbg(ep->dev->dev, "disabled %s\n", _ep->name);

	spin_unlock_irqrestore(&ep->dev->lock, flags);
	return 0;
}

/*---------------------------------------------------------------------------*/

static struct usb_request *
panasonic_alloc_request(struct usb_ep *_ep, gfp_t gfp_flags)
{
	struct panasonic_ep *ep;
	struct panasonic_request *req;

	DEBUG_PRINT( "%s: %s %s\n", __FUNCTION__, _ep->name, (_ep) ? "":"EP is wrong !!");

	if (!_ep)
		return NULL;
	ep = container_of(_ep, struct panasonic_ep, ep);

	req = kzalloc(sizeof(*req), gfp_flags);
	if (!req)
		return NULL;

	INIT_LIST_HEAD(&req->queue);

	return &req->req;
}

static void
panasonic_free_request(struct usb_ep *_ep, struct usb_request *_req)
{
	struct panasonic_ep *ep;
	struct panasonic_request *req;

	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );

	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || !_req)
		return;

	req = container_of(_req, struct panasonic_request, req);
	WARN_ON(!list_empty(&req->queue));
	list_del(&req->queue);
	kfree(req);
}

void
panasonic_done(struct panasonic_ep *ep, struct panasonic_request *req, int status)
{
	struct panasonic_udc *dev;
	unsigned stopped = ep->stopped;
	u32 index;

	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

#if 0	/*_  2014/10/9 T.B.D panasonic_udc_ep0.c で処理を行うため不要。確認後削除 _*/
	if (ep->num == 0) {
		if (ep->dev->protocol_stall) {
			ep->stopped = 1;
			set_halt(ep);
		}
		allow_status(ep);
	}
#endif

	list_del_init(&req->queue);

	if (req->req.status == -EINPROGRESS)
		req->req.status = status;
	else
		status = req->req.status;

	dev = ep->dev;
	if (use_dma && ep->dma)
		usb_gadget_unmap_request(&dev->gadget, &req->req,
				ep->is_in);

	if (status && status != -ESHUTDOWN)
		dev_vdbg(dev->dev, "complete %s req %p stat %d len %u/%u buf %p\n",
			ep->ep.name, &req->req, status,
			req->req.actual, req->req.length, req->req.buf);

	/* don't modify queue heads during completion callback */
	ep->stopped = 1;
	/* Read current index (completion may modify it) */
	index = usb_read(dev, INDEX_REG );

	spin_unlock(&dev->lock);	/*_  2014/10/9 T.B.D BP3ではunlockするとdma_irqのときにおかしい動作になったとのこと。要調整 _*/
	req->req.complete(&ep->ep, &req->req);
	spin_lock(&dev->lock);		/*_  2014/10/9 T.B.D BP3ではunlockするとdma_irqのときにおかしい動作になったとのこと。要調整 _*/
	/* Restore index */
	usb_set_index(dev, index );
	ep->stopped = stopped;
}

/* returns: 0: still running, 1: completed */
static int
panasonic_write_fifo(struct panasonic_ep *ep, struct panasonic_request *req)
{
	unsigned count, max;
	int status;
	int is_last, is_short, isODD;


	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	dev_vdbg(ep->dev->dev, "write_fifo %s actual %d len %d\n",
		ep->ep.name, req->req.actual, req->req.length);

	max = ep->ep.maxpacket;

	/*
	 * Keep loading the endpoint until the final packet is loaded,
	 * or the endpoint buffer is full.
	 */
 top:

	usb_set_index(ep->dev, ep->num);

	while ((usb_read(ep->dev, ep->csr) & MCU_IN_PKT_RDY) != MCU_IN_PKT_RDY) {
		count = panasonic_write_packet(ep, req, max);
		isODD = count%2;
		usb_set(ep->dev, MCU_IN_PKT_RDY | ((isODD)?ODD_IN_PKT:0), ep->csr );

		/* last packet is usually short (or a zlp) */
		if( unlikely(count != max) ){
			is_last = is_short = 1;
		}else{
			if( likely(req->req.length != req->req.actual) || req->req.zero )
				is_last = 0;
			else
				is_last = 1;
			/* interrupt/iso maxpacket may not fill the fifo */
			is_short = unlikely( max < ep->ep.maxpacket );
		}

		DEBUG_PRINT("%s: wrote %s %d bytes%s%s %d left %p\n", __FUNCTION__,
			ep->ep.name, count, is_last ? "/L" : "", is_short ? "/S" : "",
			req->req.length - req->req.actual, req);

		/* requests complete when all IN data is in the FIFO */
		if( is_last ){
			panasonic_done(ep, req, 0);
			if (!list_empty(&ep->queue)) {
				req = list_entry(ep->queue.next,
						struct panasonic_request,
						queue);
				DEBUG_PRINT( "%s(%d):\n", __FUNCTION__, __LINE__);
				status = panasonic_kick_dma(ep, req);

				if (status < 0){
					if ((usb_read(ep->dev, ep->csr)
							& MCU_IN_PKT_RDY) != MCU_IN_PKT_RDY)
						goto top;
				}
			}else{
				/*_ done後のIPR割り込みを受信しないように割り込み禁止 _*/
				pio_irq_disable(ep->dev, ep->num);
			}
			return 1;
		}
	}
	return 0;
}

static int
panasonic_read_packet(struct panasonic_ep *ep, u8 *buf,
	struct panasonic_request *req)
{
	unsigned bufferspace, count, is_short;
	unsigned i;

	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	bufferspace = req->req.length - req->req.actual;

	/* read all bytes from this packet */
	count = usb_read(ep->dev, OUT_WRT_CNT_REG );
	req->req.actual += min( count, bufferspace );

	dev_vdbg(ep->dev->dev, "read packet %s req %p len %u count %u\n",
		ep->ep.name, req, count,
		usb_read(ep->dev, OUT_WRT_CNT_REG));

	is_short = (count < ep->ep.maxpacket);

	DEBUG_PRINT("read %s %02x, %d bytes%s req %p %d/%d\n",
	      ep->ep.name, usb_read(ep->dev, ep->csr), count, is_short ? "/S" : "", req, req->req.actual, req->req.length);

#define SETBUF_1BYTE( x )																						\
	if( unlikely(bufferspace == 0) ){																			\
		if( req->req.status != -EOVERFLOW ) DEBUG_EP0("%s overflow i=%d count=%d\n", ep->ep.name, i, count );	\
		req->req.status = -EOVERFLOW;																			\
	} else {																									\
		*buf++ = (x);																							\
		bufferspace--;																							\
	}
	
	for( i=0 ; i < count ; i+=2 ){
		u32 tmp = usb_read(ep->dev, ep->fifo);			/*_ 読めるのは2バイト単位 _*/
		FIFO_PRINT("fifo>0x%04x\n",tmp);
		
		SETBUF_1BYTE( tmp & 0xff );
		if( count - i == 1 ) break;			/*_ 最後の一バイトをバッファに書き終えたので終了する _*/
		SETBUF_1BYTE( (tmp>>8) & 0xff );
	}
	
	usb_clear(ep->dev, MCU_OUT_PKT_RDY, ep->csr );

	return is_short;
}

/* returns: 0: still running, 1: completed */
static int
panasonic_read_fifo(struct panasonic_ep *ep, struct panasonic_request *req)
{
	u8 *buf;
	unsigned is_short;
	int status = -1;

	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	dev_vdbg(ep->dev->dev, "read_fifo %s actual %d len %d\n",
		ep->ep.name, req->req.actual, req->req.length);
 top:

	do {
		buf = req->req.buf + req->req.actual;
		prefetchw(buf);

		is_short = panasonic_read_packet(ep, buf, req);

		/* completion */
		if (unlikely(is_short ||
				((req->req.actual == req->req.length)
				 && !req->req.zero))) {

			panasonic_done(ep, req, 0);

			if (!list_empty(&ep->queue)) {
				req = list_entry(ep->queue.next,
					struct panasonic_request, queue);

				status = panasonic_kick_dma(ep, req);
				if ((status < 0) &&
				    (usb_read(ep->dev, ep->csr) & MCU_OUT_PKT_RDY) == MCU_OUT_PKT_RDY)
					goto top;
			}else{
				pio_irq_disable(ep->dev, ep->num);
			}
			return 1;
		}
	} while ((usb_read(ep->dev, ep->csr) & MCU_OUT_PKT_RDY) == MCU_OUT_PKT_RDY);

	return 0;
}

/* returns 0 on success, else negative errno */
static int
panasonic_kick_dma(struct panasonic_ep *ep, struct panasonic_request *req)
{
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	unsigned size;

	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	if (!use_dma || (ep->num == 0) || (ep->num >= UDC_MAX_ENDPOINTS) || !ep->dma)
		return -EINVAL;

	dev_vdbg(ep->dev->dev, "kick_dma %s req %p dma %08llx, length %d\n",
		ep->ep.name, req, (unsigned long long) req->req.dma, req->req.length);

	size = req->req.length;

	/* device-to-host transfer */
	if (ep->is_in) {
		/* initialize platform's dma controller */
		if (panasonic_request_write_dma(ep, req->req.dma, size, req->req.zero))
			/* unable to obtain DMA channel; return error and use pio mode */
			return -EBUSY;
		req->req.actual += size;
	/* host-to-device transfer */
	} else {
		/* initialize platform's dma controller */
		if (panasonic_request_read_dma(ep, req->req.dma, size))
			/* unable to obtain DMA channel; return error and use pio mode */
			return -EBUSY;
	}

	pio_irq_enable(ep->dev, ep->num);

	return 0;
#else
	return -EBUSY;
#endif	/* CONFIG_USB_PANASONIC_ENABLE_DMA */
}

/*---------------------------------------------------------------------------*/

static int
panasonic_queue(struct usb_ep *_ep, struct usb_request *_req, gfp_t gfp_flags)
{
	struct panasonic_request *req;
	struct panasonic_ep *ep;
	struct panasonic_udc *dev;
	unsigned long flags;
	int status = -1;

	req = container_of(_req, struct panasonic_request, req);
	if (!_req || !_req->complete || !_req->buf
			|| !list_empty(&req->queue))
		return -EINVAL;
	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || (!ep->desc && ep->num != 0))
		return -EINVAL;
	dev = ep->dev;
	if (!dev->driver || dev->gadget.speed == USB_SPEED_UNKNOWN)
		return -ESHUTDOWN;

	/* set up dma mapping in case the caller didn't */
	if (use_dma && ep->dma) {
		status = usb_gadget_map_request(&dev->gadget, _req,
				ep->is_in);
		if (status)
			return status;
	}

	DEBUG_PRINT("%s queue req %p, len %d buf %p dma %08lx %s\n",
		_ep->name, _req, _req->length, _req->buf,
		(unsigned long) _req->dma, _req->zero ? "zero" : "!zero");

	spin_lock_irqsave(&dev->lock, flags);

	_req->status = -EINPROGRESS;
	_req->actual = 0;

	QUEUE_LOG("[queue] ep:%d, list_empty(&ep->queue)=%d, !ep->stopped=%d, len=%d\n",
		ep->num,list_empty(&ep->queue),likely(!ep->stopped), req->req.length );

	/* kickstart this i/o queue? */
	if (list_empty(&ep->queue) && !ep->stopped) {
		u32 csr;
		QUEUE_LOG("%s:%d\n",__FUNCTION__,__LINE__);

		/* maybe there's no control data, just status ack */
		if (ep->num == 0){
			/* EP0 */
			QUEUE_LOG( "%s:%d\n", __FUNCTION__, __LINE__ );
			list_add_tail(&req->queue, &ep->queue);
			panasonic_udc_ep0_kick(dev, ep);
			req = 0;
		}else{
			/* EP1-EP8 */
			/* try dma first */
			status = panasonic_kick_dma(ep, req);

			if (status < 0) {
				/* dma failed (most likely in use by another endpoint)
				 * fallback to pio
				 */
				status = 0;

				if (ep->is_in){
					QUEUE_LOG( "%s:%d\n", __FUNCTION__, __LINE__ );
					pio_irq_enable(dev, ep->num);
					status = panasonic_write_fifo(ep, req);
				}else{
					usb_set_index(dev, ep->num);
					csr = usb_read(dev, ep->csr);
					QUEUE_LOG( "%s:%d:IRQ_REG=0x%04x, IRQ_ENA_REG=0x%08x req=%p ep=%d csr=%04x\n",
						__FUNCTION__, __LINE__, usb_read(dev, IRQ_REG), usb_read(dev, IRQ_ENA_REG), req, ep->num, csr );

					if ((csr & MCU_OUT_PKT_RDY) == MCU_OUT_PKT_RDY){
						status = panasonic_read_fifo(ep, req);
					}

					if(status == 0){
						/*_ Queueに入れる場合のみ、割込みを有効にする。そうしないと、空読みしてMCU_OUT_PKT_RDYを消してしまう場合がある。 _*/
						pio_irq_enable(dev, ep->num);
					}
				}

				if (unlikely(status != 0)) {
					if (status > 0)
						status = 0;
					req = NULL;
				}
			}
		}
	}
	if (likely(req)){
		QUEUE_LOG( "Q%d IRQ=%x,IRQ_ENA=%x\n", ep->num, usb_read(dev, IRQ_REG), usb_read(dev, IRQ_ENA_REG) );
		list_add_tail(&req->queue, &ep->queue);
	}

	spin_unlock_irqrestore(&dev->lock, flags);

	return 0;
}

/* dequeue ALL requests */
static void
panasonic_dequeue_all(struct panasonic_ep *ep)
{
	struct panasonic_request *req;

	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	/* called with spinlock held */
	ep->stopped = 1;

	while (!list_empty(&ep->queue)) {
		req = list_entry(ep->queue.next,
				struct panasonic_request,
				queue);
		panasonic_done(ep, req, -ESHUTDOWN);
	}
}

/* dequeue JUST ONE request */
static int
panasonic_dequeue(struct usb_ep *_ep, struct usb_request *_req)
{
	struct panasonic_ep *ep;
	struct panasonic_request *req;
	unsigned long flags;
	int stopped;

	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );

	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || (!ep->desc && ep->num != 0) || !_req)
		return -EINVAL;

	spin_lock_irqsave(&ep->dev->lock, flags);
	stopped = ep->stopped;
	ep->stopped = 1;

	/* make sure it's still queued on this endpoint */
	list_for_each_entry(req, &ep->queue, queue) {
		if (&req->req == _req)
			break;
	}
	if (&req->req != _req) {
		spin_unlock_irqrestore(&ep->dev->lock, flags);
		return -EINVAL;
	}

	/* queue head may be partially complete */
	if (ep->queue.next == &req->queue) {
		dev_dbg(ep->dev->dev, "unlink (%s) pio\n", _ep->name);
		panasonic_done(ep, req, -ECONNRESET);
	}
#if 1
	else {
		list_del_init(&req->queue);
	}
#endif

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	panasonic_dma_stop(ep);
#endif

	req = NULL;
	ep->stopped = stopped;

	spin_unlock_irqrestore(&ep->dev->lock, flags);
	return 0;
}

/*---------------------------------------------------------------------------*/

static int
panasonic_set_halt_and_wedge(struct usb_ep *_ep, int value, int wedged)
{
	struct panasonic_ep *ep;
	unsigned long flags;
	int ret = 0;
	u32 csr;

	DEBUG_PRINT( "%s: %s halt=%d wedged=%d\n", __FUNCTION__, _ep->name, value, wedged);

	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || (!ep->desc && ep->num != 0))
		return -EINVAL;
	if (!ep->dev->driver || ep->dev->gadget.speed == USB_SPEED_UNKNOWN)
		return -ESHUTDOWN;
	if (ep->desc /* not ep0 */ && usb_endpoint_xfer_isoc(ep->desc))
		return -EINVAL;

	spin_lock_irqsave(&ep->dev->lock, flags);
	usb_set_index(ep->dev, ep->num);

	if( ep->num == 0 ){
		/* EP0 */
		DEBUG_PRINT( "SEND_STALL" );
		ERROR_PRINT( "EP0 send stall in %s : ep->csr=0x%x\n", __FUNCTION__, usb_read(ep->dev, ep->csr) );
		usb_set( ep->dev, EP0_CLEAR_OPR|EP0_SEND_STALL, ep->csr );	/*_ CLEAR_OPRで良いのか？データステージのケアも必要？ _*/
	}else if( ep->is_in ){
		csr = usb_read( ep->dev, ep->csr );
		if( value && ((csr & USB_IN_PKT_RDY) || !list_empty(&ep->queue)) ){
			/*
			 * Attempts to halt IN endpoints will fail (returning -EAGAIN)
			 * if any transfer requests are still queued, or if the controller
			 * FIFO still holds bytes that the host hasn?t collected.
			 */
			spin_unlock_irqrestore(&ep->dev->lock, flags);
			DEBUG_PRINT( "Attempt to halt IN endpoint failed (returning -EAGAIN) %d %d\n", (csr & USB_IN_PKT_RDY), !list_empty(&ep->queue) );
			return -EAGAIN;
		}
		if( value ){
			DEBUG_PRINT( "IN_SEND_STALL" );
			usb_set( ep->dev, IN_SEND_STALL, ep->csr );
		}else {
			usb_clear(ep->dev, IN_SEND_STALL, ep->csr );
			usb_set( ep->dev, IN_RST_DATA_PID, ep->csr );
			if( !list_empty(&ep->queue) ){
				DEBUG_PRINT("Force Enable IRQ(%d)", ep->num );
				pio_irq_enable(ep->dev, ep->num);	/*_ queueに既に溜まっている場合、割込みを有効にする _*/
				DEBUG_PRINT( "csr=0x%04x, ir=0x%04x, en=0x%04x\n", usb_read(ep->dev, ep->csr), usb_read(ep->dev, IRQ_REG),usb_read(ep->dev, IRQ_ENA_REG) );
			}
		}
	
	}else{
		//OUT EP
		if (value){
			DEBUG_PRINT("OUT_SEND_STALL");
#if 0	/*_ GerdaC 2015/1/14 usb_setを使うとOPRを消去してしまうことがある _*/
			usb_set(ep->dev, OUT_SEND_STALL, ep->csr);
#else
			csr = usb_read( ep->dev, ep->csr );
			usb_write(ep->dev, csr | MCU_IN_PKT_RDY| OUT_SEND_STALL, ep->csr);
#endif
		}else {
#if 0	/*_ GerdaC 2015/1/14 usb_clear/usb_setを使うとOPRを消去してしまうことがある _*/
			usb_clear(ep->dev, OUT_SEND_STALL, ep->csr);
			usb_set(ep->dev, OUT_RST_DATA_PID, ep->csr);
#else
			csr = usb_read( ep->dev, ep->csr );
			csr &= ~OUT_SEND_STALL;
			usb_write(ep->dev, csr | MCU_IN_PKT_RDY | OUT_RST_DATA_PID , ep->csr);
#endif
			if( !list_empty(&ep->queue) ){
				DEBUG_PRINT("Force Enable IRQ(%d)", ep->num );
				pio_irq_enable(ep->dev, ep->num);	/*_ queueに既に溜まっている場合、割込みを有効にする _*/
				DEBUG_PRINT( "csr=0x%04x, ir=0x%04x, en=0x%04x\n", usb_read(ep->dev, ep->csr), usb_read(ep->dev, IRQ_REG),usb_read(ep->dev, IRQ_ENA_REG) );
			}
		}
	}
	
	if( value ){
		DEBUG_PRINT( "halt ep=%d\n", ep->num );
		ep->stopped = 1;
		if (wedged)
			ep->wedged = 1;

	} else {
		DEBUG_PRINT( "Dehalt ep=%d\n", ep->num );
		ep->stopped = 0;
		ep->wedged = 0;
	}
	spin_unlock_irqrestore(&ep->dev->lock, flags);

	return ret;
}

int
panasonic_set_halt(struct usb_ep *_ep, int value)
{
	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );

	return panasonic_set_halt_and_wedge(_ep, value, 0);
}

static int
panasonic_set_wedge(struct usb_ep *_ep)
{
	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );

	if (!_ep || _ep->name == ep0name)
		return -EINVAL;
	return panasonic_set_halt_and_wedge(_ep, 1, 1);
}

static int
panasonic_fifo_status(struct usb_ep *_ep)
{
	u32 csr;
	int count = 0;
	struct panasonic_ep *ep;
	unsigned long flags;
	
	ep = container_of(_ep, struct panasonic_ep, ep);
	if( !_ep ){
		ERROR_PRINT( "%s, bad ep\n", __FUNCTION__ );
		return -ENODEV;
	}
	
	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );
	
	/* LPD can't report unclaimed bytes from IN fifos */
	if( ep->is_in ) return -EOPNOTSUPP;
	
	spin_lock_irqsave( &ep->dev->lock, flags );
	usb_set_index( ep->dev, ep->num );
	
	csr = usb_read(ep->dev, ep->csr);
	if( ep->dev->gadget.speed != USB_SPEED_UNKNOWN || csr & MCU_OUT_PKT_RDY ){
		count = usb_read(ep->dev, OUT_WRT_CNT_REG);
	}
	spin_unlock_irqrestore( &ep->dev->lock, flags );
	
	return count;
}

static void
panasonic_fifo_flush(struct usb_ep *_ep)
{
	struct panasonic_ep *ep;
	unsigned long flags;
	u32 csr;

	DEBUG_PRINT( "%s: %s\n", __FUNCTION__, _ep->name );

	ep = container_of(_ep, struct panasonic_ep, ep);
	if (!_ep || (!ep->desc && ep->num != 0))
		return;
	if(ep->num == 0)
		return;
	if (!ep->dev->driver || ep->dev->gadget.speed == USB_SPEED_UNKNOWN)
		return;

	spin_lock_irqsave( &ep->dev->lock, flags );
	usb_set_index( ep->dev, ep->num );

#if 0	/*_ GerdaC 2015/1/14 usb_setを使うとIPR/OPRを消去してしまうことがある _*/
	if(ep->is_in){
		usb_set(ep->dev, IN_FIFO_FLUSH, IN_CSR_REG);
	}else{
		usb_set(ep->dev, OUT_FIFO_FLUSH, OUT_CSR_REG);
	}
#else
	csr = usb_read(ep->dev, ep->csr);

	if(ep->is_in){
		csr &= ~MCU_IN_PKT_RDY;
		usb_write(ep->dev, csr | IN_FIFO_FLUSH, IN_CSR_REG);
	}else{
		usb_write(ep->dev, csr | OUT_FIFO_FLUSH | MCU_OUT_PKT_RDY, OUT_CSR_REG);
	}
#endif

	spin_unlock_irqrestore( &ep->dev->lock, flags );

}

static struct usb_ep_ops panasonic_ep_ops = {
	.enable        = panasonic_enable,
	.disable       = panasonic_disable,

	.alloc_request = panasonic_alloc_request,
	.free_request  = panasonic_free_request,

	.queue         = panasonic_queue,
	.dequeue       = panasonic_dequeue,

	.set_halt      = panasonic_set_halt,
	.set_wedge     = panasonic_set_wedge,
	.fifo_status   = panasonic_fifo_status,
	.fifo_flush    = panasonic_fifo_flush,
};

/*---------------------------------------------------------------------------*/

static int
panasonic_get_frame(struct usb_gadget *_gadget)
{
	struct panasonic_udc *dev;
	unsigned long flags;
	u32 frame;

	DEBUG_PRINT( "%s: usb_gadget = %p\n", __FUNCTION__, _gadget );

	if (!_gadget)
		return -ENODEV;
	dev = container_of(_gadget, struct panasonic_udc, gadget);
	spin_lock_irqsave(&dev->lock, flags);

	frame = usb_read(dev, SOF_CNT_REG);							//Bit0 - Bit10 Framenumber Bit11 - Bit13 uFrame

	spin_unlock_irqrestore(&dev->lock, flags);
	return ( (frame & 0xfff) << 3 ) | ( (frame >> 11) & 0x7 );	// frame12bit + uframe 3bit
}

static int
panasonic_wakeup(struct usb_gadget *_gadget)
{
#if 1	/*_  2014/11/10 T.B.D wakeup未実装 _*/
	DEBUG_PRINT( "%s: usb_gadget = %p\n", __FUNCTION__, _gadget );

	/* host may not have enabled remote wakeup */
	return -ENOTSUPP;
#else
	struct panasonic_udc *dev;
	u8 tmp;
	unsigned long flags;

	if (!_gadget)
		return 0;
	dev = container_of(_gadget, struct panasonic_udc, gadget);

	spin_lock_irqsave(&dev->lock, flags);

	spin_unlock_irqrestore(&dev->lock, flags);

	return 0;
#endif
}

static int
panasonic_set_selfpowered(struct usb_gadget *_gadget, int value)
{
	struct panasonic_udc *dev;

	DEBUG_PRINT( "%s: usb_gadget = %p\n", __FUNCTION__, _gadget );

	if (!_gadget)
		return -ENODEV;
	dev = container_of(_gadget, struct panasonic_udc, gadget);

	dev->is_selfpowered = value;

	return 0;
}

#define USB_PORTSC1_0		(0x6C00A184UL)
#define USB_PORTSC1_1		(0x6C03A184UL)
#define USB_PORTSC1_PTW_BIT	(0x10000000UL)
#define USB_PORTSC1_PTC_BIT	(0x000F0000UL)
static void __iomem* panasonic_udc_portsc_ioremap(struct panasonic_udc* dev)
{
	unsigned long		addr;
	unsigned long		pnum;
	void __iomem		*vptr;
	struct platform_device *pdev;

	pdev = container_of(dev->dev, struct platform_device, dev);
	
	pnum = pdev->id;
	addr = (pnum == 0U) ? USB_PORTSC1_0 : USB_PORTSC1_1;
printk("portnum=%lu portsc baseaddr=%lx\n", pnum, addr);

	vptr = ioremap_nocache(addr, 0x04U);
	if(!vptr){
		ERROR_PRINT( "port %lu : Error ioremap_nocache failed.\n", pnum);
		return NULL;
	}

	return vptr;
}

static void panasonic_udc_port_reset(void __iomem *vptr, int device_mode)
{
	/* PORTSC1 PTW SET */
	if (device_mode) {
		usb_ioset32(USB_PORTSC1_PTW_BIT, vptr);
	} else {
		usb_ioclear32(USB_PORTSC1_PTW_BIT, vptr);
	}
	/* PORTSC1 PTC RESET */
	usb_ioset32(USB_PORTSC1_PTC_BIT, vptr);
	/* PORTSC1 PTC CLEAR */
	usb_ioclear32(USB_PORTSC1_PTC_BIT, vptr);
}

static void panasonic_udc_wait_pll_lock(struct panasonic_udc* dev)
{
	struct platform_device *pdev;
    	volatile unsigned long tmp ;

	pdev = container_of(dev->dev, struct platform_device, dev);
	
	usbtop_write(dev, (0x16U<<8U), USBH_PHY_PROGRAMABILITY);
	tmp = usbtop_read(dev, USBH_PHY_PROGRAMABILITY);
	tmp = usbtop_read(dev, USBH_PHY_PROGRAMABILITY);
	tmp = usbtop_read(dev, USBH_PHY_PROGRAMABILITY);
    	do {
       		tmp = ( usbtop_read(dev, USBH_PHY_PROGRAMABILITY) & 0x08U ) ; 
	} while (tmp==0x0U) ;    /* PLL LOCKwait */
}

static int
panasonic_pullup(struct usb_gadget *_gadget, int is_on)
{
	struct panasonic_udc *dev;
	unsigned long flags;
	void __iomem		*vptr;
	
	DEBUG_PRINT( "%s: usb_gadget = %p %s\n", __FUNCTION__, _gadget , 
					(is_on) == 0 ? "FUNCTION_DISABLE":"FUNCTION_ENABLE");

	if (!_gadget)
		return -ENODEV;
	dev = container_of(_gadget, struct panasonic_udc, gadget);

	if(strcmp(dev->driver->function,dummy_name) == 0){
		printk("%s: found dummy gadget driver\n",__FUNCTION__);
		return 0;
	}

	vptr = panasonic_udc_portsc_ioremap(dev);
	if(vptr==NULL){
		return -EFAULT;
	}
	
	spin_lock_irqsave(&dev->lock, flags);
	dev->softconnect = (is_on != 0);
	if (is_on){
		panasonic_udc_port_reset(vptr, 1);
		panasonic_udc_wait_pll_lock(dev);

		usbtop_clear(dev, USBSEL|DNPULLDOWN|DPPULLDOWN , USB_SEL );
		usb_set(dev, FUNCTION_ENABLE, USB_CSR );
	}
	else{
		usb_clear(dev, FUNCTION_ENABLE, USB_CSR );
		usbtop_set(dev, USBSEL|DNPULLDOWN|DPPULLDOWN, USB_SEL );

		panasonic_udc_port_reset(vptr, 0);
		panasonic_udc_wait_pll_lock(dev);
	}
	spin_unlock_irqrestore(&dev->lock, flags);

	iounmap(vptr);

	return 0;
}

static int panasonic_start(struct usb_gadget *_gadget,
		struct usb_gadget_driver *driver);
static int panasonic_stop(struct usb_gadget *_gadget,
		struct usb_gadget_driver *driver);

static const struct usb_gadget_ops panasonic_ops = {
	.get_frame	= panasonic_get_frame,
	.wakeup		= panasonic_wakeup,
	.set_selfpowered = panasonic_set_selfpowered,
	.pullup		= panasonic_pullup,
	.udc_start	= panasonic_start,
	.udc_stop	= panasonic_stop,
};

/*---------------------------------------------------------------------------*/
#if 0	/*_  2014/10/14 T.B.D 一旦カット。後日検討 _*/
static ssize_t
registers_show(struct device *_dev, struct device_attribute *attr, char *buf)
{
	struct panasonic_udc *dev;
	char *next;
	unsigned size, t;
	unsigned long flags;
	u8 t1, t2;
	int i;
	const char *s;

	dev = dev_get_drvdata(_dev);
	next = buf;
	size = PAGE_SIZE;
	spin_lock_irqsave(&dev->lock, flags);

	if (dev->driver)
		s = dev->driver->driver.name;
	else
		s = "(none)";

	/* Main Control Registers */
	t = scnprintf(next, size, "%s version %s,"
		"chiprev %02x, locctl %02x\n"
		"irqenb0 %02x irqenb1 %02x "
		"irqstat0 %02x irqstat1 %02x\n",
		driver_name, driver_vers, dev->chiprev,
		panasonic_read(dev, LOCCTL),
		panasonic_read(dev, IRQENB0),
		panasonic_read(dev, IRQENB1),
		panasonic_read(dev, IRQSTAT0),
		panasonic_read(dev, IRQSTAT1));
	size -= t;
	next += t;

	/* DMA */
	t1 = panasonic_read(dev, DMAREQ);
	t = scnprintf(next, size, "\ndmareq %02x: %s %s%s%s%s\n",
		t1, ep_name[(t1 & 0x01) + 1],
		t1 & (1 << DMA_CONTROL_DACK) ? "dack " : "",
		t1 & (1 << DMA_REQUEST_ENABLE) ? "reqenb " : "",
		t1 & (1 << DMA_REQUEST) ? "req " : "",
		t1 & (1 << DMA_BUFFER_VALID) ? "valid " : "");
	size -= t;
	next += t;

	/* USB Control Registers */
	t1 = panasonic_read(dev, USBCTL1);
	if (t1 & (1 << VBUS_PIN)) {
		if (t1 & (1 << USB_HIGH_SPEED))
			s = "high speed";
		else if (dev->gadget.speed == USB_SPEED_UNKNOWN)
			s = "powered";
		else
			s = "full speed";
	} else
		s = "not attached";
	t = scnprintf(next, size,
		"usbctl0 %02x usbctl1 %02x addr 0x%02x (%s)\n",
		panasonic_read(dev, USBCTL0), t1,
		panasonic_read(dev, OURADDR), s);
	size -= t;
	next += t;

	/* Endpoint Registers */
	for (i = 0; i < UDC_MAX_ENDPOINTS; ++i) {
		struct panasonic_ep *ep;

		ep = &dev->ep[i];
		if (i && !ep->desc)
			continue;

		t1 = panasonic_ep_read(ep, EP_CFG);
		t2 = panasonic_ep_read(ep, EP_RSPSET);
		t = scnprintf(next, size,
			"\n%s\tcfg %02x rsp (%02x) %s%s%s%s%s%s%s%s"
			"irqenb %02x\n",
			ep->ep.name, t1, t2,
			(t2 & (1 << ALT_NAK_OUT_PACKETS)) ? "NAK " : "",
			(t2 & (1 << HIDE_STATUS_PHASE)) ? "hide " : "",
			(t2 & (1 << AUTOVALIDATE)) ? "auto " : "",
			(t2 & (1 << INTERRUPT_MODE)) ? "interrupt " : "",
			(t2 & (1 << CONTROL_STATUS_PHASE_HANDSHAKE)) ? "status " : "",
			(t2 & (1 << NAK_OUT_PACKETS_MODE)) ? "NAKmode " : "",
			(t2 & (1 << ENDPOINT_TOGGLE)) ? "DATA1 " : "DATA0 ",
			(t2 & (1 << ENDPOINT_HALT)) ? "HALT " : "",
			panasonic_ep_read(ep, EP_IRQENB));
		size -= t;
		next += t;

		t = scnprintf(next, size,
			"\tstat0 %02x stat1 %02x avail %04x "
			"(ep%d%s-%s)%s\n",
			panasonic_ep_read(ep, EP_STAT0),
			panasonic_ep_read(ep, EP_STAT1),
			(panasonic_ep_read(ep, EP_AVAIL1) << 8) | panasonic_ep_read(ep, EP_AVAIL0),
			t1 & 0x0f,
			ep->is_in ? "in" : "out",
			type_string(t1 >> 5),
			ep->stopped ? "*" : "");
		size -= t;
		next += t;

		t = scnprintf(next, size,
			"\tep_transfer %06x\n",
			((panasonic_ep_read(ep, EP_TRANSFER2) & 0xff) << 16) |
			((panasonic_ep_read(ep, EP_TRANSFER1) & 0xff) << 8) |
			((panasonic_ep_read(ep, EP_TRANSFER0) & 0xff)));
		size -= t;
		next += t;

		t1 = panasonic_ep_read(ep, EP_BUFF_STATES) & 0x03;
		t2 = (panasonic_ep_read(ep, EP_BUFF_STATES) >> 2) & 0x03;
		t = scnprintf(next, size,
			"\tbuf-a %s buf-b %s\n",
			buf_state_string(t1),
			buf_state_string(t2));
		size -= t;
		next += t;
	}

	spin_unlock_irqrestore(&dev->lock, flags);

	return PAGE_SIZE - size;
}
static DEVICE_ATTR_RO(registers);
#endif

/*---------------------------------------------------------------------------*/

static void
panasonic_set_fifo_mode(struct panasonic_udc *dev, int mode)
{
	int i;
	int blkSz;
	unsigned short fifoUsed = 0;

	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	INIT_LIST_HEAD(&dev->gadget.ep_list);

	switch (mode) {
	case 0:
		/* ep1〜ep4 assain 1024byte(512*2) */
		blkSz = 1024;
		for (i = 1; i < UDC_MAX_ENDPOINTS; ++i) {

			list_add_tail(&dev->ep[i].ep.ep_list, &dev->gadget.ep_list);
			dev->ep[i].fifo_size = blkSz;

			usb_set_index(dev, dev->ep[i].num);
			usb_clear(dev, EP_SINGLE, EP_CONFIG_REG );					/*_ ダブルバッファを設定。Maxpサイズはpanasonic_enableで設定 _*/

			usb_write(dev, fifoUsed/8, FIFO_START );					/*_ FIFOの開始オフセット。8で割って指定 _*/
			usb_write(dev, blkSz/8,   FIFO_SIZE );						/*_ FIFOのサイズ。8で割って指定 _*/
			fifoUsed +=blkSz;
		}
		break;
	default:
		ERROR_PRINT( "%s: Undefined fifo mode! mode -> %d\n", __FUNCTION__, mode );
		break;
	}

}

/*---------------------------------------------------------------------------*/

static void
panasonic_usb_reset(struct panasonic_udc *dev)
{
	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	usb_write(dev, 0, IRQ_ENA_REG);			/*_ 割込み無効 _*/

#if 0	/*_  2014/10/24  panasonic_usb_reinitに移動 _*/
	panasonic_set_fifo_mode(dev, (fifo_mode <= MAX_FIFO_MODE) ? fifo_mode : 0);
#endif
	dev->gadget.speed = USB_SPEED_UNKNOWN;
	dev->usb_address = 0;
	dev->ep0state = WAIT_FOR_SETUP;

}

static void
panasonic_usb_reinit(struct panasonic_udc *dev)
{
	int i;

	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	/* basic endpoint init */
	for (i = 0; i < UDC_MAX_ENDPOINTS; ++i) {
		struct panasonic_ep *ep = &dev->ep[i];

		ep->ep.name = ep_name[i];
		ep->dev = dev;
		ep->num = i;
		ep->not_empty = 0;
		ep->fifo = ep_fifo[i];

		if (use_dma 
			&& ep->num !=0
			&& (dma_ep & (1 << ep->num)) != 0){
			ep->dma = 1;
		}
		panasonic_ep_reset(ep);
	}

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	/*_ DMA停止処理(FIFO0) _*/
	usb_write(dev, BIT4, DMA_FIFO0_CNT);
	while( usb_read(dev, DMA_FIFO0_CNT) & BIT4 );	/*_ 初期化完了待ち T.B.D _*/

	if( usb_read(dev, DMA_FIFO0_STATUS) & 0xff00 ){	/*_ 吸出し。ゴミが残っていると、次回失敗する？そもそもゴミは何？ _*/
		ERROR_PRINT( "%s:%d DMA FIFO is not empty! DMA_FIFO0_STATUS is0x%x\n", __FUNCTION__, __LINE__, usb_read(dev, DMA_FIFO0_STATUS) );
		flushOutDMAFIFO0(dev);
	}

	/*_ DMA停止処理(FIFO1) _*/
	usb_write(dev, BIT4, DMA_FIFO1_CNT);
	while( usb_read(dev, DMA_FIFO1_CNT) & BIT4 );	/*_ 初期化完了待ち T.B.D　_*/

	if( usb_read(dev, DMA_FIFO1_STATUS) & 0xff00 ){	/*_ 吸出し。ゴミが残っていると、次回失敗する？そもそもゴミは何？ _*/
		ERROR_PRINT( "%s:%d DMA FIFO is not empty! DMA_FIFO1_STATUS is0x%x\n", __FUNCTION__, __LINE__, usb_read(dev, DMA_FIFO1_STATUS) );
		flushOutDMAFIFO1(dev);
	}
#endif

	/*_  2014/10/24 panasonic_usb_resetから移動 _*/
	panasonic_set_fifo_mode(dev, (fifo_mode <= MAX_FIFO_MODE) ? fifo_mode : 0);

	usb_ep_set_maxpacket_limit(&dev->ep[0].ep, 64);

	dev->gadget.ep0 = &dev->ep[0].ep;
	dev->ep[0].stopped = 0;
	dev->ep[0].csr = EP0_CSR_REG;
	INIT_LIST_HEAD(&dev->gadget.ep0->ep_list);
}

static void
panasonic_ep0_start(struct panasonic_udc *dev)
{
	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	usb_set(dev, USB_CSR_ENABLE_SUSPEND, USB_CSR );
	usb_write(dev, EP0_INTERRUPT|VBUS_INTERRUPT, IRQ_ENA_REG );	//Enable interrupts

}

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
static inline void
panasonic_phy_programability_set(void __iomem *vptr, u32 addr, u32 wdata)
{
	u32 val0;
	u32 val1;
	u32 val2;
	
	val0 = ioread32(vptr);
	val1 = ((val0 & 0xFFFFC000UL) | (u32)(addr << 8UL) | wdata);
	val2 = ((val0 & 0xFFFFC000UL) | (u32)(addr << 8UL) | wdata | BIT13);
	iowrite32( val1, vptr);
	iowrite32( val2, vptr);
	iowrite32( val1, vptr);
}
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
static int
panasonic_activate(int usb_id)
{
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
static int
panasonic_activate(void)
{
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	void __iomem		*rst_ctrl, *usbd_clk, *sdma_base;
	int ret = 0;
#ifdef	CONFIG_USB_PANASONIC_GERDAC_DASH
	void __iomem		*usbh_msg0, *usbh_msg1;
	void __iomem		*vptr;
#endif

	DEBUG_PRINT( "%s:\n", __FUNCTION__);

#ifdef	CONFIG_USB_PANASONIC_GERDAC_DASH
	rst_ctrl = ioremap_nocache(0x6C010000, 0x118);
	if(!rst_ctrl){
		ERROR_PRINT( "%s: ioremap(0x6C010000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err;
	}

	usbd_clk = ioremap_nocache(0x6C011010, 0x94);
	if(!usbd_clk){
		ERROR_PRINT( "%s: ioremap(0x6C011010) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_dclk;
	}

	sdma_base = ioremap_nocache(0x6C000000, 0x20);
	if(!sdma_base){
		ERROR_PRINT( "%s: ioremap(0x6C000000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_sdma;
	}

	usbh_msg0 = ioremap_nocache(0x6C008030U, 0x20U);
	if(!usbh_msg0){
		ERROR_PRINT( "%s: ioremap(0x6C008030) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_usbh0;
	}
	
	usbh_msg1 = ioremap_nocache(0x6C038030U, 0x20U);
	if(!usbh_msg1){
		ERROR_PRINT( "%s: ioremap(0x6C038030) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_usbh1;
	}
#else	/* CONFIG_USB_PANASONIC_GERDAC */
	rst_ctrl = ioremap_nocache(0x9C010000, 0x100);
	if(!rst_ctrl){
		ERROR_PRINT( "%s: ioremap(0x9C010000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err;
	}

	usbd_clk = ioremap_nocache(0x9C011010, 0x20);
	if(!usbd_clk){
		ERROR_PRINT( "%s: ioremap(0x9C011010) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_dclk;
	}

	sdma_base = ioremap_nocache(0x9C000000, 0x20);
	if(!sdma_base){
		ERROR_PRINT( "%s: ioremap(0x9C000000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_sdma;
	}
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

	/*_ USB-DEVICE及び周辺回路の初期化を行う _*/
	
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(usb_id == 0){
		/*_ 1-1. USB0 PHY用リセットを、イネーブル _*/
		/*_ RSTCTRL3レジスタのUSB-PHYNRSTビット(bit5)を1に設定 _*/
		usb_ioset32(0x00000020, (void __iomem*)((u32)rst_ctrl+0x0C));
		
		/*_ 2. PHY用クロックをイネーブル _*/
		/*_ CGCTRL3のUSBPHYCLKCGビット(bit11)=1に設定 _*/
		usb_ioset32(0x00000800, (void __iomem*)((u32)usbd_clk+0x04));

		/*_ 2-1. USB0 PHY用クロックをイネーブル _*/
		/*_ CGCTRL2のUSB0PHYCLKCGビット(bit2)=1に設定 _*/
		usb_ioset32(0x00000004, (void __iomem*)((u32)usbd_clk));
		
		/*_ Release the USB 3.0 reset _*/
		/*_ RSTCTRL31 [0]=1 _*/
		usb_ioset32(0x00000001, (void __iomem*)((u32)rst_ctrl+0x114));
		
		/*_ Enable the USB 3.0 clock _*/
		/*_ CGCTRL5 [1]=1 _*/
		usb_ioset32(0x00000002, (void __iomem*)((u32)usbd_clk+0x90));
		
		/*_ 3-1. USB0用全体制御用リセットを解除 _*/
		/*_ RSTCTRL3レジスタのUSB-TOPNRSTビット(bit6)=1に設定 _*/
		usb_ioset32(0x00000040, (void __iomem*)((u32)rst_ctrl+0x0C));

		/*_ 4-1. USB0用全体制御用クロックをイネーブル _*/
		/*_ CGCTRL2レジスタのUSBTCLKCGビット（bit0)を1に設定 _*/
		usb_ioset32(0x00000001, usbd_clk);

		/*_ 4-2. USB1用全体制御用クロックをイネーブル _*/
		/*_ CGCTRL2レジスタのUSBTCLKCGビット（bit1)を1に設定 _*/
		usb_ioset32(0x00000002, usbd_clk);

		if(bdi_dma){
			/*_ 5-1-1. USB0側のUSBデバッグ用レジスタ２を設定 _*/
			/*_ USB0側のUSB_MSGHレジスタでFULLDUPビット(bit31),FULLDUP2ビット(bit30),STATERESETビット(bit29)を1に設定 _*/
			usb_ioset32(0xE0000000U, usbh_msg0);

			/*_ 5-1-2. USB1側のUSBデバッグ用レジスタ２を設定 _*/
			/*_ USB1側のUSB_MSGHレジスタでFULLDUPビット(bit31)を1に設定 _*/
			usb_ioset32(0x80000000U, usbh_msg1);

			/*_ 5-1-3. USBBRG0モード制御レジスタを設定 _*/
			/*_ USBBRG0MODEレジスタでmode0ビット(bit0)、mode1ビット(bit1)を1に設定 _*/
			usb_ioset32(0x00000003U, (void __iomem*)((u32)sdma_base+0x14U));

			/*_ 5-1-4. USBBRG1モード制御レジスタを設定 _*/
			/*_ USBBRG1MODEレジスタでmode0ビット(bit0)、mode1ビット(bit1)を0に設定 _*/
			usb_ioclear32(0x00000003U, (void __iomem*)((u32)sdma_base+0x18U));
		}else{
			/*_ USB0側のUSB_MSGHレジスタでFULLDUPビット(bit31)を0に設定 _*/
			usb_ioclear32(0xE0000000U, usbh_msg0);

			/*_ USB1側のUSB_MSGHレジスタでFULLDUPビット(bit31)を0に設定 _*/
			usb_ioclear32(0xC0000000U, usbh_msg1);
		}

		/*_ 6-1. USB0-DEVICE用リセットを解除 _*/
		/*_ RSTCTRL0レジスタのUSBHNRSTビット(bit13)を1に設定 _*/
		usb_ioset32(0x00002000, rst_ctrl);

		/*_ 7-1. USB0-DEVICE DMA用リセットを解除 _*/
		/*_ RSTCTRL3レジスタのUSB_DEVICE_DMANRSTビット(bit12)を1に設定 _*/
		usb_ioset32(0x00001000, (void __iomem*)((u32)rst_ctrl+0x0C));

		/*_ 8-1.  USB-DEVICE用クロックを解除 _*/
		/*_ CGCTRL3レジスタのUSBDCLKCGビット(bit15)を1に設定 _*/
		usb_ioset32(0x00008000, (void __iomem*)((u32)usbd_clk+0x04));

	}else{
		/*_ 1-2. USB1 PHY用リセットを、イネーブル _*/
		/*_ RSTCTRL20レジスタのUSB-PHYNRSTビット(bit0)を1に設定 _*/
		usb_ioset32(0x00000001, (void __iomem*)((u32)rst_ctrl+0x80));
		
		/*_ 2. PHY用クロックをイネーブル _*/
		/*_ CGCTRL5のusbphyclk1cgビット(bit0)=1に設定 _*/
		usb_ioset32(0x00000001, (void __iomem*)((u32)usbd_clk+0x90));

		/*_ 2-2. USB1 PHY用クロックをイネーブル _*/
		/*_ CGCTRL2のUSB0PHYCLKCGビット(bit3)=1に設定 _*/
		usb_ioset32(0x00000008, (void __iomem*)((u32)usbd_clk));
		
		/*_ Release the USB 3.0 reset _*/
		/*_ RSTCTRL31 [0]=1 _*/
		usb_ioset32(0x00000001, (void __iomem*)((u32)rst_ctrl+0x114));
		
		/*_ Enable the USB 3.0 clock _*/
		/*_ CGCTRL5 [1]=1 _*/
		usb_ioset32(0x00000002, (void __iomem*)((u32)usbd_clk+0x90));

		/*_ 3-2. USB1用全体制御用リセットを解除 _*/
		/*_ RSTCTRL20レジスタのUSB-TOPNRSTビット(bit3)=1に設定 _*/
		usb_ioset32(0x00000008, (void __iomem*)((u32)rst_ctrl+0x80));

		/*_ 4-1. USB0用全体制御用クロックをイネーブル _*/
		/*_ CGCTRL2レジスタのUSBTCLKCGビット（bit0)を1に設定 _*/
		usb_ioset32(0x00000001, usbd_clk);

		/*_ 4-2. USB1用全体制御用クロックをイネーブル _*/
		/*_ CGCTRL2レジスタのUSBTCLKCGビット（bit1)を1に設定 _*/
		usb_ioset32(0x00000002, usbd_clk);

		if(bdi_dma){
			/*_ 5-2-1. USB0側のUSBデバッグ用レジスタ２を設定 _*/
			/*_ USB0側のUSB_MSGHレジスタでFULLDUPビット(bit31),STATERESETビット(bit29)を1に設定 _*/
			usb_ioset32(0xA0000000U, usbh_msg0);

			/*_ 5-2-2. USB1側のUSBデバッグ用レジスタ２を設定 _*/
			/*_ USB1側のUSB_MSGHレジスタでFULLDUPビット(bit31),FULLDUP2ビット(bit30)を1に設定 _*/
			usb_ioset32(0xC0000000U, usbh_msg1);

			/*_ 5-2-3. USBBRG0モード制御レジスタを設定 _*/
			/*_ USBBRG0MODEレジスタでmode0ビット(bit0)、mode1ビット(bit1)を0に設定 _*/
			usb_ioclear32(0x00000003U, (void __iomem*)((u32)sdma_base+0x14U));

			/*_ 5-2-4. USBBRG1モード制御レジスタを設定 _*/
			/*_ USBBRG1MODEレジスタでmode0ビット(bit0)、mode1ビット(bit1)を1に設定 _*/
			usb_ioset32(0x00000003U, (void __iomem*)((u32)sdma_base+0x18U));
		}else{
			/*_ USB0側のUSB_MSGHレジスタでFULLDUPビット(bit31)を0に設定 _*/
			usb_ioclear32(0xE0000000U, usbh_msg0);

			/*_ USB1側のUSB_MSGHレジスタでFULLDUPビット(bit31)を0に設定 _*/
			usb_ioclear32(0xC0000000U, usbh_msg1);
		}

		/*_ 6-2. USB1-DEVICE用リセットを解除 _*/
		/*_ RSTCTRL20レジスタのUSBHNRSTビット(bit1)を1に設定 _*/
		usb_ioset32(0x00000002, (void __iomem*)((u32)rst_ctrl+0x80));

		/*_ 7-2. USB1-DEVICE DMA用リセットを解除 _*/
		/*_ RSTCTRL20レジスタのUSB_DEVICE_DMANRSTビット(bit4)を1に設定 _*/
		usb_ioset32(0x00000010, (void __iomem*)((u32)rst_ctrl+0x80));

		/*_ 8-2.  USB-DEVICE用クロックを解除 _*/
		/*_ CGCTRL2レジスタのUSBDCLKCGビット(bit6)を1に設定 _*/
		usb_ioset32(0x00000040, (void __iomem*)((u32)usbd_clk));
	}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	/*_ 1-1. USB0 PHY用リセットを、イネーブル _*/
	/*_ RSTCTRL3レジスタのUSB-PHYNRSTビット(bit5)を1に設定 _*/
	usb_ioset32(0x00000020, (void __iomem*)((u32)rst_ctrl+0x0C));

	/*_ 1-2. USB1 PHY用リセットを、イネーブル _*/
	/*_ RSTCTRL20レジスタのUSB-PHYNRSTビット(bit0)を1に設定 _*/
	usb_ioset32(0x00000001, (void __iomem*)((u32)rst_ctrl+0x80));

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	/*_ 2. PHY用クロックをイネーブル _*/
	/*_ CGCTRL3のUSBPHYCLKCGビット(bit11)=1に設定 _*/
	usb_ioset32(0x00000800, (void __iomem*)((u32)usbd_clk+0x04));
	
	/*_ CGCTRL5のusbphyclk1cgビット(bit0)=1に設定 _*/
	usb_ioset32(0x00000001, (void __iomem*)((u32)usbd_clk+0x90));
#else /* CONFIG_USB_PANASONIC_GERDAC */
	/*_ 2. PHY用クロックをイネーブル _*/
	/*_ CGCTRL3のUSBPHYCLKCGビット(bit11)=1に設定 _*/
	usb_ioset32(0x00000800, (void __iomem*)((u32)usbd_clk+0x04));
#endif

	/*_ 2-1. USB0 PHY用クロックをイネーブル _*/
	/*_ CGCTRL2のUSB0PHYCLKCGビット(bit2)=1に設定 _*/
	usb_ioset32(0x00000004, (void __iomem*)((u32)usbd_clk));
	
	/*_ 2-2. USB1 PHY用クロックをイネーブル _*/
	/*_ CGCTRL2のUSB0PHYCLKCGビット(bit3)=1に設定 _*/
	usb_ioset32(0x00000008, (void __iomem*)((u32)usbd_clk));

#ifdef	CONFIG_USB_PANASONIC_GERDAC_DASH
	/*_ Release the USB 3.0 reset _*/
	/*_ RSTCTRL31 [0]=1 _*/
	usb_ioset32(0x00000001, (void __iomem*)((u32)rst_ctrl+0x114));
	
	/*_ Enable the USB 3.0 clock _*/
	/*_ CGCTRL5 [1]=1 _*/
	usb_ioset32(0x00000002, (void __iomem*)((u32)usbd_clk+0x90));

	/*_ USB0側のUSB_MSGHレジスタでFULLDUPビット(bit31)を0に設定 _*/
	usb_ioclear32(0xE0000000U, usbh_msg0);

	/*_ USB1側のUSB_MSGHレジスタでFULLDUPビット(bit31)を0に設定 _*/
	usb_ioclear32(0xC0000000U, usbh_msg1);
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

	/*_ 3-1. USB0用全体制御用リセットを解除 _*/
	/*_ RSTCTRL3レジスタのUSB-TOPNRSTビット(bit6)=1に設定 _*/
	usb_ioset32(0x00000040, (void __iomem*)((u32)rst_ctrl+0x0C));

	/*_ 3-2. USB1用全体制御用リセットを解除 _*/
	/*_ RSTCTRL20レジスタのUSB-TOPNRSTビット(bit3)=1に設定 _*/
	usb_ioset32(0x00000008, (void __iomem*)((u32)rst_ctrl+0x80));
	
	/*_ 4-1. USB0用全体制御用クロックをイネーブル _*/
	/*_ CGCTRL2レジスタのUSBTCLKCGビット（bit0)を1に設定 _*/
	usb_ioset32(0x00000001, usbd_clk);

	/*_ 4-2. USB1用全体制御用クロックをイネーブル _*/
	/*_ CGCTRL2レジスタのUSBTCLKCGビット（bit1)を1に設定 _*/
	usb_ioset32(0x00000002, usbd_clk);
#if 0
	/*_ 5-1. USB0用全体制御用レジスタを設定 _*/
	/*_ USB_SELレジスタでDPPULLDOWNビット(bit2)、DNPULLDOWNビット(bit1)、USB_SELビット(bit0)を0に設定 _*/
	/*_ move panasonic_pullup _*/

	/*_ 5-2. USB1用全体制御用レジスタを設定 _*/
	/*_ USB_SELレジスタでDPPULLDOWNビット(bit2)、DNPULLDOWNビット(bit1)、USB_SELビット(bit0)を0に設定 _*/
	/*_ move panasonic_pullup _*/
#endif
	/*_ 6-1. USB0-DEVICE用リセットを解除 _*/
	/*_ RSTCTRL0レジスタのUSBHNRSTビット(bit13)を1に設定 _*/
	usb_ioset32(0x00002000, rst_ctrl);

	/*_ 6-2. USB1-DEVICE用リセットを解除 _*/
	/*_ RSTCTRL20レジスタのUSBHNRSTビット(bit1)を1に設定 _*/
	usb_ioset32(0x00000002, (void __iomem*)((u32)rst_ctrl+0x80));

	/*_ 7-1. USB0-DEVICE DMA用リセットを解除 _*/
	/*_ RSTCTRL3レジスタのUSB_DEVICE_DMANRSTビット(bit12)を1に設定 _*/
	usb_ioset32(0x00001000, (void __iomem*)((u32)rst_ctrl+0x0C));

	/*_ 7-2. USB1-DEVICE DMA用リセットを解除 _*/
	/*_ RSTCTRL20レジスタのUSB_DEVICE_DMANRSTビット(bit4)を1に設定 _*/
	usb_ioset32(0x00000010, (void __iomem*)((u32)rst_ctrl+0x80));

	/*_ 8-1.  USB-DEVICE用クロックを解除 _*/
	/*_ CGCTRL3レジスタのUSBDCLKCGビット(bit15)を1に設定 _*/
	usb_ioset32(0x00008000, (void __iomem*)((u32)usbd_clk+0x04));

	/*_ 8-2.  USB-DEVICE用クロックを解除 _*/
	/*_ CGCTRL2レジスタのUSBDCLKCGビット(bit6)を1に設定 _*/
	usb_ioset32(0x00000040, (void __iomem*)((u32)usbd_clk));
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

	/*_ 9. SDMACのリセットを解除 _*/
	usb_ioset32(0x00000001, rst_ctrl);					/*_ RSTCTRL0レジスタのSTRMNRSTビット(bit0)を1に設定 _*/
	usb_ioset32(0x00000001, (void __iomem*)(rst_ctrl+0x68));		/*_ RSTCTRL14レジスタのMCUSTMRSビット(bit0)を1に設定 _*/
	usb_ioset32(0x00000080, (void __iomem*)((u32)usbd_clk+0x04));		/*_ CGCTRL3レジスタのSRTMCLKCGビット(bit7)を1に設定 _*/

	usb_ioclear32(0x00000080, (void __iomem*)((u32)sdma_base+0x04));	/*_ IOBRESETレジスタ  RST[7]ビットを0に設定 _*/
	usb_ioclear32(0x000001C0, (void __iomem*)((u32)sdma_base+0x0C));	/*_ IOBPERIRESETレジスタのA_RST(bit8)、RST[7]ビット、RST[6]ビットを0に設定 _*/
	usb_ioclear32(0x00000006, (void __iomem*)((u32)sdma_base+0x10));	/*_ IOBPERICLKSTOPレジスタのPDCLKSTPビット(bit2)、PDCLKSTPビット(bit1)を0に設定 _*/

#if 0 /*_ debug _*/
	{
		u32 reg1,reg2,reg3;
		reg1 = ioread32(rst_ctrl);
		reg3 = ioread32((void __iomem*)((u32)rst_ctrl+0x0c));
		DEBUG_PRINT("RSTCTRL0(0x%08x)=%08x\nRSTCTRL3(0x%08x)=%08x\n", (u32)rst_ctrl, reg1, ((u32)rst_ctrl+0x0c), reg3);

		reg2 = ioread32(usbd_clk);
		reg3 = ioread32((void __iomem*)((u32)usbd_clk+0x04));
		DEBUG_PRINT("CGCTRL2(0x%08x)=%08x\nCGCTRL3(0x%08x)=%08x\n", (u32)usbd_clk, reg2, ((u32)usbd_clk+0x04), reg3);

		reg1 = ioread32((void __iomem*)((u32)sdma_base+0x04));
		reg2 = ioread32((void __iomem*)((u32)sdma_base+0x0c));
		reg3 = ioread32((void __iomem*)((u32)sdma_base+0x10));
		DEBUG_PRINT("IOBRESET(0x%08x)=%08x\nIOBPERIRESET(0x%08x)=%08x\nIOBPERICLKSTOP(0x%08x)=%08x\n", 
				((u32)sdma_base+0x04), reg1, ((u32)sdma_base+0x0c), reg2, ((u32)sdma_base+0x10), reg3);
	}
#endif

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	/*_ Set USB0-PHY _*/
	vptr = ioremap_nocache(0x6C008004U,4U);
	panasonic_phy_programability_set(vptr, 0x1U, BIT0);
	panasonic_phy_programability_set(vptr, 0xBU, (BIT1 | BIT0));
	panasonic_phy_programability_set(vptr, 0xCU, BIT6);
	panasonic_phy_programability_set(vptr, 0x8U, (BIT7 | BIT6 | BIT2 | BIT0));
	iounmap(vptr);
	
	/*_ Set USB1-PHY _*/
	vptr = ioremap_nocache(0x6C038004U,4U);
	panasonic_phy_programability_set(vptr, 0x1U, BIT0);
	panasonic_phy_programability_set(vptr, 0xBU, (BIT1 | BIT0));
	panasonic_phy_programability_set(vptr, 0xCU, BIT6);
	panasonic_phy_programability_set(vptr, 0x8U, (BIT7 | BIT6 | BIT2 | BIT0));
	iounmap(vptr);
#endif

	/*_ 10.  1msウェイト  (PHY PLL：発振待ち)。 _*/
	mdelay(1);

#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	iounmap(usbh_msg1);
err_usbh1:
	iounmap(usbh_msg0);
err_usbh0:
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
	iounmap(sdma_base);
err_sdma:
	iounmap(usbd_clk);
err_dclk:
	iounmap(rst_ctrl);
err:
	return ret;

}

/* when a driver is successfully registered, it will receive
 * control requests including set_configuration(), which enables
 * non-control requests.  then usb traffic follows until a
 * disconnect is reported.  then a host may connect again, or
 * the driver might get unbound.
 */
static int panasonic_start(struct usb_gadget *_gadget,
		struct usb_gadget_driver *driver)
{
	struct panasonic_udc *dev;
	unsigned i;
	int ret;

	DEBUG_PRINT( "%s: usb_gadget = %p\n", __FUNCTION__, _gadget );
	

	if (!driver || !driver->unbind || !driver->setup ||
	    driver->max_speed < USB_SPEED_FULL)
		return -EINVAL;

	dev = container_of(_gadget, struct panasonic_udc, gadget);

	if(strcmp(driver->function,dummy_name) == 0){
		printk("%s: found dummy gadget driver\n",__FUNCTION__);
		dev->driver = driver;
		return 0;
	}

	for (i = 0; i < UDC_MAX_ENDPOINTS; ++i)
		dev->ep[i].irqs = 0;
	/* hook up the driver ... */
	dev->softconnect = 1;
	driver->driver.bus = NULL;
	dev->driver = driver;

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	/*_ SDMAC 受信用chの初期化 _*/
	ret = panasonic_sdmac_init(dev, dev->dma_out_ch, USB_SDMAC_PRI_LV5, USB_SDMAC_IRQ_WRITEDONE | USB_SDMAC_IRQ_TRSTOP);
	if(ret != 0){
		return -EINVAL;
	}
	dev->dma_out_state = UDC_DMA_STATE_IDLE;

	/*_ SDMAC 送信用chの初期化 _*/
	ret = panasonic_sdmac_init(dev, dev->dma_in_ch, USB_SDMAC_PRI_LV5, USB_SDMAC_IRQ_TRSTOP);
	if(ret != 0){
		return -EINVAL;
	}
	dev->dma_in_state = UDC_DMA_STATE_IDLE;
#endif

	/* ... then enable host detection and ep0; and we're ready
	 * for set_configuration as well as eventual disconnect.
	 */
	panasonic_ep0_start(dev);

	dev_dbg(dev->dev, "%s ready\n", driver->driver.name);

	return 0;
}

static void
stop_activity(struct panasonic_udc *dev, struct usb_gadget_driver *driver)
{
	int i;

	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	/* don't disconnect if it's not connected */
	if (dev->gadget.speed == USB_SPEED_UNKNOWN)
		driver = NULL;

	/* stop hardware; prevent new request submissions;
	 * and kill any outstanding requests.
	 */
	panasonic_usb_reset(dev);
	for (i = 0; i < UDC_MAX_ENDPOINTS; i++)
		panasonic_dequeue_all(&dev->ep[i]);

	/* report disconnect; the driver is already quiesced */
	if (driver) {
		spin_unlock(&dev->lock);
		driver->disconnect(&dev->gadget);
		spin_lock(&dev->lock);
	}

	panasonic_usb_reinit(dev);
}


#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
static int
panasonic_deactivate(int usb_id)
{
	void __iomem		*usbh_msg0, *usbh_msg1;
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
static int
panasonic_deactivate(void)
{
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	void __iomem		*rst_ctrl, *usbd_clk, *sdma_base;
	int ret = 0;

	DEBUG_PRINT( "%s:\n", __FUNCTION__);

#ifdef	CONFIG_USB_PANASONIC_GERDAC_DASH
	rst_ctrl = ioremap_nocache(0x6C010000, 0x100);
	if(!rst_ctrl){
		ERROR_PRINT( "%s: ioremap(0x6C010000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err;
	}

	usbd_clk = ioremap_nocache(0x6C011010, 0x10);
	if(!usbd_clk){
		ERROR_PRINT( "%s: ioremap(0x6C011010) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_clk;
	}

	sdma_base = ioremap_nocache(0x6C000000, 0x20);
	if(!sdma_base){
		ERROR_PRINT( "%s: ioremap(0x6C000000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_sdma;
	}
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(bdi_dma){
		usbh_msg0 = ioremap_nocache(0x6C008030U, 0x20U);
		if(!usbh_msg0){
			ERROR_PRINT( "%s: ioremap(0x6C008030) fault\n", __FUNCTION__);
			ret = -EFAULT;
			goto err_usbh0;
		}
		
		usbh_msg1 = ioremap_nocache(0x6C038030U, 0x20U);
		if(!usbh_msg1){
			ERROR_PRINT( "%s: ioremap(0x6C038030) fault\n", __FUNCTION__);
			ret = -EFAULT;
			goto err_usbh1;
		}
	}
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#else	/* CONFIG_USB_PANASONIC_GERDAC */
	rst_ctrl = ioremap_nocache(0x9C010000, 0x100);
	if(!rst_ctrl){
		ERROR_PRINT( "%s: ioremap(0x9C010000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err;
	}

	usbd_clk = ioremap_nocache(0x9C011010, 0x10);
	if(!usbd_clk){
		ERROR_PRINT( "%s: ioremap(0x9C011010) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_clk;
	}

	sdma_base = ioremap_nocache(0x9C000000, 0x20);
	if(!sdma_base){
		ERROR_PRINT( "%s: ioremap(0x9C000000) fault\n", __FUNCTION__);
		ret = -EFAULT;
		goto err_sdma;
	}
#endif	/* CONFIG_USB_PANASONIC_GERDAC_DASH */

#if 0	/*_  2014/11/7 T.B.D SDMAのリセット 他モジュールでSDMACが使用中の場合はリセット不可 _*/
	usb_ioset32(0x00000180, (void __iomem*)((u32)sdma_base+0x0C));		/*_ IOBPERIRESETレジスタのA_RST(bit8)、RST[7]ビットを1に設定 _*/
	usb_ioset32(0x00000080, (void __iomem*)((u32)sdma_base+0x04));		/*_ IOBRESETレジスタ  RST[7]ビットを1に設定 _*/
	usb_ioset32(0x00000002, (void __iomem*)((u32)sdma_base+0x10));		/*_ IOBPERICLKSTOPレジスタのPDCLKSTPビット(bit1)を1に設定 _*/

	usb_ioclear32(0x00000001, rst_ctrl);								/*_ RSTCTRL0レジスタのSTRMNRSTビット(bit0)を0に設定 _*/
	usb_ioclear32(0x00000080, (void __iomem*)((u32)usbd_clk+0x04));		/*_ CGCTRL3レジスタのSRTMCLKCGビット(bit7)を0に設定 _*/
#endif

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(usb_id == 0){
		/*_ USB0-DEVICE DMAをリセット _*/
		usb_ioclear32(0x00001000, (void __iomem*)((u32)rst_ctrl+0x0C));

		/*_ USB0-DEVICEをリセット _*/
		usb_ioclear32(0x00002000, rst_ctrl);

		/*_ USB0-DEVICE用クロックを停止 _*/
		usb_ioclear32(0x00008000, (void __iomem*)((u32)usbd_clk+0x04));
	}
	else{
		/*_ USB1-DEVICE DMAをリセット _*/
		usb_ioclear32(0x00000010, (void __iomem*)((u32)rst_ctrl+0x80));

		/*_ USB1-DEVICEをリセット _*/
		usb_ioclear32(0x00000002, (void __iomem*)((u32)rst_ctrl+0x80));

		/*_ USB1-DEVICE用クロックを停止 _*/
		usb_ioclear32(0x00000040, (void __iomem*)((u32)usbd_clk));
	}

	if(bdi_dma){
		/*_ USB0側のUSB_MSGHレジスタをリセット _*/
		usb_ioclear32(0xE0000000U, usbh_msg0);

		/*_ USB1側のUSB_MSGHレジスタをリセット _*/
		usb_ioclear32(0xC0000000U, usbh_msg1);

		/*_ USBBRG0MODEレジスタをリセット _*/
		usb_ioclear32(0x00000003U, (void __iomem*)((u32)sdma_base+0x14U));

		/*_ USBBRG1MODEレジスタをリセット _*/
		usb_ioclear32(0x00000003U, (void __iomem*)((u32)sdma_base+0x18U));
	}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	/*_ USB0-DEVICE DMAをリセット _*/
	usb_ioclear32(0x00001000, (void __iomem*)((u32)rst_ctrl+0x0C));
	
	/*_ USB1-DEVICE DMAをリセット _*/
	usb_ioclear32(0x00000010, (void __iomem*)((u32)rst_ctrl+0x80));
	
	/*_ USB0-DEVICEをリセット _*/
	usb_ioclear32(0x00002000, rst_ctrl);
	
	/*_ USB1-DEVICEをリセット _*/
	usb_ioclear32(0x00000002, (void __iomem*)((u32)rst_ctrl+0x80));
#if 0
	/*_ USB0用全体制御用レジスタを設定 _*/
	/*_ USB_SELレジスタでDPPULLDOWNビット(bit2)、DNPULLDOWNビット(bit1)、USB_SELビット(bit0)を1に設定 _*/
	/*_ move panasonic_pullup _*/

	/*_ USB1用全体制御用レジスタを設定 _*/
	/*_ USB_SELレジスタでDPPULLDOWNビット(bit2)、DNPULLDOWNビット(bit1)、USB_SELビット(bit0)を1に設定 _*/
	/*_ move panasonic_pullup _*/
#endif
	/*_ USB0-DEVICE用クロックを停止 _*/
	usb_ioclear32(0x00008000, (void __iomem*)((u32)usbd_clk+0x04));
	/*_ USB1-DEVICE用クロックを停止 _*/
	usb_ioclear32(0x00000040, (void __iomem*)((u32)usbd_clk));
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(bdi_dma){
		iounmap(usbh_msg1);
	}
err_usbh1:
	if(bdi_dma){
		iounmap(usbh_msg0);
	}
err_usbh0:
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	iounmap(sdma_base);
err_sdma:
	iounmap(usbd_clk);
err_clk:
	iounmap(rst_ctrl);
err:
	return ret;

}

static int panasonic_stop(struct usb_gadget *_gadget,
		struct usb_gadget_driver *driver)
{
	struct panasonic_udc *dev;
	unsigned long flags;

	dev = container_of(_gadget, struct panasonic_udc, gadget);

	DEBUG_PRINT( "%s: _gadget %p, driver %p dev %p\n", __FUNCTION__, _gadget, driver, dev);

	spin_lock_irqsave(&dev->lock, flags);
	stop_activity(dev, driver);
	spin_unlock_irqrestore(&dev->lock, flags);

	dev->driver = NULL;

	dev_dbg(dev->dev, "unregistered driver '%s'\n", (driver) ? driver->driver.name : "NULL");

	return 0;
}

/*---------------------------------------------------------------------------*/
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA

/*_ SDMA IN中止完了割り込み処理。正常な転送完了の場合は、panasonic_dma_inで処理する _*/
static void
panasonic_handle_dma_in(struct panasonic_ep *ep)
{
	struct panasonic_udc *dev = ep->dev;
	int sdmaid = dev->dma_in_ch;

	if (unlikely((dev->dma_in_state & UDC_DMA_STATE_IP_SDMA) != UDC_DMA_STATE_IP_SDMA))
		return;

	usb_set_index(ep->dev, ep->num);

	usb_write(dev, 0, EP_CONFIG2_REG );						/*_ DMA終了 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(bdi_dma){
		usbmesg_ep3retry_set(dev);							/*_ EP3RETRYビットのセット _*/
		usb_write(dev, (u32)ep->num , DMA_FIFO1_CNT );		/*_ DMA終了 _*/
	}else{
		usb_write(dev, 0, DMA_FIFO1_CNT );					/*_ DMA終了 _*/
	}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	usb_write(dev, 0 , DMA_FIFO1_CNT );						/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	DMA_PRINT( "Cancel DMA write ep=%d\n", ep->num );

	if(is_sdma_cancel(dev, sdmaid)){
		sdmac_write(dev, 0x80000000 | 1 << sdmaid, USB_SDMAC_PARTRESET0);					/*_ [31]=1:リセット要求 _*/
	}

	dev->dma_in_state = UDC_DMA_STATE_IDLE;

}

/*_ SDMA IN転送完了時処理 _*/
static void
panasonic_dma_in(struct panasonic_ep *ep)
{
	struct panasonic_udc *dev = ep->dev;
	struct panasonic_request *req;
	u16 csr;
	u32 time=0;
	int status = -1;

	if (unlikely((dev->dma_in_state & UDC_DMA_STATE_IP_SDMA) != UDC_DMA_STATE_IP_SDMA))
		return;

	usb_set_index(dev, ep->num);
	csr = usb_read(dev, ep->csr);

	if((csr & MCU_IN_PKT_RDY) == MCU_IN_PKT_RDY){
		/*_ HostからIN転送を受信したがデータがFIFO内に残っている？BP3でそういうケースがあったらしい _*/
		ERROR_PRINT("%s:Received the last of IN transfer, but transfer is incomplete!!!",__FUNCTION__);
		while( usb_read( dev, ep->csr ) & MCU_IN_PKT_RDY ){
			ERROR_PRINT( "Wait csr 0x%04x:", usb_read( dev, ep->csr ) );
			time++;
			if( 1000 < time ){
				ERROR_PRINT( "dma in transfer is time out!\n" );
				return;	/*_ Resetでの復帰を期待する。 _*/
			}
		}
	}

	usb_clear( dev, IPR_CLEAR, ep->csr );					/*_ 転送完了ビットを落とす _*/

	usb_write(dev, 0, EP_CONFIG2_REG );						/*_ DMA終了 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if(bdi_dma){
		usbmesg_ep3retry_set(dev);							/*_ EP3RETRYビットのセット _*/
		usb_write(dev, (u32)ep->num , DMA_FIFO1_CNT );		/*_ DMA終了 _*/
	}else{
		usb_write(dev, 0, DMA_FIFO1_CNT );
	}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	usb_write(dev, 0 , DMA_FIFO1_CNT );						/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	DMA_PRINT( "END DMA write ep=%d\n", ep->num );

	dev->dma_in_state = UDC_DMA_STATE_IDLE;

	if (!list_empty(&ep->queue)){
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
	}else{
		return;
	}

	DMA_PRINT( "IN done dma. dma_count=%d, DMA_FIFO1_STATUS=0x%04x csr = %x\n\n"
		, (usb_read( dev, DMA_COUNT_H )<<16) + usb_read( dev, DMA_COUNT_L ), usb_read(dev, DMA_FIFO1_STATUS) , usb_read(dev, ep->csr));
	
	panasonic_done(ep, req, 0);
	if (!list_empty(&ep->queue)) {
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
		status = panasonic_kick_dma(ep, req);
		if (status < 0){
			status = 0;
			pio_irq_enable(dev, ep->num);
			status = panasonic_write_fifo(ep, req);
		}
	}else{
		pio_irq_disable(dev, ep->num);
	}
}

static void
panasonic_handle_dma_out(struct panasonic_ep *ep)
{
	struct panasonic_request *req;
	struct panasonic_udc *dev = ep->dev;
	u16 csr;
	u32 count;
	int status = -1;
	int sdmaid = dev->dma_out_ch;

	if (unlikely((dev->dma_out_state & UDC_DMA_STATE_IP_SDMA) != UDC_DMA_STATE_IP_SDMA))
		return;

	usb_set_index(dev, ep->num);

	csr = usb_read(dev, ep->csr);
	if((csr & SHORT_PACKET) == SHORT_PACKET) {
#if 0	/*_ GerdaC 2015/1/14 usb_clearではOPRを消去することがある _*/
		usb_clear( ep->dev, SHORT_PACKET, ep->csr );
#else
		csr &= ~SHORT_PACKET;
		usb_write(dev, (csr | MCU_OUT_PKT_RDY), ep->csr);
#endif
	}

	if(is_sdma_cancel(dev, sdmaid)){						/*_ SDMA中止要求？ _*/
		dev_vdbg(dev->dev, "%s[%d]:stop dma ep=%d, dma_state = %x\n", __FUNCTION__, __LINE__,ep->num, dev->dma_out_state);

		usb_write(dev, 0, EP_CONFIG2_REG );					/*_ DMA終了 _*/
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
		if(bdi_dma){
			usb_write(dev, (u32)ep->num , DMA_FIFO0_CNT );	/*_ DMA終了 _*/
		}else{
			usb_write(dev, 0, DMA_FIFO0_CNT );				/*_ DMA終了 _*/
		}
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
		usb_write(dev, 0 , DMA_FIFO0_CNT );					/*_ DMA終了 _*/
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

		sdmac_write(dev, 0x80000000 | 1 << sdmaid, USB_SDMAC_PARTRESET0);					/*_ [31]=1:リセット要求 _*/
		dev->dma_out_state = UDC_DMA_STATE_IDLE;
	}else{
		dev->dma_out_state = UDC_DMA_STATE_IP_ONLY | ep->num;
	}

	if (!list_empty(&ep->queue)){
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
	}else{
		return;
	}

	/*_ 転送サイズをSDMAから算出 _*/
	count = sdmac_read(dev, USB_SDMAC_CHnDSTSTRTADRS(sdmaid)) - (u32)req->req.dma;
	req->req.actual += count;
	dev_vdbg(dev->dev, "OUT done dma. sdma_count=%u, count=%d, byte_remain=%d, Out_write_count=%d\n", 
				count, (usb_read(dev, DMA_FIFO0_STATUS) >> 8), (usb_read(dev, DMA_FIFO0_STATUS) >> 1) & 0x0001, usb_read(ep->dev, OUT_WRT_CNT_REG ));

	panasonic_done(ep, req, 0);
	if (!list_empty(&ep->queue)) {
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
		status = panasonic_kick_dma(ep, req);
		if (status < 0){
			status = 0;
			usb_set_index(dev, ep->num);
			csr = usb_read(dev, ep->csr);
			if ((csr & MCU_OUT_PKT_RDY) == MCU_OUT_PKT_RDY){
				status = panasonic_read_fifo(ep, req);
			}
			if(status == 0){
				pio_irq_enable(dev, ep->num);
			}
		}
	}
}
#endif /* CONFIG_USB_PANASONIC_ENABLE_DMA */
/*---------------------------------------------------------------------------*/


static void
panasonic_handle_ep_in(struct panasonic_ep *ep)
{
	u32 csr;
	struct panasonic_request *req;

	usb_set_index(ep->dev, ep->num);
	csr = usb_read(ep->dev, ep->csr);

	DEBUG_PRINT( "%s: EP%d, csr %x, IPR = %d\n", __FUNCTION__, ep->num, csr, !!(csr & MCU_IN_PKT_RDY) );

	if( csr & IN_SENT_STALL ){
		DEBUG_PRINT("IN_SENT_STALL\n");
		usb_clear( ep->dev, IN_SENT_STALL, ep->csr );
	}

	if( !ep->desc ){
		DEBUG_PRINT( "%s: NO EP DESC\n", __FUNCTION__ );
		return;
	}

	if (unlikely(list_empty(&ep->queue)))
		return;

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	if( get_dma_state_ep(ep) == UDC_DMA_STATE_IP_SDMA) {
		panasonic_dma_in(ep);
	}else
#endif
	{
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
		if((csr & MCU_IN_PKT_RDY) == 0){
			panasonic_write_fifo(ep, req);
		}
	}
}

static void
panasonic_handle_ep_out(struct panasonic_ep *ep)
{
	u32 csr;
	struct panasonic_request *req;
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	int state;
#endif

	usb_set_index(ep->dev, ep->num);
	csr = usb_read(ep->dev, ep->csr);

	dev_vdbg(ep->dev->dev, "%s: EP%d, csr %x OPR = %d, SPK=%d\n", __FUNCTION__, ep->num, csr, !!(csr & MCU_OUT_PKT_RDY) , !!(csr & SHORT_PACKET));

	if( csr & OUT_SENT_STALL ){
		DEBUG_PRINT("OUT_SENT_STALL\n");
		usb_clear( ep->dev, OUT_SENT_STALL, ep->csr );
	}

	if( !ep->desc ){
		DEBUG_PRINT( "%s: NO EP DESC\n", __FUNCTION__ );
		return;
	}

	if (unlikely(list_empty(&ep->queue)))
		return;

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	state = get_dma_state_ep(ep);
	if(state == UDC_DMA_STATE_IP_SDMA){
		if( (csr & SHORT_PACKET) == SHORT_PACKET ){
			int ret;

			ret = panasonic_sdmac_cancel(ep->dev, ep->dev->dma_out_ch);		/*_ sdma転送中止要求 _*/
			if(ret != 0){
				ERROR_PRINT( "%s:Odd State!! dam_state = %x, CHnSTAT = %x\n" , __FUNCTION__
					, ep->dev->dma_out_state, sdmac_read(ep->dev, USB_SDMAC_CHnSTAT(ep->dev->dma_out_ch)) );
			}
			/*_  2014/11/7 SDMAの中止完了割り込みの前に次のOUT転送を拾ってしまうことがある。 _*/
			/*_ queueの順番がずれてしまうので、USB IPの割り込み禁止する _*/
			pio_irq_disable(ep->dev, ep->num);
			/*_ 続きはpanasonic_irq_dmaにて実施 _*/
		}else {
			DEBUG_PRINT("EP%d:DMA mode, Ignore interrupt\n", ep->num);
		}
	}else if(state == UDC_DMA_STATE_IP_ONLY){
		DEBUG_PRINT("EP%d:ShortPacket interrupt was received, but the dam_status is strange(%d)!!\n", ep->num, ep->dev->dma_out_state);
	}else
#endif
	if((csr & MCU_OUT_PKT_RDY) == MCU_OUT_PKT_RDY){
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
		panasonic_read_fifo(ep, req);
	}

}

static void
panasonic_handle_ep(struct panasonic_ep *ep)
{
	DEBUG_PRINT( "%s: EP%d\n", __FUNCTION__, ep->num );

	pio_irq_clear(ep->dev, ep->num);
	ep->irqs++;

	if (ep->is_in)
		panasonic_handle_ep_in(ep);
	else
		panasonic_handle_ep_out(ep);
}


static irqreturn_t panasonic_irq(int irq, void *_dev)
{
	struct panasonic_udc *dev = _dev;
	u32 intr;
	u32 en;
	u8 num;

	DEBUG_PRINT("\n\n");

	spin_lock(&dev->lock);
	/* Platform/devcice interrupt handler */
	intr = usb_read(dev, IRQ_REG);
	en = usb_read(dev, IRQ_ENA_REG);

	DEBUG_PRINT("[i%04x,e%04x]",intr,en);
	DEBUG_PRINT("%s: %p (on state %s)\n", __FUNCTION__, _dev, STATE_NAMES(dev->ep0state));

	if( intr & RESET_INTERRUPT ){
		DEBUG_PRINT("BUS RESET\n");
		usb_write(dev, RESET_INTERRUPT, IRQ_REG);
		stop_activity(dev, dev->driver);
		panasonic_ep0_start(dev);
	}
	if( intr & RESUME_INTERRUPT ){
		DEBUG_PRINT("USB resume\n");
		usb_write(dev, RESUME_INTERRUPT, IRQ_REG);
		if( dev->gadget.speed != USB_SPEED_UNKNOWN
			&& dev->driver
			&& dev->driver->resume ){
			dev->driver->resume(&dev->gadget);
		}
	}
	if( intr & SUSPEND_INTERRUPT ){
		DEBUG_PRINT("USB suspend.\n" );
		usb_write(dev, SUSPEND_INTERRUPT, IRQ_REG);
		usb_gadget_set_state(&dev->gadget, USB_STATE_SUSPENDED);
		if( dev->gadget.speed != USB_SPEED_UNKNOWN 
			&& dev->driver 
			&& dev->driver->suspend ){
			dev->driver->suspend(&dev->gadget);
		}
	}
	if( intr & VBUS_INTERRUPT ){
		DEBUG_PRINT("USB vbus\n");
		usb_write( dev, VBUS_INTERRUPT, IRQ_REG );
	}

	/* EP0 Interrupt */
	if( en & intr & EP0_INTERRUPT ){
		DEBUG_PRINT("USB_IN_INT_EP0 (control)\n");
		usb_write(dev, EP0_INTERRUPT, IRQ_REG);
		panasonic_udc_handle_ep0(dev, intr);
	}

	/* EPn Interrupt */
	for (num = 1; num < UDC_MAX_ENDPOINTS; num++) {
		struct panasonic_ep *ep;
		u8 t;

		/* does this endpoint's FIFO and queue need tending? */
		t = 1 << num;
		if ((en & intr & t) == 0)
			continue;

		DEBUG_PRINT("USB_INT_EP%d \n", num);

		ep = &dev->ep[num];
		panasonic_handle_ep(ep);
	}

	spin_unlock(&dev->lock);

	return IRQ_HANDLED;
}

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
static irqreturn_t panasonic_irq_dma(int irq, void *_dev)
{
	struct panasonic_udc *dev = _dev;
	unsigned int sdmaid;
	eSDMAC_IRQTYPE irqreg;

	DEBUG_PRINT("\n\n");

	spin_lock(&dev->lock);

	sdmaid = dev->dma_out_ch;
	irqreg = sdmac_read(dev, USB_SDMAC_CHnID(sdmaid));
	if( (irqreg & USB_SDMAC_IRQ_WRITEDONE) == USB_SDMAC_IRQ_WRITEDONE )	/*_ OUT方向ライトDONE または中止要求 _*/
	{
		u8 i= dev->dma_out_state & UDC_DMA_EP_MASK;

		DEBUG_PRINT("%s:EP%d OUT[i%08x]\n",__FUNCTION__, i, irqreg);

		panasonic_handle_dma_out(&dev->ep[i]);

		/*_ チャネル割込み要因レジスタクリア _*/
		sdmac_set(dev, irqreg, USB_SDMAC_CHnIR(sdmaid));
	}

	sdmaid = dev->dma_in_ch;
	irqreg = sdmac_read(dev, USB_SDMAC_CHnID(sdmaid));
	if( (irqreg & USB_SDMAC_IRQ_TRSTOP) == USB_SDMAC_IRQ_TRSTOP )	/*_ 中止要求 _*/
	{
		u8 i= dev->dma_in_state & UDC_DMA_EP_MASK;

		DEBUG_PRINT("%s:EP%d IN[i%08x]\n",__FUNCTION__, i, irqreg);
		panasonic_handle_dma_in(&dev->ep[i]);

		/*_ チャネル割込み要因レジスタクリア _*/
		sdmac_set(dev, irqreg, USB_SDMAC_CHnIR(sdmaid));
	}

	spin_unlock(&dev->lock);

	return IRQ_HANDLED;

}
#endif

static void
panasonic_gadget_release(struct device *_dev)
{
	struct panasonic_udc *dev = dev_get_drvdata(_dev);

	DEBUG_PRINT( "%s: device = %p\n", __FUNCTION__, _dev );

	kfree(dev);
}

/*---------------------------------------------------------------------------*/

static void
panasonic_remove(struct panasonic_udc *dev)
{
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	struct platform_device *pdev;

	pdev = container_of(dev->dev, struct platform_device, dev);
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	usb_del_gadget_udc(&dev->gadget);

	/* start with the driver above us */
	if (dev->driver) {
		/* should have been done already by driver model core */
		dev_warn(dev->dev, "pci remove, driver '%s' is still registered\n",
			dev->driver->driver.name);
		usb_gadget_unregister_driver(dev->driver);
	}

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	(void)panasonic_deactivate(pdev->id);
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	(void)panasonic_deactivate();
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

	free_irq(dev->usb_irq, dev);

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	free_irq(dev->dma_out_irq, dev);
	free_irq(dev->dma_in_irq, dev);
#endif

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (bdi_dma) {
		iounmap(dev->usbtop_usbh_mesg0);
	} else {
		iounmap(dev->sdmac_brg_addr);
	}
#else
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	iounmap(dev->sdmac_brg_addr);
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	iounmap(dev->sdmac_base_addr);
#endif
	iounmap(dev->usbtop_base_addr);
	iounmap(dev->base_addr);

#if 0	/*_  2014/10/16 T.B.D registers_show用。一旦削除 _*/
	device_remove_file(dev->dev, &dev_attr_registers);
#endif
	dev_info(dev->dev, "unbind\n");
}

static struct panasonic_udc *panasonic_probe_init(struct device *dev, unsigned int irq)
{
	struct panasonic_udc *ret;
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	struct platform_device *pdev;

	pdev = container_of(dev, struct platform_device, dev);
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

	DEBUG_PRINT( "%s: device = %p\n", __FUNCTION__, dev );

	if (!irq) {
		dev_dbg(dev, "No IRQ!\n");
		return ERR_PTR(-ENODEV);
	}

	/* alloc, and start init */
	ret = kzalloc(sizeof(*ret), GFP_KERNEL);
	if (!ret)
		return ERR_PTR(-ENOMEM);

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (panasonic_deactivate(pdev->id) != 0){
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	if (panasonic_deactivate() != 0){
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
		kfree(ret);
		return ERR_PTR(-EFAULT);
	}

	spin_lock_init(&ret->lock);
	ret->usb_irq = irq;
	ret->dev = dev;
	ret->is_selfpowered = 1; 	/* Self Powered */
	ret->gadget.ops = &panasonic_ops;
	ret->gadget.max_speed = USB_SPEED_HIGH;

	/* the "gadget" abstracts/virtualizes the controller */
	ret->gadget.name = driver_name;

	return ret;
}

static int
panasonic_probe_fin(struct panasonic_udc *dev, unsigned int irqflags)
{
	int ret;
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	struct platform_device *pdev;

	pdev = container_of(dev->dev, struct platform_device, dev);
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

	DEBUG_PRINT( "%s: panasonic_udc = %p\n", __FUNCTION__, dev );

	//panasonic_deactivate();	/*_  2014/11/7 panasonic_probe_init関数へ移動 _*/

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	ret = panasonic_activate(pdev->id);
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	ret = panasonic_activate();
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	if(ret != 0){
		ERROR_PRINT( "%s: panasonic_activate fail ret =%d\n", __FUNCTION__,ret );
		goto err;
	}

	panasonic_usb_reset(dev);
	panasonic_usb_reinit(dev);

	ret = request_irq(dev->usb_irq, panasonic_irq, irqflags, driver_name, dev);
	if (ret) {
		dev_err(dev->dev, "request interrupt %i failed\n", dev->usb_irq);
		goto err;
	}

	/* done */
	dev_info(dev->dev, "%s\n", driver_desc);
	dev_info(dev->dev, "usb_irq %i, mem %p, %s\n",
		dev->usb_irq, dev->base_addr, (use_dma) ? "DMA":"PIO");
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	if(use_dma !=0)
	{
		dev_info(dev->dev, "dma_irq_out %i, dma_irq_in %i\n",
			dev->dma_out_irq, dev->dma_in_irq);
	}
#endif	/* CONFIG_USB_PANASONIC_ENABLE_DMA */
	dev_info(dev->dev, "version: %s\n", driver_vers);

#if 0	/*_  2014/10/16 T.B.D registers_show用。一旦削除 _*/
	ret = device_create_file(dev->dev, &dev_attr_registers);
	if (ret)
		goto err_irq;
#endif
	ret = usb_add_gadget_udc_release(dev->dev, &dev->gadget,
			panasonic_gadget_release);
	if (ret)
		goto err_add_udc;

	return 0;

 err_add_udc:
#if 0	/*_  2014/10/16 T.B.D registers_show用。一旦削除 _*/
	device_remove_file(dev->dev, &dev_attr_registers);
 err_irq:
#endif
	free_irq(dev->usb_irq, dev);
 err:
	return ret;
}

/*---------------------------------------------------------------------------*/

static int
panasonic_plat_probe(struct platform_device *pdev)
{
	struct panasonic_udc *dev;
	int ret;
	unsigned int irqflags;
	resource_size_t base, len;
	struct resource *iomem, *iomem_usbtop, *irq_res;
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	struct resource *iomem_sdmac_brg = NULL;
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	struct resource *iomem_usbh_mesg_brg = NULL;
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
	resource_size_t base_usbtop, len_usbtop;
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	resource_size_t base_sdmac, len_sdmac;
	struct resource *iomem_sdmac, *irq_res_sdmac_out, *irq_res_sdmac_in;
#endif
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	resource_size_t base_sdmac_brg, len_sdmac_brg;
#ifdef	CONFIG_USB_PANASONIC_SINGLE_DEVICE
	resource_size_t base_usbh_mesg_brg, len_usbh_mesg_brg;
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */

	DEBUG_PRINT( "%s: platform_device = %p\n", __FUNCTION__, pdev );

	irq_res = platform_get_resource(pdev, IORESOURCE_IRQ, USB_RES_DEVICE_IRQ);
	iomem = platform_get_resource(pdev, IORESOURCE_MEM, USB_RES_IP_MEM);
	iomem_usbtop = platform_get_resource(pdev, IORESOURCE_MEM, USB_RES_USBTOP_MEM);
#ifdef	CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (bdi_dma) {
		iomem_usbh_mesg_brg = platform_get_resource(pdev, IORESOURCE_MEM, USB_RES_MESG0_MEM);
	} else {
		iomem_sdmac_brg = platform_get_resource(pdev, IORESOURCE_MEM, USB_RES_SDMAC_BRG_MEM);
	}
#else
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	iomem_sdmac_brg = platform_get_resource(pdev, IORESOURCE_MEM, USB_RES_SDMAC_BRG_MEM);
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	irq_res_sdmac_out = platform_get_resource(pdev, IORESOURCE_IRQ, USB_RES_SDMAC_IRQ_RX);
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (bdi_dma){
		irq_res_sdmac_in = platform_get_resource(pdev, IORESOURCE_IRQ, USB_RES_SDMAC_IRQ_TX_BDI);
	} else {
		irq_res_sdmac_in = platform_get_resource(pdev, IORESOURCE_IRQ, USB_RES_SDMAC_IRQ_TX);
	}
#else
	irq_res_sdmac_in = platform_get_resource(pdev, IORESOURCE_IRQ, USB_RES_SDMAC_IRQ_TX);
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVECE */
	iomem_sdmac = platform_get_resource(pdev, IORESOURCE_MEM, USB_RES_SDMAC_MEM);
#ifdef	CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (!irq_res || !iomem || !iomem_usbtop || !irq_res_sdmac_out || !irq_res_sdmac_in || !iomem_sdmac
		|| (bdi_dma == 1U && !iomem_usbh_mesg_brg) || (bdi_dma == 0U && !iomem_sdmac_brg)) {
#else /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	if (!irq_res || !iomem || !iomem_usbtop  || !iomem_sdmac_brg || !irq_res_sdmac_out || !irq_res_sdmac_in || !iomem_sdmac) {
#else
	if (!irq_res || !iomem || !iomem_usbtop || !irq_res_sdmac_out || !irq_res_sdmac_in || !iomem_sdmac) {
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
#else
	if (!irq_res || !iomem || !iomem_usbtop) {
#endif
		dev_err(&pdev->dev, "must provide irq/base addr");
		return -EINVAL;
	}

	dev = panasonic_probe_init(&pdev->dev, irq_res->start);
	if (IS_ERR(dev))
		return PTR_ERR(dev);

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	dev->dma_out_ch = SDMAC_RX_CH(pdev->id);
	dev->dma_out_irq = irq_res_sdmac_out->start;

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (bdi_dma) {
		dev->dma_in_ch = SDMAC_TX_CH_BDI(pdev->id);
	} else {
		dev->dma_in_ch = SDMAC_TX_CH(pdev->id);
	}
#else
	dev->dma_in_ch = SDMAC_TX_CH(pdev->id);
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	dev->dma_in_irq = irq_res_sdmac_in->start;
#endif

#define GET_IRQFLAGS(r, f)							\
	f = 0;											\
	if ((r)->flags & IORESOURCE_IRQ_HIGHEDGE)		\
		(f) |= IRQF_TRIGGER_RISING;					\
	if ((r)->flags & IORESOURCE_IRQ_LOWEDGE)		\
		(f) |= IRQF_TRIGGER_FALLING;				\
	if ((r)->flags & IORESOURCE_IRQ_HIGHLEVEL)		\
		(f) |= IRQF_TRIGGER_HIGH;					\
	if ((r)->flags & IORESOURCE_IRQ_LOWLEVEL)		\
		(f) |= IRQF_TRIGGER_LOW;

	GET_IRQFLAGS(irq_res, irqflags);

	base = iomem->start;
	len = resource_size(iomem);

	if (!request_mem_region(base, len, driver_name)) {
		dev_dbg(dev->dev, "get request memory region!\n");
		ret = -EBUSY;
		goto err;
	}
	dev->base_addr = ioremap_nocache(base, len);
	if (!dev->base_addr) {
		dev_dbg(dev->dev, "can't map memory\n");
		ret = -EFAULT;
		goto err_req;
	}

	DEBUG_PRINT( "%s: dev->base_addr = %p\n", __FUNCTION__, dev->base_addr );
		
	base_usbtop = iomem_usbtop->start;
	len_usbtop = resource_size(iomem_usbtop);

	dev->usbtop_base_addr = ioremap_nocache(base_usbtop, len_usbtop);
	if (!dev->usbtop_base_addr) {
		dev_dbg(dev->dev, "can't map memory\n");
		ret = -EFAULT;
		goto err_io_ip;
	}
		
	DEBUG_PRINT( "%s: dev->usbtop_base_addr = %p\n", __FUNCTION__, dev->usbtop_base_addr );

#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (bdi_dma) {
		base_usbh_mesg_brg = iomem_usbh_mesg_brg->start;
		len_usbh_mesg_brg = resource_size(iomem_usbh_mesg_brg);

		dev->usbtop_usbh_mesg0 = ioremap_nocache(base_usbh_mesg_brg, len_usbh_mesg_brg);
		if (!dev->usbtop_usbh_mesg0) {
			dev_dbg(dev->dev, "can't map memory\n");
			ret = -EFAULT;
			goto err_usbh_mesg_brg;
		}

		DEBUG_PRINT( "%s: dev->usbtop_usbh_mesg0 = %p\n", __FUNCTION__, dev->usbtop_usbh_mesg0 );
	} else {
		base_sdmac_brg = iomem_sdmac_brg->start;
		len_sdmac_brg = resource_size(iomem_sdmac_brg);

		dev->sdmac_brg_addr = ioremap_nocache(base_sdmac_brg, len_sdmac_brg);
		if (!dev->sdmac_brg_addr) {
			dev_dbg(dev->dev, "can't map memory\n");
			ret = -EFAULT;
			goto err_usbh_mesg_brg;
		}

		DEBUG_PRINT( "%s: dev->sdmac_brg_addr = %p\n", __FUNCTION__, dev->sdmac_brg_addr );
	}
#else
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	base_sdmac_brg = iomem_sdmac_brg->start;
	len_sdmac_brg = resource_size(iomem_sdmac_brg);

	dev->sdmac_brg_addr = ioremap_nocache(base_sdmac_brg, len_sdmac_brg);
	if (!dev->sdmac_brg_addr) {
		dev_dbg(dev->dev, "can't map memory\n");
		ret = -EFAULT;
		goto err_sdmac_brg;
	}
		
	DEBUG_PRINT( "%s: dev->sdmac_brg_addr = %p\n", __FUNCTION__, dev->sdmac_brg_addr );
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	base_sdmac = iomem_sdmac->start;
	len_sdmac = resource_size(iomem_sdmac);

	/*_  2014/10/27 sdmaは他モジュールでもmappingするためrequest_mem_regionを行わない _*/
	dev->sdmac_base_addr = ioremap_nocache(base_sdmac, len_sdmac);
	if (!dev->sdmac_base_addr) {
		dev_dbg(dev->dev, "can't map memory\n");
		ret = -EFAULT;
		goto err_io_top;
	}

	DEBUG_PRINT( "%s: dev->sdmac_base_addr = %p\n", __FUNCTION__, dev->sdmac_base_addr );
#endif

	ret = panasonic_probe_fin(dev, irqflags);
	if (ret)
		goto err_io;
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	GET_IRQFLAGS(irq_res_sdmac_out, irqflags);
	ret = request_irq(dev->dma_out_irq, panasonic_irq_dma, irqflags, driver_name, dev);
	if (ret) {
		free_irq(dev->usb_irq, dev);
		dev_err(dev->dev, "request interrupt %i failed\n", dev->dma_out_irq);
		goto err_io;
	}

	GET_IRQFLAGS(irq_res_sdmac_in, irqflags);
	ret = request_irq(dev->dma_in_irq, panasonic_irq_dma, irqflags, driver_name, dev);
	if (ret) {
		free_irq(dev->usb_irq, dev);
		free_irq(dev->dma_out_irq, dev);
		dev_err(dev->dev, "request interrupt %i failed\n", dev->dma_in_irq);
		goto err_io;
	}
#endif	/* CONFIG_USB_PANASONIC_ENABLE_DMA */

	platform_set_drvdata(pdev, dev);

	return 0;

 err_io:
#ifdef CONFIG_USB_PANASONIC_ENABLE_DMA
	iounmap(dev->sdmac_base_addr);
 err_io_top:
#endif
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if (bdi_dma) {
		iounmap(dev->usbtop_usbh_mesg0);
	} else {
		iounmap(dev->sdmac_brg_addr);
	}
 err_usbh_mesg_brg:
#else
#ifdef CONFIG_USB_PANASONIC_GERDAC_DASH
	iounmap(dev->sdmac_brg_addr);
 err_sdmac_brg:
#endif /* CONFIG_USB_PANASONIC_GERDAC_DASH */
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
	iounmap(dev->usbtop_base_addr);
 err_io_ip:
	iounmap(dev->base_addr);
 err_req:
	release_mem_region(base, len);
 err:
	return ret;
}

static int
panasonic_plat_remove(struct platform_device *pdev)
{
	struct panasonic_udc *dev = platform_get_drvdata(pdev);

	DEBUG_PRINT( "%s: platform_device = %p\n", __FUNCTION__, pdev );

	panasonic_remove(dev);

	release_mem_region(pdev->resource[0].start,
		resource_size(&pdev->resource[0]));

	kfree(dev);

	return 0;
}

#define DEVICE_NUM	ARRAY_SIZE( device_res )
static struct platform_device *panasonic_udc_device[DEVICE_NUM];

static struct platform_driver panasonic_plat_driver = {
	.probe   = panasonic_plat_probe,
	.remove  = panasonic_plat_remove,
	.driver  = {
		.name  = driver_name,
		.owner = THIS_MODULE,
	},
	/* FIXME .suspend, .resume */
};
MODULE_ALIAS("platform:panasonic");

static int __init panasonic_init(void)
{
	int ret;
	int i, isSomeone;
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	u32 chiprev_val;
	void __iomem		*chip_rev;
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

	DEBUG_PRINT( "%s:driver=%p\n", __FUNCTION__, &panasonic_plat_driver);

	ret = -1;
	isSomeone=0;
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	if((usb_port_num != 0U) && (usb_port_num != 1U)){
		ret = -EINVAL;
		return ret;
	}

	chip_rev = ioremap_nocache(0x6C010344U, 0x20U);
	if(!chip_rev){
		ERROR_PRINT( "%s: ioremap(0x6C010344) fault\n", __FUNCTION__);
		ret = -ENOMEM;
		return ret;
	}

	chiprev_val = ioread32(chip_rev);
	iounmap(chip_rev);
	if(((chiprev_val & USB_CHIPREV_MASK) >= USB_CHIPREV_ES3) && (use_bidirect_dma != 0U)){
		bdi_dma = 1U;
		dma_ep = 0x18U;
	} else {
		bdi_dma = 0U;
		dma_ep = 0x10U;
	}
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */

	for( i=0 ; i < DEVICE_NUM ; i++ ){
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
		if(i != usb_port_num){
			panasonic_udc_device[i] = NULL;
			ret = -ENODEV;
			continue;
		}
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
		panasonic_udc_device[i] = platform_device_register_simple( driver_name, i, (struct resource*)device_res[i] , ARRAY_SIZE(device_res[i]));
		if( IS_ERR(panasonic_udc_device[i]) ){
			ERROR_PRINT( "platform_device_register_simple() failed.\n" );
			panasonic_udc_device[i] = NULL;
			continue;
		}
		isSomeone=1;
	}
	
	if( isSomeone ){
		ret = platform_driver_register(&panasonic_plat_driver);
		if( ret ){
			ERROR_PRINT( "platform_driver_register() failed.\n" );
			for( i=0 ; i < DEVICE_NUM ; i++ ){
				if( panasonic_udc_device[i] == NULL ) continue;
				platform_device_unregister( panasonic_udc_device[i] );
				panasonic_udc_device[i] = NULL;
			}
		}
	}
	
	return ret;
}
module_init(panasonic_init);

static void __exit panasonic_cleanup(void)
{
	int i;
	DEBUG_PRINT( "%s:\n", __FUNCTION__);

	for( i=0 ; i < DEVICE_NUM ; i++ ){
		if( panasonic_udc_device[i] == NULL ) continue;
		platform_device_unregister( panasonic_udc_device[i] );
		panasonic_udc_device[i] = NULL;
	}
	platform_driver_unregister(&panasonic_plat_driver);
	
#ifdef CONFIG_USB_PANASONIC_SINGLE_DEVICE
	bdi_dma = 0U;
#endif /* CONFIG_USB_PANASONIC_SINGLE_DEVICE */
}
module_exit(panasonic_cleanup);

MODULE_DESCRIPTION(DRIVER_DESC);
MODULE_AUTHOR("Panasonic.");
MODULE_LICENSE("GPL");
