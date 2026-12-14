/*
 * Copyright (C) 2012, Panasonic Corporation.
 *                       All Rights Reserved.
 *
 */


#ifndef __LINUX_USB_PANASONIC_H
#define __LINUX_USB_PANASONIC_H

/*_ USBホスト ドライババージョン _*/
#define USBH_DDVERSION	0x0333

/*_ ホスト有効/無効設定用(未実装) _*/
#define USBH_ENABLEINFO_EHCI	0x01
#define USBH_ENABLEINFO_XHCI	0x02
extern uint usbh_get_host_enableinfo(int controller_type);

#endif /* __LINUX_USB_PANASONIC_H */


