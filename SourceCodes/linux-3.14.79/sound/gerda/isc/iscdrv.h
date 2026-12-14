/* Copyright (C) 2015-2018 Panasonic Semiconductor Solutions Co., Ltd. */

#ifndef ISC_DRIVER_H_
#define ISC_DRIVER_H_

/* ISC error code definition */
#define ISC_ERR_INVAL	(-1)	/**< Invalid argument */
#define ISC_ERR_NODEV	(-2)	/**< Driver is not running */
#define ISC_ERR_BUSY	(-3)	/**< Already used resource */
#define ISC_ERR_NOMEM	(-4)	/**< Out of memory */
#define ISC_ERR_NODATA	(-5)	/**< No data */
#define ISC_ERR_SYSTEM	(-6)	/**< System error */

extern int isc_send(unsigned int sysid, unsigned int channel, const void *buf, unsigned int size);
extern int isc_receive(unsigned int channel, void *buf, unsigned int size);

#endif /* ISC_DRIVER_H_ */
