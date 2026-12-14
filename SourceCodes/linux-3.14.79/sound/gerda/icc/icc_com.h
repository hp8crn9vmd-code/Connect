/* Copyright (C) 2015-2018 Panasonic Semiconductor Solutions Co., Ltd. */

#ifndef _icc_com_h
#define _icc_com_h

#define	CONFIG_MACH_GERDACDASH 
#if defined(CONFIG_MACH_GERDACDASH) || defined(LSI_GERDA_CD)

#ifndef	_GERDA_CD_HD
#define	_GERDA_CD_HD		/* HD */
#endif

/*-------------------------------------*/
/* Audio & Video shared memory address */
/*-------------------------------------*/
#ifdef	_GERDA_CD_HD
#define	AUDIO_BUF_MEMADR		(0x866C0000)
#define	AUDIO_BUF_MEMADR_IN		(0x8594C800)
#else	/* _GERDA_CD_HD */
#define	AUDIO_BUF_MEMADR		(0x85A00000)
#define	AUDIO_BUF_MEMADR_IN		(0x8519BC00)
#endif	/* _GERDA_CD_HD */
#define	VIDEO_FRM_MEMADR		(0x83440800)

#elif defined(_LSI_GERDA_C)
/*-------------------------------------*/
/* Audio & Video shared memory address */
/*-------------------------------------*/
#define	AUDIO_BUF_MEMADR		(0xA5A00000)
#endif	/* _LSI_GERDA_CD */


/*------------------*/
/* ISC define		*/
/*------------------*/
/* destination system ID */
#define ICC_ISC_SYS_ID_CPU0		( 0 )			/* CPU0 */


/* ISC CH No. */
typedef enum _EICC_ISCCH {
	EICC_ISCCH_AUDOUT0_LtoI = 2,		/* Audio OUT0 msg  */
	EICC_ISCCH_AUDOUT0_ItoL,			/* Audio OUT0 msg  */
	EICC_ISCCH_AUDOUT1_LtoI,			/* Audio OUT1 msg  */
	EICC_ISCCH_AUDOUT1_ItoL,			/* Audio OUT1 msg  */
	EICC_ISCCH_AUDOUT2_LtoI,			/* Audio OUT2 msg  */
	EICC_ISCCH_AUDOUT2_ItoL,			/* Audio OUT2 msg  */
	EICC_ISCCH_AUDIN0_LtoI,				/* Audio IN0 msg   */
	EICC_ISCCH_AUDIN0_ItoL,				/* Audio IN0 msg   */
	EICC_ISCCH_AUDIN1_LtoI,				/* Audio IN1 msg   */
	EICC_ISCCH_AUDIN1_ItoL,				/* Audio IN1 msg   */
#if defined(CONFIG_MACH_GERDACDASH) || defined(LSI_GERDA_CD)
	EICC_ISCCH_AUDOUT3_LtoI,			/* Audio OUT3 msg [Linux -> ITRON] */
	EICC_ISCCH_AUDOUT3_ItoL,			/* Audio OUT3 msg [ITRON -> Linux] */
	EICC_ISCCH_AUDOUT4_LtoI,			/* Audio OUT4 msg [Linux -> ITRON] */
	EICC_ISCCH_AUDOUT4_ItoL,			/* Audio OUT4 msg [ITRON -> Linux] */
	EICC_ISCCH_AUDIN2_LtoI,				/* Audio IN2 msg  [Linux -> ITRON] */
	EICC_ISCCH_AUDIN2_ItoL,				/* Audio IN2 msg  [ITRON -> Linux] */
	EICC_ISCCH_ETHCAM_LtoI,				/* EtherCAM CTRL msg  [Linux -> ITRON] */
	EICC_ISCCH_ETHCAM_ItoL,				/* EtherCAM CTRL msg  [ITRON -> Linux] */
										/* Non reserved */
#elif defined(_LSI_GERDA_C)
										/* 19 - 26 : reserved */
#endif	/* _LSI_GERDA_CD */
} EICC_ISCCH;



/* for ISC Audio memory allocate */
/* for 256MB DRAM */

#if defined(CONFIG_MACH_GERDACDASH) || defined(LSI_GERDA_CD)
/* Audio OUT size */
#define	ISCCH_AUDOUT0_SIZE		(600*1024)
#define	ISCCH_AUDOUT1_SIZE		ISCCH_AUDOUT0_SIZE
#define	ISCCH_AUDOUT2_SIZE		ISCCH_AUDOUT0_SIZE
#define	ISCCH_AUDOUT3_SIZE		ISCCH_AUDOUT0_SIZE
#define	ISCCH_AUDOUT4_SIZE		ISCCH_AUDOUT0_SIZE

/* Audio OUT addr */
#define	ISCCH_AUDOUT0_ADDR		AUDIO_BUF_MEMADR
#define	ISCCH_AUDOUT1_ADDR		(ISCCH_AUDOUT0_ADDR + ISCCH_AUDOUT0_SIZE)
#define	ISCCH_AUDOUT2_ADDR		(ISCCH_AUDOUT1_ADDR + ISCCH_AUDOUT1_SIZE)
#define	ISCCH_AUDOUT3_ADDR		(ISCCH_AUDOUT2_ADDR + ISCCH_AUDOUT2_SIZE)
#define	ISCCH_AUDOUT4_ADDR		(ISCCH_AUDOUT3_ADDR + ISCCH_AUDOUT3_SIZE)

/* Audio IN size */
#define	ISCCH_AUDIN0_SIZE		(300*1024)
#define	ISCCH_AUDIN1_SIZE		ISCCH_AUDIN0_SIZE
#define	ISCCH_AUDIN2_SIZE		ISCCH_AUDIN0_SIZE

/* Audio IN addr */
#define	ISCCH_AUDIN0_ADDR		AUDIO_BUF_MEMADR_IN
#define	ISCCH_AUDIN1_ADDR		(ISCCH_AUDIN0_ADDR + ISCCH_AUDIN0_SIZE)
#define	ISCCH_AUDIN2_ADDR		(ISCCH_AUDIN0_ADDR + ISCCH_AUDIN1_SIZE)
#elif defined(_LSI_GERDA_C)
/* Audio OUT size */
#define	ISCCH_AUDOUT0_SIZE		(1024*1024)
#define	ISCCH_AUDOUT1_SIZE		ISCCH_AUDOUT0_SIZE
#define	ISCCH_AUDOUT2_SIZE		ISCCH_AUDOUT0_SIZE

/* Audio OUT addr */
#define	ISCCH_AUDOUT0_ADDR		AUDIO_BUF_MEMADR
#define	ISCCH_AUDOUT1_ADDR		(ISCCH_AUDOUT0_ADDR + ISCCH_AUDOUT0_SIZE)
#define	ISCCH_AUDOUT2_ADDR		(ISCCH_AUDOUT1_ADDR + ISCCH_AUDOUT1_SIZE)

/* Audio IN size */
#define	ISCCH_AUDIN0_SIZE		(512*1024)
#define	ISCCH_AUDIN1_SIZE		ISCCH_AUDIN0_SIZE

/* Audio IN addr */
#define	ISCCH_AUDIN0_ADDR		(ISCCH_AUDOUT2_ADDR + ISCCH_AUDOUT2_SIZE)
#define	ISCCH_AUDIN1_ADDR		(ISCCH_AUDIN0_ADDR + ISCCH_AUDIN0_SIZE)
#endif	/* _LSI_GERDA_CD */


/* Audio codec type */
typedef enum _EICC_AUDIO_TYPE {
	EICC_AUDIO_TYPE_LPCM = 12,			/* LPCM */
} EICC_AUDIO_TYPE;

/* Audio CH num */
typedef enum _EICC_AUDIO_CH {
#if defined(CONFIG_MACH_GERDACDASH) || defined(LSI_GERDA_CD)
	EICC_AUDIO_CH_1 = 1,				/* 1 */
	EICC_AUDIO_CH_2,					/* 2 */
	EICC_AUDIO_CH_4,					/* 4 */
	EICC_AUDIO_CH_6,					/* 6 */
	EICC_AUDIO_CH_8						/* 8 */
#else /* (CONFIG_MACH_GERDACDASH) || (LSI_GERDA_CD) */
	EICC_AUDIO_CH_1 = 1,				/* 1 */
	EICC_AUDIO_CH_2						/* 2 */
#endif	/* (CONFIG_MACH_GERDACDASH) || (LSI_GERDA_CD) */
} EICC_AUDIO_CH;

/* Audio Fs */
typedef enum _EICC_AUDIO_FS {
	EICC_AUDIO_FS_192 = 0,				/* 192 */
	EICC_AUDIO_FS_176_4,				/* 176.4 */
	EICC_AUDIO_FS_96,					/* 96 */
	EICC_AUDIO_FS_88_2,					/* 88.2 */
	EICC_AUDIO_FS_48,					/* 48 */
	EICC_AUDIO_FS_44_1,					/* 44.1 */
	EICC_AUDIO_FS_32,					/* 32 */
	EICC_AUDIO_FS_24,					/* 24 */
	EICC_AUDIO_FS_22_05,				/* 22.05 */
	EICC_AUDIO_FS_16,					/* 16 */
	EICC_AUDIO_FS_12,					/* 12 */
	EICC_AUDIO_FS_11_025,				/* 11.025 */
	EICC_AUDIO_FS_8						/* 8 */
} EICC_AUDIO_FS;

/* Audio bit length */
typedef enum _EICC_AUDIO_QUANT_BIT {
	EICC_AUDIO_QUANT_BIT_8 = 0,			/* 8bit */
	EICC_AUDIO_QUANT_BIT_16,			/* 16bit */
	EICC_AUDIO_QUANT_BIT_24,			/* 24bit */
	EICC_AUDIO_QUANT_BIT_32				/* 32bit */
} EICC_AUDIO_QUANT_BIT;

/* Audio PREPARE message */
#define	EICC_AUDIO_PREPARE_ADR			(0xFFFFBBBBUL)
#define	EICC_AUDIO_PREPARE_SIZE			(0x00000000UL)

/* Audio CLEAR message */
#define	EICC_AUDIO_CLR_ADR				(0xFFFFCCCCUL)
#define	EICC_AUDIO_CLR_SIZE				(0x00000000UL)

/* Audio STOP message */
#define	EICC_AUDIO_STP_ADR				(0xFFFFDDDDUL)
#define	EICC_AUDIO_STP_SIZE				(0x00000000UL)

/* Audio EOS message */
#define	EICC_AUDIO_EOS_ADR				(0xFFFFEEEEUL)
#define	EICC_AUDIO_EOS_SIZE				(0x00000000UL)

/* Audio Input start message */
#define	EICC_AUDIO_REQIN_ADR			(0xFFFFAAAAUL)

#endif /* _icc_com_h */
