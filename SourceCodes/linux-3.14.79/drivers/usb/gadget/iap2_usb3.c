/*
 * iap2_usb3.c -- USB 3.0 IAP2 gadget driver
 *
 * Copyright (C) 2016 Panasonic
 *
 *  Vendor + AUDIO 2.0
 *
 */

/* #define DEBUG */
/* #define VERBOSE_DEBUG */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/usb/composite.h>

#include "f_uac2_usb3.c"
#include "f_eantransport_usb3.c"
#include "f_eantransport_usb3_2.c"

#define DRIVER_DESC		"iAP2_USB3 Gadget"/*TODO:*/

/*-------------------------------------------------------------------------*/

#define DRIVER_VENDOR_NUM		0x0525	/*  *//*TODO:*/
#define DRIVER_PRODUCT_NUM		0xa4a1	/*  *//*TODO:*/

/*-------------------------------------------------------------------------*/
USB_GADGET_COMPOSITE_OPTIONS();

static struct usb_device_descriptor device_desc = {
	.bLength =		sizeof device_desc,
	.bDescriptorType =	USB_DT_DEVICE,

	.bcdUSB =		cpu_to_le16 (0x0200),

	.bDeviceClass =		0,
	.bDeviceSubClass =	0,
	.bDeviceProtocol =	0,
	/* .bMaxPacketSize0 = f(hardware) */

	/* Vendor and product id defaults change according to what configs
	 * we support.  (As does bNumConfigurations.)  These values can
	 * also be overridden by module parameters.
	 */
	.idVendor =		cpu_to_le16 (DRIVER_VENDOR_NUM),
	.idProduct =		cpu_to_le16 (DRIVER_PRODUCT_NUM),
	/* .bcdDevice = f(hardware) */
	/* .iManufacturer = DYNAMIC */
	/* .iProduct = DYNAMIC */
	/* NO SERIAL NUMBER */
	.bNumConfigurations =	1,
};

static struct usb_otg_descriptor otg_descriptor = {
	.bLength =		sizeof otg_descriptor,
	.bDescriptorType =	USB_DT_OTG,

	/* REVISIT SRP-only hardware is possible, although
	 * it would not be called "OTG" ...
	 */
	.bmAttributes =		USB_OTG_SRP | USB_OTG_HNP,
};

static const struct usb_descriptor_header *otg_desc[] = {
	(struct usb_descriptor_header *) &otg_descriptor,
	NULL,
};

/* string IDs are assigned dynamically */
static struct usb_string strings_dev[] = {
	[USB_GADGET_MANUFACTURER_IDX].s = "Panasonic Corporation",/*TODO:*/
	[USB_GADGET_PRODUCT_IDX].s = "DVD Reciever",/*TODO:*/
	[USB_GADGET_SERIAL_IDX].s = "10",/*TODO:*/
	{  } /* end of list */
};

static struct usb_gadget_strings stringtab_dev = {
	.language	= 0x0409,	/* en-us */
	.strings	= strings_dev,
};

static struct usb_gadget_strings *dev_strings[] = {
	&stringtab_dev,
	NULL,
};

static struct usb_function_instance *f_iap2_usb3_inst;
static struct usb_function *f_iap2_usb3;

/*-------------------------------------------------------------------------*/

static int __init iap2_usb3_do_config(struct usb_configuration *c)
{
	int status;

	/* FIXME alloc iConfiguration string, set it in c->strings */

	if (gadget_is_otg(c->cdev->gadget)) {
		c->descriptors = otg_desc;
		c->bmAttributes |= USB_CONFIG_ATT_WAKEUP;
	}

	f_iap2_usb3 = usb_get_function(f_iap2_usb3_inst);
	if (IS_ERR(f_iap2_usb3)) {
		status = PTR_ERR(f_iap2_usb3);
		return status;
	}

	status = usb_add_function(c, f_iap2_usb3);
	if (status < 0)
		goto err_func_iap2_usb3;

	audio_bind_config(c);

	/* EA Native Transport */
	eantransport_usb3_bind_config(c);

	eantransport_usb3_bind_config_2(c);

	return 0;

err_func_iap2_usb3:
	usb_put_function(f_iap2_usb3);
	return status;
}

static struct usb_configuration iap2_usb3_config_driver = {
	/* .label = f(hardware) */
	.label			= "iAP2_USB3",/*TODO:*/
	.bConfigurationValue	= 1,
	/* .iConfiguration = DYNAMIC */
	.bmAttributes		= USB_CONFIG_ATT_SELFPOWER,
	.unbind			= uac2_unbind_config,
};

/*-------------------------------------------------------------------------*/

static int __init iap2_usb3_bind(struct usb_composite_dev *cdev)
{
	struct usb_gadget	*gadget = cdev->gadget;
	int			status;

	f_iap2_usb3_inst = usb_get_function_instance("iap2_usb3");
	if (IS_ERR(f_iap2_usb3_inst))
		return PTR_ERR(f_iap2_usb3_inst);
	
	/* Allocate string descriptor numbers ... note that string
	 * contents can be overridden by the composite_dev glue.
	 */

	status = usb_string_ids_tab(cdev, strings_dev);
	if (status < 0)
		goto fail0;
	device_desc.iManufacturer = strings_dev[USB_GADGET_MANUFACTURER_IDX].id;
	device_desc.iProduct = strings_dev[USB_GADGET_PRODUCT_IDX].id;
	device_desc.iSerialNumber = strings_dev[USB_GADGET_SERIAL_IDX].id;
	
	status = usb_add_config(cdev, &iap2_usb3_config_driver,
				iap2_usb3_do_config);
	if (status < 0)
		goto fail0;

	usb_composite_overwrite_options(cdev, &coverwrite);
	dev_info(&gadget->dev, "%s\n", DRIVER_DESC);

	return 0;

fail0:
	usb_put_function_instance(f_iap2_usb3_inst);
	return status;
}

static int __exit iap2_usb3_unbind(struct usb_composite_dev *cdev)
{
	/* EA Native Transport */
	eantransport_usb3_unbind_config(cdev->config);
	
	eantransport_usb3_unbind_config_2(cdev->config);
	
	if (!IS_ERR_OR_NULL(f_iap2_usb3))
		usb_put_function(f_iap2_usb3);
	if (!IS_ERR_OR_NULL(f_iap2_usb3_inst))
		usb_put_function_instance(f_iap2_usb3_inst);

	return 0;
}

static __refdata struct usb_composite_driver iap2_usb3_driver = {
	.name		= "g_iap2_usb3",
	.dev		= &device_desc,
	.strings	= dev_strings,
	.max_speed	= USB_SPEED_HIGH,
	.bind		= iap2_usb3_bind,
	.unbind		= __exit_p(iap2_usb3_unbind),
};

MODULE_DESCRIPTION(DRIVER_DESC);
MODULE_AUTHOR("Panasonic.");/*TODO:*/
MODULE_LICENSE("GPL");

static int __init init(void)
{
	return usb_composite_probe(&iap2_usb3_driver);
}
module_init(init);

static void __exit cleanup(void)
{
	usb_composite_unregister(&iap2_usb3_driver);
}
module_exit(cleanup);
