/*
 * Panasonic SoCs DMA Engine support.
 *
 * Copyright (C) 2015 Panasonic Corporation.
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */

#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/of_device.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_dma.h>
#include <linux/bitops.h>
#include <linux/serial_8250.h>
#include <linux/time.h>

#include <asm/cacheflush.h>

#include <asm/rt3.h>

#include "dmaengine.h"
#include "virt-dma.h"

#define CDGSD_STRT		(0x00)
#define CDGSD_PERFCNFG		(0x08)
#define CDGSD_CAUSE		(0x10)
#define CDGSD_STAT		(0x20)
#define CDGSD_PARTRESET		(0x50)
#define	CDGSD_MONNUM		(0x58)
#define CDGSD_MONDAT		(0x5c)
#define CDGSD_CHnCTRL1(n)	(0x100+(0x40*(n))+0x00)
#define CDGSD_CHnCTRL2(n)	(0x100+(0x40*(n))+0x04)
#define CDGSD_CHnCAUSECTRL(n)	(0x100+(0x40*(n))+0x0C)
#define CDGSD_CHnSRCAMODE(n)	(0x100+(0x40*(n))+0x20)
#define CDGSD_CHnDSTAMODE(n)	(0x100+(0x40*(n))+0x24)
#define CDGSD_CHnSRCSTRTADRS(n)	(0x100+(0x40*(n))+0x28)
#define CDGSD_CHnDSTSTRTADRS(n)	(0x100+(0x40*(n))+0x2C)
#define CDGSD_CHnSIZE(n)	(0x100+(0x40*(n))+0x30)
#define CDGSD_CHnSTAT(n)	(0x100+(0x40*(n))+0x10)
#define CDGSD_CHnIR(n)		(0x100+(0x40*(n))+0x14)
#define CDGSD_CHnIE(n)		(0x100+(0x40*(n))+0x18)
#define CDGSD_CHnID(n)		(0x100+(0x40*(n))+0x1C)
#define CDGSD_STRT_STOP_BIT	(0x80000000UL)
#define CDGSD_STRT_PAGE_BIT	(0x01000000UL)
#define CDGSD_STRT_REQ_MASK	(0x00000033UL)
#define CDGSD_CHnIR_ERIR1_BIT	(0x00020000UL)
#define CDGSD_CHnIR_CHIR13_BIT	(0x00002000UL)
#define CDGSD_CHnIR_CHIR4_BIT	(0x00000010UL)
#define CDGSD_CHnIR_CHIR1_BIT	(0x00000002UL)
#define CDGSD_CHnIE_ERIE1_BIT	(0x00020000UL)
#define CDGSD_CHnIE_CHIE13_BIT	(0x00002000UL)
#define CDGSD_CHnIE_CHIE4_BIT	(0x00000010UL)
#define CDGSD_CHnIE_CHIE1_BIT	(0x00000002UL)
#define CDGSD_CHnID_ERID1_BIT	(0x00020000UL)
#define CDGSD_CHnID_CHID13_BIT	(0x00002000UL)
#define CDGSD_CHnID_CHID4_BIT	(0x00000010UL)
#define CDGSD_CHnID_CHID1_BIT	(0x00000002UL)
#define CDGSD_PARTRESET_WFLG	(0x80000000UL)
#define CDGSD_CHnSTAT_CHSTAT4	(0x00000010UL)

#if defined(CONFIG_MACH_GERDA3)
#define CDGSD_PARTRESET_SSIF	13
#define IRQ_BASE		141
#elif defined(CONFIG_MACH_GERDAC)
#define CDGSD_PARTRESET_SSIF	17
#define IRQ_BASE		169
#elif defined(CONFIG_MACH_GERDACDASH)
#define CDGSD_PARTRESET_SSIF	17
#define IRQ_BASE		128
#endif

#define CDGSD_CHnSRCAMODE_TYPE	2
#define MN_DMA_MAX_CHANNEL	17

#define MN_DMA_DATA_TYPE_S8	(0x00)
#define MN_DMA_DATA_TYPE_S16	(0x01)
#define MN_DMA_DATA_TYPE_S32	(0x02)

#undef CHECK_TERMINATE_TIME

struct mn_dma_sg {
	dma_addr_t addr;
	uint32_t len;
};

struct mn_dma_desc {
	enum dma_transfer_direction	dma_dir;
	dma_addr_t			dev_addr;
	unsigned int			sglen;
	unsigned int			dma_cycles;
	struct virt_dma_desc		vd;
	uint8_t				es;
	struct mn_dma_sg		sg[0];
};

struct mn_dma_chan {
	struct virt_dma_chan		vc;

	void __iomem			*base;
	struct mn_dma_desc		*desc;

	struct dma_slave_config		cfg;

	bool				allocated;
	bool				error;
	int				ch_num;
	int				irq_no;
	unsigned int			line_reqno;
	unsigned int			sgidx;
	struct completion		*pdone;
};

struct mn_dma_dmadev {
	struct dma_device		dma_slave;
	struct mn_dma_chan		slave_chans[MN_DMA_MAX_CHANNEL];
	unsigned int			dma_channels;
	struct completion		done;
};

struct mn_dma_filter_data {
	struct mn_dma_dmadev		*mdc;
	struct of_phandle_args		*dma_spec;
};

static const unsigned int es_bytes[] = {
	[MN_DMA_DATA_TYPE_S8] = 1,
	[MN_DMA_DATA_TYPE_S16] = 2,
	[MN_DMA_DATA_TYPE_S32] = 4,
};

static struct device *chan2dev(struct dma_chan *chan)
{
	return &chan->dev->device;
}

static inline struct mn_dma_chan *to_mn_dma_chan(struct dma_chan *c)
{
	return container_of(c, struct mn_dma_chan, vc.chan);
}

static inline struct mn_dma_desc *to_mn_dma_desc(
	struct dma_async_tx_descriptor *t)
{
	return container_of(t, struct mn_dma_desc, vd.tx);
}

static void mn_dma_desc_free(struct virt_dma_desc *vd)
{
	kfree(container_of(vd, struct mn_dma_desc, vd));
}

static int mn_dma_terminate_all(struct dma_chan *chan)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);
	struct virt_dma_desc	*pvdd;
	unsigned long flags;
	LIST_HEAD(head);
#ifdef CHECK_TERMINATE_TIME
	struct timeval	stv, etv;
#endif
	u32 ojif;
	u32 ctrl;
	u32 ch_bit;

	dev_dbg(chan2dev(chan), "%s: ch=%p\n", __func__, ch);

	spin_lock_irqsave(&ch->vc.lock, flags);

	writel(0x00000000, ch->base + CDGSD_CHnIE(ch->ch_num));

	if (ch->desc) {
		pvdd = &ch->desc->vd;
		mn_dma_desc_free(&ch->desc->vd);
		ch->desc = NULL;
	}

	ch_bit = 0;
	ch_bit |= 1<<ch->ch_num;
	ctrl = 0;
	ctrl |= CDGSD_STRT_STOP_BIT;
	ctrl &= ~CDGSD_STRT_PAGE_BIT;
	ctrl |= (ch_bit & CDGSD_STRT_REQ_MASK);
	ch->line_reqno++;

#ifdef CHECK_TERMINATE_TIME
	do_gettimeofday(&stv);
#endif

	writel(ctrl, ch->base + CDGSD_STRT);
	ctrl = readl(ch->base + CDGSD_STRT);
	dev_dbg(chan2dev(chan), "%s: ch=%p\n", __func__, ch);

	vchan_get_all_descriptors(&ch->vc, &head);
	spin_unlock_irqrestore(&ch->vc.lock, flags);
	vchan_dma_desc_free_list(&ch->vc, &head);
	ojif = jiffies;
	while(readl(ch->base+CDGSD_CHnSTAT(ch->ch_num)) &
	      CDGSD_CHnSTAT_CHSTAT4) {
		if ((ojif + 1) < jiffies) {
			dev_warn(chan2dev(chan), "%s:o(%d),n(%d)c(%d)\n", __func__, (int)ojif, (int)jiffies, ch->line_reqno);
			break;
		}
	}

#ifdef CHECK_TERMINATE_TIME
	do_gettimeofday(&etv);

	{
		u32	tv_usec = etv.tv_usec - stv.tv_usec;

		if (tv_usec >= 4) {
			chan->terminate_tv.tv_usec = tv_usec;
			chan->terminate_tv.tv_sec = etv.tv_sec - stv.tv_sec;
			/* _TRC_usr_log_ext(0xEF, tv_usec); */
			/* printk("%s:s(%d),e(%d)\n", __func__, (int)stv.tv_usec, (int)etv.tv_usec); */
		}
	}
#endif

	return 0;
}

static int mn_dma_slave_config(struct dma_chan *chan,
			       struct dma_slave_config *cfg)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);
	u32 src_mode, dst_mode;

	ch->cfg = *cfg;
	src_mode = readl(ch->base + CDGSD_CHnSRCAMODE(ch->ch_num));
	dst_mode = readl(ch->base + CDGSD_CHnDSTAMODE(ch->ch_num));

	if (ch->cfg.direction == DMA_MEM_TO_DEV) {
		src_mode &= ~0x00000030;
		src_mode |=  0x00000000;
		dst_mode &= ~0x00000030;
		dst_mode |=  0x00000020;
	} else {
		src_mode &= ~0x00000030;
		src_mode |=  0x00000020;
		dst_mode &= ~0x00000030;
		dst_mode |=  0x00000000;
	}

	writel(src_mode, ch->base + CDGSD_CHnSRCAMODE(ch->ch_num));
	writel(dst_mode, ch->base + CDGSD_CHnDSTAMODE(ch->ch_num));

	return 0;
}

static int mn_dma_control(struct dma_chan *chan, enum dma_ctrl_cmd cmd,
			  unsigned long arg)
{
	int ret = 0;

	switch (cmd) {
	case DMA_PAUSE:
	case DMA_RESUME:
		return -EINVAL;
	case DMA_TERMINATE_ALL:
		mn_dma_terminate_all(chan);
		break;
	case DMA_SLAVE_CONFIG:
		ret = mn_dma_slave_config(chan, (struct dma_slave_config *)arg);
		break;
	default:
		ret = -ENOSYS;
	}

	return ret;
}

static struct dma_async_tx_descriptor *mn_dma_prep_slave_sg(
	struct dma_chan *chan, struct scatterlist *sgl,
	unsigned int sg_len, enum dma_transfer_direction dir,
	unsigned long tx_flags, void *context)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);
	struct mn_dma_desc *d;
	enum dma_slave_buswidth dev_width;
	dma_addr_t dev_addr;
	struct scatterlist *sgent;
	unsigned int es;
	unsigned int i;

	if (!is_slave_direction(dir)) {
		dev_err(chan2dev(chan), "%s: invalid DMA direction\n",
			__func__);
		return NULL;
	}

	if (dir == DMA_DEV_TO_MEM) {
		dev_addr = ch->cfg.src_addr;
		dev_width = ch->cfg.src_addr_width;
	} else {
		dev_addr = ch->cfg.dst_addr;
		dev_width = ch->cfg.dst_addr_width;
	}

	switch (dev_width) {
	case DMA_SLAVE_BUSWIDTH_1_BYTE:
		es = MN_DMA_DATA_TYPE_S8;
		break;
	default:
		dev_err(chan2dev(chan), "%s: unsupported data width (%u)\n",
			__func__, dev_width);
		return NULL;
	}

	d = kzalloc(sizeof(*d) + sg_len * sizeof(d->sg[0]), GFP_ATOMIC);
	if (!d)
		return NULL;

	d->dma_dir = dir;
	d->dev_addr = dev_addr;
	d->es = es;

	for_each_sg(sgl, sgent, sg_len, i) {
		d->sg[i].addr = sg_dma_address(sgent);
		d->sg[i].len = sg_dma_len(sgent);
	}

	d->sglen = sg_len;

	ch->error = 0;

	return vchan_tx_prep(&ch->vc, &d->vd, tx_flags);
}

static struct dma_chan *mn_dma_of_xlate(struct of_phandle_args *dma_spec,
					struct of_dma *ofdma)
{
	struct mn_dma_dmadev *mdc = ofdma->of_dma_data;
	struct dma_chan *chan, *ret_chan;

	chan = &mdc->slave_chans[dma_spec->args[0]].vc.chan;
	ret_chan = dma_get_slave_channel(chan);
	if (ret_chan == NULL) {
		dev_err(chan2dev(chan), "dma_get_slave_channel error\n");
		return NULL;
	}

	return chan;
}

static int mn_dma_alloc_chan_resources(struct dma_chan *chan)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);

	dev_dbg(chan2dev(chan), "%s: allocating channel #%u\n",
		__func__, ch->ch_num);
	ch->allocated = 1;

	return 0;
}

static void mn_dma_free_chan_resources(struct dma_chan *chan)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);

	vchan_free_chan_resources(&ch->vc);

	dev_dbg(chan2dev(chan), "%s: freeing channel #%u\n",
		__func__, ch->ch_num);
	ch->allocated = 0;
}

static void mn_dma_set_params(struct mn_dma_chan *ch, dma_addr_t src_addr,
				  dma_addr_t dst_addr)
{
	u32	ctrl_s, ctrl_d;
	dev_dbg(chan2dev(&ch->vc.chan), "%s: ch(%d) src(%p) dst(%p)\n",
		 __func__, ch->ch_num, (void *)src_addr, (void *)dst_addr);
	writel(src_addr, ch->base + CDGSD_CHnSRCSTRTADRS(ch->ch_num));
	ctrl_s = readl(ch->base + CDGSD_CHnSRCSTRTADRS(ch->ch_num));
	writel(dst_addr, ch->base + CDGSD_CHnDSTSTRTADRS(ch->ch_num));
	ctrl_d = readl(ch->base + CDGSD_CHnDSTSTRTADRS(ch->ch_num));
	dev_dbg(chan2dev(&ch->vc.chan), "%s: ch(%d) src(%p) dst(%p)\n",
		 __func__, ch->ch_num, (void *)ctrl_s, (void *)ctrl_d);
}

static void mn_dma_set_transfer_params(struct mn_dma_chan *ch, unsigned int len)
{
	struct mn_dma_desc *d = ch->desc;
	u32	ctrl;

	d->dma_cycles = len;
	writel(d->dma_cycles, ch->base + CDGSD_CHnSIZE(ch->ch_num));
	if (ch->desc->dma_dir == DMA_DEV_TO_MEM) {
		ch->cfg.setsize(ch->cfg.size_param, d->dma_cycles);	/* UAnSIZL set */
	}

	ctrl = (CDGSD_CHnIR_ERIR1_BIT | CDGSD_CHnIR_CHIR13_BIT |
		CDGSD_CHnIR_CHIR4_BIT | CDGSD_CHnIR_CHIR1_BIT);

	writel(ctrl, ch->base + CDGSD_CHnIR(ch->ch_num));

	ctrl = (CDGSD_CHnIE_ERIE1_BIT | CDGSD_CHnIE_CHIE13_BIT |
		CDGSD_CHnIE_CHIE1_BIT);

	writel(ctrl, ch->base + CDGSD_CHnIE(ch->ch_num));

	dev_dbg(chan2dev(&ch->vc.chan), "%s: set %u DMA cycles (len=%u) CHnIE(%p)\n",
		 __func__, d->dma_cycles, len, (void *)ctrl);
}

static void mn_dma_start_dma(struct mn_dma_chan *ch)
{
	u32 ctrl;
	u32 ch_bit;

	dev_dbg(chan2dev(&ch->vc.chan), "%s: start dma ch(%d)\n",
		 __func__, ch->ch_num);
	ch_bit = 0;
	ch_bit |= 1 << ch->ch_num;
	ctrl = 0;
	ctrl &= ~CDGSD_STRT_STOP_BIT;	/* start:bit[31]=0,stop:bit[31]=1 */
	ctrl &= ~CDGSD_STRT_PAGE_BIT;	/* page0:bit[27:24]=0,page1:bit[27:24]=1 */
	ctrl |= ch_bit & CDGSD_STRT_REQ_MASK;	/* uart0:bit[1:0],uart1:bit[5:4] */

	writel(ctrl, ch->base + CDGSD_STRT);
}

static void mn_dma_start_sg(struct mn_dma_chan *ch, unsigned int idx)
{
	struct mn_dma_desc *d = ch->desc;
	struct mn_dma_sg *sg = ch->desc->sg + idx;

	dev_dbg(chan2dev(&ch->vc.chan), "%s: addr(%p),len(%d)\n",
		__func__, (void *)sg->addr, sg->len);
	if (ch->desc->dma_dir == DMA_MEM_TO_DEV) {
		mn_dma_set_params(ch, sg->addr, (d->dev_addr & 0x00000000));
	} else if (ch->desc->dma_dir == DMA_DEV_TO_MEM) {
		mn_dma_set_params(ch, (d->dev_addr & 0x00000000), sg->addr);
	}

	mn_dma_set_transfer_params(ch, sg->len);

	mn_dma_start_dma(ch);
}

static void mn_dma_start_desc(struct dma_chan *chan)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);
	struct virt_dma_desc *vd;

	dev_dbg(chan2dev(&ch->vc.chan), "%s: enter\n", __func__);
	vd = vchan_next_desc(&ch->vc);

	if (!vd) {
		ch->desc = NULL;
		return;
	}

	list_del(&vd->node);

	ch->desc = to_mn_dma_desc(&vd->tx);
	ch->sgidx = 0;

	mn_dma_start_sg(ch, 0);
}

static void mn_dma_issue_pending(struct dma_chan *chan)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);
	unsigned long flags;
	unsigned int	ctrl;

	spin_lock_irqsave(&ch->vc.lock, flags);
	if (vchan_issue_pending(&ch->vc) && !ch->desc) {

		ctrl = CDGSD_PARTRESET_WFLG;
		ctrl |= 1<<ch->ch_num;	/* channel reset on */
		ctrl |= 1<<(ch->ch_num + CDGSD_PARTRESET_SSIF);
					/* channel SSIF on */
		writel(ctrl, ch->base + CDGSD_PARTRESET);
		if (ch->cfg.direction == DMA_DEV_TO_MEM)
			reinit_completion(ch->pdone);

		mn_dma_start_desc(chan);
	}
	spin_unlock_irqrestore(&ch->vc.lock, flags);
}

static size_t mn_dma_desc_size(struct mn_dma_desc *d,
				   unsigned int completed_sgs)
{
	unsigned int i;
	size_t size;

	for (size = i = completed_sgs; i < d->sglen; i++)
		size += d->sg[i].len;

	return size;
}

static size_t mn_dma_desc_size_in_flight(struct mn_dma_chan *ch)
{
	size_t size;
	unsigned int completed_cycles, cycles;

	size = mn_dma_desc_size(ch->desc, ch->sgidx);
	if (ch->cfg.getsize != NULL)
		cycles = ch->cfg.getsize(ch->cfg.size_param);
	else
		cycles = readl(ch->base + CDGSD_CHnSIZE(ch->ch_num));
	completed_cycles = (ch->desc->dma_cycles - cycles);
	dev_dbg(chan2dev(&ch->vc.chan), "%s: completed(%d,%d)size(%d)\n", __func__, completed_cycles, cycles, size);
	size -= completed_cycles;

	return size;
}

static enum dma_status mn_dma_tx_status(struct dma_chan *chan,
					dma_cookie_t cookie,
					struct dma_tx_state *txstate)
{
	struct mn_dma_chan *ch = to_mn_dma_chan(chan);
	struct virt_dma_desc *vd;
	struct mn_dma_desc *d;
	enum dma_status ret;
	unsigned long flags;

	/*
	 * dma_cookie_status() assigns initial residue value.
	 */
	ret = dma_cookie_status(chan, cookie, txstate);

	spin_lock_irqsave(&ch->vc.lock, flags);
	vd = vchan_find_desc(&ch->vc, cookie);
	if (vd) {
		d = to_mn_dma_desc(&vd->tx);
		txstate->residue = mn_dma_desc_size(d, 0);
	} else if (ch->desc && ch->desc->vd.tx.cookie == cookie) {
		txstate->residue = mn_dma_desc_size_in_flight(ch);
	}
	spin_unlock_irqrestore(&ch->vc.lock, flags);

	dev_dbg(chan2dev(&ch->vc.chan), "%s: size(%d)ret(%d)\n",
		 __func__, txstate->residue, ret);

	if (ch->error)
		return DMA_ERROR;

	return ret;
}

/**
 * Interrupt handler for DMA driver
 *
 * @param irq       Platform device
 * @param devid     DMA device
 * @retval IRQ_HANDLED	Success
 */
static irqreturn_t mn_dma_interrupt(int irq, void *devid)
{
	struct mn_dma_dmadev *mc = devid;
	struct mn_dma_chan *ch = &mc->slave_chans[0];
	unsigned int i;
	unsigned long flags;
	u32 ctrl;

	dev_dbg(chan2dev(&ch->vc.chan), "%s(%d,%p)\n", __func__, irq, devid);

	for (i = 0; i < MN_DMA_MAX_CHANNEL; i++, ch++) {
		if (!ch->allocated)
			continue;
		if (i != irq - IRQ_BASE)
			continue;

		ctrl = readl(ch->base + CDGSD_CHnID(ch->ch_num));

#if 0
		if (ch->cfg.direction == DMA_DEV_TO_MEM) {
			if (ctrl == 2)
				_TRC_usr_log_ext(0xEB, ctrl);
			else
				_TRC_usr_log_ext(0xEF, ctrl);
		}
#endif
		dev_dbg(chan2dev(&ch->vc.chan),
			"%s: ch=%p ch->base=%p ctrl=%x\n",
			__func__, ch, ch->base, ctrl);

		if ((ctrl & CDGSD_CHnID_CHID13_BIT) != 0 &&
		    (ch->cfg.direction == DMA_DEV_TO_MEM)) {
			dev_dbg(chan2dev(&ch->vc.chan),
				 "%s: ch=%p ch->base=%p ctrl=%x\n",
				 __func__, ch, ch->base, ctrl);
			complete(ch->pdone);
		}
		if (((ctrl & CDGSD_CHnID_CHID1_BIT) != 0) &&
		    ((ctrl & CDGSD_CHnID_ERID1_BIT) == 0)) {
			if (ch->desc) {
				spin_lock_irqsave(&ch->vc.lock, flags);
				if (++ch->sgidx < ch->desc->sglen) {
					if (ch->cfg.direction == DMA_DEV_TO_MEM)
						dev_err(chan2dev(&ch->vc.chan),
							"%s:_SG ch=%p base=%p sgi=%d sgl=%d ctrl=%x\n",
							__func__, ch, ch->base, ch->sgidx, ch->desc->sglen, ctrl);
					mn_dma_start_sg(ch, ch->sgidx);
				} else {
					if (ch->cfg.direction == DMA_DEV_TO_MEM)
						dev_err(chan2dev(&ch->vc.chan),
							"%s:_DS ch=%p base=%p sgi=%d sgl=%d ctrl=%x\n",
							__func__, ch, ch->base, ch->sgidx, ch->desc->sglen, ctrl);
					complete(ch->pdone);
					vchan_cookie_complete(&ch->desc->vd);
					mn_dma_start_desc(&ch->vc.chan);
				}
				spin_unlock_irqrestore(&ch->vc.lock, flags);
			}
		}

		if (ctrl & CDGSD_CHnID_ERID1_BIT) {
			if (ch->cfg.direction == DMA_DEV_TO_MEM)
				dev_err(chan2dev(&ch->vc.chan),
					"%s:ERID ch=%p base=%p sgi=%d sgl=%d ctrl=%x\n",
					__func__, ch, ch->base, ch->sgidx, ch->desc->sglen, ctrl);
			/* ctrl &= ~CDGSD_CHnIR_ERIR1_BIT; */
			ch->error = 1;
		}

		writel(ctrl, ch->base + CDGSD_CHnIR(ch->ch_num));
	}

	return IRQ_HANDLED;
}

static const struct of_device_id mn_dma_match[] = {
	{ .compatible = "panasonic,mn-dma" },
	{ .compatible = "panasonic,mn-sdma" },
	{ }
};

/**
 * Probe DMA driver
 *
 * @param pdev  Platform device
 * @retval 0        Success
 * @retval -ENOMEM  Failed to kzalloc
 * @retval -EINVAL  The resource definition is incorrectly
 * @retval -EBUSY   Failed to request_irq
 */
static int mn_dma_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *node = dev->of_node;
	struct resource *res;
	static void __iomem *dma_base_addr;
	int ret, i;
	unsigned int irq = 0;
	struct mn_dma_chan *ch;
	struct mn_dma_dmadev *mdc;
	const struct of_device_id *of_id;

	dev_dbg(dev, "%s enter\n", __func__);
	mdc = devm_kzalloc(dev, sizeof(*mdc), GFP_KERNEL);
	if (!mdc) {
		dev_err(dev, "can't allocate DMA container\n");
		return -ENOMEM;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	dma_base_addr = devm_ioremap_resource(dev, res);
	if (IS_ERR(dma_base_addr))
		return PTR_ERR(dma_base_addr);

	dma_cap_zero(mdc->dma_slave.cap_mask);
	dma_cap_set(DMA_SLAVE, mdc->dma_slave.cap_mask);
	dma_cap_set(DMA_PRIVATE, mdc->dma_slave.cap_mask);

	mdc->dma_slave.device_prep_slave_sg		= mn_dma_prep_slave_sg;
	mdc->dma_slave.device_alloc_chan_resources	= mn_dma_alloc_chan_resources;
	mdc->dma_slave.device_free_chan_resources	= mn_dma_free_chan_resources;
	mdc->dma_slave.device_issue_pending		= mn_dma_issue_pending;
	mdc->dma_slave.device_tx_status			= mn_dma_tx_status;
	mdc->dma_slave.device_control			= mn_dma_control;
	mdc->dma_slave.dev				= dev;
	init_completion(&mdc->done);

	INIT_LIST_HEAD(&mdc->dma_slave.channels);

	ch = &mdc->slave_chans[0];
	for (i = 0; i < MN_DMA_MAX_CHANNEL; i++, ch++) {
		ch->ch_num = i;
		ch->base = dma_base_addr;
		ch->allocated = 0;
		ch->pdone = &mdc->done;
		ch->line_reqno = 0;

		ch->vc.desc_free = mn_dma_desc_free;
		vchan_init(&ch->vc, &mdc->dma_slave);

		dev_dbg(dev, "%s: chs[%d]: ch->ch_num=%u ch->base=%p\n",
			__func__, i, ch->ch_num, ch->base);
	}

	platform_set_drvdata(pdev, mdc);

	of_id = of_match_device(mn_dma_match, &pdev->dev);
	if (of_id) {
		of_property_read_u32((&pdev->dev)->of_node,
				     "dma-channels", &mdc->dma_channels);
	}

	for (i = 0; i < mdc->dma_channels; i++) {
		irq = irq_of_parse_and_map(node, i);
		if (irq == NO_IRQ) {
			dev_err(dev, "no IRQ resource\n");
			return -EINVAL;
		}

		ret = devm_request_irq(dev, irq, mn_dma_interrupt, 0,
				       "dmaengine", mdc);
		if (ret) {
			dev_err(dev, "devm_request_irq failed\n");
			return ret;
		}
		dev_dbg(dev, "devm_request_irq(%d)\n", irq);
	}

	ret = dma_async_device_register(&mdc->dma_slave);
	if (ret) {
		dev_err(dev, "dma_async_device_register failed\n");
		return ret;
	}

	ret = of_dma_controller_register(node, mn_dma_of_xlate, mdc);
	if (ret) {
		dev_err(dev, "of_dma_controller_register failed\n");
		dma_async_device_unregister(&mdc->dma_slave);
		return ret;
	}

	dev_dbg(dev, "%s: IRQ=%u\n", __func__, irq);
	dev_dbg(dev, "%s exit\n", __func__);

	return 0;
}

/**
 * Remove DMA driver
 *
 * @param pdev  Platform device
 * @retval 0        Success
 */
static int mn_dma_remove(struct platform_device *pdev)
{
	struct mn_dma_dmadev *m = platform_get_drvdata(pdev);

	dma_async_device_unregister(&m->dma_slave);

	if (pdev->dev.of_node)
		of_dma_controller_free(pdev->dev.of_node);

	return 0;
}

static struct platform_driver mn_dma_driver = {
	.probe	= mn_dma_probe,
	.remove	= mn_dma_remove,
	.driver = {
		.name		= "mn-sdma-engine",
		.owner		= THIS_MODULE,
		.of_match_table	= mn_dma_match,
	},
};

/**
 * Initialize DMA driver
 *
 * @retval 0        Success
 * @retval -EBUSY   Failed to platform_driver_register
 */
static int mn_dma_init(void)
{
	return platform_driver_register(&mn_dma_driver);
}
subsys_initcall(mn_dma_init);

/**
 * Remove DMA driver
 *
 */
static void __exit mn_dma_exit(void)
{
	platform_driver_unregister(&mn_dma_driver);
}
module_exit(mn_dma_exit);

MODULE_AUTHOR("Panasonic Corporation.");
MODULE_DESCRIPTION("Panasonic DMA engine driver");
MODULE_LICENSE("GPL v2");
