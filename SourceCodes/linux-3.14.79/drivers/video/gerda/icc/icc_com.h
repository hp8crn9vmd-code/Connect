/* Copyright (C) 2015-2018 Panasonic Semiconductor Solutions Co., Ltd. */

#ifndef _icc_com_h
#define _icc_com_h

/*------------------*/
/* ISC define		*/
/*------------------*/
/* destination system ID */
#define ICC_ISC_SYS_ID_CPU0		( 0 )


/* ISC CH No. */
typedef enum _EICC_ISCCH {
	EICC_ISCCH_SYS_INT1_LtoI	= (28 | (2 <<28)),
} EICC_ISCCH;

/* Function ID of ISC using software interrupt (system) */
#define	EICC_INT_SYS_ID_LFB		(0x01)

#endif /* _icc_com_h */
