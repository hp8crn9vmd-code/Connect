/*
 * SIOEXT On-chip serial port UART driver
 *
 * Copyright (C) 2015 Panasonic Corporation.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public Licence
 * as published by the Free Software Foundation; either version
 * 2 of the Licence, or (at your option) any later version.
 */
#define pr_fmt(fmt)	KBUILD_MODNAME ":%s: " fmt, __func__

#include <linux/io.h>
#include <linux/module.h>
#include <linux/ioport.h>
#include <linux/delay.h>
#include <linux/tty.h>
#include <linux/tty_flip.h>
#include <linux/console.h>
#include <linux/serial_core.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/clk.h>

#ifdef CONFIG_HIGH_RES_TIMERS
#define USE_HRTIMER
#endif
#ifdef CONFIG_SERIAL_SIOEXT_MN_CTS
#define USE_SOFTWARE_CTS
#endif
#undef USE_ADAPTED_WAIT
#undef USE_MULTIPOINT_TRANSMIT
#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
#define USE_FORCE_RTS_STOP_ON_DMA_PAUSE
#endif

#include "mn_sioext.h"

/* Import from 4.1 kernel.h */
#define DIV_ROUND_CLOSEST_ULL(x, divisor)(              \
{                                                       \
        typeof(divisor) __d = divisor;                  \
        unsigned long long _tmp = (x) + (__d) / 2;      \
        do_div(_tmp, __d);                              \
        _tmp;                                           \
}                                                       \
)

static void mn_sioext_console_write(struct console *co,
				    const char *s, unsigned count);
static int __init mn_sioext_console_setup(struct console *co, char *options);

#define txfifo_can_transfer(scastr)	(((scastr) & SIOTOP_SCASTR_TBSY) == SIOTOP_SCASTR_TBSY_OK)
#define txfifo_usable_size(txtva)	(txtva)
#define txfifo_is_empty(uart, txtva)	((txtva) == (uart)->fifosize)

static unsigned int mn_sioext_tx_empty(struct uart_port *uart);
static void mn_sioext_set_mctrl(struct uart_port *uart, unsigned int mctrl);
static unsigned int mn_sioext_get_mctrl(struct uart_port *uart);
static void mn_sioext_stop_tx(struct uart_port *uart);
static void mn_sioext_start_tx(struct uart_port *uart);
static void mn_sioext_stop_rx(struct uart_port *uart);
static void mn_sioext_enable_ms(struct uart_port *uart);
static void mn_sioext_break_ctl(struct uart_port *uart, int ctl);
static int mn_sioext_startup(struct uart_port *uart);
static void mn_sioext_shutdown(struct uart_port *uart);
static void mn_sioext_set_termios(struct uart_port *uart,
				  struct ktermios *new,
				  struct ktermios *old);
static const char *mn_sioext_type(struct uart_port *uart);
static void mn_sioext_release_port(struct uart_port *uart);
static int mn_sioext_request_port(struct uart_port *uart);
static void mn_sioext_config_port(struct uart_port *uart, int type);
static int mn_sioext_verify_port(struct uart_port *uart,
				 struct serial_struct *ss);
static void mn_sioext_set_rtsctl(struct mn_sioext_port *port, int crtscts);

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
static void mn_sioext_receive_dma(struct mn_sioext_port *port);
static void mn_sioext_dma_rx_complete(void *param);
static s32 mn_sioext_rx_dma(struct mn_sioext_port *port);
static s32 mn_sioext_request_dma(struct mn_sioext_port *port);
static void mn_sioext_release_dma(struct mn_sioext_port *port);
static bool mn_dma_filter(struct dma_chan *chan, void *param);
#endif /* CONFIG_SERIAL_SIOEXT_MN_XDMA */

const struct uart_ops mn_sioext_ops = {
	.tx_empty	= mn_sioext_tx_empty,
	.set_mctrl	= mn_sioext_set_mctrl,
	.get_mctrl	= mn_sioext_get_mctrl,
	.stop_tx	= mn_sioext_stop_tx,
	.start_tx	= mn_sioext_start_tx,
	.stop_rx	= mn_sioext_stop_rx,
	.enable_ms	= mn_sioext_enable_ms,
	.break_ctl	= mn_sioext_break_ctl,
	.startup	= mn_sioext_startup,
	.shutdown	= mn_sioext_shutdown,
	.set_termios	= mn_sioext_set_termios,
	.type		= mn_sioext_type,
	.release_port	= mn_sioext_release_port,
	.request_port	= mn_sioext_request_port,
	.config_port	= mn_sioext_config_port,
	.verify_port	= mn_sioext_verify_port,
};

static void mn_sioext_receive_interrupt(struct mn_sioext_port *port);
static void mn_sioext_transmit_interrupt(struct mn_sioext_port *port);
static irqreturn_t mn_sioext_interrupt(int irq, void *dev_id);
static int mn_sioext_wait_for_enable_transfer(struct mn_sioext_port *port);
static int mn_sioext_wait_for_tx_complete(struct mn_sioext_port *port);
static void mn_sioext_dis_tx_intr(struct mn_sioext_port *port);
static void mn_sioext_en_tx_intr(struct mn_sioext_port *port);
static void mn_sioext_en_rx_intr(struct mn_sioext_port *port);
static void mn_sioext_dis_rx_intr(struct mn_sioext_port *port);
static void mn_sioext_console_putchar(struct uart_port *uart, int ch);

static int mn_sioext_get_exclk(struct mn_sioext_port *, int, u32 *);
#ifdef CONFIG_MACH_GERDAC
static int mn_sioext_get_lsirevision(struct platform_device *);

static u32	chiprevst;			/* lsi revision */
#endif


static inline unsigned int serial_in(struct mn_sioext_port *up, int offset)
{
	return readl(up->uart.membase + offset);
}

static inline void serial_out(struct mn_sioext_port *up, int offset, int value)
{
	writel(value, up->uart.membase + offset);
}

/**
 * Disable the transmit interrupt
 *
 * @param port  serial port
 */
static void mn_sioext_dis_tx_intr(struct mn_sioext_port *port)
{
	u32 contrl;

	contrl = serial_in(port, SIOTOP_TXCNT);
	contrl &= ~SIOTOP_TXCNT_EI;
	serial_out(port, SIOTOP_TXCNT, contrl);
}

/**
 * Enable the transmit interrupt
 *
 * @param port  serial port
 */
static void mn_sioext_en_tx_intr(struct mn_sioext_port *port)
{
	u32 contrl;

	contrl = serial_in(port, SIOTOP_TXCNT);
	contrl |= SIOTOP_TXCNT_EI;
	serial_out(port, SIOTOP_TXCNT, contrl);
}

/**
 * Disable the receive interrupt
 *
 * @param port  serial port
 */
static void __attribute__((__unused__)) mn_sioext_dis_rx_intr(struct mn_sioext_port *port)
{
	u32 contrl;

	contrl = serial_in(port, SIOTOP_RXCNT);
	contrl &= ~SIOTOP_RXCNT_EI;
	serial_out(port, SIOTOP_RXCNT, contrl);
}

/**
 * Enable the receive interrupt
 *
 * @param port  serial port
 */
static void __attribute__((__unused__)) mn_sioext_en_rx_intr(struct mn_sioext_port *port)
{
	u32 contrl;

	contrl = serial_in(port, SIOTOP_RXCNT);
	contrl |= SIOTOP_RXCNT_EI;
	serial_out(port, SIOTOP_RXCNT, contrl);
}

static void mn_sioext_clear_receiving_error(struct mn_sioext_port *port, u32 status)
{
	u32 scactr;

	if (status & (SIOTOP_STATUS_SCAPECLR | SIOTOP_STATUS_SCAFECLR)) {
		scactr = serial_in(port, SIOTOP_SCACTR);
		serial_out(port, SIOTOP_SCACTR,
			   scactr & ~SIOTOP_SCACTR_SCAREN);
	}

	serial_out(port, SIOTOP_STATUS, status);
	serial_out(port, SIOTOP_STATUS, status & ~(SIOTOP_STATUS_RXDFOR | SIOTOP_STATUS_SCAFECLR | SIOTOP_STATUS_SCAPECLR));

	if (status & (SIOTOP_STATUS_SCAPECLR | SIOTOP_STATUS_SCAFECLR)) {
		serial_out(port, SIOTOP_SCACTR, scactr);
	}
}

#ifdef USE_SOFTWARE_CTS
static int mn_sioext_read_gpidata(struct mn_sioext_port *port)
{
	int rtn = 0;
	int gpiodiv, gpiomod;
	if (port->cts_gpio != -1) {
		gpiodiv = port->cts_gpio / 32;
		gpiomod = port->cts_gpio % 32;
		rtn = __raw_readl(port->gpio_membase + GPIDATA0 + gpiodiv * 4) & (1 << (port->cts_gpio % 32));
	}
	return rtn;
}
#endif

#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
static int mn_sioext_init_gpio(struct mn_sioext_port *port)
{
	u32 regoff, regbit;
	u32 regval;

	regoff = port->rts_gpio / 32UL;
	regbit = port->rts_gpio % 32UL;

	regval = __raw_readl(port->gpio_membase + IECTRL0 + (regoff * 4UL));
	regval &= ~(1UL << regbit);
	__raw_writel(regval, (port->gpio_membase + IECTRL0 + (regoff * 4UL)));

	regval = __raw_readl(port->gpio_membase + GPOOE0 + (regoff * 4UL));
	regval |= (1UL << regbit);
	__raw_writel(regval, (port->gpio_membase + GPOOE0 + (regoff * 4UL)));

	regval = __raw_readl(port->gpio_membase + GPODATA0 + (regoff * 4UL));
	regval |= (1UL << regbit);
	__raw_writel(regval, (port->gpio_membase + GPODATA0 + (regoff * 4UL)));

	return 0;
}

static int mn_sioext_set_rts_to_gpio(struct mn_sioext_port *port)
{
	u32 regoff, regbit;
	u32 regval;

	regoff = (port->rts_gpio / 8UL);
	regbit = (port->rts_gpio%8UL)*4UL;

	regval = __raw_readl(port->gpio_fsel_membase + (regoff * 4UL));
	regval &= (u32)~(0x0FUL << regbit);
	regval |= (9UL << regbit);
	__raw_writel(regval, (port->gpio_fsel_membase + (regoff * 4UL)));

	return 0;
}

static int mn_sioext_set_gpio_to_rts(struct mn_sioext_port *port)
{
	u32 regoff, regbit;
	u32 regval;

	regoff = (port->rts_gpio / 8UL);
	regbit = (port->rts_gpio%8UL)*4UL;

	regval = __raw_readl(port->gpio_fsel_membase + (regoff * 4UL));
	regval &= (u32)~(0x0FUL << regbit);
	regval |= (2UL << regbit);
	__raw_writel(regval, (port->gpio_fsel_membase + (regoff * 4UL)));

	return 0;
}
#endif

static void mn_sioext_out_txdata(struct mn_sioext_port *port)
{
	struct circ_buf *xmit = &port->uart.state->xmit;
	unsigned int count = serial_in(port, SIOTOP_TXTVA);
	int	txintr = 1;
	unsigned int	permsec;

	/* Seek the number of possible transfer bytes in 1msec(max 64) */
	permsec = (port->baudrate + 9999) / 10000;

#ifdef USE_SOFTWARE_CTS
	/* if use cts transfer bytes in 0.25msec */
	if (port->crtscts & CRTSCTS) {
		permsec = (port->baudrate + 39999) / 40000;
	}
#endif

	count = min(count, permsec);

	while (count > 0) {
#ifdef USE_SOFTWARE_CTS
		if (port->crtscts & CRTSCTS) {
			if (mn_sioext_read_gpidata(port)) {
				txintr = 0;
				break;
			}
		}
#endif
		serial_out(port, SIOTOP_TXDATA, xmit->buf[xmit->tail]);
		xmit->tail = (xmit->tail + 1) & (UART_XMIT_SIZE - 1);
		port->uart.icount.tx++;
		udelay(1);
		if (uart_circ_empty(xmit)) {
			txintr = 0;
			break;
		}
#ifdef USE_SOFTWARE_CTS
		if ((port->crtscts & CRTSCTS) && (count > 1))
			while(serial_in(port, SIOTOP_TXTVA) != SIOEXT_FIFO_SIZE);
#endif
		count--;
	}
	if (txintr)
		mn_sioext_en_tx_intr(port);
	else
		mn_sioext_dis_tx_intr(port);
}

/**
 * Receive interrupt
 *
 * @param port  serial port
 */
static void mn_sioext_receive_interrupt(struct mn_sioext_port *port)
{
	struct uart_icount *icount = &port->uart.icount;
	u32 status, rxtva;
	int max_count = 256;
	unsigned char ch;
	char flag;

	status = serial_in(port, SIOTOP_STATUS);
	rxtva = serial_in(port, SIOTOP_RXTVA);
	while ((rxtva > 0) && (max_count-- > 0)) {
		ch = (unsigned char)serial_in(port, SIOTOP_RXDATA);
		flag = TTY_NORMAL;
		icount->rx++;

		if (unlikely(status & (SIOTOP_STATUS_RXDFOR | SIOTOP_STATUS_SCAFECLR | SIOTOP_STATUS_SCAPECLR))) {
			if (status & SIOTOP_STATUS_SCAFECLR) {
				dev_err(port->uart.dev, "[mn] framing error\n");
				icount->frame++;
				flag = TTY_FRAME;
			} else if (status & SIOTOP_STATUS_SCAPECLR) {
				dev_dbg(port->uart.dev, "[mn] parity error\n");
				icount->parity++;
				flag = TTY_PARITY;
			}
			if (status & SIOTOP_STATUS_RXDFOR) {
				dev_dbg(port->uart.dev, "[mn] overrun error\n");
				icount->overrun++;
			}

			mn_sioext_clear_receiving_error(port, status);
		}

		if (uart_handle_sysrq_char(&port->uart, ch)) {
			goto ignore_char;
		}

		uart_insert_char(&port->uart, status, SIOTOP_STATUS_RXDFOR, ch, flag);

ignore_char:
		status = serial_in(port, SIOTOP_STATUS);
		rxtva = serial_in(port, SIOTOP_RXTVA);
	}
	spin_unlock(&port->uart.lock);
	tty_flip_buffer_push(&port->uart.state->port);
	spin_lock(&port->uart.lock);
}

/**
 * Transmission interrupt
 *
 * @param port  serial port
 */
static void mn_sioext_transmit_interrupt(struct mn_sioext_port *port)
{
	struct circ_buf *xmit = &port->uart.state->xmit;
#ifdef USE_ADAPTED_WAIT
	int cnt = port->uart.icount.tx;
#endif

	if (port->tx_xchar) {
		serial_out(port, SIOTOP_TXDATA, port->tx_xchar);
		port->uart.icount.tx++;
		port->tx_xchar = 0;
		return;
	}
	if (uart_tx_stopped(&port->uart)) {
		mn_sioext_stop_tx(&port->uart);
		return;
	}
	if (uart_circ_empty(xmit)) {
		mn_sioext_wait_for_tx_complete(port);
		mn_sioext_stop_tx(&port->uart);
		return;
	}
	mn_sioext_out_txdata(port);

	if (uart_circ_chars_pending(xmit) < WAKEUP_CHARS) {
		uart_write_wakeup(&port->uart);
	}
#ifdef USE_ADAPTED_WAIT
	/* At the time of change of the baud rate, it will return to the user context in the shortest. */
	if ((port->uart.icount.tx - cnt) <= SIOEXT_ADAPTED_WAIT_THRESHOLD)
#endif
#ifdef USE_SOFTWARE_CTS
		if (port->crtscts & CRTSCTS)
#endif
			if (uart_circ_empty(xmit)) {
				mn_sioext_wait_for_tx_complete(port);
				mn_sioext_stop_tx(&port->uart);
			}
}

/**
 * SIOEXT interrupt handler
 *
 * @param irq     interrupt number
 * @param dev_id  device id
 * @retval IRQ_HANDLED  the interrupt is handled
 */
static irqreturn_t mn_sioext_interrupt(int irq, void *dev_id)
{
	struct mn_sioext_port *port = dev_id;
	unsigned long flags;
	u32 txtva, rxtva;
	s32 ret;

	spin_lock_irqsave(&port->uart.lock, flags);
#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (port->dma!=NULL) {
		if (irq==0) {
			mn_sioext_receive_dma(port);
			/* need tty_flip_buffer_push(), always call */
			mn_sioext_receive_interrupt(port);
			ret = mn_sioext_rx_dma(port);
			if(ret != 0){
				dev_err(port->uart.dev, "[mn] rx_dma error %s\n",__func__);
			}
		}
		/* else, do nothing. */
	} else {
		rxtva = serial_in(port, SIOTOP_RXTVA);
		if (rxtva != 0) {
			mn_sioext_receive_interrupt(port);
		}
	}
#else
	rxtva = serial_in(port, SIOTOP_RXTVA);
	if (rxtva != 0) {
		mn_sioext_receive_interrupt(port);
	}
#endif
	txtva  = serial_in(port, SIOTOP_TXTVA);
	if (txfifo_usable_size(txtva)) {
		mn_sioext_transmit_interrupt(port);
	}
	spin_unlock_irqrestore(&port->uart.lock, flags);

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (port->dma==NULL) {
		if (port->uart.timeout) {
#ifdef USE_HRTIMER
			hrtimer_start(&port->timer, ktime_set(0, port->uart.timeout * NSEC_PER_MSEC),
				      HRTIMER_MODE_REL);
#else
			mod_timer(&port->timer, jiffies + uart_poll_timeout(&port->uart));
#endif
		}
	}
#else
	if (port->uart.timeout) {
#ifdef USE_HRTIMER
		hrtimer_start(&port->timer, ktime_set(0, port->uart.timeout * NSEC_PER_MSEC),
			      HRTIMER_MODE_REL);
#else
		mod_timer(&port->timer, jiffies + uart_poll_timeout(&port->uart));
#endif
	}
#endif

	return IRQ_HANDLED;
}

/**
 * Return indication of whether the hardware transmit buffer is empty
 *
 * @param uart  uart port
 * @retval  0            transmit buffer is not empty
 * @retval TIOCSER_TEMT  transmit buffer is empty
 */
static unsigned int mn_sioext_tx_empty(struct uart_port *uart)
{
	unsigned int ret = 0;
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	u32 scastr, txtva;

	scastr = serial_in(port, SIOTOP_SCASTR);
	txtva  = serial_in(port, SIOTOP_TXTVA);
	if (txfifo_can_transfer(scastr) &&
		txfifo_usable_size(txtva)) {
		ret = TIOCSER_TEMT;
	}
	return ret;
}

/**
 * Set the modem control lines (we don't have any)
 *
 * @param uart   uart port
 * @param mctrl  modem control flag
 */
static void mn_sioext_set_mctrl(struct uart_port *uart, unsigned int mctrl)
{
}

/**
 * Get the modem control line statuses
 *
 * @param uart  uart port
 * @return modem  control line status
 */
static unsigned int mn_sioext_get_mctrl(struct uart_port *uart)
{
	return TIOCM_CAR | TIOCM_CTS | TIOCM_DSR;
}

/**
 * Stop transmitting characters
 *
 * @param uart  uart port
 */
static void mn_sioext_stop_tx(struct uart_port *uart)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);

	mn_sioext_dis_tx_intr(port);
}

/**
 * Start transmitting characters
 *
 * @param uart  uart port
 */
static void mn_sioext_start_tx(struct uart_port *uart)
{
#ifdef USE_MULTIPOINT_TRANSMIT
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	struct circ_buf *xmit = &port->uart.state->xmit;

	/* At the time of change of the baud rate, it will return to the user context in the shortest. */
	if (CIRC_CNT(xmit->head, xmit->tail, UART_XMIT_SIZE) > SIOEXT_ADAPTED_WAIT_THRESHOLD) {
		mn_sioext_out_txdata(port);
	}
#endif
}

/**
 * Stop receiving characters
 * - called while the port is being closed
 *
 * @param uart  uart port
 */
static void mn_sioext_stop_rx(struct uart_port *uart)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	u32 control;

	control = serial_in(port, SIOTOP_RXCNT);
	control &= ~(SIOTOP_RXCNT_RXD_EN | SIOTOP_RXCNT_EI);
	serial_out(port, SIOTOP_RXCNT, control);

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (port->dma!=NULL) {
		mn_sioext_receive_dma(port);
		/* need tty_flip_buffer_push(), always call */
		mn_sioext_receive_interrupt(port);
	}
#endif
}

/**
 * Enable modem status interrupts
 *
 * @param uart  uart port
 */
static void mn_sioext_enable_ms(struct uart_port *uart)
{
}

/**
 * Transmit or cease transmitting a break signal
 *
 * @param port  uart port
 * @param ctl   break control flag
 *              1: break signal on
 *              0: break signal off
 */
static void mn_sioext_break_ctl(struct uart_port *uart, int ctl)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	u32 control;

	control = serial_in(port, SIOTOP_SCACTR);
	if (ctl) {
		port->tx_break = 1;
		control |= SIOTOP_SCACTR_SCABRE;
	} else {
		port->tx_break = 0;
		control &= ~SIOTOP_SCACTR_SCABRE;
	}
	serial_out(port, SIOTOP_SCACTR, control);
#if 0
	mn_sioext_en_tx_intr(port);
#endif
}

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
/**
 * callback for rx complete
 *
 * @param param			serial port address
 */
static void mn_sioext_dma_rx_complete(void *param)
{
#ifdef sioext_dbg
	struct mn_sioext_port *port = (struct mn_sioext_port*)param;
	dev_info(port->uart.dev, "%s:%d start", __func__, __LINE__);
#endif

	mn_sioext_interrupt(0, param);
}

/**
 * Data Get from DMA Buffer
 *
 * @param up			serial port
 */
static void mn_sioext_receive_dma(struct mn_sioext_port *port)
{
	struct mn_sioext_dma	*dma = port->dma;
	struct tty_port		*tty_port = &port->uart.state->port;
	struct dma_tx_state	state;
	s32			sio_count;
	s32    ret;
	enum dma_status	dma_stat;

#ifdef sioext_dbg
	pr_debug("%s: id=%d\n", __func__, p->uart->line);
#endif
	if (dma->rx_running) {
#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
		if(port->rts_gpio>0){
			mn_sioext_set_rts_to_gpio(port);
			udelay(port->fifo_flush_delay_us);
		}
#endif
		dmaengine_pause(dma->rxchan);
		dma_stat = dmaengine_tx_status(dma->rxchan, dma->rx_cookie, &state);
		dmaengine_terminate_all(dma->rxchan);
		if (dma_stat != DMA_ERROR) {
			dma_sync_single_for_cpu(dma->rxchan->device->dev, dma->rx_addr,
						dma->rx_size, DMA_FROM_DEVICE);

			sio_count = (s32)dma->rx_size - (s32)state.residue;

			if (sio_count>0L) {
				ret = tty_insert_flip_string(tty_port, dma->rx_buf, (u32)sio_count);
				if (ret!=sio_count) {
					dev_err(port->uart.dev, "tty_insert_flip_string error! ret=%d/count=%d\n", ret, sio_count);
				}
				port->uart.icount.rx += (u32)sio_count;
			}
		}
#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
		if(port->rts_gpio>0){
			mn_sioext_set_gpio_to_rts(port);
		}
#endif
		dma->rx_running = 0U;
	}
}

/**
 * Start DMA
 *
 * @param up			serial port
 */
static s32 mn_sioext_rx_dma(struct mn_sioext_port *port)
{
	struct mn_sioext_dma		*dma = port->dma;
	struct dma_async_tx_descriptor	*desc;

#ifdef sioext_dbg
	pr_debug("%s: id=%d\n",	__func__, port->uart.line);
#endif
	
	/* Evacuation of the requested size */
	dma->rx_size = PAGE_SIZE;

	desc = dmaengine_prep_slave_single(dma->rxchan, dma->rx_addr,
					   dma->rx_size, DMA_DEV_TO_MEM,
					   DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
	if (!desc){
		return -EBUSY;
	}

	dma->rx_running = 1U;

	desc->callback = mn_sioext_dma_rx_complete;
	desc->callback_param = port;

	dma->rx_cookie = dmaengine_submit(desc);

	dma_sync_single_for_device(dma->rxchan->device->dev, dma->rx_addr,
				   dma->rx_size, DMA_FROM_DEVICE);

	dma_async_issue_pending(dma->rxchan);

#if 1	/* avoid sioext-xdma problem. */
	if (serial_in(port, SIOTOP_RXTVA) >= port->recv_req_threshold) {
		serial_out(port, SIOTOP_RXTRS, port->uart.fifosize);
		serial_out(port, SIOTOP_RXTRS, port->recv_req_threshold);
	}
#endif

	return 0;
}

/**
 * Setup DMA
 *
 * @param param		void *		serial port
 */
static s32 mn_sioext_request_dma(struct mn_sioext_port *port)
{
	struct mn_sioext_dma	*dma = port->dma;
	dma_cap_mask_t		mask;

#ifdef sioext_dbg
	pr_debug("%s: request DMA id=%d\n", __func__, port->uart.line);
#endif

	/* Default slave configuration parameters */
	dma->rxconf.direction		= DMA_DEV_TO_MEM;
	dma->rxconf.src_addr_width	= DMA_SLAVE_BUSWIDTH_1_BYTE;
	dma->rxconf.src_addr		= port->uart.mapbase + SIOTOP_RXDATA;
	dma->rxconf.src_maxburst        = port->recv_req_threshold;

	dma_cap_zero(mask);
	dma_cap_set(DMA_SLAVE, mask);

	/* Get a channel for RX */
	dma->rxchan = dma_request_slave_channel_compat(mask,
						       dma->fn, dma->rx_param,
						       port->uart.dev, "rx");
	dma->rx_chan_id = dma->rxchan->chan_id;
	if (!dma->rxchan) {
		pr_err("%s: request DMA rx channel failed id=%d\n",
			__func__, port->uart.line);
		return -ENODEV;
	}

	dmaengine_slave_config(dma->rxchan, &dma->rxconf);

	/* RX buffer */
	dma->rx_size = PAGE_SIZE;

	dma->rx_buf = dma_alloc_coherent(dma->rxchan->device->dev, dma->rx_size,
					&dma->rx_addr, GFP_KERNEL);
	if (!dma->rx_buf) {
		dma_release_channel(dma->rxchan);
		return -ENOMEM;
	}

	dev_dbg_ratelimited(port->uart.dev, "got both dma channels\n");

	return 0;
}

/**
 * 
 *
 * @param struct mn_sioext_port *	p		serial port
 */
static void mn_sioext_release_dma(struct mn_sioext_port *port)
{
	struct mn_sioext_dma *dma = port->dma;

#ifdef sioext_dbg
	pr_debug("%s: release DMA id=%d\n", __func__, port->uart.line);
#endif
	if (!dma){
		return;
	}

	/* Release RX resources */
	dmaengine_terminate_all(dma->rxchan);
	dma_free_coherent(dma->rxchan->device->dev, dma->rx_size, dma->rx_buf,
			  dma->rx_addr);
	dma_release_channel(dma->rxchan);
	dma->rxchan = NULL;
	dma->rx_chan_id = SIOEXT_XDMA_CH_NOTATTACH;

	dev_dbg_ratelimited(port->uart.dev, "dma channels released\n");
}

static bool mn_dma_filter(struct dma_chan *chan, void *param)
{
	struct mn_sioext_priv *data = param;

	return chan->chan_id == data->dma.rx_chan_id;
}
#endif /* CONFIG_SERIAL_SIOEXT_MN_XDMA */

/**
 * Register interrupts and enable the port for reception
 *
 * @param uart  uart port
 * @retval 0  Succeed
 * @retval -EBUSY  Registration failure of the interrupt handler
 */
static int mn_sioext_startup(struct uart_port *uart)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	s32	ret;
#endif
	u32 control, threshold;

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	 if (port->dma==NULL) {
		if (request_irq(port->rx_irq, mn_sioext_interrupt,
				IRQF_DISABLED, "sioext-rx", port) < 0) {
			goto error1;
		}
	}
#else
	if (request_irq(port->rx_irq, mn_sioext_interrupt,
			IRQF_DISABLED, "sioext-rx", port) < 0) {
		goto error1;
	}
#endif
	if (request_irq(port->tx_irq, mn_sioext_interrupt,
			IRQF_DISABLED, "sioext-tx", port) < 0) {
		goto error2;
	}

	/* set TX threshold */
	threshold = uart->fifosize;
	serial_out(port, SIOTOP_TXTRS, threshold);

	/* send FIFO clear, intr enable */
	control = serial_in(port, SIOTOP_TXCNT);
	control &= ~SIOTOP_TXCNT_EI;
	control |= (SIOTOP_TXCNT_TXD_EN | SIOTOP_TXCNT_FIFO_CLR);
	serial_out(port, SIOTOP_TXCNT, control);

	/* set RX threshold */
#ifdef CONFIG_SERIAL_SIOEXT_RECV_THRES_DT
	serial_out(port, SIOTOP_RXTRS, port->recv_req_threshold);
#else
	threshold = (uart->timeout) ? SIOEXT_RX_TIMEOUT_THRESHOLD : SIOEXT_RX_DEFAULT_THRESHOLD;
	serial_out(port, SIOTOP_RXTRS, threshold);
#endif

	/* receive FIFO clear, intr enable */
	control = serial_in(port, SIOTOP_RXCNT);
	control |= (SIOTOP_RXCNT_RXD_EN | SIOTOP_RXCNT_EI | SIOTOP_RXCNT_FIFO_CLR);
	serial_out(port, SIOTOP_RXCNT, control);

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (port->dma != NULL) {
		ret = mn_sioext_request_dma(port);
		if (ret != 0L) {
			pr_err("request DMA failed %d\n", ret);
			port->dma = NULL;
			goto error3;
		}
		ret = mn_sioext_rx_dma(port);
		if(ret != 0L){
			dev_err(port->uart.dev, "[mn] rx_dma error %s\n",__func__);
		}
	}
#endif	

	if (uart->timeout) {
#ifdef USE_HRTIMER
		hrtimer_start(&port->timer, ktime_set(0, port->uart.timeout * NSEC_PER_MSEC),
			      HRTIMER_MODE_REL);
#else
		mod_timer(&port->timer, jiffies + uart_poll_timeout(&port->uart));
#endif
	}

	return 0;

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
error3:
	free_irq(port->tx_irq, port);
error2:
	if (port->dma==NULL) {
		free_irq(port->rx_irq, port);
	}
#else
error2:
	free_irq(port->rx_irq, port);
#endif
error1:
	return -EBUSY;
}

/**
 * Shutdown the port and release interrupts
 *
 * @param uart  uart port
 */
static void mn_sioext_shutdown(struct uart_port *uart)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	u32 control, config;

	/* IP reset */
	config = serial_in(port, SIOTOP_CNFIG);
	config |= SIOTOP_CNFIG_RESET;
	serial_out(port, SIOTOP_CNFIG, config);

	/* receve: intr disable / FIFO clear / function disable */
	control = serial_in(port, SIOTOP_RXCNT);
	control &= ~(SIOTOP_RXCNT_EI | SIOTOP_RXCNT_RXD_EN);
	control |= SIOTOP_RXCNT_FIFO_CLR;
	serial_out(port, SIOTOP_RXCNT, control);

	/* send: intr disable / FIFO clear / function disable */
	control = serial_in(port, SIOTOP_TXCNT);
	control &= ~(SIOTOP_TXCNT_EI | SIOTOP_TXCNT_TXD_EN);
	control |= SIOTOP_TXCNT_FIFO_CLR;
	serial_out(port, SIOTOP_TXCNT, control);

	control = serial_in(port, SIOTOP_SCACTR);
	control &= (~SIOTOP_SCACTR_SCATEN & ~SIOTOP_SCACTR_SCAREN);
	serial_out(port, SIOTOP_SCACTR, control);

	if (uart->timeout) {
#ifdef USE_HRTIMER
		hrtimer_cancel(&port->timer);
#else
		del_timer_sync(&port->timer);
#endif
	}

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	/* Intr Handler unregister */
	free_irq(port->tx_irq, port);

	/* Release DMA resource */
	if (port->dma != NULL){
		mn_sioext_release_dma(port);
	}else{
		free_irq(port->rx_irq, port);
	}
#else
	/* Intr Handler unregister */
	free_irq(port->rx_irq, port);
	free_irq(port->tx_irq, port);
#endif
}

/**
 * According to the specified baudrate value, the update of the minute cycle register value.
 *
 * @param port		serial port
 * @param baudrate	change the baudrate value
 * @param exclk		SIOTOP_CYCLE register value
 * @retval 0		Success
 * @retval -EINVAL  	baudrate is illegality
 */
#ifdef CONFIG_MACH_GERDACDASH
static int mn_sioext_get_exclk(struct mn_sioext_port *port, int baudrate, u32 *exclk)
{
	u32 sio_div, div_mod, assc;
	u32 clk_calc, clk_mod;

	if (DIV_ROUND_CLOSEST(port->uart.uartclk/16U, 0xFFFU+1U) > baudrate ||
	    baudrate > DIV_ROUND_CLOSEST(port->uart.uartclk/16U, 2U))
		return -EINVAL;

	/* Calculate value of assc. */
	assc = (port->uart.uartclk / (16U * (u32)baudrate)) - 1U;

	/* Difference between actual clock and calculate clock. */
	clk_calc = 16U * (assc + 1U) * (u32)baudrate;
	clk_mod = port->uart.uartclk - clk_calc;

	/* Calculate value of divmode. */
	sio_div = clk_mod / (u32)baudrate;
	div_mod = clk_mod % (u32)baudrate;

	/* Correction prosessing to minimize deifference. */
	if(div_mod > ((u32)baudrate / 2U)) {
		sio_div += 1U;
		if(sio_div == 16U) {
			assc += 1U;
			sio_div = 0U;
		}
	}

	/* Set divmode and assc to register. */
	sio_div = sio_div << 12U;
	*exclk |= sio_div;
	*exclk |= assc;
	if (port->uart.uartclk == 200000000U){
		*exclk |= 0x00010000U;
	}

	return 0;
}
#elif defined(CONFIG_MACH_GERDAC)
static int mn_sioext_get_exclk(struct mn_sioext_port *port, int baudrate, u32 *exclk)
{
	int	i, mindiff;
	u64	tmp;
	int	cycle[DIVMODE_NUMB], dmode[DIVMODE_NUMB], ldlt[DIVMODE_NUMB];
	const int divmode[] = {
		10000,
		5000,
		2500,
		1250,
		625,
	};

	if (DIV_ROUND_CLOSEST(port->uart.uartclk/8, 0xFFF+1) > baudrate ||
	    baudrate > DIV_ROUND_CLOSEST(port->uart.uartclk/8, 2))
		return -EINVAL;
	tmp = (u64)((u64)port->uart.uartclk/8 * FIXED_DEC);
	cycle[0] = DIV_ROUND_CLOSEST_ULL(tmp, baudrate);
	for(i = 0; i < DIVMODE_NUMB; i++) {
		cycle[i] = cycle[0] - divmode[i];
		dmode[i] = cycle[i] % FIXED_DEC;
		if ((cycle[i]-FIXED_DEC) >= 0)
			ldlt[i] = min(dmode[i], FIXED_DEC-dmode[i]);
		else
			ldlt[i] = dmode[i];
	}
	for(i = mindiff = 0; i < DIVMODE_NUMB; i++) {
		if (ldlt[mindiff] > ldlt[i])
			mindiff = i;
	}
	*exclk = DIV_ROUND_CLOSEST(cycle[mindiff], FIXED_DEC);
	if (mindiff != 0)
		*exclk |= 0x00001000 << (mindiff - 1);

	return 0;
}
#endif

/**
 * Set the terminal I/O parameters
 *
 * @param uart  uart port
 * @param new   termios to be set up from now on
 * @param old   termios before a setup
 */
static void mn_sioext_set_termios(struct uart_port *uart,
				  struct ktermios *new,
				  struct ktermios *old)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	unsigned cflag;
#ifdef CONFIG_MACH_GERDACDASH
	int baud, bits;
#elif defined(CONFIG_MACH_GERDAC)
	int baud, bits, xdiv;
#endif
	u32 cycle, scactr, tmp, cnfig, exclk = 0;
	unsigned long flags;

	/* IP reset */
	cnfig = serial_in(port, SIOTOP_CNFIG);
	cnfig |= SIOTOP_CNFIG_RESET;
	serial_out(port, SIOTOP_CNFIG, cnfig);

	/* Set byte size */
	cflag = new->c_cflag;
	switch (cflag & CSIZE) {
	case CS7:
		scactr = SIOTOP_SCACTR_CLN_7BIT;
		bits = 9;
		break;
	case CS8:
		scactr = SIOTOP_SCACTR_CLN_8BIT;
		bits = 10;
		break;
	default:
		scactr = SIOTOP_SCACTR_CLN_8BIT;
		bits = 10;
		break;
	}

	/* Set stop bit mode */
	if (cflag & CSTOPB) {
		scactr |= SIOTOP_SCACTR_STB_2BIT;
		bits++;
	}

	/* Set parity bit mode */
	if (cflag & PARENB) {
		bits++;
		if (cflag & PARODD) {
			scactr |= SIOTOP_SCACTR_ODD;
		} else if (cflag & CMSPAR) {
			scactr |= SIOTOP_SCACTR_FIXED0;
		} else {
			scactr |= SIOTOP_SCACTR_EVEN;
		}
	}

	/* change protocol start-stop transmission */
	scactr |= (SIOTOP_SCACTR_SCAPTL_SYNC | SIOTOP_SCACTR_CK_IOCLK_16);

	/* Determine divisor based on baud rate */
	baud = uart_get_baud_rate(&port->uart, new, old, 0,
				  port->uart.uartclk/8);
	if (!baud) {
		baud = 9600;	/* B0 transition handled in rs_set_termios */
	}

#ifdef CONFIG_MACH_GERDACDASH
	cycle = __raw_readl(port->uart.membase + SIOTOP_CYCLE);
	if (baud != port->baudrate) {
		if(mn_sioext_get_exclk(port, baud, &exclk) != 0)
			dev_err(port->uart.dev,
				"setting the minute period failed\n");
		else {
			cycle = exclk;
			port->baudrate = baud;
		}
	}
#elif defined(CONFIG_MACH_GERDAC)
	if (chiprevst == CHIPREVST_CHIPREV_ES2) {
		cycle = __raw_readl(port->uart.membase + SIOTOP_CYCLE);
		if (baud != port->baudrate) {
			if(mn_sioext_get_exclk(port, baud, &exclk) != 0)
				dev_err(port->uart.dev,
					"setting the minute period failed\n");
			else {
				cycle = exclk;
				port->baudrate = baud;
			}
		}
	} else {
		xdiv = 1;
		if (baud == 134) {
			baud = 269;	/* 134 is really 134.5 */
			xdiv = 2;
		}

		/* round(uartclk / (baud / xdiv) / 2 - 1) */
		cycle = (port->uart.uartclk / 8 / (baud / xdiv) - 1) / 2;
		port->baudrate = baud;
	}
#endif
#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
	if(port->rts_gpio>0){
		port->fifo_flush_delay_us = ((u32)port->recv_req_threshold * SIOEXT_FIFO_FLUSH_MARGIN) + 
						(SIOEXT_BAUDRATE_PER_MINUTE / port->baudrate) + 1UL;
	}
#endif
#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	dev_info(port->uart.dev, "baudrate(%d)SIOTOP_CYCLE(%04x) / dma timeout=%d thres=%d\n",
		 baud, cycle, port->uart.timeout, port->recv_req_threshold);
#else
	dev_info(port->uart.dev, "baudrate(%d)SIOTOP_CYCLE(%04x)\n",
		 baud, cycle);
#endif

	/* make the changes */
	spin_lock_irqsave(&port->uart.lock, flags);

#ifdef USE_SOFTWARE_CTS
	if (port->capabilities & UART_CAP_AFE) {
		if (port->frtscts == 1) {
			port->crtscts = CRTSCTS;
			mn_sioext_set_rtsctl(port, CRTSCTS);
		} else {
			if (cflag & CRTSCTS) {
				port->crtscts = CRTSCTS;
			} else {
				port->crtscts = 0;
			}
			mn_sioext_set_rtsctl(port, cflag & CRTSCTS);
		}
	} else {
		mn_sioext_set_rtsctl(port, CRTSCTS);
	}
#else
	mn_sioext_set_rtsctl(port, CRTSCTS);
#endif

	/* set prescaler */
	while(serial_in(port, SIOTOP_SCASTR) &
	      (SIOTOP_SCASTR_TBSY | SIOTOP_SCASTR_RBSY));
	serial_out(port, SIOTOP_CYCLE, cycle);

	tmp = 0 | SIOTOP_SCACTR_CK_IOCLK_16;
	serial_out(port, SIOTOP_SCACTR, tmp);

	/* set up parity check flag */
	port->uart.read_status_mask = (1 << TTY_NORMAL) | (1 << TTY_OVERRUN);
	if (new->c_iflag & INPCK) {
		port->uart.read_status_mask |=
			(1 << TTY_PARITY) | (1 << TTY_FRAME);
	}
	if (new->c_iflag & (BRKINT | PARMRK)) {
		port->uart.read_status_mask |= (1 << TTY_BREAK);
	}

	/* characters to ignore */
	port->uart.ignore_status_mask = 0;
	if (new->c_iflag & IGNPAR) {
		port->uart.ignore_status_mask |=
			(1 << TTY_PARITY) | (1 << TTY_FRAME);
	}
	if (new->c_iflag & IGNBRK) {
		port->uart.ignore_status_mask |= (1 << TTY_BREAK);
		/*
		 * If we're ignoring parity and break indicators,
		 * ignore overruns to (for real raw support).
		 */
		if (new->c_iflag & IGNPAR) {
			port->uart.ignore_status_mask |= (1 << TTY_OVERRUN);
		}
	}

	/* Ignore all characters if CREAD is not set */
	if ((new->c_cflag & CREAD) == 0) {
		port->uart.ignore_status_mask |= (1 << TTY_NORMAL);
	}

	tmp = serial_in(port, SIOTOP_SCACTR);
	scactr |= (tmp | (SIOTOP_SCACTR_SCATEN | SIOTOP_SCACTR_SCAREN));
	serial_out(port, SIOTOP_SCACTR, scactr);

	cnfig = serial_in(port, SIOTOP_CNFIG);
	cnfig |= (SIOTOP_CNFIG_RXC_TXC | SIOTOP_CNFIG_DIR_DI | SIOTOP_CNFIG_DOE);
	serial_out(port, SIOTOP_CNFIG, cnfig);

	spin_unlock_irqrestore(&port->uart.lock, flags);
}

/**
 * Return description of port type
 *
 * @param uart  uart port
 * @return  port description
 */
static const char *mn_sioext_type(struct uart_port *uart)
{
	return "MN-SIOEXT";
}

/**
 * Request I/O and memory regions for port
 *
 * @param uart  uart port
 * @retval  0  success
 * @retval <0  failure
 */
static int mn_sioext_request_port(struct uart_port *uart)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	void *map_adr;

	if (!uart->mapbase) {
		return 0;
	}
	map_adr = ioremap_nocache(port->uart.mapbase, SIOTOP_REG_SIZE);
	if (!map_adr) {
		return -ENOMEM;
	}
	uart->membase = (void *)map_adr;

	request_mem_region((unsigned long)port->uart.mapbase, SIOTOP_REG_SIZE, port->name);
	return 0;
}

/**
 * Configure the type and reserve the ports
 *
 * @param uart  uart port
 * @param type
 */
static void mn_sioext_config_port(struct uart_port *uart, int type)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);

	port->uart.type = PORT_MN_SIOEXT;

	mn_sioext_request_port(uart);
}

/**
 * Release I/O and memory regions in use by port
 *
 * @param uart  uart port
 */
static void mn_sioext_release_port(struct uart_port *uart)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);

	iounmap(port->uart.membase);

	release_mem_region((unsigned long)port->uart.mapbase, SIOTOP_REG_SIZE);
}

/**
 * Verify serial parameters are suitable for this port type
 *
 * @param uart  uart port
 * @param ss    serial information
 * @retval 0  success
 * @retval <0 failure
 */
static int mn_sioext_verify_port(struct uart_port *uart,
				 struct serial_struct *ss)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);
	void *mapbase = (void *) (unsigned long) port->uart.mapbase;

	/* these things may not be changed */
	if (ss->irq		!= port->uart.irq	||
	    ss->port		!= port->uart.iobase	||
	    ss->io_type		!= port->uart.iotype	||
	    ss->iomem_base	!= mapbase ||
	    ss->iomem_reg_shift	!= port->uart.regshift	||
	    ss->hub6		!= port->uart.hub6	||
	    ss->xmit_fifo_size	!= port->uart.fifosize) {
		return -EINVAL;
	}

	if (ss->type != port->uart.type) {
		return -EINVAL;
	}

	if (ss->type != PORT_MN_SIOEXT) {
		return -EINVAL;
	}

	return 0;
}

/**
 * It waits until transmission becomes possible
 *
 * @param port  serial port
 * @retval 0           success
 * @retval -EREMOTEIO  time out error
 */
static int mn_sioext_wait_for_enable_transfer(struct mn_sioext_port *port)
{
	int ret = 0;
	unsigned int tmout = 10000;
	u32 scastr, txtva;

	scastr = serial_in(port, SIOTOP_SCASTR);
	txtva  = serial_in(port, SIOTOP_TXTVA);
	while (!(txfifo_can_transfer(scastr) &&
		 txfifo_usable_size(txtva))) {
		if (--tmout == 0) {
			dev_dbg(port->uart.dev, "[mn] enable wait timeout\n");
			ret = -EREMOTEIO;
			break;
		}
		udelay(1);
		scastr = serial_in(port, SIOTOP_SCASTR);
		txtva  = serial_in(port, SIOTOP_TXTVA);
	}
	return ret;
}

/**
 * It waits until transmission complete.
 *
 * @param port  serial port
 * @retval 0           success
 * @retval -EREMOTEIO  time out error
 */
static int mn_sioext_wait_for_tx_complete(struct mn_sioext_port *port)
{
	int ret = 0;
	unsigned int tmout = 10000;
	u32 scastr, txtva;

	scastr = serial_in(port, SIOTOP_SCASTR);
	txtva  = serial_in(port, SIOTOP_TXTVA);
	while ((txfifo_is_empty(&port->uart, txtva) == 0) ||
	       (txfifo_can_transfer(scastr) == 0)) {
		if (--tmout == 0) {
			dev_dbg(port->uart.dev, "[mn] tx wait timeout\n");
			ret = -EREMOTEIO;
			break;
		}
		udelay(1);
		scastr = serial_in(port, SIOTOP_SCASTR);
		txtva  = serial_in(port, SIOTOP_TXTVA);
	}
	return ret;
}

/**
 * One character is outputted in console processing
 *
 * @param uart  uart port
 * @param ch    output character
 */
static void mn_sioext_console_putchar(struct uart_port *uart, int ch)
{
	struct mn_sioext_port *port =
		container_of(uart, struct mn_sioext_port, uart);

	/* ch -> trans buffer */
	if (!mn_sioext_wait_for_enable_transfer(port)) {
		serial_out(port, SIOTOP_TXDATA, ch);
	}
}


static struct uart_driver mn_sioext_driver;
static struct console mn_sioext_console = {
	.name		= "ttySM",
	.write		= mn_sioext_console_write,
	.device		= uart_console_device,
	.setup		= mn_sioext_console_setup,
	.flags		= CON_PRINTBUFFER,
	.index		= -1,
	.data		= &mn_sioext_driver,
};

static struct uart_driver mn_sioext_driver = {
	.owner		= NULL,
	.driver_name	= "sioext-serial",
	.dev_name	= "ttySM",
	.major		= TTY_MAJOR,
	.minor		= 128,
	.nr		= NR_PORTS,
	.cons		= &mn_sioext_console,
};

/*
 * list of available serial ports
 */
static struct mn_sioext_port mn_sioext_ports[NR_PORTS];

/**
 * Print a string to the serial port without disturbing the real user
 * of the port too much
 * - the console must be locked by the caller
 *
 * @param co     console
 * @param s      pointer of output buffer
 * @param count  ouput count
 */
static void mn_sioext_console_write(struct console *co,
				    const char *s, unsigned count)
{
	struct mn_sioext_port *port;
	unsigned long flags;
	int locked = 1;
	u32 control, tmp;

	port = &mn_sioext_ports[co->index];

	local_irq_save(flags);
	if (port->uart.sysrq) {
		locked = 0;
	} else if (oops_in_progress) {
		locked = spin_trylock(&port->uart.lock);
	} else {
		spin_lock(&port->uart.lock);
	}

	control = serial_in(port, SIOTOP_TXCNT);
	tmp = control;
	if (!(tmp & SIOTOP_TXCNT_TXD_EN)) {
		tmp &= ~SIOTOP_TXCNT_EI;
		tmp |= (SIOTOP_TXCNT_FIFO_CLR | SIOTOP_TXCNT_TXD_EN);
		serial_out(port, SIOTOP_TXCNT, tmp);
	}

	uart_console_write(&port->uart, s, count, mn_sioext_console_putchar);

	mn_sioext_wait_for_tx_complete(port);

	serial_out(port, SIOTOP_TXCNT, control);

	if (locked) {
		spin_unlock(&port->uart.lock);
	}
	local_irq_restore(flags);
}

/**
 * Set up a serial port as a console
 * - construct a cflag setting for the first rs_open()
 * - initialize the serial port
 * - return non-zero if we didn't find a serial port.
 *
 * @param co       console
 * @param options  configuration information of a console
 * @retval 0   success
 * @retval <0  failure
 **/
static int __init mn_sioext_console_setup(struct console *co, char *options)
{
	struct mn_sioext_port *port;
	int parity = 'n', baud = 9600, bits = 8, flow = 0;

	if ((co->index < 0) || (co->index > (NR_PORTS - 1))) {
		return -ENODEV;
	}

	port = &mn_sioext_ports[co->index];
	if (!port->uart.membase) {
		return -ENODEV;
	}

	if (options)
		uart_parse_options(options, &baud, &parity, &bits, &flow);

	return uart_set_options(&port->uart, co, baud, parity, bits, flow);
}

/**
 * Register console
 *
 * @return 0  success
 */
static int __init mn_sioext_console_init(void)
{
	register_console(&mn_sioext_console);
	return 0;
}

console_initcall(mn_sioext_console_init);

#ifdef CONFIG_MACH_GERDAC
/**
 * Reading of CHIPREVST register
 *
 * @param ofdev		Platform device
 * @retval 0		Success
 * @retval -ENOMEM	Memory map could not be acquired
 */
static int mn_sioext_get_lsirevision(struct platform_device *ofdev)
{
	unsigned char __iomem	*revreg;

	revreg = ioremap(CHIPREVST_ADDR, CHIPREVST_SIZE);
	if (revreg == 0) {
		dev_err(&ofdev->dev, "failed to ioremap CHIPREVST\n");
		return  -ENOMEM;
	}

	chiprevst = __raw_readl(revreg);

	iounmap(revreg);

	return 0;
}
#endif

#ifdef USE_HRTIMER
static enum hrtimer_restart mn_sioext_timeout(struct hrtimer *data)
{
	struct mn_sioext_port *port = container_of(data, struct mn_sioext_port, timer);

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA	/* restart timer */
	if (port->dma!=NULL) {
		mn_sioext_interrupt(0, port);
		hrtimer_start(&port->timer, ktime_set(0, port->uart.timeout * NSEC_PER_MSEC), HRTIMER_MODE_REL);
	}else{
		mn_sioext_interrupt(port->rx_irq, port);
	}
#else
	mn_sioext_interrupt(port->rx_irq, port);
#endif

	return HRTIMER_NORESTART;
}
#else
static void mn_sioext_timeout(unsigned long data)
{
	struct mn_sioext_port *port = (struct mn_sioext_port *)data;

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA	/* restart timer */
	if (port->dma!=NULL) {
		mn_sioext_interrupt(0, port);
		mod_timer(&port->timer, jiffies + uart_poll_timeout(&port->uart));
	}else{
		mn_sioext_interrupt(port->rx_irq, port);
	}

#else
	mn_sioext_interrupt(port->rx_irq, port);
#endif
}
#endif

/**
 * Fill a struct uart_port for a given device node
 *
 * @param ofdev  Platform device
 * @param type   UART type
 * @param port   UART port
 * @param priv   Driver private data
 * @retval 0        Success
 * @retval -EINVAL  The resource definition is incorrectly
 * @retval -ENOENT  The clk definition is incorrectly
 */
static int of_platform_serial_setup(struct platform_device *ofdev,
				    int type, struct mn_sioext_port *port,
				    struct mn_sioext_priv *priv)
{
	struct resource *regs = platform_get_resource(ofdev, IORESOURCE_MEM, 0);
	int tx_irq = platform_get_irq_byname(ofdev, "tx");
	int rx_irq = platform_get_irq_byname(ofdev, "rx");
	struct device_node *np = ofdev->dev.of_node;
	u32 prop;

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	u32 dma_flg;

	if (of_find_property(np, "dmas", NULL)!=NULL) {
		dma_flg = 1U;
	}else{
		dma_flg = 0U;
	}
#endif

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (dma_flg == 1U) {
		if ((regs == NULL) || (tx_irq < 0)) {
			dev_err(&ofdev->dev, "[mn] missing registers or irq\n");
			return -EINVAL;
		}
	}else{
		if ((regs == NULL) || (rx_irq < 0) || (tx_irq < 0)) {
			dev_err(&ofdev->dev, "[mn] missing registers or irq\n");
			return -EINVAL;
		}
	}
#else
	if ((regs == NULL) || (rx_irq < 0) || (tx_irq < 0)) {
		dev_err(&ofdev->dev, "[mn] missing registers or irq\n");
		return -EINVAL;
	}
#endif

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (dma_flg == 1U) {
		port->uart.irq = tx_irq;
	}else{
		port->uart.irq = rx_irq;
		port->rx_irq = rx_irq;
	}
	port->tx_irq = tx_irq;
#else
	port->uart.irq = rx_irq;
	port->rx_irq = rx_irq;
	port->tx_irq = tx_irq;
#endif

	/* Get clk rate through clk driver if present */
	priv->clk = clk_get(&ofdev->dev, NULL);
	if (IS_ERR(priv->clk)) {
		dev_warn(&ofdev->dev, "[mn] clk not defined\n");
		return PTR_ERR(priv->clk);
	}
	clk_prepare_enable(priv->clk);
#ifdef CONFIG_MACH_GERDACDASH
	port->uart.uartclk = clk_get_rate(priv->clk);
#else
	port->uart.uartclk = clk_get_rate(priv->clk) / 2;
#endif

	port->uart.mapbase = regs->start;

	/* Check for fifo size */
	if (of_property_read_u32(np, "fifo-size", &prop) == 0) {
		port->uart.fifosize = prop;
	} else {
		port->uart.fifosize = SIOEXT_FIFO_SIZE;
	}

	if (of_property_read_u32(np, "timeout", &prop) == 0) {
#ifdef USE_HRTIMER
		hrtimer_init(&port->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
#else
		init_timer(&port->timer);
		port->timer.data = (unsigned long)port;
#endif
		port->uart.timeout = prop;
		port->timer.function = mn_sioext_timeout;
	}

#ifdef CONFIG_SERIAL_SIOEXT_RECV_THRES_DT
	if (of_property_read_u32(np, "fifo-recv-threshold", &prop) == 0) {
		port->recv_req_threshold = prop;
	} else {
		port->recv_req_threshold = (port->uart.timeout) ? SIOEXT_RX_TIMEOUT_THRESHOLD : SIOEXT_RX_DEFAULT_THRESHOLD;
	}
#endif

	port->uart.iotype = UPIO_MEM32;
	port->uart.type = type;
	port->uart.flags = UPF_SHARE_IRQ | UPF_BOOT_AUTOCONF | UPF_IOREMAP |
		UPF_FIXED_PORT | UPF_FIXED_TYPE | UPF_SKIP_TEST;
#ifdef USE_SOFTWARE_CTS
	port->capabilities = 0;
	port->crtscts = 0;
	port->frtscts = 0;
	port->cts_gpio = -1;
	if (of_property_read_bool(np, "auto-flow-control")) {
		port->capabilities = UART_CAP_AFE;
	}
	if (of_property_read_bool(np, "force-auto-flow-control")) {
		port->frtscts = 1;
	}
	if (of_property_read_u32(np, "cts-gpio-number", &prop) == 0) {
		if (0 <= prop && prop <= 194) {
			port->cts_gpio = prop;
		} else {
			dev_err(&ofdev->dev, "cts-gpio-number is invalid parameter\n");
			return -EINVAL;
		}
	}
	if (port->capabilities == UART_CAP_AFE && port->cts_gpio == -1) {
		dev_err(&ofdev->dev, "cts-gpio-number not specify.\n");
		return -EINVAL;
	}
#endif

#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
	port->rts_gpio = -1;
	if (of_property_read_u32(np, "rts-gpio-number", &prop) == 0) {
		if (( 0U <= prop) && (prop <= 194U) ) {
			port->rts_gpio = prop;
		} else {
			dev_err(&ofdev->dev, "rts-gpio-number is invalid parameter\n");
			return -EINVAL;
		}
	}
#endif

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (dma_flg == 1U) {
		priv->dma.rx_param = priv;
		priv->dma.fn = mn_dma_filter;
		priv->dma.ctrl_flag = 0;
		priv->dma.rx_chan_id = SIOEXT_XDMA_CH_NOTATTACH;
		port->dma = &priv->dma;
	}else{
		port->dma = NULL;
	}
#endif
	return 0;
}

static void mn_sioext_set_rtsctl(struct mn_sioext_port *port, int crts)
{
	u32 control;

	/* set RTS control info */
	control = SIOTOP_RTSCTL_READYTHR(3) | SIOTOP_RTSCTL_BUSYTHR(2) |
		SIOTOP_RTSCTL_POLARITY;
	if (crts & CRTSCTS)
		control |= SIOTOP_RTSCTL_EN;
	else
		control &= ~SIOTOP_RTSCTL_EN;
	/* RTS control register rewrite */
	__raw_writel(control, port->uart.membase + SIOTOP_RTSCTL);
}

/**
 * Probe UART driver
 *
 * @param pdev  Platform device
 * @retval 0        Success
 * @retval -ENOMEM  Failed to kzalloc
 * @retval -EINVAL  The resource definition is incorrectly
 * @retval -ENOENT  The clk definition is incorrectly
 */
static int mn_sioext_probe(struct platform_device *pdev)
{
	struct mn_sioext_priv *priv;
	struct mn_sioext_port *up;
	int ret;
	u32 i;

	for (i = 0; i < NR_PORTS; i++) {
		up = &mn_sioext_ports[i];
		if (!up->uart.mapbase) {
			break;
		}
	}
	if (i >= NR_PORTS) {
		dev_err(&pdev->dev, "[mn] all channels are already used\n");
		return -ENODEV;
	}

	priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
	if (priv == NULL) {
		dev_err(&pdev->dev, "[mn] unable to allocate private data\n");
		return -ENOMEM;
	}

	spin_lock_init(&up->uart.lock);

	ret = of_platform_serial_setup(pdev, PORT_MN_SIOEXT, up, priv);
	if (ret < 0) {
		dev_err(&pdev->dev, "[mn] unable to setup 8250 port\n");
		return ret;
	}

#ifdef CONFIG_MACH_GERDAC
	ret = mn_sioext_get_lsirevision(pdev);
	if (ret != 0) {
		dev_err(&pdev->dev, "unable to read LSI revision\n");
		return ret;
	}
#endif

	up->uart.dev = &pdev->dev;
	up->uart.private_data = priv;

	priv->line = i;

	platform_set_drvdata(pdev, priv);

	ret = uart_add_one_port(&mn_sioext_driver, &up->uart);

	if (ret < 0) {
		dev_err(&pdev->dev, "[mn] unable to register sioext port\n");
		if (priv->clk != NULL)
			clk_disable_unprepare(priv->clk);
		return ret;
	}

#ifdef USE_SOFTWARE_CTS
	up->gpio_membase = ioremap_nocache(GPIO_ADDR, GPIO_SIZE);
	if (!(up->gpio_membase)) {
		return -ENOMEM;
	}
#else
	mn_sioext_set_rtsctl(up, CRTSCTS);
#endif

#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
	if(up->rts_gpio>0){
		up->gpio_fsel_membase = ioremap_nocache( (GPIO_PERI0_ADDR +  FSEL0), GPIO_FSEL_SIZE);
		if (!(up->gpio_fsel_membase)) {
			return -ENOMEM;
		}
		mn_sioext_init_gpio(up);
		up->fifo_flush_delay_us = up->recv_req_threshold * SIOEXT_FIFO_FLUSH_MARGIN;
	}
#endif

	return 0;
}

/**
 * Remove UART driver
 *
 * @param pdev  Platform device
 * @retval 0        Success
 */
static int mn_sioext_remove(struct platform_device *pdev)
{
	struct mn_sioext_priv *priv = platform_get_drvdata(pdev);
	struct mn_sioext_port *up;

	up = &mn_sioext_ports[priv->line];
	up->uart.mapbase = 0U;
#ifdef USE_SOFTWARE_CTS
	iounmap(up->gpio_membase);
#endif
#ifdef USE_FORCE_RTS_STOP_ON_DMA_PAUSE
	if(up->rts_gpio>0){
		iounmap(up->gpio_fsel_membase);
	}
#endif
	clk_disable_unprepare(priv->clk);

#ifdef CONFIG_SERIAL_SIOEXT_MN_XDMA
	if (up->dma!=NULL) {
		priv->dma.rx_chan_id = SIOEXT_XDMA_CH_NOTATTACH;
	}
#endif
	return 0;
}

static const struct of_device_id mn_sioext_dt_ids[] = {
	{ .compatible = "panasonic,mn-sioext", },
	{},
};
MODULE_DEVICE_TABLE(of, mn_sioext_dt_ids);

static struct platform_driver mn_sioext_platform_driver = {
	.driver = {
		.name		= "mn-sioext",
		.of_match_table = mn_sioext_dt_ids,
		.owner		= THIS_MODULE,
	},
	.probe			= mn_sioext_probe,
	.remove			= mn_sioext_remove,
};

/**
 * Initialise the SIOEXT UARTs
 *
 * @retval 0        success
 * @retval -ENOENT  failure
 */
static int __init mn_sioext_init(void)
{
	struct mn_sioext_port *port;
	int ret, i;

	ret = uart_register_driver(&mn_sioext_driver);
	if (ret) {
		pr_err("[mn] uart_register_driver failed: %d\n", ret);
		goto error;
	}
	for (i = 0 ; i < NR_PORTS ; i++) {
		port = &mn_sioext_ports[i];
		port->name		= "ttySM";
		port->type		= PORT_MN_SIOEXT;
		port->uart.ops		= &mn_sioext_ops;
		port->uart.line		= i;
		port->uart.type		= PORT_MN_SIOEXT;
	}

	ret = platform_driver_register(&mn_sioext_platform_driver);
	if (ret) {
		pr_err("[mn] platform_driver_register failed: %d\n", ret);
		uart_unregister_driver(&mn_sioext_driver);
	}

error:
	return ret;
}
__initcall(mn_sioext_init);
