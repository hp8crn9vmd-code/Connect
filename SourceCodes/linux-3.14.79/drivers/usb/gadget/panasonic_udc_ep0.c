/*
 * linux/drivers/usb/gadget/panasonic_udc_ep0.c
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

#define TEST_J_PATTERN			(0x01)
#define TEST_K_PATTERN			(0x02)
#define TEST_SE0_NAK_PATTERN	(0x03)
#define TEST_PACKET_PATTERN		(0x04)

/****************************************************************/
/* End Point 0 related functions                                */
/****************************************************************/
static struct panasonic_ep *
panasonic_get_ep_by_addr(struct panasonic_udc *dev, u16 wIndex)
{
	struct panasonic_ep *ep;

	DEBUG_EP0( "%s: %p\n", __FUNCTION__, dev );

	if ((wIndex & USB_ENDPOINT_NUMBER_MASK) == 0)
		return &dev->ep[0];

	list_for_each_entry(ep, &dev->gadget.ep_list, ep.ep_list) {
		u8 bEndpointAddress;

		if (!ep->desc)
			continue;
		bEndpointAddress = ep->desc->bEndpointAddress;
		if ((wIndex ^ bEndpointAddress) & USB_DIR_IN)
			continue;
		if ((wIndex & 0x0f) == (bEndpointAddress & 0x0f))
			return ep;
	}
	return NULL;
}

//dequeue EP0 ALL requests
void panasonic_udc_nuke( struct panasonic_ep *ep, int status )
{
	struct panasonic_request *req;
	
	DEBUG_EP0( "%s, %p\n", __FUNCTION__, ep );
	
	while( !list_empty(&ep->queue) ){
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
		panasonic_done( ep, req, status );
	}
}

/*_ EP0でIN転送を行う _*/
static int write_fifo_ep0( struct panasonic_ep *ep, struct panasonic_request *req, int* isOdd )
{
	u32 max;
	unsigned count;
	int is_last;
	
	max = ep->ep.maxpacket;	//2^n
	
	DEBUG_EP0("%s\n", __FUNCTION__);
	
	count = panasonic_write_packet( ep, req, max );
	*isOdd = (count%2);
	
	/* last packet is usually short (or a zlp) */
	if( unlikely(count != max) )
		is_last = 1;
	else{
		if ( likely(req->req.length != req->req.actual) || req->req.zero )
			is_last = 0;
		else
			is_last = 1;
	}
	
	DEBUG_EP0( "%s: wrote %s %d bytes%s %d left %p\n", __FUNCTION__,
		ep->ep.name, count, is_last ? "/L" : "", req->req.length - req->req.actual, req );
	
	/* requests complete when all IN data is in the FIFO */
	if( is_last ){
		panasonic_done( ep, req, 0 );	/*_ 完了コールバック呼び出し _*/
		return 1;
	}
	
	return 0;
}

/*_ セットアップコマンド受信専用 _*/
static __inline__ int panasonic_fifo_read( struct panasonic_ep *ep, unsigned char *cp, int max )
{
	int i;
	u32 tmp;
	int count;
	u32 fifo = ep->fifo;
	
	count = usb_read(ep->dev, OUT_WRT_CNT_REG);
	if( count != 8 || max != 8 ){
		DEBUG_EP0( "%s, count=%d, max=%d\n", __FUNCTION__, count, max );
		return -1;
	}
	
	for( i=0 ; i<8 ; i+=2 ){
		tmp = usb_read(ep->dev, fifo);
		FIFO_PRINT( "fifo>0x%04x\n", fifo );
		cp[i]   = tmp     &0xff;
		cp[i+1] = (tmp>>8)&0xff;
	}
	
	return 8;
}

/*_ EP0でOUT転送を受信する _*/
static int read_fifo_ep0( struct panasonic_ep *ep, struct panasonic_request *req )
{
	u32 csr;
	u8 *buf;
	unsigned bufferspace, count, is_short;
	u32 fifo = ep->fifo;
	int i;
	
	DEBUG_EP0("%s\n", __FUNCTION__);
	
	csr = usb_read(ep->dev, EP0_CSR_REG);
//	if( !(csr & EP0_OUT_PKT_RDY) ) return 0;
	if( !(csr & EP0_OUT_PKT_RDY) ) return -1;
	
	buf = req->req.buf + req->req.actual;
	prefetchw(buf);
	bufferspace = req->req.length - req->req.actual;
	
	/* read all bytes from this packet */
	if( likely(csr & EP0_OUT_PKT_RDY) ){
		count = usb_read(ep->dev, OUT_WRT_CNT_REG);
		req->req.actual += min(count, bufferspace);
	}else			/* zlp */
		count = 0;
	
	is_short = (count < ep->ep.maxpacket);
	DEBUG_EP0("read %s %02x, %d bytes%s req %p %d/%d\n",
		  ep->ep.name, csr, count,
		  is_short ? "/S" : "", req, req->req.actual, req->req.length);
	
#define SETBUF_1BYTE( x )																						\
	if( unlikely(bufferspace == 0) ){																			\
		if (req->req.status != -EOVERFLOW) DEBUG_EP0("%s overflow i=%d count=%d\n", ep->ep.name, i, count );	\
		req->req.status = -EOVERFLOW;																			\
	} else {																									\
		*buf++ = (x);																							\
		bufferspace--;																							\
	}
	
	for( i=0 ; i < count ; i+=2 ){
		u32 tmp = usb_read(ep->dev, fifo);			/*_ 読めるのは2バイト単位 _*/
		FIFO_PRINT( "fifo>0x%04x\n", fifo );
		SETBUF_1BYTE( tmp & 0xff );
		if( i + 1  == count ) break;		/*_ 最後の一バイトをバッファに書き終えたので終了する _*/
		SETBUF_1BYTE( (tmp>>8) & 0xff );
	}
	
	if( is_short || req->req.actual == req->req.length ){
		panasonic_done( ep, req, 0 );	/*_ 完了コールバック呼び出し _*/
		return 1;
	}
	
	/* finished that packet.  the next one may be waiting... */
	return 0;
}

//Called from control endpoint function after it decodes a set address setup packet.
static void udc_set_address( struct panasonic_udc *dev, unsigned char address )
{
	DEBUG_EP0( "%s: %d\n", __FUNCTION__, address );
	dev->usb_address = address;
	usb_set( dev, BIT7|address, USB_ADDR_REG );
}

//DATA_STATE_RECV (OUT_PKT_RDY)
static void panasonic_ep0_out(struct panasonic_udc *dev, u32 csr)
{
	struct panasonic_request *req;
	struct panasonic_ep *ep = &dev->ep[0];
	int ret;
	
	DEBUG_EP0( "%s: %x\n", __FUNCTION__, csr );
	
	if( list_empty(&ep->queue) )
		req = 0;
	else
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
	
	if( !req ){
		DEBUG_EP0("NO REQ??!\n");
		return;
	}
	if( req->req.length == 0 ){
		DEBUG_EP0("ZERO LENGTH OUT!\n");
		panasonic_done( ep, req, 0 );	/*_ 完了コールバック呼び出し _*/
		usb_set(dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG);
		dev->ep0state = WAIT_FOR_SETUP;
		return;
	}
	
	ret = read_fifo_ep0(ep, req);	/*_ FIFOからデータを読み込む(OUT転送) 完了コールバックもこの中で呼ばれる _*/
#if 1
	if( ret == 1 ){
		/* Done! */
		DEBUG_EP0( "%s: finished, waiting for status\n", __FUNCTION__ );
		
		usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
		dev->ep0state = WAIT_FOR_SETUP;
	} else if( ret == -1 ){
		/* Not yet received.. */
		DEBUG_EP0("%s: not received\n", __FUNCTION__);
	} else {
		/* Not done yet.. */
		DEBUG_EP0("%s: not finished\n", __FUNCTION__);
		usb_set( dev, EP0_CLEAR_OPR, EP0_CSR_REG );
	}
#else
	if( ret ){
		/* Done! */
		DEBUG_EP0( "%s: finished, waiting for status\n", __FUNCTION__ );
		
		usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
		dev->ep0state = WAIT_FOR_SETUP;
	} else {
		/* Not done yet.. */
		DEBUG_EP0("%s: not finished\n", __FUNCTION__);
		usb_set( dev, EP0_CLEAR_OPR, EP0_CSR_REG );
	}
#endif
}

//DATA_STATE_XMIT
static int panasonic_ep0_in( struct panasonic_udc *dev, u32 csr )
{
	struct panasonic_request *req;
	struct panasonic_ep *ep = &dev->ep[0];
	int ret, need_zlp = 0;
	int isOdd;
	
	DEBUG_EP0( "%s: %x\n", __FUNCTION__, csr );
	
	if( list_empty(&ep->queue) )
		req = 0;
	else
		req = list_entry(ep->queue.next, struct panasonic_request, queue);
	
	if( !req ){
		DEBUG_EP0( "%s: NULL REQ\n", __FUNCTION__ );
		return 0;
	}
	
	if( req->req.length == 0 ){
		usb_set( dev, (EP0_IN_PKT_RDY | EP0_DATA_END), EP0_CSR_REG );
		dev->ep0state = WAIT_FOR_SETUP;
		return 1;
	}
	
	if( req->req.length - req->req.actual == EP0_PACKETSIZE ){
		/* Next write will end with the packet size, */
		/* so we need Zero-length-packet */
		need_zlp = 1;
	}
	
	ret = write_fifo_ep0( ep, req, &isOdd );	/*_ FIFOにデータを書き込む(IN転送) 完了コールバックもこの中で呼ばれる _*/
	
	if( ret == 1 && !need_zlp ){
		/* Last packet */
		DEBUG_EP0( "%s: finished, waiting for status\n", __FUNCTION__ );
		
		usb_set( dev, (EP0_IN_PKT_RDY | EP0_DATA_END | ((isOdd)?EP0_ODD_IN_PKT:0) ), EP0_CSR_REG );
		dev->ep0state = WAIT_FOR_SETUP;
	}else{
		DEBUG_EP0( "%s: not finished\n", __FUNCTION__ );
		usb_set( dev, EP0_IN_PKT_RDY | ((isOdd)?EP0_ODD_IN_PKT:0), EP0_CSR_REG );
	}
	
	if( need_zlp ){
		DEBUG_EP0( "%s: Need ZLP!\n", __FUNCTION__ );
		usb_set( dev, EP0_IN_PKT_RDY | ((isOdd)?EP0_ODD_IN_PKT:0), EP0_CSR_REG );
		dev->ep0state = DATA_STATE_NEED_ZLP;
	}
	
	return 1;
}

//get_status
static int panasonic_handle_get_status( struct panasonic_udc *dev, struct usb_ctrlrequest *ctrl )
{
	struct panasonic_ep *ep0 = &dev->ep[0];
	struct panasonic_ep *qep;
	int reqtype = (ctrl->bRequestType & USB_RECIP_MASK);
	u16 val = 0;
	
	if( reqtype == USB_RECIP_INTERFACE ){
		/* This is not supported.
		 * And according to the USB spec, this one does nothing..
		 * Just return 0
		 */
		DEBUG_SETUP( "GET_STATUS: USB_RECIP_INTERFACE\n" );
	}else if( reqtype == USB_RECIP_DEVICE ){
		DEBUG_SETUP( "GET_STATUS: USB_RECIP_DEVICE\n" );
		val |= (dev->is_selfpowered << 0);	/* Self power field  */
		val |= (dev->wakeup << 1); 			/* Remote wakeup field */
	}else if( reqtype == USB_RECIP_ENDPOINT ){
		DEBUG_SETUP( "GET_STATUS: USB_RECIP_ENDPOINT (0x%x), ctrl->wLength = %d\n", ctrl->wIndex , ctrl->wLength );

		qep = panasonic_get_ep_by_addr(dev, ctrl->wIndex);
		if( !qep || ctrl->wLength > 2 || qep->num >= UDC_MAX_ENDPOINTS )
			return -EOPNOTSUPP;
		
		if( qep->is_in != ((ctrl->wIndex & USB_DIR_IN) ? 1 : 0) && qep->num != 0 ){
			return -EOPNOTSUPP;
		}
		
		/* Return status on next IN token */
		if(qep->num == 0){
			val = (usb_read(dev, qep->csr) & EP0_SEND_STALL) == EP0_SEND_STALL;
		}else {
			usb_set_index( dev, qep->num );
			if(qep->is_in){
				val = (usb_read(dev, qep->csr) & IN_SEND_STALL) == IN_SEND_STALL;
			}else{
				val = (usb_read(dev, qep->csr) & OUT_SEND_STALL) == OUT_SEND_STALL;
			}
			usb_set_index(dev, 0 );					/* Back to EP0 index */
		}
		
		DEBUG_SETUP( "GET_STATUS, ep: %d (%x), val = %d\n", qep->num, ctrl->wIndex, val );
	} else {
		DEBUG_SETUP( "Unknown REQ TYPE: %d\n", reqtype );
		return -EOPNOTSUPP;
	}
	
	usb_set( dev, EP0_CLEAR_OPR, EP0_CSR_REG );						//Clear "out packet ready"
	usb_write( dev, val, ep0->fifo );								//Put status to FIFO
	usb_set( dev, (EP0_IN_PKT_RDY | EP0_DATA_END), EP0_CSR_REG );	//Issue "In packet ready"
	
	return 0;
}

static void write_testpacket_ep0(struct panasonic_udc *dev)
{
	u32				save_index;
	volatile u32	*fifo;
	
	save_index	= usb_read( dev, INDEX_REG );
	usb_set_index( dev, 0 );
	
	{
		u8		cnt;
		
		for (cnt=0; cnt<4; cnt++) {		// 8byte
			usb_set(dev, 0x0000, EP0_FIFO_REG);
		}
		usb_set(dev, 0xAA00, EP0_FIFO_REG);
		for (cnt=0; cnt<3; cnt++) {		// 16byte
			usb_set(dev, 0xAAAA, EP0_FIFO_REG);
		}
		usb_set(dev, 0xEEAA, EP0_FIFO_REG);
		for (cnt=0; cnt<3; cnt++) {		// 24byte
			usb_set(dev, 0xEEEE, EP0_FIFO_REG);
		}
		usb_set(dev, 0xFEEE, EP0_FIFO_REG);
		for (cnt=0; cnt<5; cnt++) {		// 36byte
			usb_set(dev, 0xFFFF, EP0_FIFO_REG);
		}
		usb_set(dev, 0x7FFF, EP0_FIFO_REG);
		usb_set(dev, 0xDFBF, EP0_FIFO_REG);
		usb_set(dev, 0xF7EF, EP0_FIFO_REG);
		usb_set(dev, 0xFDFB, EP0_FIFO_REG);
		usb_set(dev, 0x7EFC, EP0_FIFO_REG);
		usb_set(dev, 0xDFBF, EP0_FIFO_REG);
		usb_set(dev, 0xF7EF, EP0_FIFO_REG);
		usb_set(dev, 0xFDFB, EP0_FIFO_REG);
		usb_set(dev, 0x00E7, EP0_FIFO_REG); // 53byte
	}
	
	usb_set_index( dev, save_index );
}

/*
 * WAIT_FOR_SETUP (OUT_PKT_RDY)
 *      - read data packet from EP0 FIFO
 *      - decode command
 *      - if error
 *              set EP0_CLEAR_OPR | EP0_DATA_END | EP0_SEND_STALL bits
 *      - else
 *              set EP0_CLEAR_OPR | EP0_DATA_END bits
 */
static void panasonic_ep0_setup( struct panasonic_udc *dev, u32 csr )
{
	struct panasonic_ep *ep = &dev->ep[0];
	struct usb_ctrlrequest ctrl;
	int i, bytes;
	
	DEBUG_SETUP( "%s: csr=%x\n", __FUNCTION__, csr );
	

	if (dev->gadget.speed == USB_SPEED_UNKNOWN) {
		if ((usb_read(dev, USB_CSR) & USB_CSR_SPEED) == USB_CSR_SPEED)
			dev->gadget.speed = USB_SPEED_HIGH;
		else
			dev->gadget.speed = USB_SPEED_FULL;
		dev_dbg(dev->dev, "%s\n",
			usb_speed_string(dev->gadget.speed));
	}

	/* Nuke all previous transfers */
	panasonic_udc_nuke( ep, -EPROTO );
	
	/* read control req from fifo (8 bytes) */
	bytes = panasonic_fifo_read( ep, (unsigned char *)&ctrl, 8 );
	/*_ 8以外ならStallにすべきか？ _*/
	if( bytes != 8 ) return;
	
	DEBUG_SETUP("Read CTRL REQ %d bytes\n", bytes);
	DEBUG_SETUP("CTRL.bRequestType = %d (is_in %d)\n", ctrl.bRequestType, ctrl.bRequestType == USB_DIR_IN );
	DEBUG_SETUP("CTRL.bRequest = %d\n", ctrl.bRequest);
	DEBUG_SETUP("CTRL.wLength = %d\n", ctrl.wLength);
	DEBUG_SETUP("CTRL.wValue = %d (%d)\n", ctrl.wValue, ctrl.wValue >> 8);
	DEBUG_SETUP("CTRL.wIndex = %d\n", ctrl.wIndex);
	
	/* Set direction of EP0 */
	if( likely(ctrl.bRequestType & USB_DIR_IN) ){
		ep->is_in = 1;
	} else {
		ep->is_in = 0;
	}

	/* Handle some SETUP packets ourselves */
	switch( ctrl.bRequest ){
		case USB_REQ_SET_ADDRESS:
			if( ctrl.bRequestType != (USB_TYPE_STANDARD | USB_RECIP_DEVICE) )
				break;
			
			DEBUG_SETUP( "USB_REQ_SET_ADDRESS (%d)\n", ctrl.wValue );
			udc_set_address( dev, ctrl.wValue );
			usb_set(dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
			return;
		
		case USB_REQ_GET_STATUS:
			if( panasonic_handle_get_status(dev, &ctrl) == 0 )
				return;
		
		case USB_REQ_CLEAR_FEATURE:
		case USB_REQ_SET_FEATURE:
			if( ctrl.bRequestType == USB_RECIP_ENDPOINT ){
				struct panasonic_ep *qep;
				
				qep = panasonic_get_ep_by_addr(dev, ctrl.wIndex);

				/* Support only HALT feature */
				if( ctrl.wValue != 0 || ctrl.wLength != 0 || qep->num >= UDC_MAX_ENDPOINTS || qep->num < 1 )
					break;
				
				spin_unlock( &dev->lock );
				if( ctrl.bRequest == USB_REQ_SET_FEATURE ){
					DEBUG_SETUP( "SET_FEATURE (%d)\n", qep->num );
					panasonic_set_halt( &qep->ep, 1 );
				} else {
					if(qep->wedged == 1){
						DEBUG_SETUP( "CLR_FEATURE (%d) wedged, halt not cleared\n", qep->num );
					}else{
						DEBUG_SETUP( "CLR_FEATURE (%d) halt clear\n", qep->num );
						panasonic_set_halt( &qep->ep, 0 );
					}
				}
				spin_lock( &dev->lock );
				usb_set_index( dev, 0 );
				
				/* Reply with a ZLP on next IN token */
				usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
				return;
			}
			
			if( ctrl.bRequestType == USB_RECIP_DEVICE ){
				unsigned char wIndex_lbyte	= (ctrl.wIndex & 0x00FF);
				unsigned char wIndex_hbyte	= ((ctrl.wIndex & 0xFF00) >> 8);
				
				/* Support Test Mode */
				if( ctrl.wValue != 2 || ctrl.wLength != 0 || wIndex_lbyte != 0 ) {
					break;
				}
				
				switch( wIndex_hbyte ) {
					case TEST_J_PATTERN:
						printk("[USBG] TEST MODE - TEST_J\n");
						usb_set( dev, TEST_J_BIT, USB_CSR );
						usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
						return;
						
					case TEST_K_PATTERN:
						printk("[USBG] TEST MODE - TEST_K\n");
						usb_set( dev, TEST_K_BIT, USB_CSR );
						usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
						return;
						
					case TEST_SE0_NAK_PATTERN:
						printk("[USBG] TEST MODE - TEST_SE0_NAK\n");
						usb_set( dev, TEST_SE0_NAK_BIT, USB_CSR );
						usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END), EP0_CSR_REG );
						return;
						
					case TEST_PACKET_PATTERN:
						printk("[USBG] TEST MODE - TEST_PACKET\n");
						usb_set( dev, TEST_PACKET_BIT, USB_CSR );
						write_testpacket_ep0(dev);
						usb_set( dev, (EP0_CLEAR_OPR | EP0_DATA_END | EP0_IN_PKT_RDY | EP0_ODD_IN_PKT), EP0_CSR_REG );
						return;
						
					default:
						break;
				}
			}
			
			break;
		
		default:
			break;
	}
	
	if( likely(dev->driver) ){
		/* device-2-host (IN) or no data setup command, process immediately */
		spin_unlock( &dev->lock );
		i = dev->driver->setup( &dev->gadget, &ctrl );
		spin_lock( &dev->lock );
		if( i < 0 ){
			/* setup processing failed, force stall */
			ERROR_PRINT( "  --> ERROR: gadget setup FAILED (stalling), setup returned %d\n", i );
			usb_set_index(dev, 0);
			usb_set( dev, (EP0_CLEAR_OPR|EP0_DATA_END|EP0_SEND_STALL), EP0_CSR_REG );	/*_ setupで失敗した場合Stallにする _*/
			
			dev->ep0state = WAIT_FOR_SETUP;
		}
	}
}


//DATA_STATE_NEED_ZLP
static void panasonic_ep0_in_zlp(struct panasonic_udc *dev, u32 csr)
{
	DEBUG_EP0( "%s: %x\n", __FUNCTION__, csr );
	
	/* c.f. Table 15-14 */
	usb_set( dev, (EP0_IN_PKT_RDY | EP0_DATA_END), EP0_CSR_REG );
	dev->ep0state = WAIT_FOR_SETUP;
}


//handle ep0 interrupt
void panasonic_udc_handle_ep0( struct panasonic_udc *dev, u32 intr )
{
	struct panasonic_ep *ep = &dev->ep[0];
	u32 csr;
	
	usb_set_index( dev, 0 );
	csr = usb_read( dev, EP0_CSR_REG );
	
	DEBUG_EP0( "%s: csr = %x\n", __FUNCTION__, csr );
	
	if( csr & EP0_DATA_END_CLR ){	/*_ DATA_END_CLRを消す _*/
		DEBUG_PRINT( "Clear DATA_END_CLR\n" );
		usb_clear( dev, EP0_DATA_END_CLR, EP0_CSR_REG );
	}
	
	if( csr & EP0_IPR_CLEAR ){	/*_ EP0_IPR_CLEARを消す _*/
		DEBUG_PRINT( "Clear EP0_IPR_CLEAR\n" );
		usb_clear( dev, EP0_IPR_CLEAR, EP0_CSR_REG );
	}
	
	/*
	 * For overview of what we should be doing see c.f. Chapter 18.1.2.4
	 * We will follow that outline here modified by our own global state
	 * indication which provides hints as to what we think should be
	 * happening..
	 */
	
	/*
	 * if SENT_STALL is set
	 *      - clear the SENT_STALL bit
	 */
	if( csr & EP0_SENT_STALL ){
		DEBUG_EP0( "%s: EP0_SENT_STALL is set: %x\n", __FUNCTION__, csr );
		usb_clear( dev, (EP0_SENT_STALL|EP0_SEND_STALL), EP0_CSR_REG );
		panasonic_udc_nuke( ep, -ECONNABORTED );
		dev->ep0state = WAIT_FOR_SETUP;
		return;
	}
	
	/*
	 * if a transfer is in progress && IN_PKT_RDY and OUT_PKT_RDY are clear
	 *      - fill EP0 FIFO
	 *      - if last packet
	 *      -       set IN_PKT_RDY | DATA_END
	 *      - else
	 *              set IN_PKT_RDY
	 */
	if( !(csr & (EP0_IN_PKT_RDY | EP0_OUT_PKT_RDY)) ){
		DEBUG_EP0( "%s: IN_PKT_RDY and OUT_PKT_RDY are clear\n", __FUNCTION__ );
		
		switch( dev->ep0state ){
			case DATA_STATE_XMIT:
				DEBUG_EP0( "continue with DATA_STATE_XMIT\n" );
				panasonic_ep0_in( dev, csr );
				return;
			case DATA_STATE_NEED_ZLP:
				DEBUG_EP0( "continue with DATA_STATE_NEED_ZLP\n" );
				panasonic_ep0_in_zlp( dev, csr );
				return;
			default:
				if(csr & ~(EP0_DATA_END_CLR | EP0_IPR_CLEAR)) {
					/* Stall? */
					DEBUG_EP0( "Odd state!! state = %s\n", STATE_NAMES(dev->ep0state) );
					dev->ep0state = WAIT_FOR_SETUP;
					/* panasonic_udc_nuke(ep, 0); */
				}
				break;
		}
	}
	
	/*
	 * if SETUP_END is set
	 *      - abort the last transfer
	 *      - set SERVICED_SETUP_END_BIT
	 */
	if( csr & EP0_SETUP_END ){
		DEBUG_EP0( "%s: EP0_SETUP_END is set: %x\n", __FUNCTION__, csr );
		usb_set( dev, EP0_CLR_SETUP_END, EP0_CSR_REG );
		
		panasonic_udc_nuke( ep, 0 );
		dev->ep0state = WAIT_FOR_SETUP;
	}
	
	/*
	 * if EP0_OUT_PKT_RDY is set
	 *      - read data packet from EP0 FIFO
	 *      - decode command
	 *      - if error
	 *              set SERVICED_OUT_PKT_RDY | DATA_END bits | SEND_STALL
	 *      - else
	 *              set SERVICED_OUT_PKT_RDY | DATA_END bits
	 */
	if( csr & EP0_OUT_PKT_RDY ){
		DEBUG_EP0( "%s: EP0_OUT_PKT_RDY is set: %x\n", __FUNCTION__, csr );
		if( csr & ( EP0_SETUP_TOKEN | EP0_SEND_STALL ) ){
			DEBUG_PRINT( "ep0_csr=0x%x. delete EP0_SEND_STALL\n", csr );	/*_ 次のセットアップトークンが始まったので、STALLを終わる  _*/
			usb_clear( dev, EP0_SEND_STALL, EP0_CSR_REG );
		}
		
		switch( dev->ep0state ){
			case WAIT_FOR_SETUP:
				DEBUG_EP0( "WAIT_FOR_SETUP\n" );
				panasonic_ep0_setup( dev, csr );
				break;
			
			case DATA_STATE_RECV:
				DEBUG_EP0( "DATA_STATE_RECV\n" );
				panasonic_ep0_out( dev, csr );
				break;
			
			default:
				/* send stall? */
				DEBUG_EP0( "strange state!! 2. send stall? state = %d\n", dev->ep0state );
				break;
		}
	}
}

void panasonic_udc_ep0_kick( struct panasonic_udc *dev, struct panasonic_ep *ep )
{
	u32 csr;
	
	usb_set_index( dev, 0 );
	csr = usb_read( dev, EP0_CSR_REG );
	
	DEBUG_EP0( "%s: %x\n", __FUNCTION__, csr );
	
	/* Clear "out packet ready" */
	usb_set( dev, EP0_CLEAR_OPR, EP0_CSR_REG );
	
	if( ep->is_in ){
		dev->ep0state = DATA_STATE_XMIT;
		panasonic_ep0_in( dev, csr );
	} else {
		dev->ep0state = DATA_STATE_RECV;
		panasonic_ep0_out( dev, csr );
	}
}

