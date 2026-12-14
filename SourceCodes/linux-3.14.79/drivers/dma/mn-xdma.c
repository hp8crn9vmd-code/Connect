/*
 * Panasonic SoCs DMA Engine support for External Memory DMAC.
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
#include <linux/delay.h>

#include <asm/cacheflush.h>

#include "dmaengine.h"
#include "virt-dma.h"

/* Register Offset Address */
#define XDMA_CH_OFFSET		0x100U		/* XDMAn chnnel offset */
#define XDMAnCTR1(ch)		(0x0000U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnTFA(ch)		(0x0008U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnSADM(ch)		(0x0010U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnDADM(ch)		(0x0014U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnSAD(ch)		(0x0020U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnDAD(ch)		(0x0024U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnITS(ch)		(0x0028U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnTNUM(ch)		(0x002CU + (XDMA_CH_OFFSET * (ch)))
#define XDMAnTSS(ch)		(0x0030U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnIEN(ch)		(0x0034U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnSTAT(ch)		(0x0040U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnIR(ch)		(0x0044U + (XDMA_CH_OFFSET * (ch)))
#define XDMAnID(ch)		(0x0048U + (XDMA_CH_OFFSET * (ch)))

/* MN_XDMAnCTR1 reg bit */
#define XDMAnCTR1_PERI_ENB	0x00000100U
#define XDMAnCTR1_TSCTR_ENB	0x00000001U

/* MN_XDMAnTFA reg bit */
#define XDMAnTFA_LEN_ENB	0x00008000U
#define XDMAnTFA_TFA_SMASK	0xFFFFFFC0U
#define XDMAnTFA_TFA_GMASK	0x0000003FU

/* XDMAnSADM reg bit */
#define XDMAnSADM_STW1B		0x00000000U
#define XDMAnSADM_STW2B		0x01000000U
#define XDMAnSADM_STW4B		0x02000000U
#define XDMAnSADM_STW8B		0x03000000U
#define XDMAnSADM_SAM_INC	0x00000000U
#define XDMAnSADM_SAM_FIX	0x00000010U
#define XDMAnSADM_STM_NORMAL	0x00000000U
#define XDMAnSADM_STM_RECT	0x00000001U
#define XDMAnSADM_STW_MASK	0x04000000U
#define XDMAnSADM_REF_MASK	0x00FB7100U

/* XDMAnDADM reg bit */
#define XDMAnDADM_DTW1B		0x00000000U
#define XDMAnDADM_DTW2B		0x01000000U
#define XDMAnDADM_DTW4B		0x02000000U
#define XDMAnDADM_DTW8B		0x03000000U
#define XDMAnDADM_DAM_INC	0x00000000U
#define XDMAnDADM_DAM_FIX	0x00000010U
#define XDMAnDADM_DTM_NORMAL	0x00000000U
#define XDMAnDADM_DTM_RECT	0x00000001U
#define XDMAnSADM_DTW_MASK	0x04000000U
#define XDMAnDADM_REF_MASK	0x00FB7100U

/* XDMAnITS reg bit */
#define XDMAnITS_ITS_MASK	0x00FFFFFFU

/* XDMAnTNUM reg bit */
#define XDMAnTNUM_TNUM_MASK	0x0000FFFFU

/* XDMAnTSS reg bit */
#define XDMAnTSS_STOP_REQ	0x00000000U
#define XDMAnTSS_STARTUP_REQ	0x00000001U

/* MN_XDMAnIEN reg bit */
#define XDMAnIEN_ERRIEN		0x00000002U	/* Error interrupt enable */
#define XDMAnIEN_ENDIEN		0x00000001U	/* Transfer complete *
					 	 *  interrupt enable */
#define XDMAnIEN_ERRIEN_ENDIEN_ENAMBLE \
	(XDMAnIEN_ERRIEN | XDMAnIEN_ENDIEN)
	/* - Error interrupt and Transfer complete interrupt enable*/
#define XDMAnIEN_ALL_CLEAR	0x00000000U	/* interrupt enable clear */

/* MN_XDMAnSTAT reg bit */
#define XDMAnSTAT_REQF		0x00000004U	/* Transfer Request Flag */
#define XDMAnSTAT_STOPF		0x00000002U	/* Stop flag */
#define XDMAnSTAT_TENF		0x00000001U	/* Ch start-up flag */

/* MN_XDMAnIR reg bit */
#define XDMAnIR_ERRF		0x00000002U	/* Error flag */
#define XDMAnIR_ENDF		0x00000001U	/* Transfer complete flag */
#define XDMAnIR_ERRF_ENDF_CLEAR \
	(XDMAnIR_ERRF | XDMAnIR_ENDF)
	/* - No Error and Transfer-complete flag */
#define XDMAnIR_ALL_CLEAR	0x00000000U	/* interrupt factor clear */

/* MN_XDMAnID reg bit */
#define XDMAnID_ERRIDF		0x00000002U	/* Error interrupt detection */
#define XDMAnID_ERRIDF_NOTDETEC	0x00000000U	/* - interrupt not detected */
#define XDMAnID_ERRIDF_DETEC	0x00000002U	/* - interrupt detected */
#define XDMAnID_ENDIDF		0x00000001U	/* Transfer-complete*     *
						 *      interrupt detect  */
#define XDMAnID_ENDIDF_NOTDETEC	0x00000000U	/* - interrupt not detected */
#define XDMAnID_ENDIDF_DETEC	0x00000001U	/* - interrupt detected */
#define XDMAnID_ERRIDF_ENDIDF_CLEAR \
	(XDMAnID_ERRIDF_NOTDETEC | XDMAnID_ENDIDF_NOTDETEC)
	/* - All interrupt clear */
#define XDMAnID_ALL_CLEAR	0x00000000U	/* interrupt detection clear */

/* DMA Maximum Chhanel */
#define MN_XDMA_MAX_CHANNEL	6U		/* Maximum channel number */

/* DMA factor Number */
#define MN_XDMA_FACTOR_MAX	127U		/* Maximum factor number */

/* DMA process polling counter */
#define MN_DMA_POLLING_CNT	1000U

/* DMA Transfer Wide */
#define MN_XDMA_DATA_TYPE_S8	0x00U
#define MN_XDMA_DATA_TYPE_S16	0x01U
#define MN_XDMA_DATA_TYPE_S32	0x02U
#define MN_XDMA_DATA_TYPE_S64	0x03U

struct mn_xdma_sg {
	dma_addr_t addr;
	u32        len;
};

struct mn_xdma_desc {
	enum dma_transfer_direction	dma_dir;
	dma_addr_t			dev_addr;
	u32				sglen;
	u32				dma_cycles;
	struct virt_dma_desc		vd;
	uint8_t				es;
	u32				len_gap;
	struct mn_xdma_sg		sg[0];
};

struct mn_xdma_chan {
	struct virt_dma_chan		vc;

	void __iomem			*base;
	struct mn_xdma_desc		*desc;

	struct dma_slave_config		cfg;

	bool				allocated;
	bool				error;
	u32				ch_num;
	u32				sgidx;
	u32				its_size;

	u32				req_factor;
};

struct mn_xdma_dmadev {
	struct dma_device		dma_slave;
	struct mn_xdma_chan		*slave_chans;
	u32				dma_channels;
	int				irq;
};

struct mn_xdma_filter_data {
	struct mn_xdma_dmadev		*mdc;
	struct of_phandle_args		*dma_spec;
};

static const unsigned int es_bytes[] = {
	[MN_XDMA_DATA_TYPE_S8] = 1U,
	[MN_XDMA_DATA_TYPE_S16] = 2U,
	[MN_XDMA_DATA_TYPE_S32] = 4U,
};

static int mn_xdma_pause(struct dma_chan *);
static void mn_xdma_set_transfer_params(struct mn_xdma_chan *, dma_addr_t , dma_addr_t , u32 );
static void mn_xdma_interrupt_reset(struct mn_xdma_chan *ch, bool crtl_flg);

//#define MN_XDMA_DBG		1
#ifdef MN_XDMA_DBG
#define MN_XDMA_DBG_PR(dev, fmt, ...)	dev_dbg(dev, fmt, ## __VA_ARGS__ )
#else
#define MN_XDMA_DBG_PR(dev, fmt, ...)	;
#endif

/**
 * Acquisition of device information corresponding to the channel
 *
 * @param chan		DMA channel infomation
 * @retval device	Device infomation
 */
static struct device *chan2dev(struct dma_chan *chan)
{
	return &chan->dev->device;
}


/**
 * Acquisition of Virtual channel corresponding to the channel
 *
 * @param c		DMA channel infomation
 * @retval vc.chan	Virtual channel information
 */
static inline struct mn_xdma_chan *to_mn_xdma_chan(struct dma_chan *c)
{
	return container_of(c, struct mn_xdma_chan, vc.chan);
}


/**
 * Acquisition of Virtual discrepter corresponding to the discrepter
 *
 * @param t		DMA channel discrepter
 * @retval vd.tx	Virtual channel discrepter
 */
static inline struct mn_xdma_desc *to_mn_xdma_desc(
	struct dma_async_tx_descriptor *t)
{
	return container_of(t, struct mn_xdma_desc, vd.tx);
}


/**
 * Release of the Virtual channel resource
 *
 * @param vd		Virtual channel resource
 */
static void mn_xdma_desc_free(struct virt_dma_desc *vd)
{
	kfree(container_of(vd, struct mn_xdma_desc, vd));
}


/**
 * Pause the DMA
 *
 * @param chan		DMA channel resource
 * @retval 0		Success
 */
static int mn_xdma_pause(struct dma_chan *chan)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	u32 tss, dma_stat;
	u32 i;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ch=%p\n", __func__, ch);

	tss = readl(ch->base + XDMAnTSS(ch->ch_num));
	tss &= ~XDMAnTSS_STARTUP_REQ;
	writel(tss, ch->base + XDMAnTSS(ch->ch_num));

	for (i=0U; i<10U; i++) {
		dma_stat = readl(ch->base + XDMAnSTAT(ch->ch_num));
		if ((dma_stat & XDMAnSTAT_REQF) == 0U) {
			break;
		}
		udelay(10);
	}
	MN_XDMA_DBG_PR("dma pause / wait count=%d\n",i);

	return 0;
}

/**
 * Release of the DMA channel resources
 *
 * @param chan		DMA channel resource
 * @retval 0		Success
 */
static int mn_xdma_terminate_all(struct dma_chan *chan)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	struct virt_dma_desc	*pvdd;
	unsigned long flags;
	LIST_HEAD(head);
	u32 tss, dma_stat, stopf, tenf;
	u32 dma_count;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ch=%p\n", __func__, ch);

	spin_lock_irqsave(&ch->vc.lock, flags);

	if (ch->desc) {
		pvdd = &ch->desc->vd;
		mn_xdma_desc_free(&ch->desc->vd);
		ch->desc = NULL;
	}

	/* stop DMA transfer */
	tss = readl(ch->base + XDMAnTSS(ch->ch_num));
	MN_XDMA_DBG_PR(chan2dev(chan), "%s: tss=%x\n", __func__, tss);

	if (tss & XDMAnTSS_STARTUP_REQ) {
		tss &= ~((u32)XDMAnTSS_STARTUP_REQ);
		writel(tss, ch->base + XDMAnTSS(ch->ch_num));
	}
	mn_xdma_interrupt_reset(ch, (bool)false);

	/* chennel stattus check */
	dma_count = 0U;
	do {
		dma_stat = readl(ch->base + XDMAnSTAT(ch->ch_num));
		stopf = dma_stat & XDMAnSTAT_STOPF;
		tenf = dma_stat & XDMAnSTAT_TENF;
		if (dma_count == MN_DMA_POLLING_CNT){
			break;
		}
		dma_count++;
	} while((stopf == 0U)&&(tenf != 0U));

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: dma_stat=%x  stopf:%x   tenf:%x\n",
		__func__, dma_stat, stopf, tenf);

	/* resources free */
	vchan_get_all_descriptors(&ch->vc, &head);
	spin_unlock_irqrestore(&ch->vc.lock, flags);
	vchan_dma_desc_free_list(&ch->vc, &head);

	return 0;
}


/**
 * DMA transfer Slave Configuretion Parameters Setting processing
 *
 * @param chan		DMA chenenl infomation
 * @param cfg		Configuretion Parameters
 * @retval 0		Success
 * @retval -EINVAL	Invalid param
 */
static int mn_xdma_slave_config(struct dma_chan *chan,
			       struct dma_slave_config *cfg)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	u32 sadm, dadm, its;

	ch->cfg = *cfg;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: direction=%d\n", __func__, ch->cfg.direction);

	/* transfer mode register rewrite */
	sadm = (readl(ch->base + XDMAnSADM(ch->ch_num))) & XDMAnSADM_REF_MASK;
	dadm = (readl(ch->base + XDMAnDADM(ch->ch_num))) & XDMAnDADM_REF_MASK;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: [IN] sadm=%x  dadm=%x\n",
		__func__, sadm, dadm);

	/* transfer configuration parameters setting */
	if (ch->cfg.direction == DMA_MEM_TO_DEV) {
		sadm |= XDMAnSADM_SAM_INC;
		dadm |= XDMAnDADM_DAM_FIX;
		its = cfg->dst_maxburst;
	} else if (ch->cfg.direction == DMA_DEV_TO_MEM) {
		sadm |= XDMAnSADM_SAM_FIX;
		dadm |= XDMAnDADM_DAM_INC;
		its = cfg->src_maxburst;
	} else {
		return -EINVAL;
	}

	if (its>0xFFFFU) {
		return -EINVAL;
	}

	sadm |= XDMAnSADM_STW1B;
	sadm |= XDMAnSADM_STM_NORMAL;
	dadm |= XDMAnDADM_DTW1B;
	dadm |= XDMAnDADM_DTM_NORMAL;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s:  [OUT] sadm=%x  dadm=%x its=%x\n",
		__func__, sadm, dadm);

	/* transfer mode register rewrite */
	writel(sadm, ch->base + XDMAnSADM(ch->ch_num));
	writel(dadm, ch->base + XDMAnDADM(ch->ch_num));
	writel(its, ch->base + XDMAnITS(ch->ch_num));
	ch->its_size = its;

	return 0;
}


/**
 * DMA control request command processing
 *
 * @param chan		DMA chenenl infomation
 * @param cmd		control request commnd
 * @param arg		request parameters
 * @retval 0		Success
 * @retval -EINVAL	unsupported request
 * @retval -ENOSYS	parameters error
 */
static int mn_xdma_control(struct dma_chan *chan, enum dma_ctrl_cmd cmd,
			  unsigned long arg)
{
	int ret = 0;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: cmd:%x  arg:%ld\n",
		__func__, cmd, arg);

	switch (cmd) {
	case DMA_PAUSE:
		ret = mn_xdma_pause(chan);
		break;
	case DMA_RESUME:
		return -EINVAL;
	case DMA_TERMINATE_ALL:
		mn_xdma_terminate_all(chan);
		break;
	case DMA_SLAVE_CONFIG:
		ret = mn_xdma_slave_config(chan, (struct dma_slave_config *)arg);
		break;
	default:
		ret = -ENOSYS;
	}

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ret:%d \n", __func__, ret);

	return ret;
}


/**
 * DMA processing
 *
 * @param chan		DMA chenenl infomation
 * @param sg		transmit infomation
 * @param sg_len	transmit size
 * @param dir		transfer direction classification
 * @param tx_flags	transmit status
 * @param context	displayed message
 * @retval 0		Success
 * @retval Not NULL	transfer direction infomation
 * @retval NULL		failed processing
 */
static struct dma_async_tx_descriptor *mn_xdma_prep_slave_sg(
	struct dma_chan *chan, struct scatterlist *sgl,
	unsigned int sg_len, enum dma_transfer_direction dir,
	unsigned long tx_flags, void *context)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	struct mn_xdma_desc *d;
	enum dma_slave_buswidth dev_width;
	dma_addr_t dev_addr;
	struct scatterlist *sgent;
	unsigned int es;
	unsigned int i;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ch=%d  sg_len=%d  dir:%d  tx_flg=%ld\n",
		__func__, ch->ch_num, sg_len, dir, tx_flags);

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
		es = MN_XDMA_DATA_TYPE_S8;
		break;
	default:
		dev_err(chan2dev(chan), "%s: unsupported data width (%u)\n",
			__func__, dev_width);

		return NULL;
	}

	d = kzalloc(sizeof(*d) + sg_len * sizeof(d->sg[0]), GFP_ATOMIC);
	if (!d) {
		dev_err(chan2dev(chan), "%s: Memory acquisition failure (%d)\n",
			__func__, sizeof(*d) + (sg_len * sizeof(d->sg[0])));
		return NULL;
	}
	d->dma_dir = dir;
	d->dev_addr = dev_addr;
	d->es = es;

	for_each_sg(sgl, sgent, sg_len, i) {
		d->sg[i].addr = sg_dma_address(sgent);
		d->sg[i].len = sg_dma_len(sgent);
	}

	d->sglen = sg_len;

	ch->error = 0;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: vchan_tx_prep call d->len=%d\n",
		__func__, d->sglen);

	return vchan_tx_prep(&ch->vc, &d->vd, tx_flags);
}


/**
 * DMA Tranmit Chennel assignment processing
 *
 * @param dma_spec	DMA Device Specs
 * @param dma_spec	DMA Device Table
 * @retval chan		Acquisition channels
 */
static struct dma_chan *mn_xdma_of_xlate(struct of_phandle_args *dma_spec,
					struct of_dma *ofdma)
{
	struct mn_xdma_dmadev *mdc = ofdma->of_dma_data;
	struct dma_chan *chan, *ret_chan;

	chan = &mdc->slave_chans[dma_spec->args[0]].vc.chan;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s:\n", __func__);

	ret_chan = dma_get_slave_channel(chan);
	if (ret_chan == NULL) {
		dev_err(chan2dev(chan), "dma_get_slave_channel error\n");
		return NULL;
	}

	return chan;
}


/**
 * Channel resources generation processing
 *
 * @param chan		DMA chenenl infomation
 * @retval 0		Sccess
 */
static int mn_xdma_alloc_chan_resources(struct dma_chan *chan)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ch=%d\n", __func__, ch->ch_num);

	ch->allocated = 1;

	return 0;
}


/**
 * Channel resource release processing
 *
 * @param chan		DMA chenenl infomation
 */
static void mn_xdma_free_chan_resources(struct dma_chan *chan)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ch=%d\n", __func__, ch->ch_num);

	vchan_free_chan_resources(&ch->vc);
	ch->allocated = 0;
}

/**
 * DMA transfer Parameters Setting processing
 *
 * @param ch		DMA chenenl infomation
 * @param src_addr	Source Address
 * @param dst_addr	Destination Address
 * @param lenr		data size
 */
static void mn_xdma_set_transfer_params(
	struct mn_xdma_chan *ch, dma_addr_t src_addr, dma_addr_t dst_addr, u32 len)
{
	u32  tnum, ien, ir, dma_id;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
		"%s: Parameter ch(%d) src(%p) dst(%p) size(%d)\n",
		 __func__, ch->ch_num, (void *)src_addr, (void *)dst_addr, len);

	/* DMA transfer address Register */
	writel(src_addr, ch->base + XDMAnSAD(ch->ch_num));
	writel(dst_addr, ch->base + XDMAnDAD(ch->ch_num));

	/* DMA cycle-stealing transfer-size Register */
	tnum = len / ch->its_size;
	ch->desc->dma_cycles = tnum;
	ch->desc->len_gap = len - (tnum*ch->its_size);

	writel(tnum, ch->base + XDMAnTNUM(ch->ch_num));

	/* interrupt enable register */
	ien = XDMAnIEN_ERRIEN_ENDIEN_ENAMBLE;
	writel(ien, ch->base + XDMAnIEN(ch->ch_num));
	ir = XDMAnIR_ALL_CLEAR;
	writel(ir, ch->base + XDMAnIR(ch->ch_num));
	dma_id = XDMAnID_ALL_CLEAR;
	writel(dma_id, ch->base + XDMAnID(ch->ch_num));

#ifdef MN_XDMA_DBG
	{
	u32	sad, dad, its;
	/* DMA Tarbsfer Address Register Write Check */
	sad = readl(ch->base + XDMAnSAD(ch->ch_num));
	dad = readl(ch->base + XDMAnDAD(ch->ch_num));
	its = readl(ch->base + XDMAnITS(ch->ch_num));
	tnum = readl(ch->base + XDMAnTNUM(ch->ch_num));
	ien = readl(ch->base + XDMAnIEN(ch->ch_num));
	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
	"%s: Regster ch(%d) src(%p) dst(%p) len(%d) count(%d) ien(%x)\n",
	__func__, ch->ch_num, (void *)sad, (void *)dad, its, tnum, ien);
	}
#endif
}


/**
 * DMA transfer start-up processing
 *
 * @param ch		DMA chenenl infomation
 */
static void mn_xdma_start_dma(struct mn_xdma_chan *ch)
{
	u32 tfa, tss;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: ch(%d)\n", __func__, ch->ch_num);

	mn_xdma_interrupt_reset(ch, (bool)true);

	/* DMA transfer factor register */
	tfa = readl(ch->base + XDMAnTFA(ch->ch_num));
	tfa &= XDMAnTFA_TFA_SMASK;
	tfa |= ch->req_factor;
	writel(tfa, ch->base + XDMAnTFA(ch->ch_num));

	/* DMA startup and stop requestregister */
	tss = readl(ch->base + XDMAnTSS(ch->ch_num));
	tss |= XDMAnTSS_STARTUP_REQ;
	writel(tss, ch->base + XDMAnTSS(ch->ch_num));

	/* write check */
	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
		"%s: ch(%d)  tfa(%x)  tss(%x) ie(%x) ir(%x) id(%x)[LAST]\n",
		__func__, ch->ch_num, 
		readl(ch->base + XDMAnTFA(ch->ch_num)),
		readl(ch->base + XDMAnTSS(ch->ch_num)),
		readl(ch->base + XDMAnIEN(ch->ch_num)),
		readl(ch->base + XDMAnIR(ch->ch_num)),
		readl(ch->base + XDMAnID(ch->ch_num)));
}

/**
 * DMA processing
 *
 * @param ch		DMA chenenl infomation
 * @param idx		data proccessing index
 */
static void mn_xdma_start_sg(struct mn_xdma_chan *ch, unsigned int idx)
{
	struct mn_xdma_desc *d = ch->desc;
	struct mn_xdma_sg *sg = ch->desc->sg + idx;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
		"%s: start dma sg ch(%d) idx(%d) dma_dir(%d)\n", __func__, ch->ch_num, idx, ch->desc->dma_dir);

	if (ch->desc->dma_dir == DMA_MEM_TO_DEV) {
		mn_xdma_set_transfer_params(ch, sg->addr,
			d->dev_addr, sg->len);
	}
	else if (ch->desc->dma_dir == DMA_DEV_TO_MEM) {
		mn_xdma_set_transfer_params(ch, d->dev_addr,
			sg->addr, sg->len);
	}

	mn_xdma_start_dma(ch);

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: end ch(%d)\n", __func__, ch->ch_num);
}

/**
 * DMA processing
 *
 * @param chan		DMA chenenl infomation
 */
static void mn_xdma_start_desc(struct dma_chan *chan)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	struct virt_dma_desc *vd;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: start ch(%d)\n", __func__, ch->ch_num);

	vd = vchan_next_desc(&ch->vc);

	if (!vd) {
		ch->desc = NULL;

		MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: start dsec vd is null\n", __func__);
		return;
	}

	list_del(&vd->node);

	ch->desc = to_mn_xdma_desc(&vd->tx);
	ch->sgidx = 0;

	mn_xdma_start_sg(ch, 0);

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: end ch(%d)\n", __func__, ch->ch_num);
}

/**
 * DMA tranfer main processing
 *
 * @param chan		DMA chenenl infomation
 */
static void mn_xdma_issue_pending(struct dma_chan *chan)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	unsigned long flags;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: start ch(%d)\n", __func__, ch->ch_num);

	spin_lock_irqsave(&ch->vc.lock, flags);
	if (vchan_issue_pending(&ch->vc) && !ch->desc) {
		mn_xdma_start_desc(chan);
	}
	spin_unlock_irqrestore(&ch->vc.lock, flags);

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: end ch(%d)\n", __func__, ch->ch_num);
}


/**
 * DMA tranfer size cumulative processing
 *
 * @param d		DMA discription infomation
 * @param completed_sgs	DMA transfer size
 * @retval		tarnsfer size
 */
static size_t mn_xdma_desc_size(struct mn_xdma_desc *d,
				   unsigned int completed_sgs)
{
	unsigned int i;
	size_t size;

	size = 0U;
	for (i = completed_sgs; i < d->sglen; i++) {
		size += d->sg[i].len;
	}

#ifdef MN_DMA_DBG
	printk("mn_xdma_desc_size  size=%d completed_sgs=%d  d->sg[i].len=%d\n",
		size, completed_sgs, d->sg[i].len);
#endif
	return size;
}


/**
 * Get DMA transmit data size  processing
 *
 * @param ch		DMA channel infomation
 * @retval size		DMA remain data size
 */
static size_t mn_xdma_desc_size_in_flight(struct mn_xdma_chan *ch)
{
	size_t size;
	unsigned int cycles, ct_size;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: ch=%p\n", __func__, ch);

	if (ch->desc->sglen>0U) {
		/* append before start sg size */
		if ( (ch->sgidx+1U) < ch->desc->sglen) {
			size = mn_xdma_desc_size(ch->desc, ch->sgidx+1U);
		} else {
			size = 0U;
		}

		cycles = readl(ch->base + XDMAnTNUM(ch->ch_num));
		ct_size = readl(ch->base + XDMAnITS(ch->ch_num));

		if (cycles>0U) {
			size += ((cycles-1U) * ch->its_size) + ct_size;
		}
		size += ch->desc->len_gap;
	} else {
		cycles = 0U;
		ct_size = 0U;
		size = 0U;
	}

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
		"%s: size=%d cycle=0x%x ct_size=0x%x\n",
		__func__, size, cycles, ct_size);

	return size;
}


/**
 * Get DMA operation state
 *
 * @param chan		DMA channel infomation
 * @param cookie	DMA identification infomation
 * @param txstate	DMA detailed status infomation
 * @retval dma_status	DMA operation state
 * @retval DMA_ERROR	failed to calculation size
 */
static enum dma_status mn_xdma_tx_status(struct dma_chan *chan,
					dma_cookie_t cookie,
					struct dma_tx_state *txstate)
{
	struct mn_xdma_chan *ch = to_mn_xdma_chan(chan);
	struct virt_dma_desc *vd;
	struct mn_xdma_desc *d;
	enum dma_status ret;
	unsigned long flags;

	MN_XDMA_DBG_PR(chan2dev(chan), "%s: ch=%d\n", __func__, ch->ch_num);

	/*
	 * dma_cookie_status() assigns initial residue value.
	 */
	ret = dma_cookie_status(chan, cookie, txstate);

	spin_lock_irqsave(&ch->vc.lock, flags);
	vd = vchan_find_desc(&ch->vc, cookie);
	if (vd) {
		d = to_mn_xdma_desc(&vd->tx);
		txstate->residue = mn_xdma_desc_size(d, 0);
	} else if (ch->desc && ch->desc->vd.tx.cookie == cookie) {
		txstate->residue = mn_xdma_desc_size_in_flight(ch);
	}
	spin_unlock_irqrestore(&ch->vc.lock, flags);

	/* error check */
	if (ch->error) {
		dev_err(chan2dev(chan), "%s: ch=%d ch->error=%d\n", __func__, ch->ch_num, ch->error);

		return DMA_ERROR;
	}

	return ret;
}


/**
 * DMA Interrupt control reset processing
 *
 * @param chan		DMA channel infomation
 * @param crtl_flg	start-up(true) or stop(false)
 *
 * Gerda-C interrupts the DMA transfer in the DMA not the driver side,
 * recognizes the DMA interrupt driver side to be utilized,
 * for use to be processed, where no registration.
 */
static void mn_xdma_interrupt_reset(struct mn_xdma_chan *ch, bool crtl_flg)
{
	u32 ien,dma_val;


	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s: ch=%d  crtl_flg=%d\n",
		__func__, ch->ch_num, crtl_flg);

	ien = readl(ch->base + XDMAnIEN(ch->ch_num));
	/*  XDMAnID initialize */
	if (crtl_flg == (bool)true) {
		ien |= XDMAnIEN_ERRIEN_ENDIEN_ENAMBLE;
	} else {
		ien &= ~((u32)XDMAnIEN_ERRIEN_ENDIEN_ENAMBLE);
	}

	/*  XDMAnID initialize */
	writel(ien, ch->base + XDMAnIEN(ch->ch_num));
	dma_val = readl(ch->base + XDMAnIR(ch->ch_num));
	writel(dma_val, ch->base + XDMAnIR(ch->ch_num));
	dma_val = readl(ch->base + XDMAnID(ch->ch_num));
	writel(dma_val, ch->base + XDMAnID(ch->ch_num));
}


/**
 * Interrupt handler for DMA driver
 *
 * @param irq		platform device
 * @param devid		DMA device
 * @retval IRQ_HANDLED	Success
 *
 * Gerda-C interrupts the DMA transfer in the DMA not the driver side,
 * recognizes the DMA interrupt driver side to be utilized,
 * for use to be processed, where no registration.
 */
static irqreturn_t mn_xdma_interrupt(int irq, void *devid)
{
	struct mn_xdma_dmadev *mc = devid;
	struct mn_xdma_chan *ch = &mc->slave_chans[0];
	unsigned int i;
	unsigned long flags;
	u32 dma_id, ir;

	MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan), "%s:  irq=%d  devid=%p\n",
		__func__, irq, devid);

	/*  Not compatible */
	for (i = 0; i < mc->dma_channels; i++, ch++) {
		if (!ch->allocated) {
			continue;
		}

		dma_id = readl(ch->base + XDMAnID(ch->ch_num));

		MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
			"%s: ch=%p ch->base=%p dma_id=%x\n",
			__func__, ch, ch->base, dma_id);

		if ( (dma_id & XDMAnID_ENDIDF) == XDMAnID_ENDIDF) {
			if (ch->desc) {
				spin_lock_irqsave(&ch->vc.lock, flags);
				if (++ch->sgidx < ch->desc->sglen) {
					MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
					"start_sg ch=%d factor=%d\n", ch->ch_num, ch->req_factor); 

					mn_xdma_start_sg(ch, ch->sgidx);
				} else {
					MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
					"vchan_cookie_complete ch=%d factor=%d\n",
					ch->ch_num, ch->req_factor);

					vchan_cookie_complete(&ch->desc->vd);
					mn_xdma_start_desc(&ch->vc.chan);
				}
				spin_unlock_irqrestore(&ch->vc.lock, flags);
			}
		} else if ( (dma_id & XDMAnID_ERRIDF) == XDMAnID_ERRIDF) {
			dev_err(chan2dev(&ch->vc.chan),
			"%s: DMA Transfer error interruption ch=%d ch->base=%p dma_id=%x\n",
			__func__, ch->ch_num, ch->base, dma_id);
			ch->error = (bool)1U;
		} else if (dma_id > (XDMAnID_ERRIDF | XDMAnID_ENDIDF)) {
			/* Other interruption occurs */
			dev_err(chan2dev(&ch->vc.chan),
			"%s: DMA Transfer Other interruption occurs ch=%d ch->base=%p dma_id=%x\n",
			__func__, ch->ch_num, ch->base, dma_id);
		}else {
			dev_dbg(chan2dev(&ch->vc.chan),
			"%s: DMA Transfer Other interruption occurs ch=%d ch->base=%p dma_id=%x\n",
			__func__, ch->ch_num, ch->base, dma_id);
		}

		/* interrupt factor clear */
		ir = readl(ch->base + XDMAnIR(ch->ch_num));

		MN_XDMA_DBG_PR(chan2dev(&ch->vc.chan),
			"%s: ch=%p ch->base=%p ir=%x\n",
			__func__, ch, ch->base, ir);

		ir |= XDMAnIR_ERRF_ENDF_CLEAR;
		writel(ir, ch->base + XDMAnIR(ch->ch_num));
	}

	return IRQ_HANDLED;
}


static const struct of_device_id mn_xdma_match[] = {
	{ .compatible = "panasonic,mn-xdma" },
	{ }
};

/**
 * Probe DMA driver
 *
 * @param pdev		platform device
 * @retval 0		Success
 * @retval -ENOMEM	failed to kzalloc
 * @retval -EINVAL	resource definition is incorrectly
 * @retval -EBUSY	failed to request_irq
 */
static int mn_xdma_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *node = dev->of_node;
	struct resource *res;
	static void __iomem *dma_base_addr;
	int ret, i;
	unsigned int irq = 0;
	struct mn_xdma_chan *ch;
	struct mn_xdma_dmadev *mdc;
	const struct of_device_id *of_id;

	MN_XDMA_DBG_PR(dev, "%s enter\n", __func__);

	mdc = devm_kzalloc(dev, sizeof(*mdc), GFP_KERNEL);
	if (!mdc) {
		dev_err(dev, "can't allocate DMA container\n");
		return -ENOMEM;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	dma_base_addr = devm_ioremap_resource(dev, res);
	if (IS_ERR(dma_base_addr)) {
		return PTR_ERR(dma_base_addr);
	}

	dma_cap_zero(mdc->dma_slave.cap_mask);
	dma_cap_set(DMA_SLAVE, mdc->dma_slave.cap_mask);
	dma_cap_set(DMA_PRIVATE, mdc->dma_slave.cap_mask);

	mdc->dma_slave.device_prep_slave_sg		= mn_xdma_prep_slave_sg;
	mdc->dma_slave.device_alloc_chan_resources	= mn_xdma_alloc_chan_resources;
	mdc->dma_slave.device_free_chan_resources	= mn_xdma_free_chan_resources;
	mdc->dma_slave.device_issue_pending		= mn_xdma_issue_pending;
	mdc->dma_slave.device_tx_status			= mn_xdma_tx_status;
	mdc->dma_slave.device_control			= mn_xdma_control;
	mdc->dma_slave.dev				= dev;
	
	INIT_LIST_HEAD(&mdc->dma_slave.channels);

	of_id = of_match_device(mn_xdma_match, &pdev->dev);
	if (of_id) {
		ret = of_property_read_u32((&pdev->dev)->of_node,
				     "dma-channels", &mdc->dma_channels);
		if(ret!=0){
			dev_err(dev,"dts parameter [dma-channels] not setting");
			return -EINVAL;
		}
	}else{
		dev_err(dev,"dts parameter [compatible = \"panasonic,mn-dma\"] not setting");
		return -EINVAL;
	}

	if (MN_XDMA_MAX_CHANNEL < mdc->dma_channels) {
		mdc->dma_channels = MN_XDMA_MAX_CHANNEL;
	}

	mdc->slave_chans = (struct mn_xdma_chan *)devm_kzalloc(dev,
			sizeof(mdc->slave_chans[0]) * mdc->dma_channels,
			GFP_KERNEL);
	if (mdc->slave_chans == NULL) {
		dev_err(dev, "can't allocate DMA container\n");
		return -ENOMEM;
	}

	ch = mdc->slave_chans;
	for (i = 0; i < mdc->dma_channels; i++, ch++) {
		ch->ch_num = i;
		ch->base = dma_base_addr;
		ch->allocated = 0;
		
		ret = of_property_read_u32_index((&pdev->dev)->of_node,"dma-channels-factor",(u32)i, &ch->req_factor);
		if(ret!=0){
			dev_err(dev,"dts parameter [dma-channels-factor] not setting");
			return -EINVAL;
		}

		ch->vc.desc_free = mn_xdma_desc_free;
		vchan_init(&ch->vc, &mdc->dma_slave);

		ch->desc = NULL;
		ch->its_size = 32U;

		MN_XDMA_DBG_PR(dev, "%s: ch[%d]: ch->ch_num=%u ch->base=%p\n",
			__func__, i, ch->ch_num, ch->base);
	}

	platform_set_drvdata(pdev, mdc);

	/*
	 * Gerda-C interrupts the DMA transfer in the DMA
	 * not the driver side,
	 * recognizes the DMA interrupt driver side to be utilized,
	 * for use to be processed, where no registration.
	 *
	 * IRQ of DMA because of the channel common, 
	 * loop processing unnecessary.
	 */
	irq = irq_of_parse_and_map(node, 0);
	if (irq == NO_IRQ) {
		dev_err(dev, "no IRQ resource\n");
		return -EINVAL;
	}
		
	ret = devm_request_irq(dev, irq, mn_xdma_interrupt, IRQF_DISABLED,
				"xdma-dmaengine", mdc);
	if (ret) {
		dev_err(dev, "devm_request_irq failed\n");
		return ret;
	}
	MN_XDMA_DBG_PR(dev, "devm_request_irq(%d)\n", irq);

	ret = dma_async_device_register(&mdc->dma_slave);
	if (ret) {
		dev_err(dev, "dma_async_device_register failed\n");
		return ret;
	}

	ret = of_dma_controller_register(node, mn_xdma_of_xlate, mdc);
	if (ret) {
		dev_err(dev, "of_dma_controller_register failed\n");
		dma_async_device_unregister(&mdc->dma_slave);
		return ret;
	}

	MN_XDMA_DBG_PR(dev, "%s: IRQ=%u\n", __func__, irq);
	MN_XDMA_DBG_PR(dev, "%s exit\n", __func__);

	return 0;
}

/**
 * Remove DMA driver
 *
 * @param pdev		platform device
 * @retval 0		Success
 */
static int mn_xdma_remove(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mn_xdma_dmadev *m = platform_get_drvdata(pdev);

	dma_async_device_unregister(&m->dma_slave);

	if (pdev->dev.of_node)
		of_dma_controller_free(pdev->dev.of_node);

	return 0;
}

static struct platform_driver mn_xdma_driver = {
	.probe	= mn_xdma_probe,
	.remove	= mn_xdma_remove,
	.driver = {
		.name		= "mn-xdma-engine",
		.owner		= THIS_MODULE,
		.of_match_table	= mn_xdma_match,
	},
};

/**
 * Initialize DMA driver
 *
 * @retval 0		Success
 * @retval -EBUSY	Failed to platform_driver_register
 */
static int mn_xdma_init(void)
{
	return platform_driver_register(&mn_xdma_driver);
}
subsys_initcall(mn_xdma_init);

/**
 * Remove DMA driver
 *
 */
static void __exit mn_xdma_exit(void)
{
	platform_driver_unregister(&mn_xdma_driver);
}
module_exit(mn_xdma_exit);

MODULE_AUTHOR("Panasonic Corporation.");
MODULE_DESCRIPTION("Panasonic XDMA engine driver");
MODULE_LICENSE("GPL v2");
