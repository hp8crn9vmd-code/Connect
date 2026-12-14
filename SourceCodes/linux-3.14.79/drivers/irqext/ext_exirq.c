/***************************************************************************
File Name   : ext_exirq.c
Description : Extend External Interrupt Handrer
Remark      :
Date        : 2017/06/19
Copyright   : Panasonic Semiconductor Solutions Co.,Ltd. 2017
***************************************************************************/

/****************************************************************************/
/*	Include																	*/
/****************************************************************************/
#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/io.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/errno.h>

#include	"ext_exirq.h"

/****************************************************************************/
/*	Define																	*/
/****************************************************************************/
/* Extend External Interrupt Enable/Disable */
#define		EXT_EXIRQ_DISABLE	(0)												/* Extend External Interrupt Disable */
#define		EXT_EXIRQ_ENABLE	(1)												/* Extend External Interrupt Enable */

/****************************************************************************/
/*	Variables (static)														*/
/****************************************************************************/
static void (*vEXT_EXIRQ_CbFunc[EXT_EXIRQ_PERI_NUM][EXT_EXIRQ_NUM])(void) = {NULL};	/* Callback Function of Extend External Interrupt */

unsigned long extirq_p0_base = 0;
unsigned long extirq_p1_base = 0;

/****************************************************************************/
/*	Function Prototype														*/
/****************************************************************************/
int	ext_irq_init( void );											/* Initialize Extend External Interruption */
int	request_ext_irq( EXT_EXIRQ_SETUP *pstpara );					/* Request Extend External Interruption */
int	enable_ext_irq( unsigned char ucIrqNo, unsigned char ucSelPeri );				/* Enable Extend External Interruption */
int	disable_ext_irq( unsigned char ucIrqNo, unsigned char ucSelPeri );				/* Disable Extend External Interruption */

static irqreturn_t	vEXT_EXIRQ_ISR_PERI0(int irq, void *dev_id);						/* Service Routine of Extend External Interrupt (PERI0) */
static irqreturn_t	vEXT_EXIRQ_ISR_PERI1(int irq, void *dev_id);						/* Service Routine of Extend External Interrupt (PERI1) */

/* Static Function */
static void	vEXT_EXIRQ_SetCallbackFunc( void (*CallbackFunc)(void), unsigned char ucIrqNo, unsigned char ucSelPeri );
																				/* Set Callback Function of Extend External Interrupt */
static void vEXT_EXIRQ_ClearIrq( unsigned char ucIrqNo, unsigned char ucSelPeri );				/* Clear Extend External Interrupt Factor */
static void vEXT_EXIRQ_Set_IE_Reg(unsigned char ucIrqNo,unsigned char ucSelPeri,unsigned char ucMode );	/* Set GPIO32_IE Register to Enable or Disable */
static void vEXT_EXIRQ_SetIrqEdge(unsigned char ucIrqNo,unsigned char ucSelPeri,unsigned char ucEdge );	/* Set GPIO32POSNEG Register to Positive Edge or Negative Edge */


/***************************************************************************
FUNCTION	: ext_irq_init
DESCRIPTION	: Initialize Extend External Interruption
INPUT		: pstpara : Extend External Interrupt Setting
OUTPUT		:
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
int	ext_irq_init( void )
{
	int ret = 0;

	/* GPIO PERI0 Register Mapping */
	if( !extirq_p0_base ){
		extirq_p0_base = (unsigned long)ioremap_nocache(__GPIO_P0_BASE, 0x1000);
		if (!extirq_p0_base){
			printk("ext_irq_init: ioremap_nocache PERI0 error:%d\n", ret);
			return -EFAULT;
		}
	}
	/* GPIO PERI1 Register Mapping */
	if( !extirq_p1_base ){
		extirq_p1_base = (unsigned long)ioremap_nocache(__GPIO_P1_BASE, 0x1000);
		if (!extirq_p1_base){
			printk("ext_irq_init: ioremap_nocache PERI1 error:%d\n", ret);
			iounmap((void *)extirq_p0_base);
			return -EFAULT;
		}
	}

	/* Extention IRQ enable */
	ret = request_irq(INT_ID_EXT_EXIRQ_PERI0, vEXT_EXIRQ_ISR_PERI0, 0,
		  "Extention IRQ PERI0 request intr", NULL);
	if (ret < 0) {
		printk("ext_irq_init: request_irq PERI0 error:%d\n", ret);
		iounmap((void *)extirq_p0_base);
		iounmap((void *)extirq_p1_base);
		return -EINTR;
	}

	ret = request_irq(INT_ID_EXT_EXIRQ_PERI1, vEXT_EXIRQ_ISR_PERI1, 0,
		  "Extention IRQ PERI1 request intr", NULL);
	if (ret < 0) {
		printk("ext_irq_init: request_irq PERI1 error:%d\n", ret);
		iounmap((void *)extirq_p0_base);
		iounmap((void *)extirq_p1_base);
		return -EINTR;
	}
	
	return 0;

}

/***************************************************************************
FUNCTION	: request_ext_irq
DESCRIPTION	: request Extend External Interruption
INPUT		: pstpara : Extend External Interrupt Setting
OUTPUT		:
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
int	request_ext_irq( EXT_EXIRQ_SETUP *pstpara )
{
	int		ret = 0;
	unsigned char	ucIrqNo;
	unsigned char	ucEdge;
	unsigned char 	ucSelPeri;
	void	(*CallbackFunc)(void);
	unsigned char	ucIRQS_NO;
	
	ucIrqNo		= pstpara->ucIrqNo;
	ucEdge		= pstpara->ucEdge;
	ucSelPeri	= pstpara->ucPeri;
	CallbackFunc= pstpara->CallbackFunc;

	if( (ucIrqNo >= EXT_EXIRQ_NUM) ||
	(!((ucEdge == EXT_EXIRQ_NEG_EDGE) || (ucEdge == EXT_EXIRQ_POS_EDGE))) ||
	(ucSelPeri >= EXT_EXIRQ_PERI_NUM ) ||
	(CallbackFunc == NULL)){
		ret = -EINVAL;														/* Abnormal Parameter */
	}
	else {
		/* Get IRQS Number */
		if( ucSelPeri == EXT_EXIRQ_PERI0 ){										/* PERI0 */
			ucIRQS_NO = INT_ID_EXT_EXIRQ_PERI0;
		}
		else {																	/* PERI1 */
			ucIRQS_NO = INT_ID_EXT_EXIRQ_PERI1;
		}
		disable_irq(ucIRQS_NO);										/* Disable Extend External Interruption All */
		
		vEXT_EXIRQ_Set_IE_Reg( ucIrqNo, ucSelPeri, EXT_EXIRQ_DISABLE );			/* Disable Extend External Interrupt for ucIrqNo */
		vEXT_EXIRQ_ClearIrq( ucIrqNo, ucSelPeri );								/* Clear Extend External Interrupt for ucIrqNo */
		vEXT_EXIRQ_SetIrqEdge( ucIrqNo, ucSelPeri, ucEdge );					/* Set Interrupt Edge for ucIrqNo */
		vEXT_EXIRQ_SetCallbackFunc( CallbackFunc, ucIrqNo, ucSelPeri );			/* Set Callback Function of Extend External Interrupt */
		vEXT_EXIRQ_Set_IE_Reg( ucIrqNo, ucSelPeri, EXT_EXIRQ_ENABLE );			/* Ensable Extend External Interrupt for ucIrqNo */

		enable_irq(ucIRQS_NO);										/* Disable Extend External Interruption All */
	}

	return(ret);
}

/***************************************************************************
FUNCTION	: enable_ext_irq
DESCRIPTION	: Enable Extend External Interruption
INPUT		: unsigned char ucIrqNo		: Select Extend External Interrupt Number (0-31)
			: unsigned char ucSelPeri 	: Select Peripheral (PERI0 or PERI1)
OUTPUT		:
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
int	enable_ext_irq( unsigned char ucIrqNo, unsigned char ucSelPeri )
{
	int		ret = 0;
	unsigned char	ucIRQS_NO;

	if((ucIrqNo >= EXT_EXIRQ_NUM) || (ucSelPeri >= EXT_EXIRQ_PERI_NUM )){
		ret = -EINVAL;														/* Abnormal Parameter */
	}
	else {
		/* Get IRQS Number */
		if( ucSelPeri == EXT_EXIRQ_PERI0 ){										/* PERI0 */
			ucIRQS_NO = INT_ID_EXT_EXIRQ_PERI0;
		}
		else {																	/* PERI1 */
			ucIRQS_NO = INT_ID_EXT_EXIRQ_PERI1;
		}
		disable_irq(ucIRQS_NO);													/* Disable Extend External Interruption All */
		vEXT_EXIRQ_Set_IE_Reg( ucIrqNo, ucSelPeri, EXT_EXIRQ_ENABLE );			/* Enable Extend External Interrupt for ucIrqNo */
		enable_irq(ucIRQS_NO);												/* Enable Extend External Interruption All */
	}

	return(ret);
}

/***************************************************************************
FUNCTION	: disable_ext_irq
DESCRIPTION	: Disable Extend External Interruption
INPUT		: unsigned char ucIrqNo		: Select Extend External Interrupt Number (0-31)
			: unsigned char ucSelPeri 	: Select Peripheral (PERI0 or PERI1)
OUTPUT		:
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
int	disable_ext_irq( unsigned char ucIrqNo, unsigned char ucSelPeri )
{
	int		ret = 0;
	unsigned char	ucIRQS_NO;

	if((ucIrqNo >= EXT_EXIRQ_NUM) || (ucSelPeri >= EXT_EXIRQ_PERI_NUM )){
		ret = -EINVAL;														/* Abnormal Parameter */
	}
	else {
		/* Get IRQS Number */
		if( ucSelPeri == EXT_EXIRQ_PERI0 ){										/* PERI0 */
			ucIRQS_NO = INT_ID_EXT_EXIRQ_PERI0;
		}
		else {																	/* PERI1 */
			ucIRQS_NO = INT_ID_EXT_EXIRQ_PERI1;
		}
		disable_irq(ucIRQS_NO);													/* Disable Extend External Interruption All */
		vEXT_EXIRQ_Set_IE_Reg( ucIrqNo, ucSelPeri, EXT_EXIRQ_DISABLE );			/* Disable Extend External Interrupt for ucIrqNo */
		enable_irq(ucIRQS_NO);													/* Enable Extend External Interruption All */
	}

	return(ret);
}

/***************************************************************************
FUNCTION	: vEXT_EXIRQ_ISR_PERI0
DESCRIPTION	: Service Routine of Extend External Interrupt (PERI0)
INPUT		: None
OUTPUT		: None
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
static irqreturn_t	vEXT_EXIRQ_ISR_PERI0(int irq, void *dev_id)
{
	unsigned char	i;
	unsigned long	bmsk;
	unsigned long	ulGPIO32_ID_tmp;													/* Read Buffer of GPIO32_ID Register */
	
	for(i=EXT_EXIRQ_0 ; i<EXT_EXIRQ_NUM ; i++ ){
		ulGPIO32_ID_tmp = __INL(GPIO32_ID);										/* Read GPIO32 Register */
		bmsk = (unsigned long)(0x00000001UL << i);										/* Set Mask bit */
		if((ulGPIO32_ID_tmp & bmsk) == 0 ){
			;																	/* No Interrupt */
		} else {
			__OUTL( bmsk, GPIO32_IR);											/* Claer Interrupt for Number i */
			if( vEXT_EXIRQ_CbFunc[EXT_EXIRQ_PERI0][i] != NULL ){				/* If Callback Function is valid */
				vEXT_EXIRQ_CbFunc[EXT_EXIRQ_PERI0][i]();				/* Call Callback Function */
			}
		}
	}

	return IRQ_HANDLED;
}

/***************************************************************************
FUNCTION	: vEXT_EXIRQ_ISR_PERI1
DESCRIPTION	: Service Routine of Extend External Interrupt (PERI1)
INPUT		: None
OUTPUT		: None
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
static irqreturn_t	vEXT_EXIRQ_ISR_PERI1(int irq, void *dev_id)
{
	unsigned char	i;
	unsigned long	bmsk;
	unsigned long	ulGPIO32_ID_tmp;													/* Read Buffer of GPIO32_ID Register */
	
	for(i=EXT_EXIRQ_0 ; i<EXT_EXIRQ_NUM ; i++ ){
		ulGPIO32_ID_tmp = __INL(GPIO32_ID_P1);									/* Read GPIO32 Register */
		bmsk = (unsigned long)(0x00000001UL << i);										/* Set Mask bit */
		if((ulGPIO32_ID_tmp & bmsk) == 0 ){
			;																	/* No Interrupt */
		} else {
			__OUTL( bmsk, GPIO32_IR_P1);										/* Claer Interrupt for Number i */
			if( vEXT_EXIRQ_CbFunc[EXT_EXIRQ_PERI1][i] != NULL ){				/* If Callback Function is valid */
				vEXT_EXIRQ_CbFunc[EXT_EXIRQ_PERI1][i]();						/* Call Callback Function */
			}
		}
	}
	
	return IRQ_HANDLED;
}

/* Static Function */
/***************************************************************************
FUNCTION	: vEXT_EXIRQ_SetCallbackFunc
DESCRIPTION	: Set Callback Function of Extend External Interrupt
INPUT		: void (*CallbackFunc)(void)	: Callback Function of Extend External Interrupt
			: unsigned char ucIrqNo		: Select Extend External Interrupt Number (0-31)
			: unsigned char ucSelPeri 	: Select Peripheral (PERI0 or PERI1)
OUTPUT		: None
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
static void	vEXT_EXIRQ_SetCallbackFunc( void (*CallbackFunc)(void), unsigned char ucIrqNo, unsigned char ucSelPeri )
{
	vEXT_EXIRQ_CbFunc[ucSelPeri][ucIrqNo] = CallbackFunc;						/* Set Callbakc Function */
}

/***************************************************************************
FUNCTION	: vEXT_EXIRQ_ClearIrq
DESCRIPTION	: Clear Extend External Interrupt Factor
INPUT		: unsigned char ucIrqNo		: Select Extend External Interrupt Number (0-31)
			: unsigned char ucSelPeri 	: Select Peripheral (PERI0 or PERI1)
OUTPUT		: None
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
static void vEXT_EXIRQ_ClearIrq( unsigned char ucIrqNo, unsigned char ucSelPeri )
{
	unsigned long	bmsk = 0UL;
	unsigned long	ulGPIO32_ID_tmp;													/* Read Buffer of GPIO32_ID Register */

	if( ucIrqNo < EXT_EXIRQ_NUM ){
		bmsk = (unsigned long)(0x00000001UL << ucIrqNo);								/* Set Mask bit */
	}

	if( ucSelPeri == EXT_EXIRQ_PERI0 ){											/* PERI0 */
		ulGPIO32_ID_tmp = __INL(GPIO32_ID);										/* Read GPIO32 Register */
		if((ulGPIO32_ID_tmp & bmsk) != 0 ){
			__OUTL( bmsk, GPIO32_IR);											/* Claer Interrupt for Number ucIrqNo */
		}
	}
	else if( ucSelPeri == EXT_EXIRQ_PERI1 ){									/* PERI1 */
		ulGPIO32_ID_tmp = __INL(GPIO32_ID_P1);									/* Read GPIO32 Register */
		if((ulGPIO32_ID_tmp & bmsk) != 0 ){
			__OUTL( bmsk, GPIO32_IR_P1);										/* Claer Interrupt for Number ucIrqNo */
		}
	}
	else {																		/* Abnormal Parameter */
		;
	}
}

/***************************************************************************
FUNCTION	: vEXT_EXIRQ_Set_IE_Reg
DESCRIPTION	: Set GPIO32_IE Register to Enable or Disable
INPUT		: unsigned char ucIrqNo		: Select Extend External Interrupt Number (0-31)
			: unsigned char ucSelPeri 	: Select Peripheral (PERI0 or PERI1)
			: unsigned char	ucMode		: Select Interrupt Enalbe or Disable
OUTPUT		: None
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
static void vEXT_EXIRQ_Set_IE_Reg(unsigned char ucIrqNo,unsigned char ucSelPeri,unsigned char ucMode )
{
	unsigned long	bmsk = 0UL;
	unsigned long	tmp32;
	
	if( ucIrqNo < EXT_EXIRQ_NUM ){
		bmsk = (unsigned long)(0x00000001UL << ucIrqNo);								/* Set Mask bit */
	}

	if( ucSelPeri == EXT_EXIRQ_PERI0 ){											/* PERI0 */
		if( ucMode == EXT_EXIRQ_ENABLE ){										/* Interrupt Enable */
			tmp32 = __INL(GPIO32_IE);
			tmp32 = ( tmp32 | bmsk );
			__OUTL( tmp32, GPIO32_IE);											/* Set GPIO32_IE Register */
		}
		else if( ucMode == EXT_EXIRQ_DISABLE ){									/* Interrupt Disable */
			tmp32 = __INL(GPIO32_IE);
			tmp32 = ( tmp32 & ~bmsk );
			__OUTL( tmp32, GPIO32_IE);											/* Set GPIO32_IE Register */
		}
		else {																	/* Abnormal Parameter */
			;
		}
	}
	else if( ucSelPeri == EXT_EXIRQ_PERI1 ){									/* PERI1 */
		if( ucMode == EXT_EXIRQ_ENABLE ){										/* Interrupt Enable */
			tmp32 = __INL(GPIO32_IE_P1);
			tmp32 = ( tmp32 | bmsk );
			__OUTL( tmp32, GPIO32_IE_P1);										/* Set GPIO32_IE Register */
		}
		else if( ucMode == EXT_EXIRQ_DISABLE ){									/* Interrupt Disable */
			tmp32 = __INL(GPIO32_IE_P1);
			tmp32 = ( tmp32 & ~bmsk );
			__OUTL( tmp32, GPIO32_IE_P1);										/* Set GPIO32_IE Register */
		}
		else {																	/* Abnormal Parameter */
			;
		}
	}
	else {																		/* Abnormal Parameter */
		;
	}
}

/***************************************************************************
FUNCTION	: vEXT_EXIRQ_SetIrqEdge
DESCRIPTION	: Set GPIO32POSNEG Register to Positive Edge or Negative Edge
INPUT		: unsigned char ucIrqNo		: Select Extend External Interrupt Number (0-31)
			: unsigned char ucSelPeri 	: Select Peripheral (PERI0 or PERI1)
			: unsigned char	ucEdge		: Select Interrupt Edge (Positive or Negagive)
OUTPUT		: None
UPDATE		:
DATE		: 2017/06/19
***************************************************************************/
static void vEXT_EXIRQ_SetIrqEdge(unsigned char ucIrqNo,unsigned char ucSelPeri,unsigned char ucEdge )
{
	unsigned long	bmsk = 0UL;
	unsigned long	tmp32;
	
	if( ucIrqNo < EXT_EXIRQ_NUM ){
		bmsk = (unsigned long)(0x00000001UL << ucIrqNo);								/* Set Mask bit */
	}

	if( ucSelPeri == EXT_EXIRQ_PERI0 ){											/* PERI0 */
		if( ucEdge == EXT_EXIRQ_NEG_EDGE ){										/* Negative Edge */
			tmp32 = __INL(GPIO32POSNEG);
			tmp32 = ( tmp32 | bmsk );
			__OUTL( tmp32, GPIO32POSNEG);										/* Set GPIO32POSNEG Register */
		}
		else if( ucEdge == EXT_EXIRQ_POS_EDGE ){								/* Positive Edge */
			tmp32 = __INL(GPIO32POSNEG);
			tmp32 = ( tmp32 & ~bmsk );
			__OUTL( tmp32, GPIO32POSNEG);										/* Set GPIO32POSNEG Register */
		}
		else {																	/* Abnormal Parameter */
			;
		}
	}
	else if( ucSelPeri == EXT_EXIRQ_PERI1 ){									/* PERI1 */
		if( ucEdge == EXT_EXIRQ_NEG_EDGE ){										/* Negative Edge */
			tmp32 = __INL(GPIO32POSNEG_P1);
			tmp32 = ( tmp32 | bmsk );
			__OUTL( tmp32, GPIO32POSNEG_P1);									/* Set GPIO32POSNEG Register */
		} 
		else if( ucEdge == EXT_EXIRQ_POS_EDGE ){								/* Positive Edge */
			tmp32 = __INL(GPIO32POSNEG_P1);
			tmp32 = ( tmp32 & ~bmsk );
			__OUTL( tmp32, GPIO32POSNEG_P1);									/* Set GPIO32POSNEG Register */
		}
		else {																	/* Abnormal Parameter */
			;
		}
	}
	else {																		/* Abnormal Parameter */
		;
	}
}

EXPORT_SYMBOL(ext_irq_init);
EXPORT_SYMBOL(request_ext_irq);
EXPORT_SYMBOL(enable_ext_irq);
EXPORT_SYMBOL(disable_ext_irq);

subsys_initcall(ext_irq_init);

