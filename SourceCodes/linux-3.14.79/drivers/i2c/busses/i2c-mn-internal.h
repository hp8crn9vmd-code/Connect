/*
 *  i2c-mn-internal.h i2c driver Algorithm definition for Panasonic Gerda-C series adapters
 *
 *  Copyright (C) 2014 Panasonic Corporation.
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */

#ifndef I2C_MN_INTERNAL_H__INCLUDED /* [ */
#define I2C_MN_INTERNAL_H__INCLUDED 1

#include <linux/wait.h>

/*----- Register Size -----*/
#define I2C_MN_IO_SIZE			(4UL * 20UL)  /* 32bit Regs are 0x00,..0x4C (80Byte) */

/*----- Register Offset -----*/
#define I2C_MN_FI2CCR			0x00UL
#define I2C_MN_FI2CDTTX			0x04UL
#define I2C_MN_FI2CDTRX			0x04UL
#define I2C_MN_FI2CCYC			0x10UL
#define I2C_MN_FI2CLCTL			0x14UL
#define I2C_MN_FI2CSSUT			0x18UL
#define I2C_MN_FI2CDSUT			0x1CUL
#define I2C_MN_FI2CINT			0x20UL
#define I2C_MN_FI2CIE			0x24UL
#define I2C_MN_FI2CIC			0x28UL
#define I2C_MN_FI2CSR			0x2CUL
#define I2C_MN_FI2CRST			0x34UL
#define I2C_MN_FI2CBM			0x38UL
#define I2C_MN_FI2CTBC			0x40UL
#define I2C_MN_FI2CRBC			0x44UL
#define I2C_MN_FI2CTBCM			0x48UL
#define I2C_MN_FI2CRBCM			0x4CUL

/*----- Register Offset Mask -----*/
#define I2C_MN_RMSK			0x7CUL

/*----- FI2CCR -----*/
#define I2C_MN_FI2CCR_GACK		0x00000010UL
#define I2C_MN_FI2CCR_MST		0x00000008UL
#define I2C_MN_FI2CCR_MST_MASTER	0x00000008UL
#define I2C_MN_FI2CCR_STA_STO		0x00000006UL
#define I2C_MN_FI2CCR_STA_STO_NOP	0x00000000UL
#define I2C_MN_FI2CCR_STA_STO_START	0x00000004UL
#define I2C_MN_FI2CCR_STA_STO_STOP	0x00000002UL
#define I2C_MN_FI2CCR_ACK		0x00000001UL
#define I2C_MN_FI2CCR_ACK_ACK		0x00000000UL
#define I2C_MN_FI2CCR_ACK_NACK		0x00000001UL

/*----- FI2CDTTX -----*/
#define I2C_MN_FI2CDTTX_COM		0x00000100UL
#define I2C_MN_FI2CDTTX_COM_COMMAND	0x00000100UL
#define I2C_MN_FI2CDTTX_COM_DATA	0x00000000UL
#define I2C_MN_FI2CDTTX_D		0x000000FFUL

/*----- FI2CDTRX -----*/
#define I2C_MN_FI2CDTRX_D		0x000000FFUL

/*----- FI2CCYC -----*/
#define I2C_MN_FI2CCYC_D		0x000001FFUL

/*----- FI2CLCTL -----*/
#define I2C_MN_FI2CLCTL_D		0x000000FFUL

/*----- FI2CSSUT -----*/
#define I2C_MN_FI2CSSUT_D		0x000000FFUL

/*----- FI2CINT -----*/
#define I2C_MN_FI2CINT_TRI		0x00000800UL
#define I2C_MN_FI2CINT_RRI		0x00000400UL
#define I2C_MN_FI2CINT_TEI		0x00000200UL
#define I2C_MN_FI2CINT_RFI		0x00000100UL
#define I2C_MN_FI2CINT_TCI		0x00000080UL
#define I2C_MN_FI2CINT_RCI		0x00000040UL
#define I2C_MN_FI2CINT_TBI		0x00000020UL
#define I2C_MN_FI2CINT_RBI		0x00000010UL
#define I2C_MN_FI2CINT_NCI		0x00000008UL
#define I2C_MN_FI2CINT_NAI		0x00000004UL
#define I2C_MN_FI2CINT_ALI		0x00000002UL
#define I2C_MN_FI2CINT_GCI		0x00000001UL
#define I2C_MN_FI2CINT_ALL		0x00000FFFUL

/*----- FI2CIE -----*/
#define I2C_MN_FI2CIE_TRIE		0x00000800UL
#define I2C_MN_FI2CIE_RRIE		0x00000400UL
#define I2C_MN_FI2CIE_TEIE		0x00000200UL
#define I2C_MN_FI2CIE_RFIE		0x00000100UL
#define I2C_MN_FI2CIE_TCIE		0x00000080UL
#define I2C_MN_FI2CIE_RCIE		0x00000040UL
#define I2C_MN_FI2CIE_TBIE		0x00000020UL
#define I2C_MN_FI2CIE_RBIE		0x00000010UL
#define I2C_MN_FI2CIE_NCIE		0x00000008UL
#define I2C_MN_FI2CIE_NAIE		0x00000004UL
#define I2C_MN_FI2CIE_ALIE		0x00000002UL
#define I2C_MN_FI2CIE_GCIE		0x00000001UL
#define I2C_MN_FI2CIE_ALL		0x00000FFFUL
#define I2C_MN_FI2CIE_TRIE_ENABLE	I2C_MN_FI2CIE_TRIE
#define I2C_MN_FI2CIE_RRIE_ENABLE	I2C_MN_FI2CIE_RRIE
#define I2C_MN_FI2CIE_TEIE_ENABLE	I2C_MN_FI2CIE_TEIE
#define I2C_MN_FI2CIE_RFIE_ENABLE	I2C_MN_FI2CIE_RFIE
#define I2C_MN_FI2CIE_TCIE_ENABLE	I2C_MN_FI2CIE_TCIE
#define I2C_MN_FI2CIE_RCIE_ENABLE	I2C_MN_FI2CIE_RCIE
#define I2C_MN_FI2CIE_TBIE_ENABLE	I2C_MN_FI2CIE_TBIE
#define I2C_MN_FI2CIE_RBIE_ENABLE	I2C_MN_FI2CIE_RBIE
#define I2C_MN_FI2CIE_NCIE_ENABLE	I2C_MN_FI2CIE_NCIE
#define I2C_MN_FI2CIE_NAIE_ENABLE	I2C_MN_FI2CIE_NAIE
#define I2C_MN_FI2CIE_ALIE_ENABLE	I2C_MN_FI2CIE_ALIE
#define I2C_MN_FI2CIE_GCIE_ENABLE	I2C_MN_FI2CIE_GCIE
#define I2C_MN_FI2CIE_TRIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_RRIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_TEIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_RFIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_TCIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_RCIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_TBIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_RBIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_NCIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_NAIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_ALIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_GCIE_DISABLE	0x00000000UL
#define I2C_MN_FI2CIE_ALL_DISABLE	0x00000000UL

#define I2C_MN_IE_MST_SND_INDETERMINATE	( \
	0UL \
	| I2C_MN_FI2CIE_TRIE_DISABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_RRIE_DISABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_TEIE_ENABLE	/* expected intterrupt	*/	\
	| I2C_MN_FI2CIE_RFIE_ENABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_TCIE_DISABLE					\
	| I2C_MN_FI2CIE_RCIE_ENABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_TBIE_DISABLE					\
	| I2C_MN_FI2CIE_RBIE_ENABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_NCIE_ENABLE	/* abnormal state	*/	\
	| I2C_MN_FI2CIE_NAIE_ENABLE	/* abnormal state	*/	\
	| I2C_MN_FI2CIE_ALIE_ENABLE	/* abnormal state	*/	\
	| I2C_MN_FI2CIE_GCIE_ENABLE	/* should not occur	*/	\
)

#define I2C_MN_IE_MST_RCV_INDETERMINATE	( \
	0UL \
	| I2C_MN_FI2CIE_TRIE_DISABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_RRIE_DISABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_TEIE_DISABLE					\
	| I2C_MN_FI2CIE_RFIE_ENABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_TCIE_ENABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_RCIE_DISABLE					\
	| I2C_MN_FI2CIE_TBIE_ENABLE	/* should not occur	*/	\
	| I2C_MN_FI2CIE_RBIE_ENABLE	/* expected interrupt	*/	\
	| I2C_MN_FI2CIE_NCIE_ENABLE	/* abnormal state	*/	\
	| I2C_MN_FI2CIE_NAIE_ENABLE	/* abnormal state	*/	\
	| I2C_MN_FI2CIE_ALIE_ENABLE	/* abnormal state	*/	\
	| I2C_MN_FI2CIE_GCIE_ENABLE	/* should not occur	*/	\
)

/*----- FI2CIC -----*/
#define I2C_MN_FI2CIC_TEIC			0x00000200UL
#define I2C_MN_FI2CIC_RFIC			0x00000100UL
#define I2C_MN_FI2CIC_TCIC			0x00000080UL
#define I2C_MN_FI2CIC_RCIC			0x00000040UL
#define I2C_MN_FI2CIC_TBIC			0x00000020UL
#define I2C_MN_FI2CIC_RBIC			0x00000010UL
#define I2C_MN_FI2CIC_NCIC			0x00000008UL
#define I2C_MN_FI2CIC_NAIC			0x00000004UL
#define I2C_MN_FI2CIC_ALIC			0x00000002UL
#define I2C_MN_FI2CIC_GCIC			0x00000001UL
#define I2C_MN_FI2CIC_ALL			0x000003FFUL
#define I2C_MN_FI2CIC_TEIC_CLEAR		I2C_MN_FI2CIC_TEIC
#define I2C_MN_FI2CIC_RFIC_CLEAR		I2C_MN_FI2CIC_RFIC
#define I2C_MN_FI2CIC_TCIC_CLEAR		I2C_MN_FI2CIC_TCIC
#define I2C_MN_FI2CIC_RCIC_CLEAR		I2C_MN_FI2CIC_RCIC
#define I2C_MN_FI2CIC_TBIC_CLEAR		I2C_MN_FI2CIC_TBIC
#define I2C_MN_FI2CIC_RBIC_CLEAR		I2C_MN_FI2CIC_RBIC
#define I2C_MN_FI2CIC_NCIC_CLEAR		I2C_MN_FI2CIC_NCIC
#define I2C_MN_FI2CIC_NAIC_CLEAR		I2C_MN_FI2CIC_NAIC
#define I2C_MN_FI2CIC_ALIC_CLEAR		I2C_MN_FI2CIC_ALIC
#define I2C_MN_FI2CIC_GCIC_CLEAR		I2C_MN_FI2CIC_GCIC
#define I2C_MN_FI2CIC_ALL_CLEAR			I2C_MN_FI2CIC_ALL

/*----- FI2CSR -----*/
#define I2C_MN_FI2CSR_MD			0x00006000UL
#define I2C_MN_FI2CSR_DB			0x00001000UL
#define I2C_MN_FI2CSR_DB_NOT_BUSY		0x00000000UL
#define I2C_MN_FI2CSR_STS			0x00000800UL
#define I2C_MN_FI2CSR_STS_NOT_DETECT_STOP	0x00000000UL
#define I2C_MN_FI2CSR_LRB			0x00000400UL
#define I2C_MN_FI2CSR_LRB_ACK			0x00000000UL
#define I2C_MN_FI2CSR_ASS			0x00000200UL
#define I2C_MN_FI2CSR_ASS_NOT_MATCH		0x00000000UL
#define I2C_MN_FI2CSR_BB			0x00000100UL
#define I2C_MN_FI2CSR_BB_BUSY			0x00000100UL
#define I2C_MN_FI2CSR_BB_NOT_BUSY		0x00000000UL
#define I2C_MN_FI2CSR_RFF			0x00000008UL
#define I2C_MN_FI2CSR_RFF_NOT_FULL		0x00000000UL
#define I2C_MN_FI2CSR_RNE			0x00000004UL
#define I2C_MN_FI2CSR_RNE_EMPTY			0x00000000UL
#define I2C_MN_FI2CSR_TNF			0x00000002UL
#define I2C_MN_FI2CSR_TNF_NOT_FULL		0x00000002UL
#define I2C_MN_FI2CSR_TFE			0x00000001UL
#define I2C_MN_FI2CSR_TFE_EMPTY			0x00000001UL

/*----- FI2CRST -----*/
#define I2C_MN_FI2CRST_TBRST			0x00000004UL
#define I2C_MN_FI2CRST_TBRST_RST		0x00000004UL
#define I2C_MN_FI2CRST_RBRST			0x00000002UL
#define I2C_MN_FI2CRST_RBRST_RST		0x00000002UL
#define I2C_MN_FI2CRST_RST			0x00000001UL
#define I2C_MN_FI2CRST_RST_RST			0x00000001UL

/*----- FI2CBM -----*/
#define I2C_MN_FI2CBM_SCLS			0x00000001UL
#define I2C_MN_FI2CBM_SCLS_HIGH			0x00000001UL
#define I2C_MN_FI2CBM_SDAS			0x00000004UL
#define I2C_MN_FI2CBM_SDAS_HIGH			0x00000004UL

/*----- FI2CBTBC -----*/
#define I2C_MN_FI2CTBC_MASK			0x000000FFUL

/*----- FI2CBRBC -----*/
#define I2C_MN_FI2CRBC_MASK			0x000000FFUL

/* Connected to the number of adaptersy */
#ifdef CONFIG_MACH_GERDACDASH
#define I2C_MN_ADAP_MAX			6	/* I2C adap Maximum */
#elif defined(CONFIG_MACH_GERDAC)
#define I2C_MN_ADAP_MAX			4	/* I2C adap Maximum */
#else /* CONFIG_MACH_GERDA3 */
#define I2C_MN_ADAP_MAX			2	/* I2C adap Maximum */
#endif

/* Serial Clock Frequency */
#define I2C_MN_IOCLK			100000000UL	/* ioclk[Hz] is PCLK */
#if defined(CONFIG_MACH_GERDAC) || defined(CONFIG_MACH_GERDACDASH)
#define I2C_MN_CLK_DIV			4UL		/* Clock Divisor */
#else /* CONFIG_MACH_GERDAC */
#define I2C_MN_CLK_DIV			2UL		/* Clock Divisor */
#endif
/* Serial Clock Frequency Range [kHz] */
#define I2C_MN_RATE_MIN			5U
#define I2C_MN_RATE_MAX			40U
#define I2C_MN_RATE_DEFAULT		10U

/* Serial Clock Frequency (SCF) [kHz] */
#define I2C_MN_SERIAL_CLOCK_50		50UL
#define I2C_MN_SERIAL_CLOCK_100		100UL
#define I2C_MN_SERIAL_CLOCK_400		400UL

/* L Period Time [ns], when SCF is 50kHz or 100kHz or 400kHz */
#define I2C_MN_L_PERIOD_TIME_50		9440UL
#define I2C_MN_L_PERIOD_TIME_100	4720UL
#define I2C_MN_L_PERIOD_TIME_400	1320UL

/* Setup Time [ns], when SCF is 50kHz or 100kHz or 400kHz */
#define I2C_MN_SETUP_TIME_50		9440UL
#define I2C_MN_SETUP_TIME_100		4720UL
#define I2C_MN_SETUP_TIME_400		1320UL

/* Data Setup Time [ns], when SCF is 50kHz or 100kHz or 400kHz */
#define I2C_MN_DATA_SETUP_TIME_50	560UL
#define I2C_MN_DATA_SETUP_TIME_100	280UL
#define I2C_MN_DATA_SETUP_TIME_400	120UL

/* FIFO resource */
#define I2C_MN_SEND_FIFO_NUM		8U
#define I2C_MN_RECV_FIFO_NUM		8U

/* execution mode */
#define I2C_MN_EXEC_START		0U
#define I2C_MN_EXEC_READ		1U
#define I2C_MN_EXEC_SEND		2U

/* I2C Device Start state information Structure */
struct i2c_algo_mn_exec_info {
	unsigned short mode;		/* execution mode */
	unsigned short flags;		/* control flag */
	unsigned char  *buf;		/* data buffer pointer */
	unsigned short len;		/* data length */
	unsigned short cnt;		/* send/recv counter */
	int result;			/* execution result */
	unsigned short cnt_bak;		/* counter backup for watch */
	unsigned short watch_timeflag;	/* watch timer flag */
	int watch_timeval;		/* watch timer value */
	struct timer_list watch_timer;	/* execution watch timer */
};

/* I2C Device infomation definition Structure */
struct i2c_algo_mn_data {
	unsigned long base;		/* Register Base Address */
	void *iomap_base;		/* IOREMAP : Register Base Address */
	int irq;			/* IRQ No. */
	int irq_event;
	wait_queue_head_t wait;		/* for IRQ handler */
	int rate;			/* Default BusRate */
	spinlock_t lock;		/* lock for controller */
	unsigned int udelay;		/* usec delay */
	unsigned short wr2rd_wait_time;	/* read wait time just after write (msec) */
	struct i2c_algo_mn_exec_info exec_info;	/* execution information */
};

/* Bus monitoring definition */
#define I2C_MN_BUS_POLLING_CNT		0x10000UL

#endif /* ] I2C_MN_INTERNAL_H__INCLUDED */
