/*
 * f_eantransport_usb3.c -- USB3.0 EA Native Transport function driver
 *
 * Copyright (C) 2015 Panasonic
 */

#include <linux/module.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/cdev.h>
#include <linux/ioctl.h>
#include <linux/uaccess.h>

#include "u_eantransport_usb3.h"

#define EANTRANSPORT_USB3_MAX_REQUEST_SIZE	(16 * 1024)		/* 16 KByte */

static char *eap_name2;
module_param(eap_name2, charp, S_IRUGO);
MODULE_PARM_DESC(eap_name2, "External Accessory Protocol Names");
const char *tmp_name2;

static unsigned int p_id2;
module_param(p_id2, uint, S_IRUGO);
MODULE_PARM_DESC(p_id2, "Protocol ID");

#if 0
struct f_eantransport_usb3_req_list {
	struct usb_request		*req;
	unsigned int			 pos;
	struct list_head		list;
};

struct f_eantransport_usb3 {
	struct usb_ep			*in_ep;
	struct usb_ep			*out_ep;
	struct usb_request		*eantransport_usb3_inreq;
	struct usb_request		*eantransport_usb3_outreq;

	wait_queue_head_t		read_queue;
	wait_queue_head_t		write_queue;
	bool					completed_in_req;
	struct list_head		completed_out_req;

	u8						eantransport_usb3_id;

	spinlock_t				spinlock;

	struct mutex			lock;

	struct usb_function		func;
	struct cdev				cdev;

	u8						cdev_open;

	volatile u8				read_esc;
	volatile u8				write_esc;
};

static inline struct f_eantransport_usb3 *func_to_eantransport_usb3(struct usb_function *f)
{
	return container_of(f, struct f_eantransport_usb3, func);
}
#endif

static dev_t 		g_eantransport_usb3_devno_2;
struct f_eantransport_usb3		*g_eantransport_usb3_2 = NULL;

static struct usb_interface_assoc_descriptor eantransport_usb3_iad_desc_2 = {
	.bLength =		sizeof eantransport_usb3_iad_desc_2,
	.bDescriptorType =	USB_DT_INTERFACE_ASSOCIATION,

	/* .bFirstInterface = DYNAMIC, */
	.bInterfaceCount	= 2,
	.bFunctionClass		= 0xFF,
	.bFunctionSubClass	= 0xF0,
	.bFunctionProtocol	= 0x00,
	.iFunction			= 0x00,
};

/* interface descriptor1: */
static struct usb_interface_descriptor eantransport_usb3_intf1_2 = {
	.bLength			= sizeof eantransport_usb3_intf1_2,
	.bDescriptorType	= USB_DT_INTERFACE,

	/* .bInterfaceNumber	= DYNAMIC */
	.bAlternateSetting	= 0x00,
	.bNumEndpoints		= 0,
	.bInterfaceClass	= 0xFF,		/* Vendor-specific						*/
	.bInterfaceSubClass	= 0xF0,		/* MFi Accessory						*/
	.bInterfaceProtocol	= 0x01,		/* External Accessory Native Transport	*/
	/* .iInterface		= DYNAMIC */
};

/* interface descriptor2: */
static struct usb_interface_descriptor eantransport_usb3_intf2_2 = {
	.bLength			= sizeof eantransport_usb3_intf2_2,
	.bDescriptorType	= USB_DT_INTERFACE,

	/* .bInterfaceNumber	= DYNAMIC */
	.bAlternateSetting	= 0x01,
	.bNumEndpoints		= 2,
	.bInterfaceClass	= 0xFF,		/* Vendor-specific						*/
	.bInterfaceSubClass	= 0xF0,		/* MFi Accessory						*/
	.bInterfaceProtocol	= 0x01,		/* External Accessory Native Transport	*/
	/* .iInterface		= DYNAMIC */
};

static struct usb_endpoint_descriptor fs_eantransport_usb3_ep_in_desc_2 = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_IN,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
};

static struct usb_endpoint_descriptor fs_eantransport_usb3_ep_out_desc_2 = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_OUT,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
};

static struct usb_descriptor_header *eantransport_usb3_fs_function_2[] = {
	(struct usb_descriptor_header *) &eantransport_usb3_iad_desc_2,
	/* EA Native Transport descriptors */
	(struct usb_descriptor_header *) &eantransport_usb3_intf1_2,
	(struct usb_descriptor_header *) &eantransport_usb3_intf2_2,
	(struct usb_descriptor_header *) &fs_eantransport_usb3_ep_in_desc_2,
	(struct usb_descriptor_header *) &fs_eantransport_usb3_ep_out_desc_2,
	NULL,
};

/* high speed support: */
static struct usb_endpoint_descriptor hs_eantransport_usb3_ep_in_desc_2 = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,

	.bEndpointAddress	= USB_DIR_IN,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(512),
};

static struct usb_endpoint_descriptor hs_eantransport_usb3_ep_out_desc_2 = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,

	.bEndpointAddress	= USB_DIR_OUT,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(512),
};

static struct usb_descriptor_header *eantransport_usb3_hs_function_2[] = {
	(struct usb_descriptor_header *) &eantransport_usb3_iad_desc_2,
	/* EA Native Transport descriptors */
	(struct usb_descriptor_header *) &eantransport_usb3_intf1_2,
	(struct usb_descriptor_header *) &eantransport_usb3_intf2_2,
	(struct usb_descriptor_header *) &hs_eantransport_usb3_ep_in_desc_2,
	(struct usb_descriptor_header *) &hs_eantransport_usb3_ep_out_desc_2,
	NULL,
};

/* string descriptors: */
#define STRING_EANTRANSPORT_USB3_IDX	0

static struct usb_string eantransport_usb3_string_defs_2[] = {
	[STRING_EANTRANSPORT_USB3_IDX].s = "com.baidu.CarLifeVehicleProtocol",/*TODO Dynamicに変更する*/
	{  } /* end of list */
};

static struct usb_gadget_strings eantransport_usb3_string_table_2 = {
	.language	= 0x0409,	/* en-us */
	.strings	= eantransport_usb3_string_defs_2,
};

static struct usb_gadget_strings *eantransport_usb3_strings_2[] = {
	&eantransport_usb3_string_table_2,
	NULL,
};

static int alternate_2;
static ssize_t alternate_show_2(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", alternate_2);
}
static ssize_t alternate_store_2(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t n)
{
	sscanf(buf, "%du", &alternate_2);
	return n;
}
//static DEVICE_ATTR(alternate_2, 0644, alternate_show_2, alternate_store_2);
static struct device_attribute dev_attr_alternate_2 = {
       .attr	= {
		.name = "alternate",
		.mode = 0644,
	},
	.show = alternate_show_2,
	.store = alternate_store_2,
};

static ssize_t protocol_id_show_2(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", p_id2);
}
static ssize_t protocol_id_store_2(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t n)
{
	sscanf(buf, "%du", &p_id2);
	return n;
}
static struct device_attribute dev_attr_protocol_id_2 = {
       .attr	= {
		.name = "protocol_id",
		.mode = 0644,
	},
	.show = protocol_id_show_2,
	.store = protocol_id_store_2,
};

static struct attribute *ean_attrs_2[] = {
	&dev_attr_alternate_2.attr,
	&dev_attr_protocol_id_2.attr,
	NULL,   /* need to NULL terminate the list of attributes */
};

static struct attribute_group ean_attr_group_2 = {
	.name = "ea_native_transport1",
	.attrs = ean_attrs_2,
};

/*-------------------------------------------------------------------------*/
/*                              Char Device                                */
static int
eantransport_usb3_open_2(struct inode *inode, struct file *fd)
{
	struct f_eantransport_usb3	*dev;
	unsigned long			flags;
	int						ret = -EBUSY;
	
	dev = container_of(inode->i_cdev, struct f_eantransport_usb3, cdev);

	spin_lock_irqsave(&dev->spinlock, flags);

	if (!dev->cdev_open) {
		dev->cdev_open = 1;
		fd->private_data = dev;
		ret = 0;
	}
	
	spin_unlock_irqrestore(&dev->spinlock, flags);
	
	return ret;
}

static int
eantransport_usb3_release_2(struct inode *inode, struct file *fd)
{
	struct f_eantransport_usb3	*dev = fd->private_data;
	unsigned long			flags;
	
	spin_lock_irqsave(&dev->spinlock, flags);
	dev->cdev_open = 0;
	fd->private_data = NULL;
	
	spin_unlock_irqrestore(&dev->spinlock, flags);
	
	return 0;
}

static void eantransport_usb3_out_complete_2(struct usb_ep *ep, struct usb_request *req)
{
	struct f_eantransport_usb3 *dev = (struct f_eantransport_usb3 *) ep->driver_data;
	struct f_eantransport_usb3_req_list *req_list;
	unsigned long flags;

	req_list = kzalloc(sizeof(*req_list), GFP_ATOMIC);
		if (!req_list)
			return;
	
	req_list->req = req;
	
	spin_lock_irqsave(&dev->spinlock, flags);
	list_add_tail(&req_list->list, &dev->completed_out_req);
	spin_unlock_irqrestore(&dev->spinlock, flags);

	wake_up_interruptible(&dev->read_queue);
}

static void eantransport_usb3_in_complete_2(struct usb_ep *ep, struct usb_request *req)
{
	struct f_eantransport_usb3 *dev = (struct f_eantransport_usb3 *) ep->driver_data;
	
	dev->completed_in_req = 1;
	wake_up_interruptible(&dev->write_queue);
}

static long eantransport_usb3_ioctl_2(struct file *fd, unsigned int cmd, unsigned long arg)
{
	struct f_eantransport_usb3			*dev = fd->private_data;
	long								ret = -EINVAL;

	/* UnBlocking */
	if (cmd == 0x01) {
		switch(arg){
		case 0:													/* read cancel */
			dev->read_esc = 1;
			wake_up_interruptible(&dev->read_queue);
			ret = 0;
			break;

		case 1:													/* write cancel */
			dev->write_esc = 1;
			wake_up_interruptible(&dev->write_queue);
			ret = 0;
			break;

		default:
			break;
		}
	}

	return ret; 
}

static ssize_t eantransport_usb3_read_2(struct file *fd, char __user *buf, size_t len, loff_t *ptr)
{
	struct f_eantransport_usb3			*dev = fd->private_data;
	struct f_eantransport_usb3_req_list	*list;
	struct usb_request				*req;
	unsigned long					flags;
	
	mutex_lock(&dev->lock);
	spin_lock_irqsave(&dev->spinlock, flags);

	while(1) {
		spin_unlock_irqrestore(&dev->spinlock, flags);
		mutex_unlock(&dev->lock);
		if (fd->f_flags & O_NONBLOCK)
			return -EAGAIN;

		if (wait_event_interruptible(dev->read_queue, (!list_empty(&dev->completed_out_req) || dev->read_esc))) {
			return -ERESTARTSYS;
		}

		if(dev->read_esc){
			dev->read_esc = 0;
			return -ECANCELED;
		}

		mutex_lock(&dev->lock);
		spin_lock_irqsave(&dev->spinlock, flags);
		
		/* 0バイトデータ受信要求の場合、破棄する */
		if(!list_empty(&dev->completed_out_req)){
			list = list_first_entry(&dev->completed_out_req,
                                struct f_eantransport_usb3_req_list, list);
			req = list->req;
			if(req->actual == 0){
				list_del(&list->list);
				kfree(list);
			}else{
				break;
			}
		}
	}
		
	/* pick the first one */
	list = list_first_entry(&dev->completed_out_req,
                                struct f_eantransport_usb3_req_list, list);
	req = list->req;
	len = min_t(unsigned int, len, req->actual);
		
	spin_unlock_irqrestore(&dev->spinlock, flags);
	
	if ((buf == NULL) && (len == 0)) {
		/* Return received message length */
		mutex_unlock(&dev->lock);
		return req->actual;
	}
		
	copy_to_user(buf, req->buf, len);
		
	spin_lock_irqsave(&dev->spinlock, flags);
	list_del(&list->list);
	kfree(list);
	spin_unlock_irqrestore(&dev->spinlock, flags);
		
	/* Next */
	req->length		= EANTRANSPORT_USB3_MAX_REQUEST_SIZE;
	req->complete	= eantransport_usb3_out_complete_2;
	req->context	= dev;

	if (usb_ep_queue(dev->out_ep, req, GFP_KERNEL)){
		mutex_unlock(&dev->lock);
		return -EIO;
	}
	
	mutex_unlock(&dev->lock);
	
	return len;
}

static ssize_t eantransport_usb3_write_2(struct file *fd, const char __user *buf, size_t len, loff_t *ptr)
{
	struct f_eantransport_usb3	*dev = fd->private_data;
	struct usb_request		*req = dev->eantransport_usb3_inreq;
	
	mutex_lock(&dev->lock);
	
	while (!dev->completed_in_req) {
		mutex_unlock(&dev->lock);
		if (fd->f_flags & O_NONBLOCK)
			return -EAGAIN;

		if (wait_event_interruptible(dev->write_queue, (dev->completed_in_req || dev->write_esc)))
			return -ERESTARTSYS;

		if(dev->write_esc){
			dev->write_esc = 0;
			return -ECANCELED;
		}

		mutex_lock(&dev->lock);
	}
	
	len = min_t(unsigned int, len, EANTRANSPORT_USB3_MAX_REQUEST_SIZE);
	copy_from_user(req->buf, buf, len);
	req->length		= len;
	req->complete	= eantransport_usb3_in_complete_2;
	req->context	= dev;

	dev->completed_in_req = 0;
	
	if (usb_ep_queue(dev->in_ep, req, GFP_KERNEL)){
		dev->completed_in_req = 1;
		mutex_unlock(&dev->lock);
		return -EIO;
	}
	
	mutex_unlock(&dev->lock);
	
	return len;
}

static unsigned int
eantransport_usb3_poll_2(struct file *fd, poll_table *wait)
{
	struct f_eantransport_usb3	*dev = fd->private_data;
	struct f_eantransport_usb3_req_list	*list;
	struct usb_request				*req;
	unsigned int			ret = 0;

	poll_wait(fd, &dev->read_queue, wait);
	poll_wait(fd, &dev->write_queue, wait);

	/* 0バイトの受信データは破棄する */
	while(!list_empty(&dev->completed_out_req)){
		list = list_first_entry(&dev->completed_out_req,
                            struct f_eantransport_usb3_req_list, list);
		req = list->req;

		if(req->actual == 0){
			list_del(&list->list);
			kfree(list);
		}else{
			ret |= POLLIN | POLLRDNORM;
			break;
		}
	}

	if (dev->completed_in_req){
		ret |= POLLOUT | POLLWRNORM;
	}

	return ret;
}

static const struct file_operations eantransport_usb3_io_operations_2 = {
		.owner			= THIS_MODULE,
		.open			= eantransport_usb3_open_2,
		.read			= eantransport_usb3_read_2,
		.write			= eantransport_usb3_write_2,
/*		.fsync			= eantransport_usb3_fsync,*/
		.poll			= eantransport_usb3_poll_2,
		.unlocked_ioctl	= eantransport_usb3_ioctl_2,
		.release		= eantransport_usb3_release_2,
/*		.llseek			= eantransport_usb3_llseek,*/
};

/*-------------------------------------------------------------------------*/
/*                                usb_function                             */

static int eantransport_usb3_set_alt_2(struct usb_function *f, unsigned intf, unsigned alt)
{
	struct f_eantransport_usb3 *eantransport_usb3	= func_to_eantransport_usb3(f);
	struct usb_composite_dev *cdev		= f->config->cdev;
	
	dev_info(&cdev->gadget->dev, "SET_INTERFACE. interface:%d alternate:%d\n", intf, alt);
	
	/* Control interface has altsetting 0 and 1 */
	if (intf == eantransport_usb3->eantransport_usb3_id) {
		if ((alt != 0) && (alt != 1))
			goto fail;

		if (eantransport_usb3->in_ep->driver_data) 
			usb_ep_disable(eantransport_usb3->in_ep);

		if (!(eantransport_usb3->in_ep->desc)) {
			if (config_ep_by_speed(cdev->gadget, f, eantransport_usb3->in_ep))
				goto fail;
		}
		usb_ep_enable(eantransport_usb3->in_ep);
		eantransport_usb3->in_ep->driver_data = eantransport_usb3;
		
		if (eantransport_usb3->out_ep->driver_data) 
			usb_ep_disable(eantransport_usb3->out_ep);

		if (!(eantransport_usb3->out_ep->desc)) {
			if (config_ep_by_speed(cdev->gadget, f, eantransport_usb3->out_ep))
				goto fail;
		}
		usb_ep_enable(eantransport_usb3->out_ep);
		eantransport_usb3->out_ep->driver_data = eantransport_usb3;
		
		eantransport_usb3->completed_in_req = 1;
		if (eantransport_usb3->eantransport_usb3_outreq) {
			eantransport_usb3->read_esc = 0;
			eantransport_usb3->write_esc = 0;
			eantransport_usb3->eantransport_usb3_outreq->length	= EANTRANSPORT_USB3_MAX_REQUEST_SIZE;
			eantransport_usb3->eantransport_usb3_outreq->complete	= eantransport_usb3_out_complete_2;
			eantransport_usb3->eantransport_usb3_outreq->context	= eantransport_usb3;
			usb_ep_queue(eantransport_usb3->out_ep, eantransport_usb3->eantransport_usb3_outreq, GFP_KERNEL);
		}
		
		alternate_2 = alt;
		sysfs_notify(&cdev->gadget->dev.kobj, NULL, "alternate_2");
		dev_info(&cdev->gadget->dev, "Notify alternate:%d to USER APL.\n", alt);
	} else
		goto fail;

	
	return 0;
fail:
	return -EINVAL;
}

static void eantransport_usb3_disable_2(struct usb_function *f)
{
	struct f_eantransport_usb3			*eantransport_usb3	= func_to_eantransport_usb3(f);
	struct f_eantransport_usb3_req_list	*list, *next;
	
	if (eantransport_usb3->in_ep->driver_data) {
		usb_ep_disable(eantransport_usb3->in_ep);
		eantransport_usb3->in_ep->driver_data = NULL;
		eantransport_usb3->in_ep->desc = NULL;
	}
	eantransport_usb3->completed_in_req = 0;
	
	if (eantransport_usb3->out_ep->driver_data) {
		usb_ep_disable(eantransport_usb3->out_ep);
		eantransport_usb3->out_ep->driver_data = NULL;
		eantransport_usb3->out_ep->desc = NULL;
	}

	list_for_each_entry_safe(list, next, &eantransport_usb3->completed_out_req, list) {
		list_del(&list->list);
		kfree(list);
	}

}
/*-------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------*/

static void eantransport_usb3_create_attr_2(struct usb_configuration *c)
{
	struct usb_composite_dev	*cdev			= c->cdev;
	if(cdev != NULL){
		dev_info(&cdev->gadget->dev, "Create sysfs group.\n");
		sysfs_create_group(&(cdev->gadget->dev.kobj), &ean_attr_group_2);
	}
}

static void eantransport_usb3_remove_attr_2(struct usb_configuration *c)
{
	struct usb_composite_dev	*cdev			= c->cdev;
	if(cdev != NULL){
		dev_info(&cdev->gadget->dev, "Remove sysfs group.\n");
		sysfs_remove_group(&(c->cdev->gadget->dev.kobj), &ean_attr_group_2);
	}
}


/* function driver setup/binding */
static int f_eantransport_usb3_bind_2(struct usb_configuration *c, struct usb_function *f)
{
	struct usb_composite_dev	*cdev			= c->cdev;
	struct f_eantransport_usb3		*eantransport_usb3	= func_to_eantransport_usb3(f);
	struct usb_string			*us;
	int							status;
	struct usb_ep				*ep;

	us = usb_gstrings_attach(cdev, eantransport_usb3_strings_2,
				ARRAY_SIZE(eantransport_usb3_string_defs_2));
	if (IS_ERR(us))
		return PTR_ERR(us);
	eantransport_usb3_intf1_2.iInterface = us[STRING_EANTRANSPORT_USB3_IDX].id;
	
	eantransport_usb3_intf2_2.iInterface = us[STRING_EANTRANSPORT_USB3_IDX].id;
	
	/* allocate instance-specific interface IDs */
	status = usb_interface_id(c, f);
	if (status < 0)
		goto fail;
	eantransport_usb3->eantransport_usb3_id			= status;
	eantransport_usb3_iad_desc_2.bFirstInterface	= status;
	eantransport_usb3_intf1_2.bInterfaceNumber		= status;
	
	/* 規格書：Table 32-2. Must be the same as the default interface */
	eantransport_usb3_intf2_2.bInterfaceNumber		= status;
	
	/* EndPoint名更新(EndPoint番号の変更) */
	//usb_ep_update_name(cdev->gadget, &fs_eantransport_usb3_ep_in_desc, &fs_eantransport_usb3_ep_out_desc, ep_in, ep_out);
	
	/* allocate instance-specific endpoints */
	status = -ENODEV;

	ep = usb_ep_autoconfig(cdev->gadget, &fs_eantransport_usb3_ep_out_desc_2);
	if (!ep)
		goto fail;
	eantransport_usb3->out_ep = ep;
	ep->driver_data = cdev;	/* claim */

	ep = usb_ep_autoconfig(cdev->gadget, &fs_eantransport_usb3_ep_in_desc_2);
	if (!ep)
		goto fail;
	eantransport_usb3->in_ep = ep;
	ep->driver_data = cdev;	/* claim */
	
	/* allocate notification request and buffer */
	eantransport_usb3->eantransport_usb3_inreq = usb_ep_alloc_request(eantransport_usb3->in_ep, GFP_KERNEL);
	if (!eantransport_usb3->eantransport_usb3_inreq)
		goto fail;
	eantransport_usb3->eantransport_usb3_inreq->buf = kmalloc(EANTRANSPORT_USB3_MAX_REQUEST_SIZE, GFP_KERNEL);
	if (!eantransport_usb3->eantransport_usb3_inreq->buf)
		goto fail;
	
	eantransport_usb3->eantransport_usb3_outreq = usb_ep_alloc_request(eantransport_usb3->out_ep, GFP_KERNEL);
	if (!eantransport_usb3->eantransport_usb3_outreq)
		goto fail;
	eantransport_usb3->eantransport_usb3_outreq->buf = kmalloc(EANTRANSPORT_USB3_MAX_REQUEST_SIZE, GFP_KERNEL);
	if (!eantransport_usb3->eantransport_usb3_outreq->buf)
		goto fail;

	
	hs_eantransport_usb3_ep_in_desc_2.bEndpointAddress		= fs_eantransport_usb3_ep_in_desc_2.bEndpointAddress;
	hs_eantransport_usb3_ep_out_desc_2.bEndpointAddress	= fs_eantransport_usb3_ep_out_desc_2.bEndpointAddress;

	status = usb_assign_descriptors(f, eantransport_usb3_fs_function_2, eantransport_usb3_hs_function_2,
			NULL);
	if (status)
		goto fail;

	mutex_init(&eantransport_usb3->lock);
	spin_lock_init(&eantransport_usb3->spinlock);
    init_waitqueue_head(&eantransport_usb3->write_queue);
    init_waitqueue_head(&eantransport_usb3->read_queue);
	INIT_LIST_HEAD(&eantransport_usb3->completed_out_req);
	eantransport_usb3->completed_in_req = 0;
	
	/*
	 * Register a character device as an interface to a user mode
	 * program that handles the printer specific functionality.
	 */
	status = alloc_chrdev_region(&g_eantransport_usb3_devno_2, 0, 1, "USB ea native transport_usb3 gadget 2");
	if(status)
		goto fail;
	
	cdev_init(&eantransport_usb3->cdev, &eantransport_usb3_io_operations_2);
	status = cdev_add(&eantransport_usb3->cdev, g_eantransport_usb3_devno_2, 1);
	if(status)
		goto fail;
	
	eantransport_usb3->cdev_open = 0;
	
	return 0;

fail:
	usb_free_all_descriptors(f);
	
	if (eantransport_usb3->eantransport_usb3_inreq != NULL) {
		kfree(eantransport_usb3->eantransport_usb3_inreq->buf);
		usb_ep_free_request(eantransport_usb3->in_ep, eantransport_usb3->eantransport_usb3_inreq);
	}
	
	if (eantransport_usb3->eantransport_usb3_outreq != NULL) {
		kfree(eantransport_usb3->eantransport_usb3_outreq->buf);
		usb_ep_free_request(eantransport_usb3->out_ep, eantransport_usb3->eantransport_usb3_outreq);
	}

	/* we might as well release our claims on endpoints */
	if (eantransport_usb3->in_ep)
		eantransport_usb3->in_ep->driver_data = NULL;
	if (eantransport_usb3->out_ep)
		eantransport_usb3->out_ep->driver_data = NULL;

	ERROR(cdev, "%s: can't bind, err %d\n", f->name, status);

	return status;
}


#if 0
CONFIGFS_ATTR_STRUCT(f_eantransport_usb3_opts);
#endif

#if 0 /**/
static inline struct f_eantransport_usb3_opts *to_f_eantransport_usb3_opts(struct config_item *item)
{
	return container_of(to_config_group(item), struct f_eantransport_usb3_opts,
			    func_inst.group);
}

static void eantransport_usb3_attr_release(struct config_item *item)
{
	struct f_eantransport_usb3_opts *opts = to_f_eantransport_usb3_opts(item);

	usb_put_function_instance(&opts->func_inst);
}

static struct configfs_item_operations eantransport_usb3_item_ops = {
	.release	= eantransport_usb3_attr_release,
};

static struct configfs_attribute *eantransport_usb3_attrs[] = {
	NULL,
};

static struct config_item_type eantransport_usb3_func_type = {
	.ct_item_ops	= &eantransport_usb3_item_ops,
	.ct_attrs		= eantransport_usb3_attrs,
	.ct_owner		= THIS_MODULE,
};


static void eantransport_usb3_free_inst(struct usb_function_instance *f)
{
	struct f_eantransport_usb3_opts *opts;

	opts = container_of(f, struct f_eantransport_usb3_opts, func_inst);

	kfree(opts);
}

static struct usb_function_instance *eantransport_usb3_alloc_inst(void)
{
	struct f_eantransport_usb3_opts *opts;

	opts = kzalloc(sizeof(*opts), GFP_KERNEL);
	if (!opts)
		return ERR_PTR(-ENOMEM);

	opts->func_inst.free_func_inst = eantransport_usb3_free_inst;
	
	config_group_init_type_name(&opts->func_inst.group, "", &eantransport_usb3_func_type);

	return &opts->func_inst;
}
#endif

static void eantransport_usb3_free_2(struct usb_function *f)
{
	struct f_eantransport_usb3 *eantransport_usb3;
	
	eantransport_usb3 = func_to_eantransport_usb3(f);
	kfree(eantransport_usb3);
}

static void f_eantransport_usb3_unbind_2(struct usb_configuration *c, struct usb_function *f)
{
	struct f_eantransport_usb3 *eantransport_usb3 = func_to_eantransport_usb3(f);

	DBG(c->cdev, "eantransport_usb3 unbind\n");

	usb_free_all_descriptors(f);

	/* disable/free request and end point */
	usb_ep_disable(eantransport_usb3->in_ep);
	usb_ep_dequeue(eantransport_usb3->in_ep, eantransport_usb3->eantransport_usb3_inreq);
	kfree(eantransport_usb3->eantransport_usb3_inreq->buf);
	usb_ep_free_request(eantransport_usb3->in_ep, eantransport_usb3->eantransport_usb3_inreq);
	
	usb_ep_disable(eantransport_usb3->out_ep);
	usb_ep_dequeue(eantransport_usb3->out_ep, eantransport_usb3->eantransport_usb3_outreq);
	kfree(eantransport_usb3->eantransport_usb3_outreq->buf);
	usb_ep_free_request(eantransport_usb3->out_ep, eantransport_usb3->eantransport_usb3_outreq);
	
	cdev_del( &eantransport_usb3->cdev );
	unregister_chrdev_region( g_eantransport_usb3_devno_2, 1 );
	
	/* Delete Attribute */
	eantransport_usb3_remove_attr_2(c);
}

#if 0	/**/
static struct usb_function *eantransport_usb3_alloc(struct usb_function_instance *fi)
{
	struct f_eantransport_usb3		*eantransport_usb3;

	/* allocate and initialize one new instance */
	eantransport_usb3 = kzalloc(sizeof(*eantransport_usb3), GFP_KERNEL);
	if (!eantransport_usb3)
		return ERR_PTR(-ENOMEM);

	
	eantransport_usb3->func.name			= "eantransport_usb3";
	eantransport_usb3->func.strings		= eantransport_usb3_strings;
	eantransport_usb3->func.bind			= f_eantransport_usb3_bind;
	eantransport_usb3->func.unbind		= f_eantransport_usb3_unbind;
	eantransport_usb3->func.set_alt		= eantransport_usb3_set_alt;
	eantransport_usb3->func.disable		= eantransport_usb3_disable;
	eantransport_usb3->func.free_func	= eantransport_usb3_free;

	return &eantransport_usb3->func;
}
#endif

static int eantransport_usb3_bind_config_2(struct usb_configuration *cfg)
{
	int res;

	if( p_id2 == 0 && eap_name2 == NULL){
		/* Do Nothing */
		return 0;
	}
	
	if(eap_name2 != NULL){
		tmp_name2 = kstrdup(eap_name2, GFP_KERNEL);
		eantransport_usb3_string_defs_2[STRING_EANTRANSPORT_USB3_IDX].s = tmp_name2;
	}
	
	/* allocate and initialize one new instance */
	g_eantransport_usb3_2 = kzalloc(sizeof(*g_eantransport_usb3_2), GFP_KERNEL);
	if (!g_eantransport_usb3_2)
		return -ENOMEM;
	
	g_eantransport_usb3_2->func.name		= "eantransport_usb3_2";
	g_eantransport_usb3_2->func.strings	= eantransport_usb3_strings_2;
	g_eantransport_usb3_2->func.bind		= f_eantransport_usb3_bind_2;
	g_eantransport_usb3_2->func.unbind	= f_eantransport_usb3_unbind_2;
	g_eantransport_usb3_2->func.set_alt	= eantransport_usb3_set_alt_2;
	g_eantransport_usb3_2->func.disable	= eantransport_usb3_disable_2;
	g_eantransport_usb3_2->func.free_func	= eantransport_usb3_free_2;
	
	res = usb_add_function(cfg, &g_eantransport_usb3_2->func);
	if (res < 0)
		kfree(g_eantransport_usb3_2);
	
	/* Create attribute. */
	eantransport_usb3_create_attr_2(cfg);
	
	return res;
}

static void eantransport_usb3_unbind_config_2(struct usb_configuration *cfg)
{
	DBG(cfg->cdev, "eantransport_usb3 unbind\n");
	
	if( p_id2 == 0 && tmp_name2 == NULL){	/* Do Nothing */
		return;
	}
	
	kfree(g_eantransport_usb3_2);
	g_eantransport_usb3_2 = NULL;
	if(tmp_name2){
		kfree(tmp_name2);
		tmp_name2 = NULL;
	}
	p_id2 = 0;
}

#if 0	/**/
DECLARE_USB_FUNCTION_INIT(eantransport_usb3, eantransport_usb3_alloc_inst, eantransport_usb3_alloc);
#endif
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Panasonic.");
