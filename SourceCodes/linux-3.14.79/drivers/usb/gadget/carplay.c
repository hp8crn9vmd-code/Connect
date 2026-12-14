/*
 * carplay.c -- CARPLAY gadget driver
 *
 * Copyright (C) 2015 Panasonic
 *
 *  Vendor + NCM
 */

/* #define DEBUG */
/* #define VERBOSE_DEBUG */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/usb/composite.h>

#include "u_ether.h"
#include "u_ncm.h"

#define DRIVER_DESC		"CarPlay Gadget"/*TODO:確衦*/

/*-------------------------------------------------------------------------*/

#define DRIVER_VENDOR_NUM		0x0525	/*  *//*TODO:確衦*/
#define DRIVER_PRODUCT_NUM		0xa4a1	/*  *//*TODO:確衦*/

/*-------------------------------------------------------------------------*/
USB_GADGET_COMPOSITE_OPTIONS();

USB_ETHERNET_MODULE_PARAMETERS();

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
	[USB_GADGET_MANUFACTURER_IDX].s = "Panasonic Corporation",/*TODO:確衦*/
	[USB_GADGET_PRODUCT_IDX].s = "DVD Reciever",/*TODO:確衦*/
	[USB_GADGET_SERIAL_IDX].s = "10",/*TODO:確衦*/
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

static struct usb_function_instance *f_ncm_inst;
static struct usb_function *f_ncm;
static struct usb_function_instance *f_iap2_inst;
static struct usb_function *f_iap2;

/*-------------------------------------------------------------------------*/

static int __init carplay_do_config(struct usb_configuration *c)
{
	int status;

	/* FIXME alloc iConfiguration string, set it in c->strings */

	if (gadget_is_otg(c->cdev->gadget)) {
		c->descriptors = otg_desc;
		c->bmAttributes |= USB_CONFIG_ATT_WAKEUP;
	}

	f_iap2 = usb_get_function(f_iap2_inst);
	if (IS_ERR(f_iap2)) {
		status = PTR_ERR(f_iap2);
		return status;
	}

	status = usb_add_function(c, f_iap2);
	if (status < 0)
		goto err_func_iap2;

	f_ncm = usb_get_function(f_ncm_inst);
	if (IS_ERR(f_ncm)) {
		status = PTR_ERR(f_ncm);
		return status;
	}

	status = usb_add_function(c, f_ncm);
	if (status < 0)
		goto err_func_ncm;

	return 0;
err_func_ncm:
	usb_put_function(f_ncm);
err_func_iap2:
	usb_put_function(f_iap2);
	return status;
}

static struct usb_configuration carplay_config_driver = {
	/* .label = f(hardware) */
	.label			= "iAP2",/*TODO:確衦*/
	.bConfigurationValue	= 1,
	/* .iConfiguration = DYNAMIC */
	.bmAttributes		= USB_CONFIG_ATT_SELFPOWER,
};

/*-------------------------------------------------------------------------*/

static int __init carplay_bind(struct usb_composite_dev *cdev)
{
	struct usb_gadget	*gadget = cdev->gadget;
	struct f_ncm_opts	*ncm_opts;
	int			status;

	f_iap2_inst = usb_get_function_instance("iap2");
	if (IS_ERR(f_iap2_inst))
		return PTR_ERR(f_iap2_inst);
	
	f_ncm_inst = usb_get_function_instance("ncm");
	if (IS_ERR(f_ncm_inst)){
		status = PTR_ERR(f_ncm_inst);
		goto fail;
	}
	
	ncm_opts = container_of(f_ncm_inst, struct f_ncm_opts, func_inst);

	gether_set_qmult(ncm_opts->net, qmult);
	if (!gether_set_host_addr(ncm_opts->net, host_addr))
		pr_info("using host ethernet address: %s", host_addr);
	if (!gether_set_dev_addr(ncm_opts->net, dev_addr))
		pr_info("using self ethernet address: %s", dev_addr);

	/* Allocate string descriptor numbers ... note that string
	 * contents can be overridden by the composite_dev glue.
	 */

	status = usb_string_ids_tab(cdev, strings_dev);
	if (status < 0)
		goto fail0;
	device_desc.iManufacturer = strings_dev[USB_GADGET_MANUFACTURER_IDX].id;
	device_desc.iProduct = strings_dev[USB_GADGET_PRODUCT_IDX].id;
	device_desc.iSerialNumber = strings_dev[USB_GADGET_SERIAL_IDX].id;
	
	status = usb_add_config(cdev, &carplay_config_driver,
				carplay_do_config);
	if (status < 0)
		goto fail0;

	usb_composite_overwrite_options(cdev, &coverwrite);
	dev_info(&gadget->dev, "%s\n", DRIVER_DESC);

	return 0;

fail0:
	usb_put_function_instance(f_ncm_inst);
fail:
	usb_put_function_instance(f_iap2_inst);
	return status;
}

static int __exit carplay_unbind(struct usb_composite_dev *cdev)
{
	if (!IS_ERR_OR_NULL(f_iap2))
		usb_put_function(f_iap2);
	if (!IS_ERR_OR_NULL(f_iap2_inst))
		usb_put_function_instance(f_iap2_inst);
	
	if (!IS_ERR_OR_NULL(f_ncm))
		usb_put_function(f_ncm);
	if (!IS_ERR_OR_NULL(f_ncm_inst))
		usb_put_function_instance(f_ncm_inst);
	
	return 0;
}

static __refdata struct usb_composite_driver carplay_driver = {
	.name		= "g_carplay",
	.dev		= &device_desc,
	.strings	= dev_strings,
	.max_speed	= USB_SPEED_HIGH,
	.bind		= carplay_bind,
	.unbind		= __exit_p(carplay_unbind),
};

MODULE_DESCRIPTION(DRIVER_DESC);
MODULE_AUTHOR("Panasonic.");/*TODO:確衦*/
MODULE_LICENSE("GPL");

static int __init init(void)
{
	return usb_composite_probe(&carplay_driver);
}
module_init(init);

static void __exit cleanup(void)
{
	usb_composite_unregister(&carplay_driver);
}
module_exit(cleanup);
