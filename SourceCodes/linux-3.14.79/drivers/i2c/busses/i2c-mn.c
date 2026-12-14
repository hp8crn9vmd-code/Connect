/*
 *  i2c-mn.c i2c driver Hardware-specific control code for Panasonic Gerda-C series
 *
 *  Copyright (C) 2014 Panasonic Corporation.
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */

#include <linux/kernel.h>
#include <linux/ioport.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/pci.h>
#include <linux/platform_device.h>
#include <asm/uaccess.h>

#include <linux/i2c.h>
#include <linux/i2c/i2c-mn.h>
#include "i2c-mn-internal.h"

#include <asm/io.h>
#include <asm/irq.h>
/*
 * Confirmation
 */
/* #include <mach/intctl-regs.h> */

#include <linux/syscalls.h>
#include <linux/kthread.h>

#undef DEBUG_I2C_MN
/* #define DEBUG_I2C_MN */

/* I2C  Debug level variable */
static int i2c_debug;

#ifdef DEBUG_I2C_MN
/* Infomation mode */
#define DEB1(fmt, args...) do { if (i2c_debug >= 1) printk(fmt, ## args); } while (0)
/* Tracking mode */
#define DEB2(fmt, args...) do { if (i2c_debug >= 2) printk(fmt, ## args); } while (0)
/* Debuging mode */
#define DEB3(fmt, args...) do { if (i2c_debug >= 3) printk(fmt, ## args); } while (0)
#else	/* DEBUG_I2C_MN */
#define DEB1(fmt, args...) do {} while (0)
#define DEB2(fmt, args...) do {} while (0)
#define DEB3(fmt, args...) do {} while (0)
#endif	/* DEBUG_I2C_MN */

#undef DEBUG_IO
/* #define DEBUG_IO */

#ifdef DEBUG_IO
static char *names[] = {
	"FI2CCR(0x00)",
	"FI2CDTTX/FI2CDTRX(0x04)",
	"Nothing(0x08)",
	"NotUse(0x0c)",
	"FI2CCYC(0x10)",
	"FI2CLCTL(0x14)",
	"FI2CSSUT(0x18)",
	"FI2CDSUT(0x1C)",
	"FI2CINT(0x20)",
	"FI2CIE(0x24)",
	"FI2CIC(0x28)",
	"FI2CSR(0x2C)",
	"Nothing(0x30)",
	"FI2CRST(0x34)",
	"FI2CBM(0x38)",
	"Nothing(0x3C)",
	"FI2CTBC(0x40)",
	"FI2CRBC(0x44)",
	"FI2CTBCM(0x48)",
	"FI2CRBCM(0x4c)",
};
#endif

/*
 * Prototype declaration Section
 */
static void i2c_mn_add_watch_timer(struct i2c_algo_mn_data *mn_adap);
static void i2c_mn_del_watch_timer(struct i2c_algo_mn_data *mn_adap);
static void i2c_mn_watch_timer_handler(unsigned long data);
static int i2c_mn_get_busrate(struct i2c_algo_mn_data *adap);
static int i2c_mn_set_busrate(struct i2c_algo_mn_data *adap, unsigned int rate);
static void i2c_mn_write32(struct i2c_algo_mn_data *adap, unsigned long reg, unsigned long val);
static int i2c_mn_write_cmd_fifo(struct i2c_algo_mn_data *adap, unsigned long ie, unsigned long dttx, unsigned long cr, int timeout);
static unsigned long i2c_mn_read32(struct i2c_algo_mn_data *adap, unsigned long reg);
static int i2c_mn_remove(struct platform_device *pdev);
static int i2c_mn_busmonitor_check(struct i2c_algo_mn_data *adap, unsigned long bm);
static int i2c_mn_set_ie(struct i2c_algo_mn_data *mn_adap, unsigned long setie);
static void i2c_mn_stop(struct i2c_adapter *i2c_adap);
static int i2c_mn_start(struct i2c_adapter *i2c_adap, struct i2c_msg *msg);
static int i2c_mn_sendbytes(struct i2c_adapter *i2c_adap);
static int i2c_mn_xfer(struct i2c_adapter *i2c_adap, struct i2c_msg msgs[], int num);
static u32 i2c_mn_func(struct i2c_adapter *i2c_adap);
static int i2c_mn_init(struct i2c_algo_mn_data *mn_adap);
static int i2c_mn_add_bus(struct i2c_adapter *i2c_adap);
static int i2c_mn_del_bus(struct i2c_adapter *i2c_adap);
static int i2c_mn_reset(struct i2c_algo_mn_data *mn_adap, struct i2c_busreset_ioctl_data *setting);
static int i2c_mn_control(struct i2c_adapter *i2c_adap, unsigned int cmd, unsigned long arg);
static irqreturn_t i2c_mn_handler(int this_irq, void *dev_id);
static int i2c_mn_bus_init_sub(struct i2c_adapter *i2c_adap);
static int i2c_mn_probe(struct platform_device *pdev);
static void i2c_mn_bus_exit_sub(struct i2c_adapter *i2c_adap);
static int __init i2c_mn_bus_init(void);
static void __exit i2c_mn_bus_exit(void);

/**
 * @brief i2c_mn_check_status
 *
 * Confirmation of the interrupt status.
 *
 * @param  exec_info        [in]  struct i2c_algo_mn_exec_info *
 *                                               Device operation status.
 * @param  ifct             [in]  unsigned long  Interrupt source Register information.
 * @param  stat             [in]  unsigned long  Status Register information.
 * @retval 0                        Normal end or Mode excluded.
 * @retval -EREMOTEIO(-121)         Status mismatch or Bus Busy.
 *
 * @attention
 * This function is called from the interrupt handler receiving process
 *
 */
static inline int i2c_mn_check_status(
	struct i2c_algo_mn_exec_info *exec_info, unsigned long ifct,
	unsigned long stat)
{
	unsigned long stat_mask;
	unsigned long stat_expect;

	if ((exec_info->flags & I2C_M_IGNORE_NAK) != 0U) {
		return 0;
	}

	stat_mask = I2C_MN_FI2CSR_STS
			| I2C_MN_FI2CSR_ASS
			| I2C_MN_FI2CSR_BB;

	stat_expect = I2C_MN_FI2CSR_STS_NOT_DETECT_STOP
			| I2C_MN_FI2CSR_ASS_NOT_MATCH
			| I2C_MN_FI2CSR_BB_BUSY;

	if (((stat & stat_mask) == stat_expect) &&
	    ((ifct & I2C_MN_FI2CINT_ALI) == 0UL)) {
		return 0;
	}

	return -EREMOTEIO;
}

/**
 * @brief i2c_mn_check_ifct_read
 *
 * Checking of received byte complete interrupt.
 *
 * @param  ifct             [in]  unsigned long  Interrupt source Register information.
 * @retval 0                        Normal end or Mode excluded.
 * @retval -EREMOTEIO(-121)         Status mismatch.
 *
 * @attention
 * This function is called from the interrupt handler receiving process
 *
 */
static inline int i2c_mn_check_ifct_read(unsigned long ifct)
{
	/* abnormal state */
	if ((ifct & (I2C_MN_FI2CINT_NCI
		     | I2C_MN_FI2CINT_NAI
		     | I2C_MN_FI2CINT_ALI)) != 0UL) {
		return -EREMOTEIO;
	}

	/* should not occur */
	if ((ifct & (I2C_MN_FI2CINT_RFI
		     | I2C_MN_FI2CINT_TCI
		     | I2C_MN_FI2CINT_TBI
		     | I2C_MN_FI2CINT_GCI)) != 0UL) {
		printk(KERN_ERR "%s: detect interrupt that should not occur. ifct = %#08lx\n", __func__, ifct);
		return -EREMOTEIO;
	}

	/* expected interrupt */
	if ((ifct & I2C_MN_FI2CINT_RBI) == 0UL) {
		BUG();
		return -EREMOTEIO;
	}
	return 0;
}

/**
 * @brief i2c_mn_check_ifct_send
 *
 * Check the transmit byte complete interrupt.
 *
 * @param  ifct             [in]  unsigned long  Interrupt source Register information.
 * @retval 0                        Normal end or Mode excluded.
 * @retval -EREMOTEIO(-121)         Status mismatch or Bus Busy.
 *
 * @attention
 * This function is called from the interrupt handler receiving process
 *
 */
static inline int i2c_mn_check_ifct_send(unsigned long ifct)
{
	/* abnormal state */
	if ((ifct & (I2C_MN_FI2CINT_NCI
		     | I2C_MN_FI2CINT_NAI
		     | I2C_MN_FI2CINT_ALI)) != 0UL) {
		return -EREMOTEIO;
	}

	/* should not occur */
	if ((ifct & (I2C_MN_FI2CINT_RFI
		     | I2C_MN_FI2CINT_RCI
		     | I2C_MN_FI2CINT_RBI
		     | I2C_MN_FI2CINT_GCI)) != 0UL) {
		printk(KERN_ERR "%s: detect interrupt that should not occur. ifct = %#08lx\n", __func__, ifct);
		return -EREMOTEIO;
	}

	/* expected interrupt */
	if ((ifct & I2C_MN_FI2CINT_TEI) == 0UL) {
		return -EREMOTEIO;
	}
	return 0;
}

/**
 * @brief i2c_mn_busmonitor_check
 *
 * Processing availability check in the status and the current mode of the I2C.
 *
 * @param  adap             [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @param  bm               [in]  unsigned long              Mask value of bus monitor register.
 * @retval 0                        Success.
 * @retval -1                       Failure.
 *
 */
static int i2c_mn_busmonitor_check(
	struct i2c_algo_mn_data *adap, unsigned long bm)
{
	unsigned long stat;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);

	/* Get the state line from FI2CnBM register */
	stat = i2c_mn_read32(adap, I2C_MN_FI2CBM);

	/* mask check*/
	if ((stat & bm) == bm) {
#ifdef DBG_I2C
		printk("%s: I2C_MN_FI2CBM MATCH\n", __func__);
#endif	/* DBG_I2C */
		return 0;
	}

#ifdef DBG_I2C
	printk("%s: I2C_MN_FI2CBM NO MATCH stat=%08lx, bm=%08lx\n", __func__, stat, bm);
#endif	/* DBG_I2C */
	return -1;
}

/**
 * @brief i2c_mn_set_ie
 *
 * Generate a stop condition on the i2c bus
 * returns after the stop condition has been generated
 *
 * @param  mn_adap          [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @param  setie            [in]  unsigned long              Set in the interrupt mask value.
 * @retval 0                        Normal end or Mode excluded.
 * @retval -1                       Status mismatch.
 *
 */
static int i2c_mn_set_ie(struct i2c_algo_mn_data *mn_adap, unsigned long setie)
{
	unsigned long nowie;
	unsigned long sr;
	int ret = -1;

	nowie = i2c_mn_read32(mn_adap, I2C_MN_FI2CIE);
	if (nowie != setie) {
		/* empty check for Send/Receive FIFO before set ie. */
		sr = i2c_mn_read32(mn_adap, I2C_MN_FI2CSR);
		if ((sr & (I2C_MN_FI2CSR_RNE | I2C_MN_FI2CSR_TFE)) ==
		    (I2C_MN_FI2CSR_RNE_EMPTY | I2C_MN_FI2CSR_TFE_EMPTY)) {
			i2c_mn_write32(mn_adap, I2C_MN_FI2CIE, setie);
			ret = 0;
		} else {
			printk(KERN_ERR "%s: Send or Receive FIFO is not empty, can not set IE. FI2CSR => %#lx\n", __func__, sr);
		}
	} else {
		ret = 0;
	}
	return ret;
}

/**
 * @brief i2c_mn_stop
 *
 * Generate a stop condition on the i2c bus
 * returns after the stop condition has been generated
 *
 * @param  adap             [in]  struct i2c_adapter *  I2C Adapter Infomation.
 *
 */
static void
i2c_mn_stop(
	struct i2c_adapter *i2c_adap
)
{
	struct i2c_algo_mn_data *mn_adap;
	unsigned long cr;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (i2c_adap == NULL) {
		printk(KERN_ERR "i2c-algo-mn: Access to invalid pointer.\n");
		return;
	}

	mn_adap = i2c_adap->algo_data;
	if ((i2c_mn_read32(mn_adap, I2C_MN_FI2CSR) & I2C_MN_FI2CSR_BB) !=
	    I2C_MN_FI2CSR_BB_BUSY) {
		DEB1("=== already STOP\n");
		return;
	}

	/* Stop Condition */
	cr = i2c_mn_read32(mn_adap, I2C_MN_FI2CCR);
	cr &= I2C_MN_FI2CCR_GACK;
	cr |= (I2C_MN_FI2CCR_MST_MASTER
	       | I2C_MN_FI2CCR_STA_STO_STOP
	       | I2C_MN_FI2CCR_ACK_NACK);

	DEB1("=== STOP\n");

	i2c_mn_write32(mn_adap, I2C_MN_FI2CCR, cr);
}
/**
 * @brief i2c_mn_start
 *
 * Generate a stop condition on the i2c bus
 * returns after the start condition has been generated
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @param  msg              [in]  struct i2c_msg *       message data.
 * @retval 0                        Normal end or Mode excluded.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EREMOTEIO(-121)         Status mismatch or Bus Busy.
 * @retval -ETIMEDOUT(-60)          Data transmission timeout.
 *
 */
static int
i2c_mn_start(
	struct i2c_adapter *i2c_adap, struct i2c_msg *msg
)
{
	struct i2c_algo_mn_exec_info *exec_info;
	struct i2c_algo_mn_data *mn_adap;
	unsigned short flags, nak_ok;
	unsigned long ie;
	unsigned long dttx;
	unsigned long cr;
	unsigned short addr;
	int ret = 0;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if ((i2c_adap == NULL) || (msg == NULL)) {
		printk(KERN_ERR "i2c-algo-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}

	if (msg->len == 0) {
		return 0;
	}

	mn_adap = i2c_adap->algo_data;
	exec_info = &(mn_adap->exec_info);
	flags   = msg->flags;
	nak_ok  = flags & (unsigned short)I2C_M_IGNORE_NAK;

	DEB1("=== START/ReSTART\n");

	addr = (msg->addr << 1U);
	if ((flags & I2C_M_RD) != 0U) {
		addr |= 1U;
	}
	if ((flags & I2C_M_REV_DIR_ADDR) != 0U) {
		addr ^= 1U;
	}

	if ((addr & 0x01U) != 0U) {
		/* read */
		/* keep the initial value of FI2CRBC . */
		ie = I2C_MN_IE_MST_RCV_INDETERMINATE;
		if (msg->len == 1U) {
			cr = I2C_MN_FI2CCR_ACK_NACK;
		} else {
			cr = I2C_MN_FI2CCR_ACK_ACK;
		}
	} else {
		/* write */
		/* keep the initial value of FI2CTBC . */
		ie = I2C_MN_IE_MST_SND_INDETERMINATE;
		cr = I2C_MN_FI2CCR_ACK_NACK;
	}
	if ((i2c_mn_read32(mn_adap, I2C_MN_FI2CSR) & I2C_MN_FI2CSR_BB) ==
	    I2C_MN_FI2CSR_BB_BUSY) {
		cr |= I2C_MN_FI2CCR_STA_STO_NOP;
	} else {
		cr |= I2C_MN_FI2CCR_STA_STO_START;
	}
	cr |= I2C_MN_FI2CCR_MST_MASTER;

	/* Data */
	dttx = (I2C_MN_FI2CDTTX_COM_COMMAND | (I2C_MN_FI2CDTTX_D & addr));

	DEB2("=== SLAVE ADDRESS %#04x+%c=%#04x\n",
		msg->addr, flags & I2C_M_RD ? 'R' : 'W', addr
	);

	ret = i2c_mn_write_cmd_fifo(mn_adap, ie, dttx, cr, i2c_adap->timeout);

	if (-EREMOTEIO == ret) {
		i2c_mn_stop(i2c_adap);
	}

	return ret;
}
/**
 * @brief i2c_mn_sendbytes
 *
 * Waiting to send a NACK or ACK.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *  I2C Adapter Infomation.
 * @retval  >=0                     The number of characters written.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EREMOTEIO(-121)         Status mismatch or Bus Busy.
 * @retval -ETIMEDOUT(-60)          Data transmission time-out.
 *
 */
static int
i2c_mn_sendbytes(struct i2c_adapter *i2c_adap)
{
	struct i2c_algo_mn_data *mn_adap;
	struct i2c_algo_mn_exec_info *exec_info;
	unsigned char *buf;
	int wrcount = 0;
	int ret = 0;
	unsigned long ie;
	unsigned long cr;
	unsigned long dttx;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (i2c_adap == NULL) {
		printk(KERN_ERR "i2c-algo-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}

	mn_adap = i2c_adap->algo_data;
	exec_info = &(mn_adap->exec_info);
	buf = exec_info->buf;

	if (exec_info->len > 0U) {
		ie = I2C_MN_IE_MST_SND_INDETERMINATE;
		cr = I2C_MN_FI2CCR_STA_STO_NOP | I2C_MN_FI2CCR_ACK_NACK;
		dttx = I2C_MN_FI2CDTTX_COM_DATA	|
			(I2C_MN_FI2CDTTX_D & (unsigned long)buf[exec_info->cnt]);

		ret = i2c_mn_write_cmd_fifo(mn_adap, ie, dttx, cr, i2c_adap->timeout);
		if (ret != 0) {
			i2c_mn_stop(i2c_adap);
			return ret;		/* NAK or TIMEDOUT */
		}

		wrcount = (int)exec_info->cnt;
	}

	return wrcount;
}

/**
 * @brief i2c_mn_xfer
 *
 * Transfer process of the I2C master message.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @param  msgs[]           [in]  struct i2c_msg         Message Info. Array.
 * @param  num              [in]  int                    Number of Message Info. Array.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EINVAL(-22)             Input parameter Error.
 * @retval -EREMOTEIO(-121)         Status mismatch or Bus Busy.
 * @retval -EAGAIN(-11)             Transfer time-out.
 *
 */
static int i2c_mn_xfer(
	struct i2c_adapter *i2c_adap,
	struct i2c_msg msgs[],
	int num
)
{
	int i, ret = 0;
	struct i2c_msg *pmsg;
	struct i2c_algo_mn_data *mn_adap;
	struct i2c_algo_mn_exec_info *exec_info;

	#ifdef DBG_I2C
	{
		unsigned int cnt;

		printk("%d: %s  num = %d:\n", current->pid, __func__, num);
		printk("%d: %s: msg[0].len   = 0x%08X\n", current->pid, __func__, msgs[0].len);
		printk("%d: %s: msg[0].addr  = 0x%08X\n", current->pid, __func__, msgs[0].addr);
		printk("%d: %s: msg[0].flags = 0x%08X\n", current->pid, __func__, msgs[0].flags);
		for (cnt = 0; cnt < msgs[0].len; cnt++) {
			printk("%d: %s: msg[0].buf[%d] = 0x%08X\n", current->pid, __func__, cnt, msgs[0].buf[cnt]);
		}
		for (cnt = 1; cnt < num; cnt++) {
			printk("%d: %s: msg[%d].len   = 0x%08X\n", current->pid, __func__, cnt, msgs[cnt].len);
			printk("%d: %s: msg[%d].addr  = 0x%08X\n", current->pid, __func__, cnt, msgs[cnt].addr);
			printk("%d: %s: msg[%d].flags = 0x%08X\n", current->pid, __func__, cnt, msgs[cnt].flags);
		}
	}
	#endif	/* DBG_I2C */

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if ((i2c_adap == NULL) || (msgs == NULL))	{
		printk(KERN_ERR "i2c-algo-mn: Access to invalid pointer.\n");
		ret = -ENODEV;
		goto MN_END;
	}
	mn_adap = i2c_adap->algo_data;
	exec_info = &(mn_adap->exec_info);

	DEB1("=== i2c_mn_xfer\n");

	{
		unsigned long cnt;
		unsigned long sr;

		for (cnt = 0UL; cnt < I2C_MN_BUS_POLLING_CNT; cnt++) {
			sr = i2c_mn_read32(mn_adap, I2C_MN_FI2CSR);
			if ((sr & I2C_MN_FI2CSR_DB)
			    == I2C_MN_FI2CSR_DB_NOT_BUSY) {
				break;
			}
			cond_resched();
		}

		if (I2C_MN_BUS_POLLING_CNT == cnt) {
			ret = -EAGAIN;
			goto MN_END;
		}

		for (cnt = 0UL; cnt < I2C_MN_BUS_POLLING_CNT; cnt++) {
			sr = i2c_mn_read32(mn_adap, I2C_MN_FI2CSR);
			if ((sr & I2C_MN_FI2CSR_BB)
			   == I2C_MN_FI2CSR_BB_NOT_BUSY) {
				break;
			}
			cond_resched();
		}
		if (I2C_MN_BUS_POLLING_CNT == cnt) {
			ret = -EAGAIN;
			goto MN_END;
		}

		sr = i2c_mn_read32(mn_adap, I2C_MN_FI2CSR);
		if ((sr & (I2C_MN_FI2CSR_RNE | I2C_MN_FI2CSR_TFE))
		   != (I2C_MN_FI2CSR_RNE_EMPTY | I2C_MN_FI2CSR_TFE_EMPTY)) {
			i2c_mn_write32(mn_adap, I2C_MN_FI2CRST,
			(I2C_MN_FI2CRST_TBRST_RST | I2C_MN_FI2CRST_RBRST_RST));
		    for (cnt = 0UL; cnt < I2C_MN_BUS_POLLING_CNT; cnt++) {
				sr = i2c_mn_read32(mn_adap, I2C_MN_FI2CSR);
				if ((sr & (I2C_MN_FI2CSR_RNE | I2C_MN_FI2CSR_TFE))
				   == (I2C_MN_FI2CSR_RNE_EMPTY | I2C_MN_FI2CSR_TFE_EMPTY)) {
					break;
				}
				cond_resched();
			}
			if (I2C_MN_BUS_POLLING_CNT == cnt) {
				ret = -EAGAIN;
				goto MN_END;
			}
		}
	}

	for (i = 0; i < num; ++i) 	{
		/* READ wait just after WRITE */
		if (i != 0) {
			if (((msgs[i].flags & I2C_M_RD) != 0U) && ((msgs[i - 1].flags & I2C_M_RD) == 0U)) {
				if (mn_adap->wr2rd_wait_time != 0U) {
					signed long waitjiffies;

					waitjiffies = ((signed long)mn_adap->wr2rd_wait_time + 1000 / HZ - 1) *
						HZ / 1000 + 1;
					set_current_state(TASK_UNINTERRUPTIBLE);
					schedule_timeout(waitjiffies);
				}
			}
		}

		pmsg = &msgs[i];
		exec_info->flags = pmsg->flags;		/* control flag */
		exec_info->len = pmsg->len;		/* data length */
		exec_info->buf = pmsg->buf;		/* data buffer pointer */
		exec_info->cnt = 0U;			/* send/recv counter */

		if ((pmsg->flags & I2C_M_NOSTART) == 0U) {
			/* Start or ReStart Condition & Slave Address & R/W Command */
			exec_info->mode = I2C_MN_EXEC_START;		/* execution mode */
			ret = i2c_mn_start(i2c_adap, pmsg);
			if (ret < 0) {
				if (ret == -EREMOTEIO) {
					DEB2("=== i2c_mn_xfer: NAK from device addr %2.2x msg #%d\n"
						, msgs[i].addr, i
					);
				}
				goto MN_END;
			}
		} else if ((pmsg->flags & I2C_M_RD) != 0U) {
			/* read bytes into buffer*/
			DEB2("=== i2c_mn_xfer: read %d bytes.\n", ret);
			ret = -1;
			BUG();
		} else {
			/* write bytes from buffer */
			exec_info->mode = I2C_MN_EXEC_SEND;		/* execution mode */
			ret = i2c_mn_sendbytes(i2c_adap);
			DEB2("=== i2c_mn_xfer: wrote %d bytes.\n", ret);
			if (ret < 0) {
				goto MN_END;
			}
		}
	}
	i2c_mn_stop(i2c_adap);	/* STOP CONDITION */

	ret = num;
MN_END:

	#ifdef DBG_I2C
		if (0 <= ret) {
			printk("%d: %s: return = %d\n", current->pid, __func__, ret);
		} else {
			printk("%d: %s: ERROR: return = %d\n", current->pid, __func__, ret);
		}
	#endif	/* DBG_I2C */
	return ret;
}

/**
 * @brief i2c_mn_func
 *
 * Acquisition of I2C processing mode.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @retval I2C_FUNC_I2C(1)           Processing mode of the I2C standard.
 *
 */
static u32 i2c_mn_func(struct i2c_adapter *i2c_adap)
{
	u32 ret;

	#ifdef DBG_I2C
		printk("%d: %s:\n", current->pid, __func__);
	#endif	/* DBG_I2C */
	DEB1("=== i2c_mn_func\n");
	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	ret = I2C_FUNC_I2C;
	#ifdef DBG_I2C
		if (0 <= ret) {
			printk("%d: %s: return = %d\n", current->pid, __func__, ret);
		} else {
			printk("%d: %s: ERROR: return = %d\n", current->pid, __func__, ret);
		}
	#endif	/* DBG_I2C */
	return ret;
}

/**
 * @brief i2c_mn_init
 *
 * Do the initialization process of the device..
 *
 * @param  mn_adap          [in]  i2c_algo_mn_data *  I2C Adapter Infomation.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -ETIMEDOUT(-60)          Failed to register the bus rate.
 *
 */
static int
i2c_mn_init(struct i2c_algo_mn_data *mn_adap)
{

	int		result = 0;
	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (mn_adap == NULL) {
		printk(KERN_ERR "Access to invalid pointer.\n");
		return -ENODEV;
	}

	/*
	 * Set Bus Rate
	 */
	result = i2c_mn_set_busrate(mn_adap, (unsigned int)mn_adap->rate);
	if (result < 0) {
		printk(KERN_ERR "Failed to register the bus rate in the initialization process.\n");
		return result;
	}

	return 0;
}

/*
 * i2c_algorithm Control data
 */
static struct i2c_algorithm mn_algo = {
	.master_xfer   = i2c_mn_xfer,
	.functionality = i2c_mn_func,
};

/**
 * @brief i2c_mn_add_bus
 *
 * registration of i2c adapter.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @retval 0                        Normal end.
 * @retval -ENODEV                  The corresponding device can not be found.
 * @retval -ETIMEDOUT(-60)          Failed to register the bus rate.
 *
 */
static int
i2c_mn_add_bus(struct i2c_adapter *i2c_adap)
{
	struct i2c_algo_mn_data *mn_adap = i2c_adap->algo_data;
	int rval;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	/* register new adapter to i2c module... */
	i2c_adap->algo  = &mn_algo;
	i2c_adap->timeout = HZ;			/* default values, should */
	i2c_adap->retries = 3;			/* default values, should */

	rval = i2c_mn_init(mn_adap);

	if (rval == 0) {
		i2c_add_numbered_adapter(i2c_adap);
	}
	return rval;
}

/**
 * @brief i2c_mn_del_bus
 *
 * unregistration of i2c adapter.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @retval 0                        Normal end.
 *
 * @attention
 * For the wrapper function that simply calls the i2c adapter deletion process
 *  of the common process, the return value will be 0 (normal end) always regardless
 *  of the contents of the result.
 *
 */
static int
i2c_mn_del_bus(struct i2c_adapter *i2c_adap)
{
	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	i2c_del_adapter(i2c_adap);
	return 0;
}

/**
 * @brief i2c_mn_reset
 *
 * Do a forced reset of the bus.
 *
 * @param  mn_adap          [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @param  setting          [in]  struct i2c_busreset_ioctl_data * Monitoring timer information.
 * @retval 0                        Normal end.
 * @retval -EINVAL(-121)            The corresponding device can not be found.
 * @retval -EFAULT(-14)             Bus reset time-out.
 *
 */
static int
i2c_mn_reset(
	struct i2c_algo_mn_data *mn_adap
	, struct i2c_busreset_ioctl_data *setting
)
{
	unsigned int interval, times;
	unsigned long bmmask;
	unsigned int cnt;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if ((mn_adap == NULL) || (setting == NULL)) {
		return -EINVAL;
	}

	interval = setting->interval;
	times    = setting->times;
	if ((interval == 0U) || (times == 0U)) {
		if (times == 0U) {
			return -EINVAL;
		} else {
			return 0;
		}
	}

	i2c_mn_write32(mn_adap, I2C_MN_FI2CRST, I2C_MN_FI2CRST_RST_RST);

	bmmask = (I2C_MN_FI2CBM_SCLS_HIGH | I2C_MN_FI2CBM_SDAS_HIGH);

	for (cnt = 0U; cnt < times; cnt++) {
		if (i2c_mn_busmonitor_check(mn_adap, bmmask) == 0) {
			return 0;
		} else {
			i2c_mn_write32(mn_adap, I2C_MN_FI2CRST, I2C_MN_FI2CRST_RST_RST);
		}

		udelay(interval);
	}

	return -EFAULT;
}

/**
 * @brief i2c_mn_control
 *
 * do the processing for the request of ioctl.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @param  cmd              [in]  unsigned int           Request command.
 * @param  arg              [in]  unsigned long          Supplied parameters.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EINVAL(-22)             Input parameter Error.
 * @retval -EFAULT(-14)             Request processing failed.
 * @retval -ENOTTY(-25)             Non-compliant request command.
 *
 */
static int i2c_mn_control(
	struct i2c_adapter *i2c_adap, unsigned int cmd, unsigned long arg
)
{
	struct i2c_algo_mn_data *mn_adap;
	int		status = 0;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (i2c_adap == NULL) {
		printk(KERN_ERR "i2c-algo-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}
	mn_adap = i2c_adap->algo_data;

	DEB1("=== i2c_mn_control\n");

	if (arg == 0UL) {
		return -EINVAL;
	}

	switch (cmd) {
	case I2C_BUSRESET:
		{
			struct i2c_busreset_ioctl_data	sBusresetData;

			i2c_lock_adapter(i2c_adap);
			#ifdef DBG_I2C
				printk("%d: %s: BUSRESET\n", current->pid, __func__);
			#endif	/* DBG_I2C */
			status = copy_from_user(&sBusresetData, (void *)arg, sizeof(struct i2c_busreset_ioctl_data));
			if (status != 0) {
				i2c_unlock_adapter(i2c_adap);
				return -EFAULT;
			}
			status = i2c_mn_reset(mn_adap, &sBusresetData);
			#ifdef DBG_I2C
				if (0 <= status) {
					printk("%d: %s: return = %d\n", current->pid, __func__, status);
				} else {
					printk("%d: %s: ERROR: return = %d\n", current->pid, __func__, status);
				}
			#endif	/* DBG_I2C */
			i2c_unlock_adapter(i2c_adap);
			return status;
		}
	case I2C_SET_BUSRATE:
		{
			i2c_lock_adapter(i2c_adap);
			#ifdef DBG_I2C
				printk("%d: %s: SET_BUSRATE\n", current->pid, __func__);
			#endif	/* DBG_I2C */
			status = i2c_mn_set_busrate(mn_adap, arg);
			#ifdef DBG_I2C
				if (0 <= status) {
					printk("%d: %s: SET_BUSRATE return = %d\n", current->pid, __func__, status);
				} else {
					printk("%d: %s: SET_BUSRATE ERROR: return = %d\n", current->pid, __func__, status);
				}
			#endif	/* DBG_I2C */
			i2c_unlock_adapter(i2c_adap);
			return status;
		}
	case I2C_GET_BUSRATE:
		{
			int	busRate;

			i2c_lock_adapter(i2c_adap);
			#ifdef DBG_I2C
				printk("%d: %s: GET_BUSRATE\n", current->pid, __func__);
			#endif	/* DBG_I2C */
			busRate = i2c_mn_get_busrate(mn_adap);
			put_user(busRate, (unsigned int *)arg);
			#ifdef DBG_I2C
				printk("%d: %s: GET_BUSRATE: return = 0\n", current->pid, __func__);
			#endif	/* DBG_I2C */
			i2c_unlock_adapter(i2c_adap);
			break;
		}
	default:
		return -ENOTTY;
	}
	return 0;
}

/**
 * @brief i2c_mn_write32
 *
 * write the value of the register.
 *
 * @param  adap             [in] struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @param  reg              [in] unsigned long              Offset Address of the register.
 * @param  val              [in] unsigned long              Register value to writer.
 *
 * @attention
 * It does not become the case processing error of the parameter error..
 *
 */
static void
i2c_mn_write32(
	struct i2c_algo_mn_data *adap, unsigned long reg, unsigned long val
)
{
	void *addr;
	unsigned long flags;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);

	if (adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return;
	}
	spin_lock_irqsave(&(adap->lock), flags);
	addr = (unsigned char *)adap->iomap_base + (reg & I2C_MN_RMSK);
	writel(val, addr);	/* iowrite32(val, addr); */
	spin_unlock_irqrestore(&(adap->lock), flags);

#ifdef DEBUG_IO
	DEB3("*** write %s at %#lx <= %#04lx\n", names[reg/4], (unsigned long)addr, val);
#endif
}
/**
 * @brief i2c_mn_read32
 *
 * load the value of the register.
 *
 * @param  adap             [in] struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @param  reg              [in] unsigned long              Offset Address of the register.
 * @retval >= 0                     Register value read.
 *
 * @attention
 * It becomes the return value is zero in the case of parameter error..
 *
 */
static unsigned long
i2c_mn_read32(struct i2c_algo_mn_data *adap, unsigned long reg)
{
	void *addr;
	unsigned long val, flags;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return 0UL;
	}
	spin_lock_irqsave(&(adap->lock), flags);
	addr = (unsigned char *)adap->iomap_base + (reg & I2C_MN_RMSK);
	val  = readl(addr);	/* ioread32(addr); */
	spin_unlock_irqrestore(&(adap->lock), flags);

#ifdef DEBUG_IO
	DEB3("*** read  %s => %#lx\n", names[reg/4], val);
#endif
	return val;
}

/**
 * @brief i2c_mn_add_watch_timer
 *
 * Registration of the watch doc timer.
 *
 * @param  mn_adap          [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 *
 */
static void
i2c_mn_add_watch_timer(struct i2c_algo_mn_data *mn_adap)
{
	struct i2c_algo_mn_exec_info *exec_info = &mn_adap->exec_info;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	exec_info->watch_timeflag = 1U;
	exec_info->cnt_bak = exec_info->cnt;

	exec_info->watch_timer.expires = jiffies + exec_info->watch_timeval;
	exec_info->watch_timer.data = (unsigned long)mn_adap;
	exec_info->watch_timer.function = i2c_mn_watch_timer_handler;
	add_timer(&exec_info->watch_timer);
}

/**
 * @brief i2c_mn_del_watch_timer
 *
 * Unregistration of the watch doc timer.
 *
 * @param  mn_adap          [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 *
 */
static void
i2c_mn_del_watch_timer(struct i2c_algo_mn_data *mn_adap)
{
	struct i2c_algo_mn_exec_info *exec_info = &mn_adap->exec_info;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	exec_info->watch_timeflag = 0U;
	del_timer(&exec_info->watch_timer);
}

/**
 * @brief i2c_mn_watch_timer_handler
 *
 * Handler for timeout Of watch doc timer.
 *
 * @param  data             [in]  unsigned long  ID number of the cyclic handler to be referenced.
 *
 */
static void
i2c_mn_watch_timer_handler(unsigned long data)
{
	struct i2c_algo_mn_data *mn_adap = (struct i2c_algo_mn_data *)data;
	struct i2c_algo_mn_exec_info *exec_info = &(mn_adap->exec_info);
	unsigned long flags;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	exec_info->watch_timeflag = 0U;

	/* check whether to have already done wakeup.  */
	if (1 == mn_adap->irq_event) {
		/* Wakeup has already been executed.  */
		return;
	}

	if (exec_info->cnt != exec_info->cnt_bak) {
		/* next watch timer */
		i2c_mn_add_watch_timer(mn_adap);
	} else {
		/* timeout error, wakeup */
		exec_info->result = -ETIMEDOUT;

		/* wake up */
		spin_lock_irqsave(&(mn_adap->lock), flags);
		mn_adap->irq_event = 1;
		spin_unlock_irqrestore(&(mn_adap->lock), flags);
		wake_up(&(mn_adap->wait));
	}
}

/**
 * @brief i2c_mn_write_cmd_fifo
 *
 * .
 *
 * @param  adap             [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @param  ie               [in]  unsigned long              Interrupt mask value.
 * @param  dttx             [in]  unsigned long              Transmit FIFO value.
 * @param  cr               [in]  unsigned long              Control register value.
 * @param  timeout          [in]  int                        Timeout value.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EREMOTEIO(-121)         Status mismatch or Bus Busy.
 * @retval -ETIMEDOUT(-60)          Data transmission time-out.
 *
 * @attention
 * Please Call after you Open the device this function.
 * However, you can not directly call from the user application.
 *
 */
static int
i2c_mn_write_cmd_fifo(
	struct i2c_algo_mn_data *adap,
	unsigned long ie,	/* FI2CIE all bits fixed */
	unsigned long dttx,	/* FI2CDTTX all bits fixed */
	unsigned long cr,	/* FI2CCR.MST,STA,STO,ACK  FI2CCR.GACK not fixed */
	int timeout)
{
	void *addr_dttx;
	void *addr_cr;
	int irq;
	int ret = 0;
	unsigned long flags;
	unsigned long nowcr;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}

	if (i2c_mn_set_ie(adap, ie) != 0) {
		return -EREMOTEIO;
	}

	addr_dttx = (unsigned char *)adap->iomap_base + (I2C_MN_FI2CDTTX & I2C_MN_RMSK);
	addr_cr   = (unsigned char *)adap->iomap_base + (I2C_MN_FI2CCR   & I2C_MN_RMSK);
	irq = adap->irq;

#ifdef DEBUG_IO
	DEB2(
		"*** Write CMD and Wait IRQ [%lu msec] TIMEOUT[%u]\n"
		, ((jiffies * 1000) / HZ), timeout
	);
	DEB3("=== Enable IRQ\n");
#endif
	nowcr = i2c_mn_read32(adap, I2C_MN_FI2CCR);

	/*
	 *  1byte Read with Restart (expertise of H/W team)
	 *   1byte Read Command with ReStart: RBC <-- 1: Rcv Byte Num Spec Flow
	 *   Read Command of except above   : RBC <-- 0: Indeterminate Length Flow
	 *   * Write Command or data are not related to RBC, leave RBC as it is.
	 */
	if ((dttx & (I2C_MN_FI2CDTTX_COM | 0x01UL))
	    == (I2C_MN_FI2CDTTX_COM_COMMAND | 0x01UL)) {
		if ((cr & (I2C_MN_FI2CCR_STA_STO | I2C_MN_FI2CCR_ACK))
		    == (I2C_MN_FI2CCR_STA_STO_NOP | I2C_MN_FI2CCR_ACK_NACK)) {
			i2c_mn_write32(adap, I2C_MN_FI2CRBC, 1UL);
		} else {
			i2c_mn_write32(adap, I2C_MN_FI2CRBC, 0UL);
		}
	}

	if ((cr & I2C_MN_FI2CCR_STA_STO)
	    == I2C_MN_FI2CCR_STA_STO_START) {
		/*
		 *   When 1st msg (w/ Start)
		 */
		cr |= (nowcr & I2C_MN_FI2CCR_GACK);
		#ifdef DEBUG_IO
		DEB3("*** write(writel) %s at %#lx <= %#04lx\n",
		     names[I2C_MN_FI2CDTTX/4], (unsigned long)addr_dttx, dttx);
		DEB3("*** write(writel) %s at %#lx <= %#04lx\n",
		     names[I2C_MN_FI2CCR/4], (unsigned long)addr_cr, cr);
		#endif
		enable_irq(irq);
		spin_lock_irqsave(&(adap->lock), flags);
		adap->irq_event = 0;
		adap->exec_info.result = 0;
		writel(dttx, addr_dttx); /* set command */
		writel(cr, addr_cr);     /* issue Start condition */
		spin_unlock_irqrestore(&(adap->lock), flags);
	} else if ((cr & I2C_MN_FI2CCR_STA_STO)
		   == I2C_MN_FI2CCR_STA_STO_NOP) {
		/*
		 *  When 2nd or later msg
		 */
		if (((nowcr ^ cr) & I2C_MN_FI2CCR_ACK) != 0UL) {
			i2c_mn_write32(adap, I2C_MN_FI2CCR,
				(nowcr & ~I2C_MN_FI2CCR_ACK)
				| (cr & I2C_MN_FI2CCR_ACK));
		}
		#ifdef DEBUG_IO
		DEB3("*** write(writel) %s at %#lx <= %#04lx\n",
		     names[I2C_MN_FI2CDTTX/4], (unsigned long)addr_dttx, dttx);
		#endif
		enable_irq(irq);
		spin_lock_irqsave(&(adap->lock), flags);
		adap->irq_event = 0;
		adap->exec_info.result = 0;
		writel(dttx, addr_dttx); /* When ReStart set command */
								 /* and issue ReStart */
		spin_unlock_irqrestore(&(adap->lock), flags);
	} else {
		BUG();
	}

	if (irq > -1) {
		adap->exec_info.watch_timeval = timeout;
		i2c_mn_add_watch_timer(adap);

		wait_event(adap->wait, (adap->irq_event == 1));
		ret = adap->exec_info.result;

		if (adap->exec_info.watch_timeflag == 1U) {
			i2c_mn_del_watch_timer(adap);
		}
#ifdef DEBUG_IO
		DEB3("*** i2c_mn_write_cmd_fifo Result = %d(%x)\n", ret, ret);
#endif
	} else {
		unsigned long start;

		ret = 0;
		start = jiffies;
		/* Wait for SCL High */
		while ((i2c_mn_read32(adap, I2C_MN_FI2CBM) & I2C_MN_FI2CBM_SCLS) != I2C_MN_FI2CBM_SCLS_HIGH) {
			if (time_after_eq(jiffies, start + (unsigned long)timeout)) {
				if ((i2c_mn_read32(adap, I2C_MN_FI2CBM) & I2C_MN_FI2CBM_SCLS) == I2C_MN_FI2CBM_SCLS_HIGH) {
					break;
				}
				ret = -ETIMEDOUT;
				break;
			}
			cond_resched();
		}
	}

#ifdef DEBUG_IO
	DEB2(
		"*** End Wait [%lu msec] errno = %d\n"
		, ((jiffies * 1000) / HZ), ret
	);
	DEB3("=== Disable IRQ\n");
#endif

	/* Disable all int fact */
	i2c_mn_write32(adap, I2C_MN_FI2CIE, I2C_MN_FI2CIE_ALL_DISABLE);

	/* Clear all int fact */
	i2c_mn_write32(adap, I2C_MN_FI2CIC, I2C_MN_FI2CIC_ALL_CLEAR);

	disable_irq(irq);

	return ret;
}

/**
 * @brief i2c_mn_get_l_period_time
 *
 * Calculation function of the period timer associated with the setting of the clock frequency.
 *
 * @param  scf              [in]  unsigned long  Clock cycle.
 * @retval >= 0                     period timer was calculated.
 *
 */
static inline unsigned long i2c_mn_get_l_period_time(unsigned long scf)
{
	unsigned long col;

	if (scf < I2C_MN_SERIAL_CLOCK_100) {
		col = ((((I2C_MN_L_PERIOD_TIME_50 - I2C_MN_L_PERIOD_TIME_100)
			   * (I2C_MN_SERIAL_CLOCK_100 - scf))
			   / (I2C_MN_SERIAL_CLOCK_100 - I2C_MN_SERIAL_CLOCK_50))
			   + I2C_MN_L_PERIOD_TIME_100);
	} else {
		col = ((((I2C_MN_L_PERIOD_TIME_100 - I2C_MN_L_PERIOD_TIME_400)
			   * (I2C_MN_SERIAL_CLOCK_400 - scf))
			   / (I2C_MN_SERIAL_CLOCK_400 - I2C_MN_SERIAL_CLOCK_100))
			   + I2C_MN_L_PERIOD_TIME_400);
	}

	return col;
}

/**
 * @brief i2c_mn_get_setup_time
 *
 * Calculation function of the setup timer associated with the setting of the clock frequency.
 *
 * @param  scf              [in]  unsigned long  Clock cycle.
 * @retval >= 0                     Setup timer was calculated.
 *
 */
static inline unsigned long i2c_mn_get_setup_time(unsigned long scf)
{
	unsigned long col;

	if (scf < I2C_MN_SERIAL_CLOCK_100) {
		col = ((((I2C_MN_SETUP_TIME_50 - I2C_MN_SETUP_TIME_100)
			   * (I2C_MN_SERIAL_CLOCK_100 - scf))
			   / (I2C_MN_SERIAL_CLOCK_100 - I2C_MN_SERIAL_CLOCK_50))
			   + I2C_MN_SETUP_TIME_100);
	} else {
		col = ((((I2C_MN_SETUP_TIME_100 - I2C_MN_SETUP_TIME_400)
			   * (I2C_MN_SERIAL_CLOCK_400 - scf))
			   / (I2C_MN_SERIAL_CLOCK_400 - I2C_MN_SERIAL_CLOCK_100))
			   + I2C_MN_SETUP_TIME_400);
	}

	return col;
}

/**
 * @brief i2c_mn_get_data_setup_time
 *
 * Calculation function of the setup timer associated with the setting of the clock frequency.
 *
 * @param  scf              [in]  unsigned long  Clock cycle.
 * @retval >= 0                     Data Setup timer was calculated.
 *
 */
static inline unsigned long i2c_mn_get_data_setup_time(unsigned long scf)
{
	unsigned long col;

	if (scf < I2C_MN_SERIAL_CLOCK_100) {
		col = ((((I2C_MN_DATA_SETUP_TIME_50 - I2C_MN_DATA_SETUP_TIME_100)
			   * (I2C_MN_SERIAL_CLOCK_100 - scf))
			   / (I2C_MN_SERIAL_CLOCK_100 - I2C_MN_SERIAL_CLOCK_50))
			   + I2C_MN_DATA_SETUP_TIME_100);
	} else {
		col = ((((I2C_MN_DATA_SETUP_TIME_100 - I2C_MN_DATA_SETUP_TIME_400)
			   * (I2C_MN_SERIAL_CLOCK_400 - scf))
			   / (I2C_MN_SERIAL_CLOCK_400 - I2C_MN_SERIAL_CLOCK_100))
			   + I2C_MN_DATA_SETUP_TIME_400);
	}

	return col;
}

/**
 * @brief i2c_mn_set_busrate
 *
 * I will change the bus rate of the specified device.
 *
 * @param  adap             [in]  struct i2c_algo_mn_data *    I2C Adapter Infomation.
 * @param  rate             [in]  unsigned int                 BusRate value you want to set.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EFAULT(-14)             Bus reset time-out.
 *
 * @attention
 * Please Call after you Open the device this function.
 * However, you can not directly call from the user application.
 *
 */
static int
i2c_mn_set_busrate(struct i2c_algo_mn_data *adap, unsigned int rate)
{
	unsigned long scf;
	unsigned long val;
	struct i2c_busreset_ioctl_data sBusresetData;
	int ret;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}

	/* Keep bus clock frequency (rate = SCL freq[kHz] / 10[kHz])       */
	/* Bus clock can be changed by only attach entry.           */
	if (rate < I2C_MN_RATE_MIN) {
		#ifdef DBG_I2C
			printk("%s: %d: rate Below the minimum value\n", __func__, rate);
		#endif	/* DBG_I2C */
		rate = I2C_MN_RATE_MIN;
	} else if (I2C_MN_RATE_MAX < rate) {
		#ifdef DBG_I2C
			printk("%s: %d: rate Maximum value or more\n", __func__, rate);
		#endif	/* DBG_I2C */
		rate = I2C_MN_RATE_MAX;
	}

	/* Bus Reset */
	sBusresetData.interval = HZ;
	sBusresetData.times    = 3U;

	ret = i2c_mn_reset(adap, &sBusresetData);
	if (ret < 0) {
		printk(KERN_ERR "i2c-mn:  busrate rewrite timeoutr.\n");
		return  ret;
	}

	/*
	 *  Set Clock etc.
	 *   Serial Clock Frequency(scf) = rate * 10 [kHz]
	 *   I2C_MN_IOCLK = PCLK[Hz]
	 *   I2C_MN_CLK_DIV = 4
	 *   FI2CCYC.C = (PCLK[Hz] / (scf * 1000)) / 4 [kHz]
	 *   FI2CLCTL.L = (L Period Time[ms] * PCLK[Hz]) / 4 [ns]
	 *   FI2CSSUT.S = (Setup Time[ms] * PCLK[Hz])  / 4 [ns]
	 *   FI2CDSUT.T = (Data Setup Time[ms] * PCLK[Hz])  / 4 [ns]
	 *   * L Period Time, Setup Time, Data Setup Time are
	 *     proportionally between 100[kHz] and 400[kHz].
	 */
	scf = (unsigned long)(rate * 10U);
	val = (I2C_MN_IOCLK / (scf * 1000UL)) / I2C_MN_CLK_DIV;
	i2c_mn_write32(adap, I2C_MN_FI2CCYC, val);

	val = (i2c_mn_get_l_period_time(scf) * (I2C_MN_IOCLK / I2C_MN_CLK_DIV / 1000UL)) / 1000000UL;
	i2c_mn_write32(adap, I2C_MN_FI2CLCTL, val);

	val = (i2c_mn_get_setup_time(scf) * (I2C_MN_IOCLK / I2C_MN_CLK_DIV / 1000UL)) / 1000000UL;
	i2c_mn_write32(adap, I2C_MN_FI2CSSUT, val);

	val = (i2c_mn_get_data_setup_time(scf) * (I2C_MN_IOCLK / I2C_MN_CLK_DIV / 1000UL)) / 1000000UL;
	i2c_mn_write32(adap, I2C_MN_FI2CDSUT, val);

	udelay(adap->udelay);

	/* Calc Delay [sec = 1 / Hz] => [msec =    1 / kHz] */
	/*                           => [usec = 1000 / kHz] */
	adap->udelay = ((1000U / scf) / 1000U) + 1U;

#ifdef DEBUG_IO
	DEB3("*** i2c_mn_set_busrate : udelay %d\n", adap->udelay);
#endif

	return 0;
}

/**
 * @brief i2c_mn_get_busrate
 *
 * Acquisition of setting bus rate of the specified device.
 *
 * @param  adap             [in]  struct i2c_algo_mn_data *  I2C Adapter Infomation.
 * @retval >=0                      BusRate value read.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 *
 * @attention
 * Please Call after you Open the device this function.
 * However, you can not directly call from the user application.
 *
 */
static int
i2c_mn_get_busrate(struct i2c_algo_mn_data *adap)
{
	int rate;
	unsigned long cnt;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}

	/*
	 *   I2C_MN_IOCLK = PCLK[Hz]
	 *   I2C_MN_CLK_DIV = 4
	 *   scf = (rate * 10)[kHz]
	 *   FI2CCYC.C = (PCLK[Hz] / (scf * 1000)) / 4 [kHz]
	 *   rate = (PCLK[Hz] /FI2CCYC.C ) / 4 / 1000 / 10 [kHz]
	 */
	cnt = i2c_mn_read32(adap, I2C_MN_FI2CCYC);
	rate = (int)((I2C_MN_IOCLK / cnt) / I2C_MN_CLK_DIV / 1000UL / 10UL);

	return rate;
}

/**
 * @brief i2c_mn_handler
 *
 * Interrupt Control.
 *
 * @param  this_irq         [in]  int    Interrupt number.
 * @param  dev_id           [in]  void * Interrupt target device identification number.
 * @retval IRQ_HANDLED              interrupt was handled(0x01).
 *
 */
static irqreturn_t
i2c_mn_handler(int this_irq, void *dev_id)
{
	struct i2c_algo_mn_data *mn_adap =
		((struct i2c_adapter *)dev_id)->algo_data;
	struct i2c_algo_mn_exec_info *exec_info =
		&(mn_adap->exec_info);
	unsigned char *buf = exec_info->buf;
	unsigned long flags;
	unsigned long ifct, ifct_mask;
	unsigned long stat;
	unsigned long dttx;
	unsigned long cr;
	unsigned long sr;
	unsigned short sendnum;
	unsigned short i;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	/* check whether to have already done wakeup.  */
	if (1 == mn_adap->irq_event) {
		/* Wakeup has already been executed.  */
		return IRQ_HANDLED;
	}

	/* get interrupt factor and status info */
	ifct = i2c_mn_read32(mn_adap, I2C_MN_FI2CINT);
	stat = i2c_mn_read32(mn_adap, I2C_MN_FI2CSR);

	ifct_mask = I2C_MN_FI2CINT_ALL &
		(I2C_MN_FI2CINT_TRI | I2C_MN_FI2CINT_RRI);
	if ((ifct & ifct_mask) == 0UL) {
		return IRQ_HANDLED;
	}

	/* check the execution result */
	switch (exec_info->mode) {
	case I2C_MN_EXEC_START:
		if (i2c_mn_check_status(exec_info, ifct, stat) == 0) {
			/* set next operation */
			if ((exec_info->flags & I2C_M_RD) != 0U) {
				exec_info->mode = I2C_MN_EXEC_READ;
				if (i2c_mn_check_ifct_read(ifct) == 0) {
					buf[exec_info->cnt]
						= (i2c_mn_read32(mn_adap, I2C_MN_FI2CDTRX) & I2C_MN_FI2CDTRX_D);
					exec_info->cnt++;
				} else {
					#ifdef DBG_I2C
						printk("%d: %s: ERROR: %d: flags = 0x%08X\n", current->pid, __func__, __LINE__, exec_info->flags);
					#endif	/* DBG_I2C */
					exec_info->result = -EREMOTEIO;
				}
			} else {
				exec_info->mode = I2C_MN_EXEC_SEND;
				if (i2c_mn_check_ifct_send(ifct) != 0) {
					#ifdef DBG_I2C
						printk("%d: %s: ERROR: %d: flags = 0x%08X\n", current->pid, __func__, __LINE__, exec_info->flags);
					#endif	/* DBG_I2C */
					exec_info->result = -EREMOTEIO;
				}
			}
		} else {
			#ifdef DBG_I2C
				printk("%d: %s: ERROR: %d: flags = 0x%08X\n", current->pid, __func__, __LINE__, exec_info->flags);
			#endif	/* DBG_I2C */
			exec_info->result = -EREMOTEIO;	/* NAK */
		}
		break;

	case I2C_MN_EXEC_READ:
		if (i2c_mn_check_ifct_read(ifct) == 0) {
			buf[exec_info->cnt]
			= i2c_mn_read32(mn_adap, I2C_MN_FI2CDTRX);
			exec_info->cnt++;
		} else {
			#ifdef DBG_I2C
				printk("%d: %s: ERROR: %d: flags = 0x%08X\n", current->pid, __func__, __LINE__, exec_info->flags);
			#endif	/* DBG_I2C */
			exec_info->result = -EREMOTEIO;
		}
		break;

	case I2C_MN_EXEC_SEND:
		if ((i2c_mn_check_status(exec_info, ifct, stat) == 0) &&
		    ((i2c_mn_check_ifct_send(ifct)) == 0)) {
			exec_info->cnt++;
		} else {
			#ifdef DBG_I2C
				printk("%d: %s: ERROR: %d: flags = 0x%08X\n", current->pid, __func__, __LINE__, exec_info->flags);
			#endif	/* DBG_I2C */
			exec_info->result = -EREMOTEIO;	/* NAK */
		}
	    break;

	default:
	    break;
	}

	if ((exec_info->cnt < exec_info->len) && (0 == exec_info->result)) {
		/* execute the next byte */
		if (exec_info->mode == I2C_MN_EXEC_READ) {
			/* get now FI2CCR for create setting value. */
			cr = i2c_mn_read32(mn_adap, I2C_MN_FI2CCR);
			if ((exec_info->cnt < (exec_info->len - 1U)) && ((exec_info->flags & I2C_M_NO_RD_ACK) == 0U)) {
				cr &= ~I2C_MN_FI2CCR_ACK;
				cr |= I2C_MN_FI2CCR_ACK_ACK; /* Send Ack */
			} else {
				cr &= ~I2C_MN_FI2CCR_ACK;
				cr |= I2C_MN_FI2CCR_ACK_NACK; /* NoAck */
			}

			i2c_mn_write32(mn_adap, I2C_MN_FI2CCR, cr);
		} else if (exec_info->mode == I2C_MN_EXEC_SEND) {
			sendnum = exec_info->len - exec_info->cnt;
			if (sendnum >= I2C_MN_SEND_FIFO_NUM) {
				sendnum = I2C_MN_SEND_FIFO_NUM;
			}
			for (i = 0U; i < sendnum; i++) {
				sr = i2c_mn_read32(mn_adap,
						      I2C_MN_FI2CSR);
				/* write to Send FIFO with check of not full */
				if ((sr & I2C_MN_FI2CSR_TNF)
				    == I2C_MN_FI2CSR_TNF_NOT_FULL) {
					dttx = I2C_MN_FI2CDTTX_COM_DATA
						| (I2C_MN_FI2CDTTX_D & buf[exec_info->cnt + i]);
					i2c_mn_write32(mn_adap,
							  I2C_MN_FI2CDTTX,
							  dttx);
				} else {
					/*
					 *  FIXME: It should not occur that
					 *         Send FIFO is full.
					 */
					BUG();
				}
			}
			/* the last one is added at next interrupt. */
			exec_info->cnt += (sendnum - 1);
		}
		/* clear int fact */
		i2c_mn_write32(mn_adap, I2C_MN_FI2CIC, ifct & I2C_MN_FI2CIC_ALL);
	} else {
		/* clear int fact */
		i2c_mn_write32(mn_adap, I2C_MN_FI2CIC, ifct & I2C_MN_FI2CIC_ALL);
		/* wake up */
		spin_lock_irqsave(&(mn_adap->lock), flags);
		mn_adap->irq_event = 1;
		spin_unlock_irqrestore(&(mn_adap->lock), flags);
		wake_up(&(mn_adap->wait));
	}

	return IRQ_HANDLED;
}

/*
 * Default information for each chip
 */
static struct i2c_algo_mn_data mn_data_ch0;
static struct i2c_adapter mn_ops_ch0 = {
	.owner          = THIS_MODULE,
	.class          = I2C_CLASS_HWMON,
	.algo_data      = &mn_data_ch0,
	.name           = "MN I2C Adapter(ch0)",
	.pfControl	= i2c_mn_control,
	.nr		= 0,
};

static struct i2c_algo_mn_data mn_data_ch1;
static struct i2c_adapter mn_ops_ch1 = {
	.owner          = THIS_MODULE,
	.class          = I2C_CLASS_HWMON,
	.algo_data      = &mn_data_ch1,
	.name           = "MN I2C Adapter(ch1)",
	.pfControl	= i2c_mn_control,
	.nr		= 1,
};

#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
static struct i2c_algo_mn_data mn_data_ch2;
static struct i2c_adapter mn_ops_ch2 = {
	.owner          = THIS_MODULE,
	.class          = I2C_CLASS_HWMON,
	.algo_data      = &mn_data_ch2,
	.name           = "MN I2C Adapter(ch2)",
	.pfControl	= i2c_mn_control,
	.nr		= 2,
};

static struct i2c_algo_mn_data mn_data_ch3;
static struct i2c_adapter mn_ops_ch3 = {
	.owner          = THIS_MODULE,
	.class          = I2C_CLASS_HWMON,
	.algo_data      = &mn_data_ch3,
	.name           = "MN I2C Adapter(ch3)",
	.pfControl	= i2c_mn_control,
	.nr		= 3,
};
#endif

#ifdef CONFIG_MACH_GERDACDASH
static struct i2c_algo_mn_data mn_data_ch4;
static struct i2c_adapter mn_ops_ch4 = {
	.owner          = THIS_MODULE,
	.class          = I2C_CLASS_HWMON,
	.algo_data      = &mn_data_ch4,
	.name           = "MN I2C Adapter(ch4)",
	.pfControl	= i2c_mn_control,
	.nr		= 4,
};

static struct i2c_algo_mn_data mn_data_ch5;
static struct i2c_adapter mn_ops_ch5 = {
	.owner          = THIS_MODULE,
	.class          = I2C_CLASS_HWMON,
	.algo_data      = &mn_data_ch5,
	.name           = "MN I2C Adapter(ch5)",
	.pfControl	= i2c_mn_control,
	.nr		= 5,
};
#endif

/*
 * Chip Basic data
 */
static struct i2c_adapter *mn_ops[I2C_MN_ADAP_MAX + 1] = {
	[0] = &mn_ops_ch0,
	[1] = &mn_ops_ch1,
#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
	[2] = &mn_ops_ch2,
	[3] = &mn_ops_ch3,
#endif /* CONFIG_MACH_GERDAC */
#ifdef CONFIG_MACH_GERDACDASH
	[4] = &mn_ops_ch4,
	[5] = &mn_ops_ch5,
#endif
	[I2C_MN_ADAP_MAX] = NULL,
};

/**
 * @brief i2c_mn_bus_init_sub
 *
 * Sub-function for "i2c_mn_bus_init".
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 *
 */
static int i2c_mn_bus_init_sub(struct i2c_adapter *i2c_adap)
{
	struct i2c_algo_mn_data *mn_adap;
	unsigned long base;
	int           irq;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (i2c_adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}
	mn_adap = i2c_adap->algo_data;

	if (mn_adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return -ENODEV;
	}
	base = mn_adap->base;
	irq  = mn_adap->irq;

	init_waitqueue_head(&(mn_adap->wait));
	mn_adap->irq_event = 0;
	spin_lock_init(&(mn_adap->lock));

	printk(KERN_INFO "i2c-mn: i/o base %#08lx. irq %d\n", base, irq);

	if (request_mem_region(base, I2C_MN_IO_SIZE, "i2c-mn") == 0) {
		printk(KERN_ERR "i2c-mn: I/O address %#08lx is in use.\n", base);
		goto out;
	}

	mn_adap->iomap_base = ioremap(base, I2C_MN_IO_SIZE);
	if ((mn_adap->iomap_base) == 0) {
		printk(KERN_ERR "i2c-mn: I/O address %#08lx can't map.\n", base);
		goto out_region;
	}

	disable_irq(irq);

	if (irq > -1) {
		if (request_irq(irq, i2c_mn_handler, 0, "i2c-mn", i2c_adap) < 0) {
			printk(KERN_ERR "i2c-mn: Request irq%d failed\n", irq);
			goto out_remap;
		}
	}

	/*
	 * Confirmation
	 */
	/* Clear INTC
	mn_intc_clear( irq );
	*/

	disable_irq(irq);

	init_timer(&mn_adap->exec_info.watch_timer);

	if (i2c_mn_add_bus(i2c_adap) < 0) {
		printk(KERN_ERR "i2c-mn: Failed to add i2c bus\n");
		goto out_irq;
	}
	return 0;

 out_irq:
	if (irq > -1)
		free_irq(irq, i2c_adap);
 out_remap:
	iounmap(mn_adap->iomap_base);
 out_region:
	release_mem_region(base, I2C_MN_IO_SIZE);
 out:
	return -ENODEV;
}

/**
 * @brief i2c_mn_probe
 *
 * Driver registration process.
 *
 * @param  pdev             [in]  struct platform_device *  Device Registration Information.
 * @retval 0                        Normal end.
 * @retval -ENODEV(-19)             The corresponding device can not be found.
 * @retval -EINVAL(-22)             Number of registered over.
 *
 */
static int i2c_mn_probe(struct platform_device *pdev)
{
	struct i2c_mn_pdata		*pdata = dev_get_platdata(&pdev->dev);
	struct i2c_algo_mn_data		*psAlgoData;
	int		ret;

	if (I2C_MN_ADAP_MAX <= pdev->id) {
		return -EINVAL;
	}

	psAlgoData = (struct i2c_algo_mn_data *)mn_ops[pdev->id]->algo_data;
	psAlgoData->base = pdata->base;
	psAlgoData->irq  = pdata->irq;
	psAlgoData->rate = pdata->rate;

	ret = i2c_mn_bus_init_sub(mn_ops[pdev->id]);
	return ret;
}

/*
 * I2C driver Control data
 */
static struct platform_driver i2c_mn_driver = {
	.probe = i2c_mn_probe,
	.remove = i2c_mn_remove,
	.driver = {
		.name = "i2c-mn",
		.owner = THIS_MODULE,
	},
};

/**
 * @brief i2c_mn_bus_exit_sub
 *
 * Sub-function for Release process of the driver when deleting.
 *
 * @param  i2c_adap         [in]  struct i2c_adapter *   I2C Adapter Infomation.
 *
 */
static void
i2c_mn_bus_exit_sub(struct i2c_adapter *i2c_adap)
{
	struct i2c_algo_mn_data *mn_adap;
	unsigned long base;
	int           irq;

	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	if (i2c_adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return;
	}

	mn_adap = i2c_adap->algo_data;
	if (mn_adap == NULL) {
		printk(KERN_ERR "i2c-mn: Access to invalid pointer.\n");
		return;
	}

	base = mn_adap->base;
	irq  = mn_adap->irq;

	i2c_mn_del_bus(i2c_adap);

	if (irq > 0) {
		disable_irq(irq);
		free_irq(irq, i2c_adap);
	}
	iounmap(mn_adap->iomap_base);
	release_mem_region(base, I2C_MN_IO_SIZE);
}

/**
 * @brief i2c_mn_remove
 *
 * Release process of the driver when deleting.
 *
 * @param  pdev             [in]  struct platform_device *     Device Registration Information.
 * @retval 0                        Normal end.
 *
 * @attention
 * This function is Wrapper function of "i2c_mn_bus_exit_sub".
 *
 */
static int i2c_mn_remove(struct platform_device *pdev)
{
	DEB3("\n\n##** %s, %d, %s **##\n\n", __FILE__, __LINE__, __func__);
	i2c_mn_bus_exit_sub(mn_ops[pdev->id]);

	return 0;
}

/**
 * @brief i2c_mn_bus_init
 *
 * Initialization process of driver registration.
 *
 * @retval 0                        Normal end.
 * @retval -EBUSY(-16)              Already registered.
 * @retval -EINVAL(-22)             Connection destination bus is missing.
 * @retval -ENOMEM(-12)             Required memory acquisition failure.
 *
 * @attention
 * This function is called from the kernel to the driver when registering.
 *
 */
static int __init i2c_mn_bus_init(void)
{
	int		status;

	status = platform_driver_register(&i2c_mn_driver);

	return status;
}

/**
 * @brief i2c_mn_bus_exit
 *
 * Release process of the driver when deleting.
 *
 * @attention
 * This function is called from the kernel to the driver when released.
 *
 */
static void __exit i2c_mn_bus_exit(void)
{
	platform_driver_unregister(&i2c_mn_driver);
}

MODULE_LICENSE("GPL");
subsys_initcall(i2c_mn_bus_init);
module_exit(i2c_mn_bus_exit);

module_param(i2c_debug, int, 0);
