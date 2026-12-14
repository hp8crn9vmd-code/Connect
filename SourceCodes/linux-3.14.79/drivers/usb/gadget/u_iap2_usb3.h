/*
 * u_iap2_usb3.h
 *
 * Copyright (C) 2015 Panasonic
 */

#ifndef __U_IAP2_USB3_H
#define __U_IAP2_USB3_H

#include <linux/usb/composite.h>

struct f_iap2_usb3_opts {
	struct usb_function_instance func_inst;
};

#endif /* __U_IAP2_USB3_H */
