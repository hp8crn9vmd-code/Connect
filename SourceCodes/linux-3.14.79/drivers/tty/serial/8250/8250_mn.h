/*
 * 8250 UART serial registers
 * drivers/tty/serial/8250/8250_mn.h
 *
 * Copyright (C) 2015 Panasonic Corporation.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version
 * 2 of the License, or (at your option) any later version.
 */
#ifndef _LINUX_8250_SERIAL_MN_H
#define _LINUX_8250_SERIAL_MN_H

#ifdef __KERNEL__

/* Register offset address */
#define MN_UART_RX	0x0000UL	/* receive data register */
#define MN_UART_TX	0x0000UL	/* transmit data register */
#define MN_UART_IER	0x0004UL	/* interrupt enable register */
#define MN_UART_IIR	0x0008UL	/* interrupt identification register */
#define MN_UART_FCR	0x000cUL	/* FIFO control register */
#define MN_UART_LCR	0x0010UL	/* line control register */
#define MN_UART_MCR	0x0010UL	/*  */
#define MN_UART_LSR	0x0014UL	/* Line status register */
#define MN_UART_MSR	0x0018UL	/* modem status register */
#define MN_UART_DLL	0x0024UL	/* Divisor latch register */
#ifdef CONFIG_SERIAL_8250_MN_SDMA
#define MN_UART_RX_LG	0x00FFUL	/* receive data register(long read) */
#define MN_UART_TFD	0x001CUL	/* transmit data register(Private) */
#define MN_UART_RFD	0x0020UL	/* receive data register(Private) */
#define MN_UART_TOCLR	0x0020UL	/* TIMEOUT clear register */
#define MN_UART_DMACR	0x0028UL	/* DMA controller register */
#define MN_UART_DDIR	0x002CUL	/* DMA direction control register */
#define MN_UART_DSIZL	0x0030UL	/* DMA trans size lower register */
#define MN_UART_DSIZH	0x0034UL	/* DMA trans size upper register */
#define MN_UART_WBUFNUM	0x0038UL	/* TX remaining number of data register */
#define MN_UART_RBUFNUM	0x003CUL	/* RX remaining number of data register */
#endif	/* CONFIG_SERIAL_8250_MN_SDMA */

#define MN_UART_REG_SIZE	0x0100UL	/* UART ioremap size */

/* MN_UARTFCR Register bit data */
#define MN_UART_FCR_RTL_NRTS_1	0x0040UL	/* NRTS trigger lvl one */
#define MN_UART_FCR_RTL_NRTS_3	0x0080UL	/* NRTS trigger lvl three */
#define MN_UART_FCR_RTL_NRTS_7	0x00C0UL	/* NRTS trigger lvl seven */
#define MN_UART_FCR_RTSMODE1	0x0020UL	/* Auto NRTS control timeout */
#define MN_UART_FCR_RTSMODE0	0x0010UL	/* NRTS or control */
#define MN_UART_FCR_FEN_ENABLE	0x0001UL	/* FIFO mode of use enable */

/* MN_UART_LCR Register bit data */
#define MN_UART_LCR_AEF_ENABLE	0x0020UL	/* Auto flow control enable */
#define MN_UART_LCR_RTS_ENABLE	0x0002UL	/* Auto NRTS control enable */
#define MN_UART_LCR_TOMODE	0x0001UL	/* Timeout interrupt generation condition switching */

/* MN_UART_DMACR Register bit data */
#define MN_UART_DMACR_TXDMAE	0x0002UL	/* Transmit DMA ope enable */
#define MN_UART_DMACR_RXDMAE	0x0001UL	/* Receive DMA ope enable */
#define MN_UART_DMACR_NONDMA	0x0000UL	/* DMA ope disable */

/* MN_UART_DDIR Register bit data */
#define MN_UART_DDIR_ADDIR	0x0002UL	/* transfer direction       *
						 *        automatic control */
#define MN_UART_DDIR_TX		0x0001UL
/* MN_UART_DSIZL Register */
#define MN_UART_DSIZL_MASK	0xFFFFUL	/* Lower size mask bit */

/* MN_UART_DSIZH Register */
#define MN_UART_DSIZH_SHIFT	16		/* Upper size shift count */
#define MN_UART_DSIZH_MASK	0x00FFUL	/* Upper size mask bit  */

/* MN_UART_DLL Register */
#define MN_UART_DLR_MASK	0x00000FFFUL	/* ES2 dlr mask */

/* */
#define MN_UART_CONBUF_MAX	4		/* Conversion buffer maximum */

/* Stream device interrupt number */
#if defined(CONFIG_MACH_GERDACDASH)
#define UART_IRQ_NO		112		/* CH0:112  CH1:113 */
#elif defined(CONFIG_MACH_GERDAC)
#define UART_IRQ_NO		129		/* CH0:129  CH1:130 */
#elif defined(CONFIG_MACH_GERDA3)
#define UART_IRQ_NO		122		/* CH0:121  CH1:122 */
#endif

/* CHIPREVST register bit assignment */
#ifdef CONFIG_MACH_GERDACDASH
#elif defined(CONFIG_MACH_GERDAC)
#define CHIPREVST_ADDR                  0x9C010344      /* registar address */
#define CHIPREVST_SIZE                  0x00000100      /* map size */
#define CHIPREVST_CHIPREV_ES1           0x00000000      /* Chip revision ES1 */
#define CHIPREVST_CHIPREV_ES2           0x00000001      /* Chip revision ES2 */
#endif

#define DIVMODE_NUMB (4)
#define FIXED_DEC 1000

#define ENABLE_RX_DMA	1
#undef	USE_HW_TIMEOUT		/* not use hw error */
#undef	FORCE_MANUAL_FLOW_CONTROL

#endif /* __KERNEL_ */
#endif /* _LINUX_8250_SERIAL_MN_H */
