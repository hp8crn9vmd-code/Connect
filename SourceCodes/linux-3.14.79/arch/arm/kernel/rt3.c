/*
 * rt3.c: rt3 trace log related routines.
 *
 * Copyright (C) Panasonic Corporation
 * All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version
 * 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#include <linux/string.h>
#include <linux/types.h>
#include <linux/interrupt.h>
#include <linux/irq.h>

#include <asm/irq.h>
#include <asm/uaccess.h>
#include <linux/module.h>
#include <linux/compiler.h>
#include <linux/sched.h>

#include <asm/rt3.h>

#include <linux/irq.h>

#ifndef CONFIG_RT3_TRACE_DO_ENABLE
volatile int rt3_linux_trace_enabled = 0;
#endif

#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM
u32 rt3_linux_trace_buff[RT3_TRACE_BUFF_SIZE_IN_WORD];
u32 rt3_linux_buff_size = sizeof(rt3_linux_trace_buff);
volatile u32 *rt3_linux_trace_buff_ptr = rt3_linux_trace_buff;
volatile int rt3_linux_trace_buff_ovrflw = 0;
#endif

#ifdef CONFIG_RT3_LOG_EXIT_TRACE_LOG
struct rt3_trace_exit_struct rt3_exit_log_table[CONFIG_RT3_LOG_EXIT_TRACE_LOG_NUM];
volatile int rt3_exit_log_cnt = 0;
volatile int rt3_exit_log_index = 0;

#endif /* CONFIG_RT3_EXIT_TRACE_LOG */

#define	LOGID(a)	(((u32)(a) >> 24) & 0x000000ff)
#define	STAMP(a)	(((u32)(a) >>  8) & 0x0000ffff)
#define	VALUE(a)	(((u32)(a) >>  0) & 0x000000ff)
#define	VALUE2(a)	(((u32)(a) >>  0) & 0x00ffffff)

/* for rt3ctrl */

/**
 * @brief exit_task_name_by_pid
 *
 * It calls the rt3_trace_get_tskname to implement its function.
 *
 * @param  pid  [in]  pid_t   pid.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static char *exit_task_name_by_pid(pid_t pid)
{
#ifdef CONFIG_RT3_LOG_EXIT_TRACE_LOG
	int i;
	for (i = 0; i < rt3_exit_log_cnt; i++) {
		if (rt3_exit_log_table[i].pid == pid) {
			return rt3_exit_log_table[i].comm;
		}
	}
#endif
	return NULL;
}

/**
 * @brief rt3_get_tskpri
 *
 * It calls the rt3_trace to implement its function.
 *
 * @param  exinf  [out]  OBS_TSK_INFO   task struct.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static int
rt3_get_tskpri(OBS_TSK_INFO *exinf)
{
	pid_t			pid;
	struct task_struct	*task;
	unsigned long		flags;
	int				err;
	
	err = get_user(pid, &(exinf->tid));
	if (pid == 0 || err !=0)
		return -1;

	raw_local_irq_save(flags);

	task = find_task_by_vpid(pid);
	if (task != NULL) {
		exinf->tskpri = task->rt_priority;
	} else {
		exinf->tskpri = 0;
	}

	raw_local_irq_restore(flags);
	return 0;
}

/**
 * @brief rt3_trace_get_tskname
 *
 * It calls the rt3_trace to implement its function.
 *
 * @param  exinf  [out]  OBS_TSK_INFO   task struct.
 * @return 0   success
 *         <0  failure
 * @attention
 * This function is reentrant.
 *
 */
static int
rt3_trace_get_tskname(OBS_FNAME_INFO *exinf)
{
	pid_t			pid;
	struct task_struct	*task;

	char			buf[16+1];
	int			i;
	unsigned long 		flags;
	int				err;

	err = get_user(pid, &(exinf->pid));
	if (err != 0)
		return -EFAULT;
	if (pid == 0)
		return -EINVAL;

	raw_local_irq_save(flags);

	task = find_task_by_vpid(pid);
	if (task != NULL) {
		memcpy(buf, task->comm, 16);
		for (i = 0; i < 16; i++) {
			if ((buf[i] < 0x20) || (buf[i] > 0x7e))
				break;
		}
		buf[i] = '\0';
		if (copy_to_user(exinf->name, buf, 16) != 0) {
			err = -EFAULT;
		}
	} else if (exit_task_name_by_pid(pid) != NULL) {
		memcpy(buf, exit_task_name_by_pid(pid), 16);
		for (i = 0; i < 16; i++) {
			if ((buf[i] < 0x20) || (buf[i] > 0x7e))
				break;
		}
		buf[i] = '\0';
		if (copy_to_user(exinf->name, buf, 16) != 0) {
			err = -EFAULT;
		}
	}

	raw_local_irq_restore(flags);
	return err;
}

#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM
/**
 * @brief rt3_trace_init_buffer
 *
 * It calls the rt3_trace to implement its function.
 *
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static void
rt3_trace_init_buffer(void)
{
	unsigned long flags;
	raw_local_irq_save(flags);

	rt3_linux_trace_buff_ptr	= rt3_linux_trace_buff;
	rt3_linux_trace_buff_ovrflw	= 0;

	raw_local_irq_restore(flags);
	return;
}
#endif

/**
 * @brief rt3_trace_get_rt3info
 *
 * It calls the rt3_trace to implement its function.
 *
 * @param  exinf  [in]  rt3_info   task struct.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static int
rt3_trace_get_rt3info(rt3_info *exinf)
{
	unsigned long flags;
	ulong timer_cycle = (RT3_TIME_STAMP >> RT3_TRACE_TIMESTAMP_SHIFT);
	raw_local_irq_save(flags);
	put_user(0,					&(exinf->linux_smp));
	put_user((u32)RT3_TRACE_SOFTIRQ_PID,		&(exinf->softirq_pid));
#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM
	put_user((u32)rt3_linux_trace_buff,		&(exinf->buff));
	put_user((u32)rt3_linux_buff_size,		&(exinf->buffsize));
	put_user((u32)rt3_linux_trace_buff_ptr,		&(exinf->ptr));
	put_user((u32)rt3_linux_trace_buff_ovrflw,	&(exinf->ovrflw));
#endif
#ifndef CONFIG_RT3_TRACE_DO_ENABLE
	put_user((u32)rt3_linux_trace_enabled,		&(exinf->enabled));
#else
	put_user(1,					&(exinf->enabled));
#endif
	put_user((u32)timer_cycle,			&(exinf->timer_cycle));

	raw_local_irq_restore(flags);
	return 0;
}

#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM

/**
 * @brief rt3_trace_get_buf
 *
 * It calls the rt3_trace to implement its function.
 *
 * @param  exinf  [out]  exinf  logwrite pointer.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static int
rt3_trace_get_buf(rt3_getlog *exinf)
{
	u32		*ptr, c, cprev = 0, cprev2[2] = {0, 0};
	u32		tmp;
	u32		logflame = 0;

	unsigned long flags;
	raw_local_irq_save(flags);

	get_user(tmp, &(exinf->ptr));
	ptr = (u32 *)tmp;

	if (rt3_linux_trace_buff_ovrflw == 0) {
		if (ptr == rt3_linux_trace_buff) {			/* Buffer Empty */
			put_user(0, &(exinf->ptr));			/* End of buffer */
			goto out_with_unlock;
		}
		if (ptr == 0) {						/* Set buffer top */
			ptr = (u32 *)rt3_linux_trace_buff_ptr;
		}
		while (1) {
			ptr--;
			c = *ptr;
			if (LOGID(c) != 0x00)
				break;
			cprev2[logflame++] = c;
			cprev = c;
			if (ptr == rt3_linux_trace_buff) {		/* Bottom ? */
				put_user(0, &(exinf->ptr));		/* End of buffer */
				goto out_with_unlock;
			}
		}
	} else { /* In case of rt3_linux_trace_buff_ovrflw == 1 */
		if (ptr == rt3_linux_trace_buff_ptr) {			/* Already Bottom ? */
			put_user(0, &(exinf->ptr));			/* End of buffer */
			goto out_with_unlock;
		}
		if (ptr == 0) {						/* Set buffer top */
			ptr = (u32 *)rt3_linux_trace_buff_ptr;
		}
		while (1) {
			ptr--;
			if (ptr < rt3_linux_trace_buff) {		/* Boundary of buffer */
				ptr += RT3_TRACE_BUFF_SIZE_IN_WORD;
			}
			c = *ptr;
			if (LOGID(c) != 0x00)
				break;
			cprev2[logflame++] = c;
			cprev = c;
			if (ptr == rt3_linux_trace_buff_ptr) {
				put_user(0, &(exinf->ptr));		/* End of buffer */
				goto out_with_unlock;
			}
		}
	}

	put_user((u32)ptr,           &(exinf->ptr));
	put_user((u32)LOGID(c),      &(exinf->logid));	/* 1st word  8bit logid */
	put_user((u32)STAMP(c),      &(exinf->ts));	/* 1st word 16bit tstamp */
	put_user((u32)VALUE(c),      &(exinf->val));	/* 1st word  8bit value */

	if (LOGID(c) == 0x99) {
		cprev = (cprev2[1] << 24) + cprev2[0];
		put_user((u32)cprev, &(exinf->val2));	/* 2nd word 24bit value */
	} else {
		put_user((u32)VALUE2(cprev), &(exinf->val2));	/* 2nd word 24bit value */
	}

out_with_unlock:
	raw_local_irq_restore(flags);

	return 0;
}
#endif

/**
 * @brief rt3_trace_get_isrname
 *
 * It calls the rt3_trace to implement its function.
 *
 * @param  isr       [in]  int   isr id.
 * @param  isrname   [out]  char* interrupt handler name.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */
int
rt3_trace_get_isrname(int isr, char *isrname)
{
	struct irqaction	*action;
	struct irq_desc *desc;
	char				buf[48+1], *dst;
	unsigned long		flags;
	int					i;


	buf[0]	= '\0';
	dst		= buf;

	desc = irq_to_desc(isr);
	if (desc == NULL)
		return -1;

	raw_local_irq_save(flags);

	action = desc->action;

	while (action != NULL) {
		strncpy(dst, action->name, 16);
		for (i = 0; i < 16; i++) {
			if ((dst[i] < 0x20) || (dst[i] > 0x7e))
				break;
		}
		dst  = dst + i;
		*dst = '\0';
		if ((dst - buf) > 32)
			break;

		action = action->next;
		if (action == NULL)
			break;

		strcat(dst, "->");
		dst += 2;
		if ((dst - buf) > 32)
			break;
	}

	buf[31] = '\0';
	copy_to_user(isrname, buf, 32);

	raw_local_irq_restore(flags);

	return 0;
}

/**
 * @brief rt3_trace
 *
 * It calls the rt3ctrl to implement its function.
 *
 * @param  log_id       [in]  int id;
 * @param  info         [in]  int info1
 * @param  *exinfo      [out]  int info2
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

u32 rt3_trace(int log_id, int info, int *exinfo)
{
	
	u32 err = 0;
	switch (log_id) {

#ifndef CONFIG_RT3_TRACE_DO_ENABLE
	case RT3_TRACE_DISABLE:
		rt3_log_disable_event(current->pid);
		break;

	case RT3_TRACE_ENABLE:
		rt3_log_enable_event();
		break;
#else
	case RT3_TRACE_DISABLE:
	case RT3_TRACE_ENABLE:
		err = -1;
		break;

#endif /* !CONFIG_RT3_TRACE_DO_ENABLE */
	case RT3_TRACE_USERLOG:
		rt3_log_user_event(info);
		break;

	case RT3_TRACE_USERLOG_EXT:
		rt3_log_user8_24_event(info, (int)exinfo);
		break;

	case RT3_SYS_TRACE_RT3INFO:
		err = rt3_trace_get_rt3info((rt3_info *)exinfo);
		break;

#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM
	case RT3_SYS_TRACE_GETBUF:
		err = rt3_trace_get_buf((rt3_getlog *)exinfo);
		break;

	case RT3_SYS_TRACE_INIT:
		rt3_trace_init_buffer();
		break;
#else
	case RT3_SYS_TRACE_GETBUF:
	case RT3_SYS_TRACE_INIT:
		err = -1;
		break;
#endif/* !CONFIG_RT3_TRACE_LOG_ON_MEM */
	case RT3_SYS_TRACE_GETNAME:
		err = rt3_trace_get_tskname((OBS_FNAME_INFO *)exinfo);
		break;

#ifdef CONFIG_RT3_LOG_ISR
	case RT3_SYS_TRACE_GETISR:
		err = rt3_trace_get_isrname(info, (char *)exinfo);
		break;
#else
	case RT3_SYS_TRACE_GETISR:
		err = -1;
		break;
#endif/* !CONFIG_RT3_LOG_ISR */

	case RT3_SYS_TRACE_GETPRI:
		err = rt3_get_tskpri((OBS_TSK_INFO *)exinfo);
		break;

	default:
		break;
		
	}

	return err;
}

EXPORT_SYMBOL(rt3_trace);

#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM
/**
 * @brief rt3_log_event
 *
 * It calls the rt3log to implement its function.
 *
 * @param  data       [in]  u32;
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */
void rt3_log_event(u32 data)
{
	*rt3_linux_trace_buff_ptr = data;
	if (rt3_linux_trace_buff_ptr
	    < (rt3_linux_trace_buff + RT3_TRACE_BUFF_SIZE_IN_WORD - 1)) {
		rt3_linux_trace_buff_ptr++;
	} else {
		rt3_linux_trace_buff_ovrflw = 1;
		rt3_linux_trace_buff_ptr = rt3_linux_trace_buff;
	}
}
#endif /* CONFIG_RT3_TRACE_LOG_ON_MEM */
