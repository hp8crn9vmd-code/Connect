/*
 * u_eantransport.h
 *
 * Copyright (C) 2015 Panasonic
 */

#ifndef __U_EANTRANSPORT_H
#define __U_EANTRANSPORT_H

#include <linux/usb/composite.h>

struct f_eantransport_opts {
	struct usb_function_instance func_inst;
};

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

#endif /* __U_EANTRANSPORT_H */
