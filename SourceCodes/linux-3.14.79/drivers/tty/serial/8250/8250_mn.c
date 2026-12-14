/*
 * Panasonic SOCs 8250 Driver
 *
 *  Copyright (C) 2014 Panasonic Corporation
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 * Derived from drivers/tty/serial/8250/8250_em.c
 */

#include <linux/device.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/console.h>
#include <linux/delay.h>
#include <linux/tty.h>
#include <linux/tty_flip.h>
#include <linux/serial_8250.h>
#include <linux/serial_core.h>
#include <linux/serial_reg.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/clk.h>
#include <linux/slab.h>

#include <asm/io.h>
#include <asm/irq.h>

#include "8250.h"
#include <asm/rt3.h>

#define MN_UART_HWCTRL_ENABLE		1
#define MN_UART_HWCTRL_DISABLE		0

#if 0
#define DEBUG_INTR(fmt...)      printk(fmt)
#else
#define DEBUG_INTR(fmt...)      do { } while (0)
#endif

struct serial8250_mn_priv {
	struct clk *clk;
	int line;
#ifdef CONFIG_SERIAL_8250_MN_SDMA
	struct uart_8250_dma dma;
	int dma_type;
	int hw_ctrl;
#endif
};

#define DIV_ROUND_CLOSEST_ULL(x, divisor)(              \
{                                                       \
        typeof(divisor) __d = divisor;                  \
        unsigned long long _tmp = (x) + (__d) / 2;      \
        do_div(_tmp, __d);                              \
        _tmp;                                           \
}                                                       \
)


static void serial8250_mn_serial_out(struct uart_port *p, int offset, int value);
static unsigned int serial8250_mn_serial_in(struct uart_port *p, int offset);
static int serial8250_mn_serial_dl_read(struct uart_8250_port *up);
static void serial8250_mn_serial_dl_write(struct uart_8250_port *up, int value);
static int serial8250_mn_es2_serial_dl_read(struct uart_8250_port *up);
static void serial8250_mn_es2_serial_dl_write(struct uart_8250_port *up, int value);
static int of_platform_serial_setup(struct platform_device *ofdev, int type,
				    struct uart_port *port, struct serial8250_mn_priv *priv);
static int serial8250_mn_probe(struct platform_device *pdev);
static int serial8250_mn_remove(struct platform_device *pdev);
static int serial8250_mn_get_lsirevision(struct platform_device *pdev);

#ifdef CONFIG_SERIAL_8250_MN_SDMA
static void serial8250_mn_setup_dma(struct uart_port *port,
			struct serial8250_mn_priv *priv);
void serial8250_mn_set_dsize(void *port, u32 dsize);
u32 serial8250_mn_get_dsize(void *port);
static bool serial8250_mn_dma_filter(struct dma_chan *chan, void *param);
static void serial8250_mn_serial_out_dma(struct uart_8250_port *up, u32 offset, u32 value);
static unsigned int serial8250_mn_serial_in_dma(struct uart_8250_port *up, u32 offset);
static int serial8250_mn_handle_irq(struct uart_port *port, unsigned int iir);
#endif
/**
 * Reading of CHIPREVST register
 *
 * @param ofdev         Platform device
 * @retval 0            Success
 * @retval -ENOMEM      Memory map could not be acquired
 */
static int serial8250_mn_get_lsirevision(struct platform_device *ofdev)
{
#ifdef CONFIG_MACH_GERDACDASH
	return 0;
#elif defined(CONFIG_MACH_GERDAC)
	unsigned char __iomem   *revreg;
	int	lsiver;

	revreg = ioremap(CHIPREVST_ADDR, CHIPREVST_SIZE);
	if (revreg == 0) {
		dev_err(&ofdev->dev, "[mn] failed to ioremap CHIPREVST\n");
		return  -ENOMEM;
	}

	lsiver = __raw_readl(revreg);

	iounmap(revreg);

	return lsiver;
#endif
}

/**
 * Set value to UART register
 *
 * @param p       UART port
 * @param offset  UART register offset
 * @param value   Set value
 *
 * @attention The argument offset is to be converted to match the specification
 *            of the UART registers.
 */
static void serial8250_mn_serial_out(struct uart_port *p, int offset, int value)
{
	struct uart_8250_port *up =
		container_of(p, struct uart_8250_port, port);

	switch (offset) {
	case UART_TX:
		writeb_relaxed(value, p->membase);
		break;
	case UART_IER:
		writel_relaxed(value, p->membase + MN_UART_IER);
		break;
	case UART_FCR:
		writel_relaxed(value, p->membase + MN_UART_FCR);
		break;
	case UART_LCR:
		value = (value & ~UART_LCR_DLAB) << 8U;
		value |= readl_relaxed(p->membase + MN_UART_LCR) & 0x00ffU;
		writel_relaxed(value, p->membase + MN_UART_LCR);
		break;
	case UART_MCR:
		value &= ~(UART_MCR_DTR | UART_MCR_OUT1 | UART_MCR_OUT2);
		value |= readl_relaxed(p->membase + MN_UART_MCR) & 0xff00U;
		writel_relaxed(value, p->membase + MN_UART_MCR);
		break;
	case UART_SCR:
		break;
#if 1
	case MN_UART_DSIZL:
	case MN_UART_DSIZH:
	case MN_UART_TFD:
	case MN_UART_RFD:
	case MN_UART_DMACR:
	case MN_UART_DDIR:
	case MN_UART_WBUFNUM:
	case MN_UART_RBUFNUM:
		serial8250_mn_serial_out_dma(up, offset, value);
		break;
#endif
	default:
		break;
	}
}

/**
 * Get value from UART register
 *
 * @param p       UART port
 * @param offset  UART register offset
 * @return        Get value
 *
 * @attention The argument offset is to be converted to match the specification
 *            of the UART registers.
 */
static unsigned int serial8250_mn_serial_in(struct uart_port *p, int offset)
{
	struct uart_8250_port *up =
		container_of(p, struct uart_8250_port, port);

	switch (offset) {
	case UART_RX:
		return readb_relaxed(p->membase);
	case UART_IIR:
		if (up->iir == -1) {
			return readb_relaxed(p->membase + (offset << 2U));
		} else {
			unsigned int iir = readb_relaxed(p->membase + (offset << 2U));
			iir &= ~UART_IIR_NO_INT;
			iir |= up->iir;
			up->iir = -1;
			return iir;
		}
	case UART_LSR:
		if (up->lsr == -1) {
			return readb_relaxed(p->membase + (offset << 2U));
		} else {
			unsigned int lsr = readb_relaxed(p->membase + (offset << 2U));
			lsr |= up->lsr;
			up->lsr = -1;
			return lsr;
		}
	case UART_MSR:
	case UART_IER:
		return readl_relaxed(p->membase + (offset << 2U));
	case UART_LCR:
		return readl_relaxed(p->membase + MN_UART_LCR) >> 8U;
	case UART_MCR:
		return readl_relaxed(p->membase + MN_UART_MCR) & 0x00ffU;
	case UART_SCR:
		return (unsigned int)p->membase;
#if 1
	case MN_UART_FCR:
	case MN_UART_LCR:
	case MN_UART_RX_LG:
	case MN_UART_TFD:
	case MN_UART_RFD:
	case MN_UART_DMACR:
	case MN_UART_DDIR:
	case MN_UART_DSIZL:
	case MN_UART_DSIZH:
	case MN_UART_WBUFNUM:
	case MN_UART_RBUFNUM:
		return serial8250_mn_serial_in_dma(up, offset);
#endif
	default:
		return 0;
	}
}

/**
 * Read from UART DL register
 *
 * @param up  UART port
 * @return    Read value
 */
static int serial8250_mn_serial_dl_read(struct uart_8250_port *up)
{
	return readl_relaxed(up->port.membase + MN_UART_DLL);
}

/**
 * Write to UART DL register
 *
 * @param up     UART port
 * @param value  Write value
 */
static void serial8250_mn_serial_dl_write(struct uart_8250_port *up, int value)
{
#ifdef CONFIG_MACH_GERDACDASH
	struct uart_port *port = &up->port;
	struct ktermios		local_termios;
	u32	baud;
	u32 dlr, ext_div;
	u32 ext_mod, clk_mod;

	local_termios.c_cflag = port->cons->cflag;
	if (port->state->port.tty && local_termios.c_cflag == 0) {
		local_termios.c_cflag = port->state->port.tty->termios.c_cflag;
		local_termios.c_ispeed = port->state->port.tty->termios.c_ispeed;
		local_termios.c_ospeed = port->state->port.tty->termios.c_ospeed;

		baud = uart_get_baud_rate(port, &local_termios, NULL,
					  port->uartclk / 16U / 0xfffU,
					  port->uartclk / 16U);

		/* Calculate value of DLR. */
		dlr = port->uartclk / (baud * 16U);
		/* Difference between Actual clock and Calculate clock. */
		clk_mod = port->uartclk - (dlr * 16U * baud);
		/* Get value of EXDIVVAL. */
		ext_div = clk_mod / baud;
		ext_mod = clk_mod % baud;

		/* Correction prosessing to minimize deifference. */
		if (ext_mod > (baud / 2U)) {
			ext_div += 1U;
			if (ext_div == 16U) {
				dlr += 1U;
				ext_div = 0U;
			}
		}

		/* Set EXDIVVAL and DLR to register. */
		ext_div = ext_div << 2U;
		ext_div |= 0x00000040U;
		writel_relaxed(ext_div, up->port.membase + MN_UART_DMACR);
		value = (int)dlr;
	}
#endif
	writel_relaxed(value, up->port.membase + MN_UART_DLL);
}

/**
 * Read from UART DL register
 *
 * @param up  UART port
 * @return    Read value
 */
static int serial8250_mn_es2_serial_dl_read(struct uart_8250_port *up)
{
	u32	dll;

	dll = readl_relaxed(up->port.membase + MN_UART_DLL);
	dll &= 0x00000FFF;

	return dll;
}

/**
 * Write to UART DL register
 *
 * @param up     UART port
 * @param value  Write value
 */
static void serial8250_mn_es2_serial_dl_write(struct uart_8250_port *up, int value)
{
	struct uart_port *port = &up->port;
	struct ktermios		termios;
	int	lpc, mindiff;
	int	baud;
	int	oval;
	u64	tmp;
	int	ldlr[DIVMODE_NUMB], lmod[DIVMODE_NUMB], ldlt[DIVMODE_NUMB];
	const int divmode[] = {
		0,
		500,
		250,
		125,
	};
		

	oval = value;
	if (~MN_UART_DLR_MASK & value) {
		printk(KERN_ERR	"setting the minute period failed\n");
		return;
	}

	value &= MN_UART_DLR_MASK;
	termios.c_cflag = port->cons->cflag;
	if (port->state->port.tty && termios.c_cflag == 0) {
		termios.c_cflag = port->state->port.tty->termios.c_cflag;
		termios.c_ispeed = port->state->port.tty->termios.c_ispeed;
		termios.c_ospeed = port->state->port.tty->termios.c_ospeed;
	}
	baud = uart_get_baud_rate(port, &termios, NULL,
				  port->uartclk / 16 / 0xfff,
				  port->uartclk / 16);
	if (value > 2) {
		tmp = (u64)((u64)(port->uartclk / 16) * FIXED_DEC);
		ldlr[0] = DIV_ROUND_CLOSEST_ULL(tmp, baud);
		for(lpc = 0; lpc < DIVMODE_NUMB; lpc++) {
			ldlr[lpc] = ldlr[0] - divmode[lpc];
			lmod[lpc] = ldlr[lpc] % FIXED_DEC;
			ldlt[lpc] = min(lmod[lpc],FIXED_DEC-lmod[lpc]);
		}

		for(lpc = mindiff = 0; lpc < DIVMODE_NUMB; lpc++) {
			if (ldlt[mindiff] > ldlt[lpc])
				mindiff = lpc;
		}
		value = DIV_ROUND_CLOSEST(ldlr[mindiff], 1000);
	} else {
		mindiff = 0;
	}
	switch(mindiff) {
	case 1:
		value |= 0x00006000;
		break;
	case 2:
		value |= 0x00005000;
		break;
	case 3:
		value |= 0x00003000;
		break;
	default:
		value |= 0x00007000;
	}
	dev_info(up->port.dev, "baud(%d)old(%04x)new(%04x)\n", baud, oval, value);
	writel_relaxed(value, up->port.membase + MN_UART_DLL);
}

/**
 * poring timer intterrupt handler
 *
 * @param data   8250 UART port
 */
void serial8250_mn_timeout(unsigned long data)
{
	struct uart_8250_port	*up = (struct uart_8250_port *)data;
	struct uart_8250_dma	*dma = up->dma;
	struct dma_tx_state	state;
	int	dmalen, nowlen;
	unsigned int	msr;

	local_irq_disable();

restart:
	nowlen = serial_in(up, MN_UART_RBUFNUM);
	if (dma != NULL) {
		if (dma->rx_running == 0) {
			up->iir = serial_in(up, UART_IIR);
			up->iir &= ~UART_IIR_NO_INT;
			up->iir |= UART_IIR_RDI;

			serial8250_rx_dma(up, up->iir);

			goto exit;
		}

		dmaengine_tx_status(dma->rxchan, dma->rx_cookie, &state);
		dmalen = nowlen + (dma->rx_size - state.residue);
	} else {
		dmalen = nowlen;
	}

	msr = serial_in(up, UART_MSR);

	if (dmalen != 0 || (msr & UART_MSR_ANY_DELTA)) {
		if (up->msr_saved_flags == 0)
			up->msr_saved_flags = msr;

		if (dmalen != 0) {
			up->iir = serial_in(up, UART_IIR);
			up->iir = (up->iir & ~UART_IIR_NO_INT) |
				UART_IIR_RX_TIMEOUT | UART_IIR_RDI;
			up->lsr = serial_in(up, UART_LSR);
			up->lsr = up->lsr | UART_LSR_DR | UART_LSR_BI;
			_TRC_usr_log_ext(0xF3, dmalen);

			serial8250_mn_handle_irq(&up->port, serial_in(up, UART_IIR));
		} else {
			up->iir = serial_in(up, UART_IIR);
			up->iir &= ~UART_IIR_NO_INT;

			serial8250_mn_handle_irq(&up->port, serial_in(up, UART_IIR));
		}
#ifdef ENABLE_RX_DMA	/* RX_DMA enable */
		if (up->port.type == PORT_MN_STRM &&
		    dma->rx_running == 0) {
			goto restart;
		}
#endif
	} else {
		dev_dbg(up->port.dev, "%s: exit(%d)\n" ,__func__, 0);
	}

exit:
	local_irq_enable();

	mod_timer(&up->timer, jiffies + uart_poll_timeout(&up->port));
}

/**
 * 1 copy of the letter the loaded data to the tty buffer
 *
 * @param up   8250 UART port
 * @param lsr  line status register
 * @param ch   read charactor
 */
static unsigned char
serial8250_mn_rx_char(struct uart_8250_port *up,
		      unsigned char lsr, unsigned char ch)
{
	struct uart_port *port = &up->port;
	char flag;

	{
		flag = TTY_NORMAL;
		port->icount.rx++;

		lsr |= up->lsr_saved_flags;
		up->lsr_saved_flags = 0;

		if (unlikely(lsr & UART_LSR_BRK_ERROR_BITS)) {
			if (!(lsr & UART_LSR_BI)) {
//				printk("%s:error lsr(%x)\n",__func__ , lsr);
				_TRC_usr_log_ext(0x0E, (int)lsr);
			}
			if (lsr & UART_LSR_BI) {
				lsr &= ~(UART_LSR_FE | UART_LSR_PE);
				port->icount.brk++;
				/*
				 * We do the SysRQ and SAK checking
				 * here because otherwise the break
				 * may get masked by ignore_status_mask
				 * or read_status_mask.
				 */
				if (uart_handle_break(port)) {
					printk("%s:uart_handle_break\n", __func__);
					goto ignore_char;
				}
			} else if (lsr & UART_LSR_PE)
				port->icount.parity++;
			else if (lsr & UART_LSR_FE)
				port->icount.frame++;
			if (lsr & UART_LSR_OE)
				port->icount.overrun++;

			/*
			 * Mask off conditions which should be ignored.
			 */
			lsr &= port->read_status_mask;

			if (lsr & UART_LSR_BI) {
				dev_dbg(up->port.dev, "handling break....");
				flag = TTY_BREAK;
			} else if (lsr & UART_LSR_PE)
				flag = TTY_PARITY;
			else if (lsr & UART_LSR_FE)
				flag = TTY_FRAME;
		}
		if (uart_handle_sysrq_char(port, ch)) {
			dev_dbg(up->port.dev, "%s:uart_handle_sysrq_char(%x)\n", __func__, ch);
			goto ignore_char;
		}

		uart_insert_char(port, lsr, UART_LSR_OE, ch, flag);

ignore_char:
		lsr = serial_in(up, UART_LSR);
	}
	return lsr;
}

/*
 * serial8250_rx_chars: processes according to the passed in LSR
 * value, and returns the remaining LSR bits not handled
 * by this Rx routine.
 */
static unsigned char
serial8250_mn_rx_chars(struct uart_8250_port *up, unsigned char lsr)
{
	struct uart_port *port = &up->port;
	unsigned char ch;
	unsigned int	ch4;
	int rxlen;
	int i;
	int count;
	unsigned int	lcntr;

	count = port->icount.rx;
	port->ignore_status_mask = 0;	/* FIXME */

	lcntr = serial_in(up, MN_UART_DMACR);
	serial_out(up, MN_UART_DMACR, (lcntr & ~MN_UART_DMACR_RXDMAE));

	while((rxlen = serial_in(up, MN_UART_RBUFNUM)) == MN_UART_CONBUF_MAX) {
		ch4 = serial_in(up, MN_UART_RX_LG);

		lcntr = serial_in(up, MN_UART_DMACR);
		serial_out(up, MN_UART_DMACR, (lcntr | MN_UART_DMACR_RXDMAE));

//		_TRC_usr_log_ext(0xFE, ch4);
		for (i = 0; i < MN_UART_CONBUF_MAX; i++) {
			ch = (ch4 >> 8*i) & 0x000000FF;
			lsr = serial8250_mn_rx_char(up, lsr, ch);
		}

		lcntr = serial_in(up, MN_UART_DMACR);
		serial_out(up, MN_UART_DMACR, (lcntr & ~MN_UART_DMACR_RXDMAE));

	}
#if 1	/* The one character at a time reading four or more characters */
	while((rxlen = serial_in(up, MN_UART_RBUFNUM))) {
		serial_out(up, MN_UART_DSIZL, rxlen);
		for (i = 0; i < rxlen; i++) {
			ch = serial_in(up, UART_RX);
//			_TRC_usr_log_ext(0xfe,ch);
			lsr = serial8250_mn_rx_char(up, lsr, ch);
		}

		lcntr = serial_in(up, MN_UART_DMACR);
		serial_out(up, MN_UART_DMACR, (lcntr | MN_UART_DMACR_RXDMAE));
		udelay( 1 );
		lcntr = serial_in(up, MN_UART_DMACR);
		serial_out(up, MN_UART_DMACR, (lcntr & ~MN_UART_DMACR_RXDMAE));
	}
#else	/* max 4char read */
	serial_out(up, MN_UART_DSIZL, rxlen);

	for (i = 0; i < rxlen; i++) {
		ch = serial_in(up, UART_RX);
//		_TRC_usr_log_ext(0xfe,ch);
		lsr = serial8250_mn_rx_char(up, lsr, ch);
	}
#endif
	lcntr = serial_in(up, MN_UART_DMACR);
	serial_out(up, MN_UART_DMACR, (lcntr | MN_UART_DMACR_RXDMAE));
	count = port->icount.rx - count;

	_TRC_usr_log_ext(0xFF,count);

	if (up->dma)
		serial_out(up, MN_UART_DSIZL, up->dma->rx_size);
	else
		serial_out(up, MN_UART_DSIZL, PAGE_SIZE);

	spin_unlock(&port->lock);
	tty_flip_buffer_push(&port->state->port);
	spin_lock(&port->lock);
	return lsr;
}

/*
 * This handles the interrupt from one port.
 */
static int serial8250_mn_handle_irq(struct uart_port *port, unsigned int iir)
{
	unsigned char status;
	unsigned long flags;
	struct uart_8250_port *up =
		container_of(port, struct uart_8250_port, port);
	int	dma_err = 0;
	unsigned int	lcntr;
#ifdef FORCE_MANUAL_FLOW_CONTROL
	unsigned int	mcr, oafe = 0;
#endif

	if (iir & UART_IIR_NO_INT)
		return 0;

	spin_lock_irqsave(&port->lock, flags);

#ifndef ENABLE_RX_DMA		/* RX_DMA enable */
	dma = up->dma;
	up->dma = NULL;
#endif

#ifdef FORCE_MANUAL_FLOW_CONTROL
	/* Effectively it can be in Garda-C ES2 later. */
	mcr = serial_port_in(port, UART_MCR);
	dev_dbg(port->dev, "%s: ent iir(%x),mcr(%x)\n", __func__, (u32)iir, (u32)mcr);
	oafe = mcr & UART_MCR_AFE;
	if (oafe == UART_MCR_AFE &&
	    up->lsirevision == CHIPREVST_CHIPREV_ES2) {
		u32	fcr = serial_port_in(port, MN_UART_FCR);
		fcr |= MN_UART_FCR_RTSMODE0;
		serial_out(up, UART_FCR, fcr);
	} else {
		lcntr = serial_port_in(port, UART_MCR);
		lcntr &= ~(UART_MCR_AFE | UART_MCR_RTS);
		serial_out(up, UART_MCR, lcntr);
	}
#endif

	lcntr = serial_port_in(port, UART_IER);
	serial_out(up, UART_IER, lcntr & ~UART_IER_RDI);

	status = serial_port_in(port, UART_LSR);

	DEBUG_INTR("status = %x...", status);
	_TRC_usr_log_ext(0xD1, (int)status);

	if (status & (UART_LSR_DR | UART_LSR_BI)) {
		if (up->dma) {
			lcntr = serial_in(up, MN_UART_DMACR);
			serial_out(up, MN_UART_DMACR, (lcntr & ~MN_UART_DMACR_RXDMAE));
			dma_err = serial8250_rx_dma(up, iir);
			lcntr = serial_in(up, MN_UART_DMACR);
			serial_out(up, MN_UART_DMACR, (lcntr | MN_UART_DMACR_RXDMAE));
		}
		if (!up->dma || dma_err)
			status = serial8250_mn_rx_chars(up, status);
	}
	serial8250_modem_status(up);
#ifndef ENABLE_RX_DMA 	/* enable rx_dma */
	up->dma = dma;
#endif
	if (!up->dma && (status & UART_LSR_THRE))
		serial8250_tx_chars(up);

	lcntr = serial_port_in(port, UART_IER);
	serial_out(up, UART_IER, lcntr | UART_IER_RDI);

#ifdef FORCE_MANUAL_FLOW_CONTROL
	/* manual RTS on */
	/* Effectively it can be in Garda-C ES2 later. */
	if (oafe == UART_MCR_AFE &&
	    up->lsirevision == CHIPREVST_CHIPREV_ES2) {
		u32	fcr = serial_port_in(port, MN_UART_FCR);
		fcr &= ~MN_UART_FCR_RTSMODE0;
		serial_out(up, UART_FCR, fcr);
	} else {
		lcntr = serial_port_in(port, UART_MCR);
		lcntr |= oafe | UART_MCR_RTS;
		serial_out(up, UART_MCR, lcntr);
	}
#endif

	spin_unlock_irqrestore(&port->lock, flags);
	return 1;
}

#ifdef CONFIG_SERIAL_8250_MN_SDMA
/**
 * Setting for using of the DMA control registers.
 *
 * @param port   8250 UART port
 */
static void serial8250_mn_setup_dma(struct uart_port *port,
	struct serial8250_mn_priv *priv)
{
	u32  dmacr, ddir;

	/* set rx/tx DMA control enable */
	dmacr = MN_UART_DMACR_TXDMAE | MN_UART_DMACR_RXDMAE;
	writel_relaxed(dmacr, port->membase + MN_UART_DMACR);

	/* set DMA Transfer direction auto control */
	ddir = readl_relaxed(port->membase + MN_UART_DDIR);
	ddir |= MN_UART_DDIR_ADDIR;
	writel_relaxed(ddir, port->membase + MN_UART_DDIR);
}

/**
 * This handles the interrupt from one port.
 *
 * @param port   UART port
 */
static int serial8250_mn_default_handle_irq(struct uart_port *port)
{
	unsigned int iir = serial_port_in(port, UART_IIR);

	return serial8250_mn_handle_irq(port, iir);
}

/**
 * Write to UART DSIZL/DSIZH register.
 *
 * @param port   8250 UART port
 * @param dsize  Transfer data size
 */
void serial8250_mn_set_dsize(void *port, u32 dsize)
{
	struct uart_8250_port *up = (struct uart_8250_port *)port;
	u32 value;

	value = (dsize & MN_UART_DSIZL_MASK);
	writel_relaxed(value, up->port.membase + MN_UART_DSIZL);
	value = ((dsize >> MN_UART_DSIZH_SHIFT) & MN_UART_DSIZH_MASK);
	writel_relaxed(value, up->port.membase + MN_UART_DSIZH);
}

/**
 * Read to UART DSIZL/DSIZH register.
 *
 * @param port   8250 UART port
 * @param dsize  Transfer data size
 */
u32 serial8250_mn_get_dsize(void *port)
{
	struct uart_8250_port *up = (struct uart_8250_port *)port;
	u32 valuel, valueh;

	valuel = readl_relaxed(up->port.membase + MN_UART_DSIZL);
	valueh = readl_relaxed(up->port.membase + MN_UART_DSIZH);

	return(valueh << MN_UART_DSIZH_SHIFT | valuel);
}

/**
 * Collation of DMA device.
 *
 * @param chan   DMA channel data
 * @param param  Private data address
 */
static bool serial8250_mn_dma_filter(struct dma_chan *chan, void *param)
{
	struct serial8250_mn_priv *data = param;

	return chan->chan_id == data->dma.tx_chan_id ||
	       chan->chan_id == data->dma.rx_chan_id;
}

/**
 * Set value to UART register for DMA-related
 *
 * @paramu up      UART port
 * @param offset  UART register offset
 * @param value   Set value
 *
 * @attention The argument offset is to be converted to match the specification
 *            of the UART registers.
 */
static void serial8250_mn_serial_out_dma(
	struct uart_8250_port *up, u32 offset, u32 value)
{
	u32 tmp_val;

	switch (offset) {
	case MN_UART_DSIZL:
		tmp_val = (value & MN_UART_DSIZL_MASK);
		writel_relaxed(tmp_val, up->port.membase + offset);
		break;
	case MN_UART_DSIZH:
		tmp_val = ((value >> MN_UART_DSIZH_SHIFT) & MN_UART_DSIZH_MASK);
		writel_relaxed(tmp_val, up->port.membase + offset);
		break;
	case MN_UART_TFD:
	case MN_UART_RFD:
	case MN_UART_DMACR:
	case MN_UART_DDIR:
	case MN_UART_WBUFNUM:
	case MN_UART_RBUFNUM:
		writel_relaxed(value, up->port.membase + offset);
		break;
	default:
		break;
	}
}

/**
 * Get value from UART register for DMA-related
 *
 * @param up      UART port
 * @param offset  UART register offset
 * @return        Get value
 *
 * edttention The argument offset is to be converted to match the specification
 *            of the UART registers.
 */
static unsigned int serial8250_mn_serial_in_dma(struct uart_8250_port *up, u32 offset)
{
	switch (offset) {
	case MN_UART_RX_LG:
		return readl_relaxed(up->port.membase);
	case MN_UART_FCR:
	case MN_UART_LCR:
	case MN_UART_TFD:
	case MN_UART_RFD:
	case MN_UART_DMACR:
	case MN_UART_DDIR:
	case MN_UART_DSIZL:
	case MN_UART_DSIZH:
	case MN_UART_WBUFNUM:
	case MN_UART_RBUFNUM:
		return readl_relaxed(up->port.membase + offset);
	default:
		return 0;
	}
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
			int type, struct uart_port *port,
			struct serial8250_mn_priv *priv)
{
	struct resource *regs = platform_get_resource(ofdev, IORESOURCE_MEM, 0);
	struct resource *irq = platform_get_resource(ofdev, IORESOURCE_IRQ, 0);

	struct device_node *np = ofdev->dev.of_node;
	u32 prop;

	if ((regs == NULL) || (irq == NULL)) {
		dev_err(&ofdev->dev, "missing registers or irq\n");
		return -EINVAL;
	}

	port->irq = irq->start;

	/* Get clk rate through clk driver if present */
	priv->clk = clk_get(&ofdev->dev, NULL);
	if (IS_ERR(priv->clk)) {
		dev_warn(&ofdev->dev, "clk not defined\n");
		return PTR_ERR(priv->clk);
	}
	clk_prepare_enable(priv->clk);
	port->uartclk = clk_get_rate(priv->clk);

	port->mapbase = regs->start;

	/* Check for fifo size */
	if (of_property_read_u32(np, "fifo-size", &prop) == 0)
		port->fifosize = prop;

	port->iotype = UPIO_MEM32;
	port->type = type;
	port->flags = UPF_SHARE_IRQ | UPF_BOOT_AUTOCONF | UPF_IOREMAP
		| UPF_FIXED_PORT | UPF_FIXED_TYPE | UPF_SKIP_TEST;
#ifdef CONFIG_SERIAL_8250_MN_SDMA
	if (of_device_is_compatible(np, "panasonic,mn-uart-sdma")) {
		port->type = PORT_MN_STRM;
		/* DMA type set to be used */
		if (of_property_read_u32(np, "dma-type", &prop) == 0)
			priv->dma_type = prop;

		priv->dma.rx_param = priv;
		priv->dma.tx_param = priv;
		priv->dma.fn = serial8250_mn_dma_filter;

		if (of_property_read_u32(np, "hw-ctrl", &prop) == 0)
			priv->hw_ctrl = prop;
	} else {
		priv->dma_type = 0;
		priv->dma.rx_param = NULL;
		priv->dma.tx_param = NULL;
		priv->dma.fn = NULL;
	}
#endif
	return 0;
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
static int serial8250_mn_probe(struct platform_device *pdev)
{
	struct serial8250_mn_priv *priv;
	struct uart_8250_port up;
	int ret;

	priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
	if (priv == NULL) {
		dev_err(&pdev->dev, "unable to allocate private data\n");
		return -ENOMEM;
	}

	memset(&up, 0, sizeof(up));

	spin_lock_init(&up.port.lock);

	ret = of_platform_serial_setup(pdev, PORT_MN, &up.port, priv);
	if (ret < 0) {
		dev_err(&pdev->dev, "unable to setup 8250 port\n");
		return ret;
	}

	up.port.flags &= ~UPF_IOREMAP;
	up.port.membase = ioremap_nocache(up.port.mapbase, MN_UART_REG_SIZE);
	if (!up.port.membase) {
		dev_err(&pdev->dev, "ioremap failed \n");
		ret = -ENOMEM;
		goto fail;
	}

	up.port.dev = &pdev->dev;
	up.port.private_data = priv;
	up.port.serial_in = serial8250_mn_serial_in;
	up.port.serial_out = serial8250_mn_serial_out;
	up.port.timeout = 1;

	switch(up.port.type) {
	case PORT_MN:
		up.dl_read = serial8250_mn_serial_dl_read;
		up.dl_write = serial8250_mn_serial_dl_write;
		break;
#ifdef CONFIG_MACH_GERDAC
	case PORT_MN_STRM:
		up.lsirevision = serial8250_mn_get_lsirevision(pdev);
		if (up.lsirevision < 0) {
			dev_err(&pdev->dev, "[mn] unable to read LSI revision\n");
			ret = up.lsirevision;
			goto fail;
		}
		/* DMA and FIFO use settings to register */
		serial8250_mn_setup_dma(&up.port, priv);
		up.port.handle_irq = serial8250_mn_default_handle_irq;
		if (up.lsirevision == CHIPREVST_CHIPREV_ES2) {
			up.dl_read = serial8250_mn_es2_serial_dl_read;
			up.dl_write = serial8250_mn_es2_serial_dl_write;
		} else {
			up.dl_read = serial8250_mn_serial_dl_read;
			up.dl_write = serial8250_mn_serial_dl_write;
		}
		break;
#endif
	default:
		break;
	}
#ifdef CONFIG_SERIAL_8250_MN_SDMA
	if(priv->dma_type != 0){
		up.dma = &priv->dma;
	}
#endif

	ret = serial8250_register_8250_port(&up);
	if (ret < 0) {
		dev_err(&pdev->dev, "unable to register 8250 port\n");
		if (priv->clk != NULL)
			clk_disable_unprepare(priv->clk);
		goto fail;
	}

	priv->line = ret;
	platform_set_drvdata(pdev, priv);
	return 0;
fail:
	if (up.port.membase)
		iounmap(up.port.membase);
	return ret;
}


/**
 * Remove UART driver
 *
 * @param pdev  Platform device
 * @retval 0        Success
 */
static int serial8250_mn_remove(struct platform_device *pdev)
{
	struct serial8250_mn_priv *priv = platform_get_drvdata(pdev);
#ifdef CONFIG_SERIAL_8250_MN_SDMA
	struct device_node *np = pdev->dev.of_node;
	struct uart_port *port = platform_get_drvdata(pdev);
#endif
	serial8250_unregister_port(priv->line);
	clk_disable_unprepare(priv->clk);
#ifdef CONFIG_SERIAL_8250_MN_SDMA
	if (of_device_is_compatible(np, "panasonic,mn-uart-sdma")) {
		/* DMA control information clear */
		priv->dma_type = 0;
		priv->dma.rx_chan_id = -1;
		priv->dma.tx_chan_id = -1;

		/* membase iounmap */
		iounmap(port->membase);
		port->membase = NULL;
	}
#endif
	return 0;
}

static const struct of_device_id serial8250_mn_dt_ids[] = {
	{ .compatible = "panasonic,mn-uart", },
#ifdef CONFIG_SERIAL_8250_MN_SDMA
	{ .compatible = "panasonic,mn-uart-sdma", },
#endif
	{},
};
MODULE_DEVICE_TABLE(of, serial8250_mn_dt_ids);

static struct platform_driver serial8250_mn_platform_driver = {
	.driver = {
		.name		= "mn-uart",
		.of_match_table = serial8250_mn_dt_ids,
		.owner		= THIS_MODULE,
	},
	.probe			= serial8250_mn_probe,
	.remove			= serial8250_mn_remove,
};

module_platform_driver(serial8250_mn_platform_driver);

#ifdef CONFIG_SERIAL_8250_MN_SDMA
static struct platform_driver serial8250_mn_dma_platform_driver = {
	.driver = {
		.name		= "mn-uart-sdma",
		.of_match_table = serial8250_mn_dt_ids,
		.owner		= THIS_MODULE,
	},
	.probe			= serial8250_mn_probe,
	.remove			= serial8250_mn_remove,
};

module_platform_driver(serial8250_mn_dma_platform_driver);
#endif

MODULE_AUTHOR("Panasonic Corporation");
MODULE_DESCRIPTION("Panasonic SOCs 8250 Driver");
MODULE_LICENSE("GPL v2");
