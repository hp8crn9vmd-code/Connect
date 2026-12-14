/***************************************************************************
File Name   : extirq.h
Description : Extend External Interrupt Header File
Remark      :
Date        : 2017/06/19
Copyright   : Panasonic Semiconductor Solutions Co.,Ltd. 2017
***************************************************************************/

#ifndef _EXTIRQ_H
#define _EXTIRQ_H

/****************************************************************************/
/*	Include																	*/
/****************************************************************************/

/****************************************************************************/
/*	Define																	*/
/****************************************************************************/
/* Extend External Interrupt Terminal Number Definition */
#define		EXT_EXIRQ_0			(0)												/* Extend External Interrupt 0  */
#define		EXT_EXIRQ_1			(1)												/* Extend External Interrupt 1  */
#define		EXT_EXIRQ_2			(2)												/* Extend External Interrupt 2  */
#define		EXT_EXIRQ_3			(3)												/* Extend External Interrupt 3  */
#define		EXT_EXIRQ_4			(4)												/* Extend External Interrupt 4  */
#define		EXT_EXIRQ_5			(5)												/* Extend External Interrupt 5  */
#define		EXT_EXIRQ_6			(6)												/* Extend External Interrupt 6  */
#define		EXT_EXIRQ_7			(7)												/* Extend External Interrupt 7  */
#define		EXT_EXIRQ_8			(8)												/* Extend External Interrupt 8  */
#define		EXT_EXIRQ_9			(9)												/* Extend External Interrupt 9  */
#define		EXT_EXIRQ_10		(10)											/* Extend External Interrupt 10 */
#define		EXT_EXIRQ_11		(11)											/* Extend External Interrupt 11 */
#define		EXT_EXIRQ_12		(12)											/* Extend External Interrupt 12 */
#define		EXT_EXIRQ_13		(13)											/* Extend External Interrupt 13 */
#define		EXT_EXIRQ_14		(14)											/* Extend External Interrupt 14 */
#define		EXT_EXIRQ_15		(15)											/* Extend External Interrupt 15 */
#define		EXT_EXIRQ_16		(16)											/* Extend External Interrupt 16 */
#define		EXT_EXIRQ_17		(17)											/* Extend External Interrupt 17 */
#define		EXT_EXIRQ_18		(18)											/* Extend External Interrupt 18 */
#define		EXT_EXIRQ_18		(18)											/* Extend External Interrupt 18 */
#define		EXT_EXIRQ_19		(19)											/* Extend External Interrupt 19 */
#define		EXT_EXIRQ_20		(20)											/* Extend External Interrupt 20 */
#define		EXT_EXIRQ_21		(21)											/* Extend External Interrupt 21 */
#define		EXT_EXIRQ_22		(22)											/* Extend External Interrupt 22 */
#define		EXT_EXIRQ_23		(23)											/* Extend External Interrupt 23 */
#define		EXT_EXIRQ_24		(24)											/* Extend External Interrupt 24 */
#define		EXT_EXIRQ_25		(25)											/* Extend External Interrupt 25 */
#define		EXT_EXIRQ_26		(26)											/* Extend External Interrupt 26 */
#define		EXT_EXIRQ_27		(27)											/* Extend External Interrupt 27 */
#define		EXT_EXIRQ_28		(28)											/* Extend External Interrupt 28 */
#define		EXT_EXIRQ_29		(29)											/* Extend External Interrupt 29 */
#define		EXT_EXIRQ_30		(30)											/* Extend External Interrupt 30 */
#define		EXT_EXIRQ_31		(31)											/* Extend External Interrupt 31 */
#define		EXT_EXIRQ_NUM		(32)											/* Number of Extend External Interrupt */

/* Peripheral Definition */
#define		EXT_EXIRQ_PERI0		(0)												/* Peripheral 0 */
#define		EXT_EXIRQ_PERI1		(1)												/* Peripheral 1 */
#define		EXT_EXIRQ_PERI_NUM	(2)												/* Number of Peripheral */

/* Edge Definition */
#define		EXT_EXIRQ_POS_EDGE	(0)												/* Extend External Interrupt Positive Edge */
#define		EXT_EXIRQ_NEG_EDGE	(1)												/* Extend External Interrupt Negative Edge */


/****************************************************************************/
/*	Structure 																*/
/****************************************************************************/
/* Extend External Interrupt Setting */
typedef	struct {
	unsigned char	ucIrqNo;															/* Extend External Interrupt Number */
	unsigned char	ucPeri;																/* Select Peripheral */
	unsigned char	ucEdge;																/* Select Interrupt Edge */
	void	(*CallbackFunc)(void);														/* Callback Function of Extend External Interrupt */
} EXT_EXIRQ_SETUP;

/****************************************************************************/
/*	Variables 																*/
/****************************************************************************/

/****************************************************************************/
/*	Function																*/
/****************************************************************************/
extern int	ext_irq_init( void );											/* Initialize Extend External Interruption */
extern int	request_ext_irq( EXT_EXIRQ_SETUP *pstpara );					/* Request Extend External Interruption */
extern int	enable_ext_irq( unsigned char ucIrqNo, unsigned char ucSelPeri );				/* Enable Extend External Interruption */
extern int	disable_ext_irq( unsigned char ucIrqNo, unsigned char ucSelPeri );				/* Disable Extend External Interruption */

#endif	/* _EXTIRQ_H */
