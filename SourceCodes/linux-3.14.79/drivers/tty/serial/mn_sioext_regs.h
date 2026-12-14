/*
 * SIOEXT serial registers
 *
 * Copyright (C) 2015 Panasonic Corporation.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */
#ifndef MN_SIOEXT_REGS_H_
#define MN_SIOEXT_REGS_H_

#ifdef __KERNEL__

#define SIOTOP_REG_SIZE		0x00000100

/* register offset address */
#define SIOTOP_CNFIG		0x00000000	/* config */
#define SIOTOP_CYCLE		0x00000004	/* EXCLK */
#define SIOTOP_RXDATA		0x00000008	/* receive buffer */
#define SIOTOP_RXTVA		0x0000000C	/* receive buffer remain */
#define SIOTOP_RXTRS		0x00000010	/* receive buffer threshold */
#define SIOTOP_RXCNT		0x00000014	/* receive control */
#define SIOTOP_TXDATA		0x00000018	/* transmit buffer */
#define SIOTOP_TXTVA		0x0000001C	/* transmit buffer remain */
#define SIOTOP_TXTRS		0x00000020	/* transmit buffer threshold */
#define SIOTOP_TXFIN		0x00000024	/* transmit buffer set remain */
#define SIOTOP_TXCNT		0x00000028	/* transmit control */
#ifdef CONFIG_ARCH_GERDA
#define SIOTOP_SCACTR		0x00000040	/* control */
#define SIOTOP_SCASTR		0x00000044	/* store */
#define SIOTOP_STATUS		0x00000050	/* status */
#else
#error need to implement an architecture specific drivers/tty/serial/mn_sioext_regs.h
#endif

/* SIOTOP_CNFIG register bit assignment */
#define SIOTOP_CNFIG_BYPASS	0x8000		/* bypas switch */
#define SIOTOP_CNFIG_MODEM	0x3000		/* trans mode */
#define SIOTOP_CNFIG_MODEM_ASC	0x0000		/* - start-stop synchronous */
#define SIOTOP_CNFIG_MODEM_SSC	0x1000		/* - clock synchronous  */
#define SIOTOP_CNFIG_RESET	0x0100		/* IP reset */
#define SIOTOP_CNFIG_CLK	0x0010		/* SSC receive signal */
#define SIOTOP_CNFIG_CLK_DOWN	0x0000		/* - down edge signal */
#define SIOTOP_CNFIG_CLK_UP	0x0010		/* - up edge signal */
#define SIOTOP_CNFIG_RXC	0x0008		/* rxc input select */
#define SIOTOP_CNFIG_RXC_GIO	0x0000		/* - GIO_CK_I */
#define SIOTOP_CNFIG_RXC_TXC	0x0008		/* - txc */
#define SIOTOP_CNFIG_COE	0x0004		/* SIO_CK_O output enable */
#define SIOTOP_CNFIG_COE_IN	0x0000		/* - input */
#define SIOTOP_CNFIG_COE_PUT	0x0004		/* - output */
#define SIOTOP_CNFIG_DIR	0x0002		/* data input setting */
#define SIOTOP_CNFIG_DIR_DO	0x0000		/* - GIO_DO_I */
#define SIOTOP_CNFIG_DIR_DI	0x0002		/* - GIO_DI_I */
#define SIOTOP_CNFIG_DOE	0x0001		/* data output enable */

/* SIOTOP_RXCNT register bit assignment */
#define SIOTOP_RXCNT_RXD_FLAG	0x1000		/* check receive interrupt */
#define SIOTOP_RXCNT_EI		0x0080		/* interrupt enable */
#define SIOTOP_RXCNT_FIFO_CLR	0x0002		/* FIFO clear */

/* SIOTOP_CYCLE reg bit */
#define SIOTOP_CYCLE_DIVMODE_MODE0	0x0000	/* EXCLK division setting mode of 0 */
#define SIOTOP_CYCLE_DIVMODE_MODE1	0x1000	/* EXCLK division setting mode of 1 */
#define SIOTOP_CYCLE_DIVMODE_MODE2	0x2000	/* EXCLK division setting mode of 2 */
#define SIOTOP_CYCLE_DIVMODE_MODE4	0x4000	/* EXCLK division setting mode of 4 */
#define SIOTOP_CYCLE_DIVMODE_MODE8	0x8000	/* EXCLK division setting mode of 8 */
#define SIOTOP_RXCNT_RXD_EN	0x0001		/* receive enable */

/* SIOTOP_TXCNT register bit assignment */
#define SIOTOP_TXCNT_EI_FIN	0x8000		/* interrupt enable bit for bug fix */
#define SIOTOP_TXCNT_TXD_FLAG	0x1000		/* check transmit interrupt */
#define SIOTOP_TXCNT_EI		0x0080		/* interrupt enable */
#define SIOTOP_TXCNT_FIFO_CLR	0x0002		/* FIFO clear */
#define SIOTOP_TXCNT_TXD_EN	0x0001		/* transmit enable */

/* SIOTOP_SCACTR register bit assignment */
#define SIOTOP_SCACTR_SCATEN		0x8000		/* transmit enable */
#define SIOTOP_SCACTR_SCAREN		0x4000		/* receive enable */
#define SIOTOP_SCACTR_SCABRE		0x2000		/* break transmit enable */
#define SIOTOP_SCACTR_SCAPTL		0x0800		/* mode select */
#define SIOTOP_SCACTR_SCAPTL_SYNC	0x0000		/* - start-stop synchronous */
#define SIOTOP_SCACTR_SCAPTL_CLOCK_SYNC	0x0800		/* - clock synchronous */
#define SIOTOP_SCACTR_SCAOB		0x0200		/* bit order select */
#define SIOTOP_SCACTR_SCAOB_LSB		0x0000		/* - LSB first */
#define SIOTOP_SCACTR_SCAOB_MSB		0x0200		/* - MSB first */
#define SIOTOP_SCACTR_CLN		0x0080		/* character length */
#define SIOTOP_SCACTR_CLN_7BIT		0x0000		/* - 7 bit chars */
#define SIOTOP_SCACTR_CLN_8BIT		0x0080		/* - 8 bit chars */
#define SIOTOP_SCACTR_SCAPTY		0x0070		/* parity bit select */
#define SIOTOP_SCACTR_NONE		0x0000		/* - no parity */
#define SIOTOP_SCACTR_FIXED0		0x0040		/* - fixed at 0 */
#define SIOTOP_SCACTR_FIXED1		0x0050		/* - fixed at 1 */
#define SIOTOP_SCACTR_EVEN		0x0060		/* - even parity */
#define SIOTOP_SCACTR_ODD		0x0070		/* - odd parity */
#define SIOTOP_SCACTR_STB		0x0008		/* stop bit select */
#define SIOTOP_SCACTR_STB_1BIT		0x0000		/* - 1 stop bit */
#define SIOTOP_SCACTR_STB_2BIT		0x0008		/* - 2 stop bits */
#define SIOTOP_SCACTR_CK		0x0003		/* clock source select */
#define SIOTOP_SCACTR_CK_IOCLK_2	0x0001		/* - 1/2 IOCLK */
#define SIOTOP_SCACTR_CK_IOCLK_16	0x0003		/* - 1/16 IOCLK */

/* SIOTOP_SCASTR register bit assignment */
#define SIOTOP_SCASTR_TBSY		0x8000		/* transmit state */
#define SIOTOP_SCASTR_TBSY_OK		0x0000		/* - transmit enable */
#define SIOTOP_SCASTR_TBSY_BSY		0x8000		/* - busy */
#define SIOTOP_SCASTR_RBSY		0x4000		/* receive state */
#define SIOTOP_SCASTR_RBSY_OK		0x0000		/* - receive enable */
#define SIOTOP_SCASTR_RBSY_BSY		0x4000		/* - busy */
#define SIOTOP_SCASTR_RXA		0x1000		/* receive buffer status */
#define SIOTOP_SCASTR_RXA_NONE		0x0000		/* - not receive data */
#define SIOTOP_SCASTR_RXA_AVAIL		0x1000		/* - available receive data */
#define SIOTOP_SCASTR_SCAFE		0x0400		/* framing error */
#define SIOTOP_SCASTR_SCAPE		0x0200		/* parity error */
#define SIOTOP_SCASTR_SCAOE		0x0100		/* overrun error */

/* SIOTOP_STATUS register bit assignment */
#define SIOTOP_STATUS_TXDIR_FIN		0x0400		/* transmit finished interrupt */
#define SIOTOP_STATUS_TXDIR		0x0200		/* transmit interrupt */
#define SIOTOP_STATUS_RXDIR		0x0100		/* receive interrupt */
#define SIOTOP_STATUS_RXDFOR		0x0040		/* overrun error */
#define SIOTOP_STATUS_SCAFECLR		0x0008		/* framing error */
#define SIOTOP_STATUS_SCAPECLR		0x0004		/* parity error */

/* SIOTOP_RTSCTL reg bit */
#define SIOTOP_RTSCTL_READYTHR(n)	(((n) << 24) & 0x7f000000)	/* ready threshold */
#define SIOTOP_RTSCTL_BUSYTHR(n)	(((n) << 16) & 0x007f0000)	/* busy threshold */
#define SIOTOP_RTSCTL_POLARITY		0x00000010	/* polarity control */
#define SIOTOP_RTSCTL_EN		0x00000001	/* hardware flow control */
#define SIOTOP_RTSCTL			0x00000054	/* RTS flow control reg */


/* CHIPREVST register bit */
#ifdef CONFIG_MACH_GERDAC
#define CHIPREVST_ADDR			0x9C010344	/* registar address */
#define CHIPREVST_SIZE			0x00000100	/* map size */
#define CHIPREVST_CHIPREV_ES1		0x00000000	/* Chip revision ES1 */
#define CHIPREVST_CHIPREV_ES2		0x00000001	/* Chip revision ES2 */
#endif

/* GPIO register bit */
#ifdef CONFIG_MACH_GERDACDASH
#define GPIO_ADDR			0x6C056000	/* registar address */
#define GPIO_PERI0_ADDR			0x6C016000	/* registar address */
#elif defined(CONFIG_MACH_GERDAC)
#define GPIO_ADDR			0x9C016000	/* registar address */
#endif
#define GPIO_SIZE			0x00001000	/* map size */
#define GPIO_FSEL_SIZE			0x00000060	/* map size */
#define IECTRL0				0x000UL		/* IECTRL0 offset no */
#define GPIDATA0			0x040UL		/* GPIDATA0 offset no */
#define GPODATA0			0x060UL		/* GPODATA0 offset no */
#define GPOOE0				0x080UL		/* GPOOE0 offset no */
#define FSEL0				0x120UL		/* FSEL0 offset no */
#define UART_CAP_AFE			(1 << 11)	/* MCR-based hw flow control */

#endif

#endif /* MN_SIOEXT_REGS_H_ */
