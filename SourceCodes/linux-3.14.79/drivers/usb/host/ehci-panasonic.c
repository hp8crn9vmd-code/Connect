/*
 * Panasonic EHCI Host Controller Driver
 *
 * Based on "ehci-ixp4xx.c" by Vladimir Barinov <vbarinov@embeddedalley.com>
 *
 * Copyright (C) 2010, Panasonic Corporation 
 *
 * This file is licensed under
 * the terms of the GNU General Public License version 2. This program
 * is licensed "as is" without any warranty of any kind, whether express
 * or implied.
 */

#include <linux/platform_device.h>
#include "../core/usb-panasonic.h"

/*_---------------------------------------------------------------------------
     panasonic用 hc_driver
---------------------------------------------------------------------------_*/
static int panasonic_ehci_setup( struct usb_hcd *hcd )	/*_ hc_driver.resetの実装 _*/
{
	struct ehci_hcd		*ehci = hcd_to_ehci(hcd);
	int					retval;
	
	ehci->caps = hcd->regs + INTERNAL_EHCI_CAPS_BASE;
	
	hcd->has_tt = 1;
	
	retval = ehci_setup(hcd);
	if( retval ) return retval;
	/* BURSTSIZE */
	_WRITEL ( USBH_EHCI_BURSTSIZE, &ehci->regs->burstsize );
	
	/* TXFILLTUNING */
	_WRITEL ( USBH_EHCI_TXFILLTUNING, &ehci->regs->txfill_tuning );
	
	return retval;
}

static const struct hc_driver panasonic_ehci_hc_driver = {
	.description		= hcd_name,
	.product_desc		= "panasonic EHCI Host Controller",
	.hcd_priv_size		= sizeof(struct ehci_hcd),
	.irq				= ehci_irq,
	.flags				= HCD_MEMORY | HCD_USB2 | HCD_BH,
	.reset				= panasonic_ehci_setup,	/*_ resetのみ独自のメソッドを使用する。 _*/
	.start				= ehci_run,
	.stop				= ehci_stop,
	.shutdown			= ehci_shutdown,
	.urb_enqueue		= ehci_urb_enqueue,
	.urb_dequeue		= ehci_urb_dequeue,
	.endpoint_disable	= ehci_endpoint_disable,
	.endpoint_reset		= ehci_endpoint_reset,
	.get_frame_number	= ehci_get_frame,
	.hub_status_data	= ehci_hub_status_data,
	.hub_control		= ehci_hub_control,
#if defined(CONFIG_PM)
	.bus_suspend		= ehci_bus_suspend,
	.bus_resume			= ehci_bus_resume,
#endif
	.relinquish_port	= ehci_relinquish_port,
	.port_handed_over	= ehci_port_handed_over,
	
	.clear_tt_buffer_complete	= ehci_clear_tt_buffer_complete,
};

/*_--------------------------------------------------------------------------
     panasonic用 USBホストドライバ
---------------------------------------------------------------------------_*/
static int panasonic_ehci_probe(struct platform_device *pdev)
{
	const struct hc_driver *driver = &panasonic_ehci_hc_driver;
	struct usb_hcd	*hcd;
	struct resource *res;
	unsigned long	rsrc_start;	/*_  memory/io resource start _*/
	unsigned long	rsrc_len;	/*_  memory/io resource length _*/
	int		irq;
	int		retval=0;
	
	if( usb_disabled() ) return -ENODEV;
	
#ifdef CONFIG_USB_PANASONIC_GPIO_FOR_VBUS
	/*_ 複数ホストの場合、呼び分ける事 _*/
	USBH_RHP_VBUS_INIT();					/*_ RootHub Vbus制御用GPIOの初期設定 _*/
	USBH_RHP_VBUS_SET(pdev->id, USBH_RHP_VBUS_OFF);	/*_ RootHub Vbus OFF制御 by GPIO _*/
#endif /* CONFIG_USB_PANASONIC_GPIO_FOR_VBUS */
	
	/*_ デバイスからIRQを取得する _*/
	res = platform_get_resource( pdev, IORESOURCE_IRQ, 0 );
	assert( res );	/*_ resourceは、デバイス登録時にStaticで登録するから失敗するはずが無い。失敗したならロジックエラーかメモリ不足。 _*/
	if( !res ) goto done;
	irq = res->start;
	
	/*_ デバイスからアドレスを取得する _*/
	res = platform_get_resource( pdev, IORESOURCE_MEM, 0 );
	assert( res );
	if( !res ) goto done;
	rsrc_start = res->start;
	rsrc_len =   resource_size(res);
	
	/*_ hcd作成 _*/
	hcd = usb_create_hcd( driver, &pdev->dev, dev_name(&pdev->dev) );
	if( !hcd ){
		retval = -ENOMEM;
		goto done;
	}
	
	/*_ hcdにパラメータセット _*/
	hcd->rsrc_start = rsrc_start;
	hcd->rsrc_len = rsrc_len;
	hcd->regs = (struct ehci_regs*)( rsrc_start - USBH_IOBASEADDR );

/*_ @LINUXHOST:V0302nx[11/11/11] IOREMAPをコンフィグで選択できるように変更 _*/
#ifdef CONFIG_USB_PANASONIC_EHCI_IOREMAP
	/*_ デバイス終了時に自動的にunmapされる。 _*/
	hcd->regs = devm_ioremap_nocache( &pdev->dev, (resource_size_t)hcd->regs, rsrc_len );
#endif
	hcd->irq = irq;
	

/*_ @LINUXHOST:V0106nx[10/08/23] 割込登録時のフラグに SA_SAMPLE_RANDOM 追加 _*/
#ifdef CONFIG_SS_SC
	/*_ hcdを登録 _*/
	retval = usb_add_hcd( hcd, irq, (IRQF_SHARED | IRQF_SAMPLE_RANDOM) );
#else
	/*_ hcdを登録 _*/
	retval = usb_add_hcd( hcd, irq, IRQF_SHARED );
#endif

	if( retval ){
		usb_put_hcd( hcd );
		goto done;
	}
	
done:
	return retval;
}

static int panasonic_ehci_remove(struct platform_device *pdev)
{
	struct usb_hcd *hcd = platform_get_drvdata(pdev);
	
	usb_remove_hcd(hcd);
	usb_put_hcd(hcd);
	
#ifdef CONFIG_USB_PANASONIC_GPIO_FOR_VBUS
	/*_ 複数ホストの場合、呼び分ける事 _*/
	/*_ GerdaC ではVBUS落とさない _*/
	/*USBH_RHP_VBUS_INIT();*/					/*_ RootHub Vbus制御用GPIOの初期設定 _*/
	/*USBH_RHP_VBUS_SET(USBH_RHP_VBUS_OFF);*/	/*_ RootHub Vbus OFF制御 by GPIO _*/
#endif /* CONFIG_USB_PANASONIC_GPIO_FOR_VBUS */
	
	return 0;
}

MODULE_ALIAS("platform:panasonic-ehci");

static struct platform_driver panasonic_ehci_driver = {
	.probe = panasonic_ehci_probe,
	.remove = panasonic_ehci_remove,
	.driver = {
		.name = "panasonic-ehci",	/*_ platform_deviceと同じ名前を指定する事。 _*/
	},
};

/*_---------------------------------------------------------------------------
    panasonic用 USBホストデバイス
---------------------------------------------------------------------------_*/
#define HOST_NUM	ARRAY_SIZE( host_res )
static struct platform_device *myDevices[HOST_NUM];

static int panasonic_ehci_device_init( void )
{
	int i, isSomeone;
	
	/*_ @LINUXHOST:V0302nx[11/11/11] ホスト有効/無効の動的切替用 _*/
	uint ehci_info;

	/*_ @LINUXHOST:V0302nx[11/11/11] ドライババージョン情報の出力 _*/
	printk("Panasonic EHCI host driver v%04x start \n",USBH_DDVERSION);

	/*_ @LINUXHOST:V0302nx[11/11/11] ホスト有効/無効の動的切替用 _*/
	ehci_info = usbh_get_host_enableinfo(USBH_ENABLEINFO_EHCI);
	printk("Enable EHCI Info = %08x\n",ehci_info);

	/*_  periphery Hardware init _*/
	internal_host_peripheryhw_init();
	
	isSomeone=0;
	for( i=0 ; i < HOST_NUM ; i++ ){

		/*_ @LINUXHOST:V0302nx[11/11/11] ホスト有効/無効の動的切替用 _*/
		if( ehci_info & (0x000000001 << i) ){
			printk(" Ignore EHCI No.%d \n",i);
			myDevices[i]=NULL;
			continue;
		}
		assert( myDevices[i] == NULL );
		
		/*_ platform_deviceとして、USBホストデバイスを登録する _*/
		myDevices[i] = platform_device_register_simple( "panasonic-ehci", i, (struct resource*)host_res[i], ARRAY_SIZE(host_res[i]) );
		if( IS_ERR(myDevices[i]) ){
			printk( "%s:%d error i=%d\n", __FUNCTION__, __LINE__, i );
			myDevices[i]=NULL;
			continue;
		}
		myDevices[i]->dev.coherent_dma_mask=0xffffffffull;
		myDevices[i]->dev.dma_mask = &myDevices[i]->dev.coherent_dma_mask;
		isSomeone=1;
	}
	
	if( isSomeone ) return 0;
	return -1;
}

static void panasonic_ehci_device_exit( void )
{
	int i;
	
	for( i=0 ; i < HOST_NUM ; i++ ){
		if( myDevices[i] == NULL ) continue;
		platform_device_unregister( myDevices[i] );
		myDevices[i] = NULL;
	}
	/*_  periphery Hardware End _*/
	internal_host_peripheryhw_end();
}

#if defined(CONFIG_USB_PANASONIC_TEST_MODE_IN_USB_DRIVER)
#include "ehci-panasonic-test-mode.c"
#endif

