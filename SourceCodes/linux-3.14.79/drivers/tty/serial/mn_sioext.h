/*
 * SIOEXT serial port driver definitions
 *
 * Copyright (C) 2015 Panasonic Corporation.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */
#ifndef MN_SIOEXT_H_
#define MN_SIOEXT_H_

#include "mn_sioext_regs.h"

#define NR_PORTS                2

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
#include <linux/kernel.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#endif

#ifdef CONFIG_ARCH_GERDA
#define SIOEXT_FIFO_SIZE		64
#define SIOEXT_RX_DEFAULT_THRESHOLD	1
#define SIOEXT_RX_TIMEOUT_THRESHOLD	60
#define SIOEXT_ADAPTED_WAIT_THRESHOLD	8
#else
#error need to implement an architecture specific drivers/tty/serial/mn_sioext.h
#endif
#define DIVMODE_NUMB 5
#define FIXED_DEC    10000
#define SIOEXT_FIFO_FLUSH_MARGIN (5)
#define SIOEXT_BAUDRATE_PER_MINUTE (10000000)

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA

/* XDMA Used Chhanel No */
#define SIOEXT_XDMA_CH_NOTATTACH	-1	/* DMA channel not attach flag */

struct mn_sioext_dma {
	dma_filter_fn           fn;
	int			ctrl_flag;	/* DMA control flag */
	int			req_flag;	/* Transmit request flag */

	void			*rx_param;
	s32			rx_chan_id;
	struct dma_slave_config	rxconf;
	struct dma_chan		*rxchan;
	dma_addr_t		rx_addr;
	dma_cookie_t		rx_cookie;
	void			*rx_buf;
	size_t			rx_size;
	u8			rx_running;
};
#endif /* CONFIG_SERIAL_SIOEXT_MN_XDMA */

struct mn_sioext_port {
	const char		*name;		/* name of serial port */
	unsigned short		type;		/* type of serial port */

	struct uart_port	uart;
#ifdef USE_HRTIMER
	struct hrtimer		timer;
#else
	struct timer_list	timer;
#endif

	u8			tx_xchar;	/* high-priority XON/XOFF buffer */
	unsigned short		tx_break;	/* current break reception status */
	int			rx_irq;		/* reception IRQ */
	int			tx_irq;		/* transmission IRQ */
	unsigned int		baudrate;	/* private baudrate */
#ifdef USE_SOFTWARE_CTS
	int			capabilities;	/* auto flow control */
	int			crtscts;	/* RTS/CTS on/off */
	int			frtscts;	/* force RTS/CTS on */
	void __iomem		*gpio_membase;	/* ioremap cookie or NULL */
	int			cts_gpio;	/* specify gpio number */
#endif
#ifdef CONFIG_SERIAL_SIOEXT_RECV_THRES_DT
	u32			recv_req_threshold;	/* RECV FIFO Request Threshold */
#endif
#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	struct mn_sioext_dma 	*dma;		/* DMA Control info */
#endif  /* CONFIG_SERIAL_SIOEXT_MN_XDMA */
#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
	void __iomem		*gpio_fsel_membase;	/* ioremap cookie or NULL */
	int			rts_gpio;		/* specify gpio number */
	u32			fifo_flush_delay_us;	/* wait time (us) */
#endif
};

struct mn_sioext_priv {
	struct clk *clk;
	int line;
#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	struct mn_sioext_dma dma;
#endif  /* CONFIG_SERIAL_SIOEXT_MN_XDMA */
};

struct mn_sioext_baudrate_table {
	unsigned int		baudrate;	/* baudrate */
	unsigned short		mode;		/* EXCLK divemode */
	unsigned short		period;		/* Minute period */
};

void mn_sioext_direct_console_write(struct mn_sioext_port *,
					const char *, unsigned);
void mn_sioext_fifo_console_write(struct mn_sioext_port *,
					const char *, unsigned);
int mn_sioext_ioremap(struct mn_sioext_port *port);

extern const struct uart_ops mn_sioext_direct_ops;
extern const struct uart_ops mn_sioext_fifo_ops;

#endif /* MN_SIOEXT_H_ */
