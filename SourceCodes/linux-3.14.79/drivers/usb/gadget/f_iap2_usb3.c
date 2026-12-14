/*
 * f_iap2_usb3.c -- USB3.0 iAP2 function driver
 *
 * Copyright (C) 2015 Panasonic
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/cdev.h>

#include <linux/uaccess.h>

#include "u_iap2_usb3.h"

#define IAP2_MAX_REQUEST_SIZE	512

struct f_iap2_usb3_req_list {
	struct usb_request		*req;
	unsigned int			 pos;
	struct list_head		list;
};

struct f_iap2_usb3 {
	struct usb_ep			*in_ep;
	struct usb_ep			*out_ep;
	struct usb_request		*iap2_usb3_inreq;
	struct usb_request		*iap2_usb3_outreq;

	wait_queue_head_t		read_queue;
	wait_queue_head_t		write_queue;
	bool				completed_in_req;
	struct list_head		completed_out_req;
	
	u8						iap2_usb3_id;

	spinlock_t				spinlock;
	
	struct mutex			lock;
	
	struct usb_function		func;
	struct cdev				cdev;
	
	u8						cdev_open;
};

static inline struct f_iap2_usb3 *func_to_iap2_usb3(struct usb_function *f)
{
	return container_of(f, struct f_iap2_usb3, func);
}

static dev_t 		g_iap2_usb3_devno;

static struct usb_interface_assoc_descriptor iap2_usb3_iad_desc = {
	.bLength =		sizeof iap2_usb3_iad_desc,
	.bDescriptorType =	USB_DT_INTERFACE_ASSOCIATION,

	/* .bFirstInterface =	DYNAMIC, */
	.bInterfaceCount =	1,
	.bFunctionClass =	0xFF,/*TODO*/
	.bFunctionSubClass =	0xF0,/*TODO*/
	.bFunctionProtocol =	0x00,
	.iFunction =	0x00,
};

/* interface descriptor: */
static struct usb_interface_descriptor iap2_usb3_intf = {
	.bLength =		sizeof iap2_usb3_intf,
	.bDescriptorType =	USB_DT_INTERFACE,

	/* .bInterfaceNumber = DYNAMIC */
	.bAlternateSetting = 0x00,
	.bNumEndpoints =	2,
	.bInterfaceClass =	0xFF,
	.bInterfaceSubClass =	0xF0,
	.bInterfaceProtocol =	0x00,
	/* .iInterface = DYNAMIC */
};

static struct usb_endpoint_descriptor fs_iap2_usb3_ep_in_desc = {
	.bLength =		USB_DT_ENDPOINT_SIZE,
	.bDescriptorType =	USB_DT_ENDPOINT,
	.bEndpointAddress =	USB_DIR_IN,
	.bmAttributes =		USB_ENDPOINT_XFER_BULK,
};

static struct usb_endpoint_descriptor fs_iap2_usb3_ep_out_desc = {
	.bLength =		USB_DT_ENDPOINT_SIZE,
	.bDescriptorType =	USB_DT_ENDPOINT,
	.bEndpointAddress =	USB_DIR_OUT,
	.bmAttributes =		USB_ENDPOINT_XFER_BULK,
};

static struct usb_descriptor_header *iap2_usb3_fs_function[] = {
	(struct usb_descriptor_header *) &iap2_usb3_iad_desc,
	/* iAP2 descriptors */
	(struct usb_descriptor_header *) &iap2_usb3_intf,
	(struct usb_descriptor_header *) &fs_iap2_usb3_ep_in_desc,
	(struct usb_descriptor_header *) &fs_iap2_usb3_ep_out_desc,
	NULL,
};

/* high speed support: */
static struct usb_endpoint_descriptor hs_iap2_usb3_ep_in_desc = {
	.bLength =		USB_DT_ENDPOINT_SIZE,
	.bDescriptorType =	USB_DT_ENDPOINT,

	.bEndpointAddress =	USB_DIR_IN,
	.bmAttributes =		USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize =	cpu_to_le16(512),
};

static struct usb_endpoint_descriptor hs_iap2_usb3_ep_out_desc = {
	.bLength =		USB_DT_ENDPOINT_SIZE,
	.bDescriptorType =	USB_DT_ENDPOINT,

	.bEndpointAddress =	USB_DIR_OUT,
	.bmAttributes =		USB_ENDPOINT_XFER_BULK,
	.wMaxPacketSize =	cpu_to_le16(512),
};

static struct usb_descriptor_header *iap2_usb3_hs_function[] = {
	(struct usb_descriptor_header *) &iap2_usb3_iad_desc,
	/* iAP2 descriptors */
	(struct usb_descriptor_header *) &iap2_usb3_intf,
	(struct usb_descriptor_header *) &hs_iap2_usb3_ep_in_desc,
	(struct usb_descriptor_header *) &hs_iap2_usb3_ep_out_desc,
	NULL,
};

/* string descriptors: */
#define STRING_IAP2_IDX	0

static struct usb_string iap2_usb3_string_defs[] = {
	[STRING_IAP2_IDX].s = "iAP Interface",/*TODO*/
	{  } /* end of list */
};

static struct usb_gadget_strings iap2_usb3_string_table = {
	.language =		0x0409,	/* en-us */
	.strings =		iap2_usb3_string_defs,
};

static struct usb_gadget_strings *iap2_usb3_strings[] = {
	&iap2_usb3_string_table,
	NULL,
};

/*-------------------------------------------------------------------------*/
/*                              Char Device                                */
static int
iap2_usb3_open(struct inode *inode, struct file *fd)
{
	struct f_iap2_usb3		*dev;
	unsigned long		flags;
	int					ret = -EBUSY;
	
	dev = container_of(inode->i_cdev, struct f_iap2_usb3, cdev);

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
iap2_usb3_release(struct inode *inode, struct file *fd)
{
	struct f_iap2_usb3		*dev = fd->private_data;
	unsigned long		flags;
	
	spin_lock_irqsave(&dev->spinlock, flags);
	dev->cdev_open = 0;
	fd->private_data = NULL;
	
	spin_unlock_irqrestore(&dev->spinlock, flags);
	
	return 0;
}

static void iap2_usb3_out_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct f_iap2_usb3 *dev = (struct f_iap2_usb3 *) ep->driver_data;
	struct f_iap2_usb3_req_list *req_list;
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

static void iap2_usb3_in_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct f_iap2_usb3 *dev = (struct f_iap2_usb3 *) ep->driver_data;
	
	dev->completed_in_req = 1;
	wake_up_interruptible(&dev->write_queue);
}

static ssize_t
iap2_usb3_read(struct file *fd, char __user *buf, size_t len, loff_t *ptr)
{
	struct f_iap2_usb3		*dev = fd->private_data;
	struct f_iap2_usb3_req_list *list;
	struct usb_request	*req;
	unsigned long		flags;
	
	mutex_lock(&dev->lock);
	spin_lock_irqsave(&dev->spinlock, flags);

	while(list_empty(&dev->completed_out_req)) {
		spin_unlock_irqrestore(&dev->spinlock, flags);
		mutex_unlock(&dev->lock);
		if (fd->f_flags & O_NONBLOCK)
			return -EAGAIN;

		if (wait_event_interruptible(dev->read_queue, !list_empty(&dev->completed_out_req)))
			return -ERESTARTSYS;

		mutex_lock(&dev->lock);
		spin_lock_irqsave(&dev->spinlock, flags);
	}
		
	/* pick the first one */
	list = list_first_entry(&dev->completed_out_req,
                                struct f_iap2_usb3_req_list, list);
	req = list->req;
	len = min_t(unsigned int, len, req->actual);
		
	spin_unlock_irqrestore(&dev->spinlock, flags);
		
	copy_to_user(buf, req->buf, len);
		
	spin_lock_irqsave(&dev->spinlock, flags);
	list_del(&list->list);
	kfree(list);
	spin_unlock_irqrestore(&dev->spinlock, flags);
		
	/* Next */
	req->length = IAP2_MAX_REQUEST_SIZE;
	req->complete = iap2_usb3_out_complete;
	req->context  = dev;	

	if (usb_ep_queue(dev->out_ep, req, GFP_KERNEL)){
		mutex_unlock(&dev->lock);
		return -EIO;
	}
	
	mutex_unlock(&dev->lock);
	
	return len;
}

static ssize_t
iap2_usb3_write(struct file *fd, const char __user *buf, size_t len, loff_t *ptr)
{
	struct f_iap2_usb3		*dev = fd->private_data;
	struct usb_request	*req = dev->iap2_usb3_inreq;
	
	mutex_lock(&dev->lock);
	
	while (!dev->completed_in_req) {
			mutex_unlock(&dev->lock);
			if (fd->f_flags & O_NONBLOCK)
				return -EAGAIN;

			if (wait_event_interruptible(dev->write_queue, dev->completed_in_req))
				return -ERESTARTSYS;
		
			mutex_lock(&dev->lock);
	}
	
	len = min_t(unsigned int, len, IAP2_MAX_REQUEST_SIZE);
	copy_from_user(req->buf, buf, len);
	req->length   = len;
	req->complete = iap2_usb3_in_complete;
	req->context  = dev;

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
iap2_usb3_poll(struct file *fd, poll_table *wait)
{
	struct f_iap2_usb3      *dev = fd->private_data;
	unsigned int    ret = 0;

	poll_wait(fd, &dev->read_queue, wait);
	poll_wait(fd, &dev->write_queue, wait);

	if(!list_empty(&dev->completed_out_req))
		ret |= POLLIN | POLLRDNORM;

	if (dev->completed_in_req)
		ret |= POLLOUT | POLLWRNORM;

	return ret;
}

static const struct file_operations iap2_usb3_io_operations = {
		.owner =		THIS_MODULE,
		.open =			iap2_usb3_open,
		.read =			iap2_usb3_read,
		.write =		iap2_usb3_write,
/*		.fsync =		iap2_usb3_fsync,*/
		.poll =			iap2_usb3_poll,
/*		.unlocked_ioctl =		iap2_usb3_ioctl,*/
		.release =		iap2_usb3_release,
/*		.llseek =		iap2_usb3_llseek,*/
};

/*-------------------------------------------------------------------------*/
/*                                usb_function                             */

static int iap2_usb3_set_alt(struct usb_function *f, unsigned intf, unsigned alt)
{
	struct f_iap2_usb3		*iap2_usb3 = func_to_iap2_usb3(f);
	struct usb_composite_dev *cdev = f->config->cdev;

	/* Control interface has only altsetting 0 */
	if (intf == iap2_usb3->iap2_usb3_id) {
		if (alt != 0)
			goto fail;

		if (iap2_usb3->in_ep->driver_data) 
			usb_ep_disable(iap2_usb3->in_ep);

		if (!(iap2_usb3->in_ep->desc)) {
			if (config_ep_by_speed(cdev->gadget, f, iap2_usb3->in_ep))
				goto fail;
		}
		usb_ep_enable(iap2_usb3->in_ep);
		iap2_usb3->in_ep->driver_data = iap2_usb3;
		
		if (iap2_usb3->out_ep->driver_data) 
			usb_ep_disable(iap2_usb3->out_ep);

		if (!(iap2_usb3->out_ep->desc)) {
			if (config_ep_by_speed(cdev->gadget, f, iap2_usb3->out_ep))
				goto fail;
		}
		usb_ep_enable(iap2_usb3->out_ep);
		iap2_usb3->out_ep->driver_data = iap2_usb3;
		
		iap2_usb3->completed_in_req = 1;
		if (iap2_usb3->iap2_usb3_outreq) {
			iap2_usb3->iap2_usb3_outreq->length = IAP2_MAX_REQUEST_SIZE;
			iap2_usb3->iap2_usb3_outreq->complete = iap2_usb3_out_complete;
			iap2_usb3->iap2_usb3_outreq->context  = iap2_usb3;
			usb_ep_queue(iap2_usb3->out_ep, iap2_usb3->iap2_usb3_outreq, GFP_KERNEL);
		}
		
	} else
		goto fail;

	return 0;
fail:
	return -EINVAL;
}

static void iap2_usb3_disable(struct usb_function *f)
{
	struct f_iap2_usb3		*iap2_usb3 = func_to_iap2_usb3(f);
	struct f_iap2_usb3_req_list *list, *next;
	
	if (iap2_usb3->in_ep->driver_data) {
		usb_ep_disable(iap2_usb3->in_ep);
		iap2_usb3->in_ep->driver_data = NULL;
		iap2_usb3->in_ep->desc = NULL;
	}
	iap2_usb3->completed_in_req = 0;
	
	if (iap2_usb3->out_ep->driver_data) {
		usb_ep_disable(iap2_usb3->out_ep);
		iap2_usb3->out_ep->driver_data = NULL;
		iap2_usb3->out_ep->desc = NULL;
	}

	list_for_each_entry_safe(list, next, &iap2_usb3->completed_out_req, list) {
		list_del(&list->list);
		kfree(list);
	}

}
/*-------------------------------------------------------------------------*/

/*-------------------------------------------------------------------------*/

/* function driver setup/binding */
static int iap2_usb3_bind(struct usb_configuration *c, struct usb_function *f)
{
	struct usb_composite_dev *cdev = c->cdev;
	struct f_iap2_usb3		*iap2_usb3 = func_to_iap2_usb3(f);
	struct usb_string       *us;
	int			status;
	struct usb_ep		*ep;

	us = usb_gstrings_attach(cdev, iap2_usb3_strings,
				ARRAY_SIZE(iap2_usb3_string_defs));
	if (IS_ERR(us))
		return PTR_ERR(us);
	iap2_usb3_intf.iInterface = us[STRING_IAP2_IDX].id;

	/* allocate instance-specific interface IDs */
	status = usb_interface_id(c, f);
	if (status < 0)
		goto fail;
	iap2_usb3->iap2_usb3_id = status;
	iap2_usb3_iad_desc.bFirstInterface = status;
	iap2_usb3_intf.bInterfaceNumber = status;

	/* allocate instance-specific endpoints */
	status = -ENODEV;
	ep = usb_ep_autoconfig(cdev->gadget, &fs_iap2_usb3_ep_in_desc);
	if (!ep)
		goto fail;
	iap2_usb3->in_ep = ep;
	ep->driver_data = cdev;	/* claim */

	ep = usb_ep_autoconfig(cdev->gadget, &fs_iap2_usb3_ep_out_desc);
	if (!ep)
		goto fail;
	iap2_usb3->out_ep = ep;
	ep->driver_data = cdev;	/* claim */

	/* allocate notification request and buffer */
	iap2_usb3->iap2_usb3_inreq = usb_ep_alloc_request(iap2_usb3->in_ep, GFP_KERNEL);
	if (!iap2_usb3->iap2_usb3_inreq)
		goto fail;
	iap2_usb3->iap2_usb3_inreq->buf = kmalloc(IAP2_MAX_REQUEST_SIZE, GFP_KERNEL);
	if (!iap2_usb3->iap2_usb3_inreq->buf)
		goto fail;
	
	iap2_usb3->iap2_usb3_outreq = usb_ep_alloc_request(iap2_usb3->out_ep, GFP_KERNEL);
	if (!iap2_usb3->iap2_usb3_outreq)
		goto fail;
	iap2_usb3->iap2_usb3_outreq->buf = kmalloc(IAP2_MAX_REQUEST_SIZE, GFP_KERNEL);
	if (!iap2_usb3->iap2_usb3_outreq->buf)
		goto fail;

	
	hs_iap2_usb3_ep_in_desc.bEndpointAddress = fs_iap2_usb3_ep_in_desc.bEndpointAddress;
	hs_iap2_usb3_ep_out_desc.bEndpointAddress = fs_iap2_usb3_ep_out_desc.bEndpointAddress;

	status = usb_assign_descriptors(f, iap2_usb3_fs_function, iap2_usb3_hs_function,
			NULL);
	if (status)
		goto fail;

	mutex_init(&iap2_usb3->lock);
	spin_lock_init(&iap2_usb3->spinlock);
    init_waitqueue_head(&iap2_usb3->write_queue);
    init_waitqueue_head(&iap2_usb3->read_queue);
	INIT_LIST_HEAD(&iap2_usb3->completed_out_req);
	iap2_usb3->completed_in_req = 0;
	
	/*
	 * Register a character device as an interface to a user mode
	 * program that handles the printer specific functionality.
	 */
	status = alloc_chrdev_region(&g_iap2_usb3_devno, 0, 1, "USB iap2_usb3 gadget");
	if(status)
		goto fail;
	
	cdev_init(&iap2_usb3->cdev, &iap2_usb3_io_operations);
	status = cdev_add(&iap2_usb3->cdev, g_iap2_usb3_devno, 1);
	if(status)
		goto fail;
	
	iap2_usb3->cdev_open = 0;
	
	return 0;

fail:
	usb_free_all_descriptors(f);
	
	if (iap2_usb3->iap2_usb3_inreq != NULL) {
		kfree(iap2_usb3->iap2_usb3_inreq->buf);
		usb_ep_free_request(iap2_usb3->in_ep, iap2_usb3->iap2_usb3_inreq);
	}
	
	if (iap2_usb3->iap2_usb3_outreq != NULL) {
		kfree(iap2_usb3->iap2_usb3_outreq->buf);
		usb_ep_free_request(iap2_usb3->out_ep, iap2_usb3->iap2_usb3_outreq);
	}

	/* we might as well release our claims on endpoints */
	if (iap2_usb3->in_ep)
		iap2_usb3->in_ep->driver_data = NULL;
	if (iap2_usb3->out_ep)
		iap2_usb3->out_ep->driver_data = NULL;

	ERROR(cdev, "%s: can't bind, err %d\n", f->name, status);

	return status;
}


CONFIGFS_ATTR_STRUCT(f_iap2_usb3_opts);

static inline struct f_iap2_usb3_opts *to_f_iap2_usb3_opts(struct config_item *item)
{
	return container_of(to_config_group(item), struct f_iap2_usb3_opts,
			    func_inst.group);
}

static void iap2_usb3_attr_release(struct config_item *item)
{
	struct f_iap2_usb3_opts *opts = to_f_iap2_usb3_opts(item);

	usb_put_function_instance(&opts->func_inst);
}

static struct configfs_item_operations iap2_usb3_item_ops = {
	.release	= iap2_usb3_attr_release,
};

static struct configfs_attribute *iap2_usb3_attrs[] = {
	NULL,
};

static struct config_item_type iap2_usb3_func_type = {
	.ct_item_ops	= &iap2_usb3_item_ops,
	.ct_attrs	= iap2_usb3_attrs,
	.ct_owner	= THIS_MODULE,
};


static void iap2_usb3_free_inst(struct usb_function_instance *f)
{
	struct f_iap2_usb3_opts *opts;

	opts = container_of(f, struct f_iap2_usb3_opts, func_inst);

	kfree(opts);
}

static struct usb_function_instance *iap2_usb3_alloc_inst(void)
{
	struct f_iap2_usb3_opts *opts;

	opts = kzalloc(sizeof(*opts), GFP_KERNEL);
	if (!opts)
		return ERR_PTR(-ENOMEM);

	opts->func_inst.free_func_inst = iap2_usb3_free_inst;
	
	config_group_init_type_name(&opts->func_inst.group, "", &iap2_usb3_func_type);

	return &opts->func_inst;
}

static void iap2_usb3_free(struct usb_function *f)
{
	struct f_iap2_usb3 *iap2_usb3;

	iap2_usb3 = func_to_iap2_usb3(f);
	kfree(iap2_usb3);
}

static void iap2_usb3_unbind(struct usb_configuration *c, struct usb_function *f)
{
	struct f_iap2_usb3 *iap2_usb3 = func_to_iap2_usb3(f);

	DBG(c->cdev, "iap2_usb3 unbind\n");

	usb_free_all_descriptors(f);

	/* disable/free request and end point */
	usb_ep_disable(iap2_usb3->in_ep);
	usb_ep_dequeue(iap2_usb3->in_ep, iap2_usb3->iap2_usb3_inreq);
	kfree(iap2_usb3->iap2_usb3_inreq->buf);
	usb_ep_free_request(iap2_usb3->in_ep, iap2_usb3->iap2_usb3_inreq);
	
	usb_ep_disable(iap2_usb3->out_ep);
	usb_ep_dequeue(iap2_usb3->out_ep, iap2_usb3->iap2_usb3_outreq);
	kfree(iap2_usb3->iap2_usb3_outreq->buf);
	usb_ep_free_request(iap2_usb3->out_ep, iap2_usb3->iap2_usb3_outreq);
	
	cdev_del( &iap2_usb3->cdev );
	unregister_chrdev_region( g_iap2_usb3_devno, 1 );
}

static struct usb_function *iap2_usb3_alloc(struct usb_function_instance *fi)
{
	struct f_iap2_usb3		*iap2_usb3;

	/* allocate and initialize one new instance */
	iap2_usb3 = kzalloc(sizeof(*iap2_usb3), GFP_KERNEL);
	if (!iap2_usb3)
		return ERR_PTR(-ENOMEM);

	
	iap2_usb3->func.name = "iap2_usb3";
	iap2_usb3->func.strings = iap2_usb3_strings;
	iap2_usb3->func.bind = iap2_usb3_bind;
	iap2_usb3->func.unbind = iap2_usb3_unbind;
	iap2_usb3->func.set_alt = iap2_usb3_set_alt;
	iap2_usb3->func.disable = iap2_usb3_disable;
	iap2_usb3->func.free_func = iap2_usb3_free;

	return &iap2_usb3->func;
}

DECLARE_USB_FUNCTION_INIT(iap2_usb3, iap2_usb3_alloc_inst, iap2_usb3_alloc);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Panasonic.");/*TODO*/
