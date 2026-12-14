/*
 * Panasonic xHCI Host Controller Driver
 *
 * Copyright (C) 2017 Panasonic Corporation
 *
 */
#include <linux/io.h>
#include <linux/kernel.h>
#include "xhci-panasonic-register-gerdac.h"

#ifdef CONFIG_USB_PANASONIC_GPIO_FOR_VBUS
/*_ Vbusêßå‰GPIOíËã` GPIO141 _*/
const unsigned long int _XHCI_REG_GPODATA[1][3] ={
	/* addr        mask        write_data */
	{0x6C056070, 0xFFFFDFFF, 0x00002000},
};
#endif /* CONFIG_USB_PANASONIC_GPIO_FOR_VBUS */
