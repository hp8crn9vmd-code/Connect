/*
 * l2ca-regs.h: L2CA specification
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.
 */
#ifndef CACHE_MN_L2_H_
#define CACHE_MN_L2_H_

#define	L2C_DEF(type, offs)	(((type) << 16U) | (offs))

/* L2C Register 0 */
#define L2CID	        	L2C_DEF(0U, 0x0100U)	/* ID */
#define L2CID_REVISION		0x0000007fU	/* revision */

#define L2CINFO			L2C_DEF(0U, 0x0104U)	/* information */

/* L2C Register 1 */
#define L2CC			L2C_DEF(1U, 0x0000U)	/* control */
#define L2CC_ON			0x00000001U	/* on */
#define L2CC_EX			0x00002000U	/* exclusive cache */
#define L2CC_WA			0x00010000U	/* write allocate for WB */
#define L2CC_PRD		0x00020000U	/* hardware prefecth */
#define L2CC_WTG		0x00040000U	/* write gathering for WT */
#define L2CC_ACT		0x00080000U	/* ID separate active way */
#define L2CC_ACT_UNIFIED	0x00000000U	/* - ID unified */
#define L2CC_ACT_SEPARATE	0x00080000U	/* - ID separate */
#define L2CC_BST		0x00100000U	/* burst read for UCWG */
#define L2CC_UG			0x00200000U	/* write gathering for UCWG */
#define L2CC_CPPRD		0x02000000U	/* hardware prefetch for SCP */
#define L2CC_CPBST		0x10000000U	/* burst read for SCP */

#define L2CC_MASK		0xffffffffU
#define L2CC_SETTING		L2CC_ON

#define L2CLPDAWCR		L2C_DEF(1U, 0x0030U)	/* active way data LP */
#define L2CLPIAWCR		L2C_DEF(1U, 0x0034U)	/* active way inst LP */
#define L2CDAWCR(n)		(L2C_DEF(1U, 0x0c00U) + (n) * 4U)	/* active way data */
#define L2CIAWCR(n)		(L2C_DEF(1U, 0x1400U) + (n) * 4U)	/* active way inst */

#define L2CSCPAWCR		L2C_DEF(1U, 0x0c80U)	/* SCP active way control */
#define L2CLCKW			L2C_DEF(1U, 0x0008U)	/* Lock way control */

/* L2C Register 2 */
#define L2COSYNC		L2C_DEF(2U, 0x0240U)	/* CO sync */
#define L2COSYNC_CM		0x00000001U	/* execute sync data */

#define L2COPE			L2C_DEF(2U, 0x0244U)	/* CO primitive entry */
#define L2COPE_CM		0x0000000fU	/* cache command */
#define L2COPE_CM_INV		0x00000000U	/* - invalidate */
#define L2COPE_CM_WB		0x00000001U	/* - write back */
#define L2COPE_CM_WBINV		0x00000002U	/* - write back & invalidate */
#define L2COPE_CM_SYNC		0x00000008U	/* - sync */
#define L2COPE_CM_FLSH_PFBUF	0x00000009U	/* - flush pref buff */
#define L2COPE_SL		0x00000060U	/* subline mode */
#define L2COPE_ENTRY		0x07ffff80U	/* entry for cache operation */
#define L2COPE_WAY		0xf8000060U	/* way for cache operation */

#define L2COQM			L2C_DEF(2U, 0x0248U)	/* CO que mode */
#define L2COQM_CM		0x00000007U	/* cache command */
#define L2COQM_CM_INV		0x00000000U	/* - invalidate */
#define L2COQM_CM_WB		0x00000001U	/* - write back */
#define L2COQM_CM_WBINV		0x00000002U	/* - write back & invalidate */
#define L2COQM_CM_PF_L2C	0x00000003U	/* - prefecth to L2C */
#define L2COQM_CM_PF_PFBUF	0x00000004U	/* - prefecth to prefetch buff */
#define L2COQM_CM_TOUCH		0x00000005U	/* - touch */
#define L2COQM_CM_TOUCH_ZERO	0x00000006U	/* - touch zero */
#define L2COQM_CM_TOUCH_DIRTY	0x00000007U	/* - touch dirty */
#define L2COQM_CW		0x00004000U	/* notification mode */
#define L2COQM_CW_FLAG		0x00000000U	/* - flag */
#define L2COQM_CW_FLAG_INT	0x00004000U	/* - flag & interrupt */
#define L2COQM_CE		0x00008000U	/* notification enable */
#define L2COQM_S		0x00060000U	/* specification mode */
#define L2COQM_S_ADDRESS	0x00000000U	/* - address (range/line) */
#define L2COQM_S_ALL		0x00020000U	/* - all */
#define L2COQM_S_WAY		0x00040000U	/* - way */
#define L2COQM_TID		0x00600000U	/* destination */
#define L2COQM_TID_DAWCR	0x00000000U	/* - LRU/data active way (when CM=3,5,6,7) */
#define L2COQM_TID_IAWCR	0x00200000U	/* - LRU/inst active way (when CM=3,5,6,7) */
#define L2COQM_TID_WAY		0x00400000U	/* - specified way (when CM=3,5,6,7) */
#define L2COQM_TID_DPFBUF	0x00000000U	/* - data pref buff (when CM=4) */
#define L2COQM_TID_IPFBUF	0x00200000U	/* - inst pref buff (when CM=4) */

#define L2COQAD			L2C_DEF(2U, 0x024cU)	/* CO que addresss */

#define L2COQSZ			L2C_DEF(2U, 0x0250U)	/* CO que size */
#define L2COQSZ_SIZE		0x003fffffU	/* size */

#define L2COQMASK		L2C_DEF(2U, 0x0254U)	/* CO que mask */

#define L2COQWN			L2C_DEF(2U, 0x0258U)	/* CO que way num */

#define L2COPPQSEF		L2C_DEF(2U, 0x025cU)	/* CO que set flag PP */
#define L2COPPQSEF_OE		0x00000001U	/* failure except for que full */
#define L2COPPQSEF_FE		0x00000002U	/* failure for que full */
#define L2COPPQSEF_QN		0x00000300U	/* number of set queue */

#define L2COLPQS		L2C_DEF(2U, 0x0260U)	/* CO que status LP */
#define L2COLPQS_QST		0x00000001U	/* que status flag */
#define L2COLPQS_EST		0x00000002U	/* que error flag */
#define L2COLPQS_EF		0x00000004U	/* complete flag */

#define L2COQCEARM		L2C_DEF(2U, 0x0280U)	/* CO que cmd complete flag */

#define L2COQCSARM		L2C_DEF(2U, 0x02a0U)	/* CO que cmd status */

#define L2COQS(n)		L2C_DEF(2U, 0x02c0U + (n) * 4U)	/* CO que status */
#define L2COQS_QST		0x00000001U
#define L2COQS_EST		0x00000002U
#define L2COQS_EF		0x00000004U

#endif /* CACHE_MN_L2_H_ */
