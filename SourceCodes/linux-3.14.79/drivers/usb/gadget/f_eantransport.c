/*
 * f_eantransport.c -- USB EA Native Transport function driver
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

#include "u_eantransport.h"

#define EANTRANSPORT_MAX_REQUEST_SIZE	(16 * 1024)		/* 16 KByte */

static char *eap_name1;
module_param(eap_name1, charp, S_IRUGO);
MODULE_PARM_DESC(eap_name1, "External Accessory Protocol Names");
const char *tmp_name1;

static unsigned int p_id1;
module_param(p_id1, uint, S_IRUGO);
MODULE_PARM_DESC(p_id1, "Protocol ID");

#if 0
struct f_eantransport_req_list {
	struct usb_request		*req;
	unsigned int			 pos;
	struct list_head		list;
};

struct f_eantransport {
	struct usb_ep			*in_ep;
	struct usb_ep			*out_ep;
	struct usb_request		*eantransport_inreq;
	struct usb_request		*eantransport_outreq;

	wait_queue_head_t		read_queue;
	wait_queue_head_t		write_queue;
	bool					completed_in_req;
	struct list_head		completed_out_req;

	u8						eantransport_id;

	spinlock_t				spinlock;

	struct mutex			lock;

	struct usb_function		func;
	struct cdev				cdev;

	u8						cdev_open;

	volatile u8				read_esc;
	volatile u8				write_esc;
};

static inline struct f_eantransport *func_to_eantransport(struct usb_function *f)
{
	return container_of(f, struct f_eantransport, func);
}
#endif

static dev_t 		g_eantransport_devno;
struct f_eantransport		*g_eantransport = NULL;

static struct usb_interface_assoc_descriptor eantransport_iad_desc = {
	.bLength =		sizeof eantransport_iad_desc,
	.bDescriptorType =	USB_DT_INTERFACE_ASSOCIATION,

	/* .bFirstInterface = DYNAMIC, */
	.bInterfaceCount	= 2,
	.bFunctionClass		= 0xFF,
	.bFunctionSubClass	= 0xF0,
	.bFunctionProtocol	= 0x00,
	.iFunction			= 0x00,
};

/* interface descriptor1: */
static struct usb_interface_descriptor eantransport_intf1 = {
	.bLength			= sizeof eantransport_intf1,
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
static struct usb_interface_descriptor eantransport_intf2 = {
	.bLength			= sizeof eantransport_intf2,
	.bDescriptorType	= USB_DT_INTERFACE,

	/* .bInterfaceNumber	= DYNAMIC */
	.bAlternateSetting	= 0x01,
	.bNumEndpoints		= 2,
	.bInterfaceClass	= 0xFF,		/* Vendor-specific						*/
	.bInterfaceSubClass	= 0xF0,		/* MFi Accessory						*/
	.bInterfaceProtocol	= 0x01,		/* External Accessory Native Transport	*/
	/* .iInterface		= DYNAMIC */
};

static struct usb_endpoint_descriptor fs_eantransport_ep_in_desc = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_IN,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
};

static struct usb_endpoint_descriptor fs_eantransport_ep_out_desc = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,
	.bEndpointAddress	= USB_DIR_OUT,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
};

static struct usb_descriptor_header *eantransport_fs_function[] = {
	(struct usb_descriptor_header *) &eantransport_iad_desc,
	/* EA Native Transport descriptors */
	(struct usb_descriptor_header *) &eantransport_intf1,
	(struct usb_descriptor_header *) &eantransport_intf2,
	(struct usb_descriptor_header *) &fs_eantransport_ep_in_desc,
	(struct usb_descriptor_header *) &fs_eantransport_ep_out_desc,
	NULL,
};

/* high speed support: */
static struct usb_endpoint_descriptor hs_eantransport_ep_in_desc = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,

	.bEndpointAddress	= USB_DIR_IN,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(512),
};

static struct usb_endpoint_descriptor hs_eantransport_ep_out_desc = {
	.bLength			= USB_DT_ENDPOINT_SIZE,
	.bDescriptorType	= USB_DT_ENDPOINT,

	.bEndpointAddress	= USB_DIR_OUT,
	.bmAttributes		= USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize		= cpu_to_le16(512),
};

static struct usb_descriptor_header *eantransport_hs_function[] = {
	(struct usb_descriptor_header *) &eantransport_iad_desc,
	/* EA Native Transport descriptors */
	(struct usb_descriptor_header *) &eantransport_intf1,
	(struct usb_descriptor_header *) &eantransport_intf2,
	(struct usb_descriptor_header *) &hs_eantransport_ep_in_desc,
	(struct usb_descriptor_header *) &hs_eantransport_ep_out_desc,
	NULL,
};

/* string descriptors: */
#define STRING_EANTRANSPORT_IDX	0

static struct usb_string eantransport_string_defs[] = {
	[STRING_EANTRANSPORT_IDX].s = NULL,
	{  } /* end of list */
};

static struct usb_gadget_strings eantransport_string_table = {
	.language	= 0x0409,	/* en-us */
	.strings	= eantransport_string_defs,
};

static struct usb_gadget_strings *eantransport_strings[] = {
	&eantransport_string_table,
	NULL,
};

static int alternate;
static ssize_t alternate_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", alternate);
}
static ssize_t alternate_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t n)
{
	sscanf(buf, "%du", &alternate);
	return n;
}
static DEVICE_ATTR(alternate, 0644, alternate_show, alternate_store);

static ssize_t protocol_id_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", p_id1);
}
static ssize_t protocol_id_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t n)
{
	sscanf(buf, "%du", &p_id1);
	return n;
}
static DEVICE_ATTR(protocol_id, 0644, protocol_id_show, protocol_id_store);

static struct attribute *ean_attrs[] = {
	&dev_attr_alternate.attr,
	&dev_attr_protocol_id.attr,
	NULL,   /* need to NULL terminate the list of attributes */
};

static struct attribute_group ean_attr_group = {
	.name = "ea_native_transport0",
	.attrs = ean_attrs,
};

/*-------------------------------------------------------------------------*/
/*                              Char Device                                */
static int
eantransport_open(struct inode *inode, struct file *fd)
{
	struct f_eantransport	*dev;
	unsigned long			flags;
	int						ret = -EBUSY;
	
	dev = container_of(inode->i_cdev, struct f_eantransport, cdev);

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
eantransport_release(struct inode *inode, struct file *fd)
{
	struct f_eantransport	*dev = fd->private_data;
	unsigned long			flags;
	
	spin_lock_irqsave(&dev->spinlock, flags);
	dev->cdev_open = 0;
	fd->private_data = NULL;
	
	spin_unlock_irqrestore(&dev->spinlock, flags);
	
	return 0;
}

static void eantransport_out_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct f_eantransport *dev = (struct f_eantransport *) ep->driver_data;
	struct f_eantransport_req_list *req_list;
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

static void eantransport_in_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct f_eantransport *dev = (struct f_eantransport *) ep->driver_data;
	
	dev->completed_in_req = 1;
	wake_up_interruptible(&dev->write_queue);
}

static long eantransport_ioctl(struct file *fd, unsigned int cmd, unsigned long arg)
{
	struct f_eantransport			*dev = fd->private_data;
	long							ret = -EINVAL;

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

static ssize_t eantransport_read(struct file *fd, char __user *buf, size_t len, loff_t *ptr)
{
	struct f_eantransport			*dev = fd->private_data;
	struct f_eantransport_req_list	*list;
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
                                struct f_eantransport_req_list, list);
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
                                struct f_eantransport_req_list, list);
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
	req->length		= EANTRANSPORT_MAX_REQUEST_SIZE;
	req->complete	= eantransport_out_complete;
	req->context	= dev;

	if (usb_ep_queue(dev->out_ep, req, GFP_KERNEL)){
		mutex_unlock(&dev->lock);
		return -EIO;
	}
	
	mutex_unlock(&dev->lock);
	
	return len;
}

static ssize_t eantransport_write(struct file *fd, const char __user *buf, size_t len, loff_t *ptr)
{
	struct f_eantransport	*dev = fd->private_data;
	struct usb_request		*req = dev->eantransport_inreq;
	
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
	
	len = min_t(unsigned int, len, EANTRANSPORT_MAX_REQUEST_SIZE);
	copy_from_user(req->buf, buf, len);
	req->length		= len;
	req->complete	= eantransport_in_complete;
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
eantransport_poll(struct file *fd, poll_table *wait)
{
	struct f_eantransport	*dev = fd->private_data;
	struct f_eantransport_req_list	*list;
	struct usb_request				*req;
	unsigned int			ret = 0;

	poll_wait(fd, &dev->read_queue, wait);
	poll_wait(fd, &dev->write_queue, wait);

	/* 0バイトの受信データは破棄する */
	while(!list_empty(&dev->completed_out_req)){
		list = list_first_entry(&dev->completed_out_req,
                            struct f_eantransport_req_list, list);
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

static const struct file_operations eantransport_io_operations = {
		.owner			= THIS_MODULE,
		.open			= eantransport_open,
		.read			= eantransport_read,
		.write			= eantransport_write,
/*		.fsync			= eantransport_fsync,*/
		.poll			= eantransport_poll,
		.unlocked_ioctl	= eantransport_ioctl,
		.release		= eantransport_release,
/*		.llseek			= eantransport_llseek,*/
};

/*-------------------------------------------------------------------------*/
/*                                usb_function                             */

static int eantransport_set_alt(struct usb_function *f, unsigned intf, unsigned alt)
{
	struct f_eantransport *eantransport	= func_to_eantransport(f);
	struct usb_composite_dev *cdev		= f->config->cdev;
	
	dev_info(&cdev->gadget->dev, "SET_INTERFACE. interface:%d alternate:%d\n", intf, alt);
	
	/* Control interface has altsetting 0 and 1 */
	if (intf == eantransport->eantransport_id) {
		if ((alt != 0) && (alt != 1))
			goto fail;

		if (eantransport->in_ep->driver_data) 
			usb_ep_disable(eantransport->in_ep);

		if (!(eantransport->in_ep->desc)) {
			if (config_ep_by_speed(cdev->gadget, f, eantransport->in_ep))
				goto fail;
		}
		usb_ep_enable(eantransport->in_ep);
		eantransport->in_ep->driver_data = eantransport;
		
		if (eantransport->out_ep->driver_data) 
			usb_ep_disable(eantransport->out_ep);

		if (!(eantransport->out_ep->desc)) {
			if (config_ep_by_speed(cdev->gadget, f, eantransport->out_ep))
				goto fail;
		}
		usb_ep_enable(eantransport->out_ep);
		eantransport->out_ep->driver_data = eantransport;
		
		eantransport->completed_in_req = 1;
		if (eantransport->eantransport_outreq) {
			eantransport->read_esc = 0;
			eantransport->write_esc = 0;
			eantransport->eantransport_outreq->length	= EANTRANSPORT_MAX_REQUEST_SIZE;
			eantransport->eantransport_outreq->complete	= eantransport_out_complete;
			eantransport->eantransport_outreq->context	= eantransport;
			usb_ep_queue(eantransport->out_ep, eantransport->eantransport_outreq, GFP_KERNEL);
		}
		
		alternate = alt;
		sysfs_notify(&cdev->gadget->dev.kobj, NULL, "alternate");
		dev_info(&cdev->gadget->dev, "Notify alternate:%d to USER APL.\n", alt);
	} else
		goto fail;

	
	return 0;
fail:
	return -EINVAL;
}

static void eantransport_disable(struct usb_function *f)
{
	struct f_eantransport			*eantransport	= func_to_eantransport(f);
	struct f_eantransport_req_list	*list, *next;
	
	if (eantransport->in_ep->driver_data) {
		usb_ep_disable(eantransport->in_ep);
		eantransport->in_ep->driver_data = NULL;
		eantransport->in_ep->desc = NULL;
	}
	eantransport->completed_in_req = 0;
	
	if (eantransport->out_ep->driver_data) {
		usb_ep_disable(eantransport->out_ep);
		eantransport->out_ep->driver_data = NULL;
		eantransport->out_ep->desc = NULL;
	}

	list_for_each_entry_safe(list, next, &eantransport->completed_out_req, list) {
		list_del(&list->list);
		kfree(list);
	}

}
/*-------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------*/

static void eantransport_create_attr(struct usb_configuration *c)
{
	struct usb_composite_dev	*cdev			= c->cdev;
	if(cdev != NULL){
		dev_info(&cdev->gadget->dev, "Create sysfs group.\n");
		sysfs_create_group(&(cdev->gadget->dev.kobj), &ean_attr_group);
	}
}

static void eantransport_remove_attr(struct usb_configuration *c)
{
	struct usb_composite_dev	*cdev			= c->cdev;
	if(cdev != NULL){
		dev_info(&cdev->gadget->dev, "Remove sysfs group.\n");
		sysfs_remove_group(&(c->cdev->gadget->dev.kobj), &ean_attr_group);
	}
}


/* function driver setup/binding */
static int f_eantransport_bind(struct usb_configuration *c, struct usb_function *f)
{
	struct usb_composite_dev	*cdev			= c->cdev;
	struct f_eantransport		*eantransport	= func_to_eantransport(f);
	struct usb_string			*us;
	int							status;
	struct usb_ep				*ep;

	us = usb_gstrings_attach(cdev, eantransport_strings,
				ARRAY_SIZE(eantransport_string_defs));
	if (IS_ERR(us))
		return PTR_ERR(us);
	eantransport_intf1.iInterface = us[STRING_EANTRANSPORT_IDX].id;
	
	eantransport_intf2.iInterface = us[STRING_EANTRANSPORT_IDX].id;
	
	/* allocate instance-specific interface IDs */
	status = usb_interface_id(c, f);
	if (status < 0)
		goto fail;
	eantransport->eantransport_id			= status;
	eantransport_iad_desc.bFirstInterface	= status;
	eantransport_intf1.bInterfaceNumber		= status;
	
	/* 規格書：Table 32-2. Must be the same as the default interface */
	eantransport_intf2.bInterfaceNumber		= status;
	
	/* EndPoint名更新(EndPoint番号の変更) */
	//usb_ep_update_name(cdev->gadget, &fs_eantransport_ep_in_desc, &fs_eantransport_ep_out_desc, ep_in, ep_out);
	
	/* allocate instance-specific endpoints */
	status = -ENODEV;
	ep = usb_ep_autoconfig(cdev->gadget, &fs_eantransport_ep_in_desc);
	if (!ep)
		goto fail;
	eantransport->in_ep = ep;
	ep->driver_data = cdev;	/* claim */

	ep = usb_ep_autoconfig(cdev->gadget, &fs_eantransport_ep_out_desc);
	if (!ep)
		goto fail;
	eantransport->out_ep = ep;
	ep->driver_data = cdev;	/* claim */

	/* allocate notification request and buffer */
	eantransport->eantransport_inreq = usb_ep_alloc_request(eantransport->in_ep, GFP_KERNEL);
	if (!eantransport->eantransport_inreq)
		goto fail;
	eantransport->eantransport_inreq->buf = kmalloc(EANTRANSPORT_MAX_REQUEST_SIZE, GFP_KERNEL);
	if (!eantransport->eantransport_inreq->buf)
		goto fail;
	
	eantransport->eantransport_outreq = usb_ep_alloc_request(eantransport->out_ep, GFP_KERNEL);
	if (!eantransport->eantransport_outreq)
		goto fail;
	eantransport->eantransport_outreq->buf = kmalloc(EANTRANSPORT_MAX_REQUEST_SIZE, GFP_KERNEL);
	if (!eantransport->eantransport_outreq->buf)
		goto fail;

	
	hs_eantransport_ep_in_desc.bEndpointAddress		= fs_eantransport_ep_in_desc.bEndpointAddress;
	hs_eantransport_ep_out_desc.bEndpointAddress	= fs_eantransport_ep_out_desc.bEndpointAddress;

	status = usb_assign_descriptors(f, eantransport_fs_function, eantransport_hs_function,
			NULL);
	if (status)
		goto fail;

	mutex_init(&eantransport->lock);
	spin_lock_init(&eantransport->spinlock);
    init_waitqueue_head(&eantransport->write_queue);
    init_waitqueue_head(&eantransport->read_queue);
	INIT_LIST_HEAD(&eantransport->completed_out_req);
	eantransport->completed_in_req = 0;
	
	/*
	 * Register a character device as an interface to a user mode
	 * program that handles the printer specific functionality.
	 */
	status = alloc_chrdev_region(&g_eantransport_devno, 0, 1, "USB ea native transport gadget");
	if(status)
		goto fail;
	
	cdev_init(&eantransport->cdev, &eantransport_io_operations);
	status = cdev_add(&eantransport->cdev, g_eantransport_devno, 1);
	if(status)
		goto fail;
	
	eantransport->cdev_open = 0;
	
	return 0;

fail:
	usb_free_all_descriptors(f);
	
	if (eantransport->eantransport_inreq != NULL) {
		kfree(eantransport->eantransport_inreq->buf);
		usb_ep_free_request(eantransport->in_ep, eantransport->eantransport_inreq);
	}
	
	if (eantransport->eantransport_outreq != NULL) {
		kfree(eantransport->eantransport_outreq->buf);
		usb_ep_free_request(eantransport->out_ep, eantransport->eantransport_outreq);
	}

	/* we might as well release our claims on endpoints */
	if (eantransport->in_ep)
		eantransport->in_ep->driver_data = NULL;
	if (eantransport->out_ep)
		eantransport->out_ep->driver_data = NULL;

	ERROR(cdev, "%s: can't bind, err %d\n", f->name, status);

	return status;
}


CONFIGFS_ATTR_STRUCT(f_eantransport_opts);

#if 0 /**/
static inline struct f_eantransport_opts *to_f_eantransport_opts(struct config_item *item)
{
	return container_of(to_config_group(item), struct f_eantransport_opts,
			    func_inst.group);
}

static void eantransport_attr_release(struct config_item *item)
{
	struct f_eantransport_opts *opts = to_f_eantransport_opts(item);

	usb_put_function_instance(&opts->func_inst);
}

static struct configfs_item_operations eantransport_item_ops = {
	.release	= eantransport_attr_release,
};

static struct configfs_attribute *eantransport_attrs[] = {
	NULL,
};

static struct config_item_type eantransport_func_type = {
	.ct_item_ops	= &eantransport_item_ops,
	.ct_attrs		= eantransport_attrs,
	.ct_owner		= THIS_MODULE,
};


static void eantransport_free_inst(struct usb_function_instance *f)
{
	struct f_eantransport_opts *opts;

	opts = container_of(f, struct f_eantransport_opts, func_inst);

	kfree(opts);
}

static struct usb_function_instance *eantransport_alloc_inst(void)
{
	struct f_eantransport_opts *opts;

	opts = kzalloc(sizeof(*opts), GFP_KERNEL);
	if (!opts)
		return ERR_PTR(-ENOMEM);

	opts->func_inst.free_func_inst = eantransport_free_inst;
	
	config_group_init_type_name(&opts->func_inst.group, "", &eantransport_func_type);

	return &opts->func_inst;
}
#endif

static void eantransport_free(struct usb_function *f)
{
	struct f_eantransport *eantransport;
	
	eantransport = func_to_eantransport(f);
	kfree(eantransport);
}

static void f_eantransport_unbind(struct usb_configuration *c, struct usb_function *f)
{
	struct f_eantransport *eantransport = func_to_eantransport(f);

	DBG(c->cdev, "eantransport unbind\n");

	usb_free_all_descriptors(f);

	/* disable/free request and end point */
	usb_ep_disable(eantransport->in_ep);
	usb_ep_dequeue(eantransport->in_ep, eantransport->eantransport_inreq);
	kfree(eantransport->eantransport_inreq->buf);
	usb_ep_free_request(eantransport->in_ep, eantransport->eantransport_inreq);
	
	usb_ep_disable(eantransport->out_ep);
	usb_ep_dequeue(eantransport->out_ep, eantransport->eantransport_outreq);
	kfree(eantransport->eantransport_outreq->buf);
	usb_ep_free_request(eantransport->out_ep, eantransport->eantransport_outreq);
	
	cdev_del( &eantransport->cdev );
	unregister_chrdev_region( g_eantransport_devno, 1 );
	
	/* Delete Attribute */
	eantransport_remove_attr(c);
}

#if 0	/**/
static struct usb_function *eantransport_alloc(struct usb_function_instance *fi)
{
	struct f_eantransport		*eantransport;

	/* allocate and initialize one new instance */
	eantransport = kzalloc(sizeof(*eantransport), GFP_KERNEL);
	if (!eantransport)
		return ERR_PTR(-ENOMEM);

	
	eantransport->func.name			= "eantransport";
	eantransport->func.strings		= eantransport_strings;
	eantransport->func.bind			= f_eantransport_bind;
	eantransport->func.unbind		= f_eantransport_unbind;
	eantransport->func.set_alt		= eantransport_set_alt;
	eantransport->func.disable		= eantransport_disable;
	eantransport->func.free_func	= eantransport_free;

	return &eantransport->func;
}
#endif

static int eantransport_bind_config(struct usb_configuration *cfg)
{
	int res;

	if( p_id1 == 0 && eap_name1 == NULL){
		/* Do Nothing */
		return 0;
	}
	
	if(eap_name1 != NULL){
		tmp_name1 = kstrdup(eap_name1, GFP_KERNEL);
		eantransport_string_defs[STRING_EANTRANSPORT_IDX].s = tmp_name1;
	}
	
	/* allocate and initialize one new instance */
	g_eantransport = kzalloc(sizeof(*g_eantransport), GFP_KERNEL);
	if (!g_eantransport)
		return -ENOMEM;
	
	g_eantransport->func.name		= "eantransport";
	g_eantransport->func.strings	= eantransport_strings;
	g_eantransport->func.bind		= f_eantransport_bind;
	g_eantransport->func.unbind		= f_eantransport_unbind;
	g_eantransport->func.set_alt	= eantransport_set_alt;
	g_eantransport->func.disable	= eantransport_disable;
	g_eantransport->func.free_func	= eantransport_free;
	
	res = usb_add_function(cfg, &g_eantransport->func);
	if (res < 0)
		kfree(g_eantransport);
	
	/* Create attribute. */
	eantransport_create_attr(cfg);
	
	return res;
}

static void eantransport_unbind_config(struct usb_configuration *cfg)
{
	DBG(cfg->cdev, "eantransport unbind\n");
	
	if( p_id1 == 0 && tmp_name1 == NULL){	/* Do Nothing */
		return 0;
	}
	
	kfree(g_eantransport);
	g_eantransport = NULL;
	if(tmp_name1){
		kfree(tmp_name1);
		tmp_name1 = NULL;
	}
	p_id1 = 0;
}

#if 0	/**/
DECLARE_USB_FUNCTION_INIT(eantransport, eantransport_alloc_inst, eantransport_alloc);
#endif
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Panasonic.");
