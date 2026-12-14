/*
 * rt3.h: rt3 trace log related definitions.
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

#ifndef	_RT3_H_
#define	_RT3_H_

#include <linux/compiler.h>
#ifndef __ASSEMBLY__
#include <linux/irqflags.h>
#include <linux/hardirq.h>
#include <linux/sched.h>
#include <linux/io.h>
#endif

#ifdef CONFIG_RT3_TRACE

#define RT3_TRACE_BUFF_SIZE_IN_WORD \
	((CONFIG_RT3_TRACE_BUFF_SIZE * 1024) / sizeof(u32))

#define RT3_TRACE_DISABLE			0x00000010
#define RT3_TRACE_ENABLE			0x00000011
#define RT3_TRACE_USERLOG			0x00000012
#define RT3_TRACE_USERLOG_EXT		0x00000022
#define RT3_SYS_TRACE_RT3INFO		0x00000017
#define RT3_SYS_TRACE_GETISR		0x00000019
#define RT3_SYS_TRACE_GETBUF		0x00000018
#define RT3_SYS_TRACE_GETNAME		0x00000021
#define RT3_SYS_TRACE_INIT			0x00000023
#define RT3_SYS_TRACE_GETPRI		0x00000024


#define RT3_EVE_DISPATCH			0x87000000
#define RT3_EVE_IRQ_ENTRY			0x01000000
#define RT3_EVE_IRQ_EXIT			0x81000000

#ifdef CONFIG_RT3_LOG_ISR
#define RT3_EVE_ISR_ENTRY			0x02000000
#define RT3_EVE_ISR_EXIT			0x82000000
#endif

#define RT3_EVE_LOG_ENABLE			0x0b000000
#define RT3_EVE_LOG_DISABLE			0x9b000000
#define RT3_EVE_USERLOG				0x09000000
#define RT3_EVE_USERLOG8_24			0x99000000
#define RT3_TRACE_SOFTIRQ_PID		0x8000	/* pseudo pid for softirq */
#define RT3_TRACE_LOCAL_TIMER		0x8004
#define RT3_TRACE_DO_IPI			0x8008
#define RT3_TIME_STAMP				100000000
#define RT3_TRACE_TIMESTAMP_SHIFT	4


#ifndef /*************************/ __ASSEMBLY__ /*************************/

typedef struct obs_fname_info {
	ulong	pid;
	char	name[32];
} OBS_FNAME_INFO;
extern u32 gerda_timer_read_rt3(void);


typedef struct	obs_tsk_info {
	u32		tid;
	u32		tskstat;
	u32		tskpri;
	u32		tskwait;
	u32		wobjid;
	u32		task;
	u32		mode;
} OBS_TSK_INFO;

typedef struct rt3_info_t {
	u32		linux_smp;
	u32		softirq_pid;
	u32		buff;
	u32		buffsize;
	u32		ptr;
	u32		ovrflw;
	u32		enabled;
	u32		timer_cycle;
} rt3_info;

typedef struct rt3_getlog_t {
	u32		ptr;
	u32		logid;
	u32		val;
	u32		ts;
	u32		val2;
} rt3_getlog;

extern u32 rt3_trace(int log_id, int info, int *exinfo);

#define _TRC_usr_log(info) \
	rt3_trace(RT3_TRACE_USERLOG, info, NULL)

#define _TRC_usr_log_ext(info1, info2) \
	rt3_trace(RT3_TRACE_USERLOG_EXT, (int)(info1), (int *)(info2))

#ifdef CONFIG_RT3_TRACE_DO_ENABLE
#define rt3_trace_is_enabled()	1	/* always enabled */
#define rt3_trace_enable()		do { } while (0)
#define rt3_trace_disable()		do { } while (0)
#define _TRC_sta_log()
#define _TRC_stp_log()
#else	/* CONFIG_RT3_TRACE_DO_ENABLE */
extern volatile int rt3_linux_trace_enabled;
#define _TRC_sta_log() \
	rt3_trace(RT3_TRACE_ENABLE, 0, NULL)

#define _TRC_stp_log() \
	rt3_trace(RT3_TRACE_DISABLE, 0, NULL)

#define rt3_trace_is_enabled()	rt3_linux_trace_enabled
#define rt3_trace_enable() \
	do { rt3_linux_trace_enabled = 1; } while (0)
#define rt3_trace_disable() \
	do { rt3_linux_trace_enabled = 0; } while (0)
#endif	/* CONFIG_RT3_TRACE_DO_ENABLE */

#ifdef CONFIG_RT3_TRACE_LOG_ON_MEM
extern u32 rt3_linux_trace_buff[];
extern volatile u32 *rt3_linux_trace_buff_ptr;
extern volatile int rt3_linux_trace_buff_ovrflw;
extern void rt3_log_event(u32 data);
#else /* CONFIG_RT3_TRACE_LOG_ON_MEM */
#define rt3_log_event(data)					\
do {													\
	*((volatile u32 *)0x60205000) = (u32)(data);		\
} while (0)
#endif /* CONFIG_RT3_TRACE_LOG_ON_MEM */

/*
 * rt3_log_xxx_event() functions must be used
 * in interrupt disabled context for the consistency of the time-stamp.
 */


/**
 * @brief rt3_time_get
 *
 * It calls the rt3 log event to implement its function.
 * @return time 16bit downcounter
 *
 * @attention
 * This function is reentrant.
 *
 */

static unsigned int rt3_time_get(void)
{
	static unsigned int time;
	time = 0x00FFFF00 & (gerda_timer_read_rt3()  << (8-RT3_TRACE_TIMESTAMP_SHIFT));
	return time;
}

/**
 * @brief rt3_log_dispatch_event
 *
 * It calls the rt3_log_dispatch_event to implement its function.
 *
 * @param  ppid   [in]  pid_t      Prev task id.
 * @param  npid   [in]  pid_t      New task id.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_dispatch_event(pid_t ppid, pid_t npid)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_DISPATCH |
		rt3_time_get());
		rt3_log_event(0xffff & ppid);
	}
	raw_local_irq_restore(flags);
}

/**
 * @brief rt3_log_irq_entry_event
 *
 * It calls the handle_IRQ to implement its function.
 *
 * @param  ims   [in]  int      Intterrupt mask level.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_irq_entry_event(int ims)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_IRQ_ENTRY |
		rt3_time_get() | (0xff & ims));
	}
	raw_local_irq_restore(flags);
}

/**
 * @brief rt3_log_irq_exit_event
 *
 * It calls the handle_IRQ to implement its function.
 *
 * @param  ims   [in]  int      Intterrupt mask level.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_irq_exit_event(int ims)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_IRQ_EXIT |
		rt3_time_get() | (0xff & ims));
	}
	raw_local_irq_restore(flags);
}

#ifdef CONFIG_RT3_LOG_ISR
/**
 * @brief rt3_log_isr_entry_event
 *
 * It calls the handle_irq_event_percpu to implement its function.
 *
 * @param  isrid_intno   [in]  int   Intterrupt mask level.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */
static inline void rt3_log_isr_entry_event(int isrid_intno)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_ISR_ENTRY |
			rt3_time_get() | 0x00);
		rt3_log_event(isrid_intno);
	}
	raw_local_irq_restore(flags);
}

/**
 * @brief rt3_log_isr_exit_event
 *
 * It calls the handle_irq_event_percpu to implement its function.
 *
 * @param  ims   [in]  int      Intterrupt mask level.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_isr_exit_event(int isrid_intno)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_ISR_EXIT |
			rt3_time_get() | 0x00);
		rt3_log_event(isrid_intno);
	}
	raw_local_irq_restore(flags);
}
#endif /* CONFIG_RT3_LOG_ISR */


#ifdef CONFIG_RT3_LOG_EXIT_TRACE_LOG
struct rt3_trace_exit_struct {
	pid_t pid;
	char comm[TASK_COMM_LEN];
	long code;
};

extern struct rt3_trace_exit_struct rt3_exit_log_table[CONFIG_RT3_LOG_EXIT_TRACE_LOG_NUM];
extern volatile int rt3_exit_log_cnt;
extern volatile int rt3_exit_log_index;

/**
 * @brief rt3_log_process_exit_event
 *
 * It calls the handle_irq_event_percpu to implement its function.
 *
 * @param  tsk   [out]  *task_struct      task contorol block.
 * @param  code   [in]  long             error code.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_process_exit_event(struct task_struct *tsk, long code)
{
	unsigned long flags;

	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_exit_log_table[rt3_exit_log_index].pid = tsk->pid;
		memcpy(rt3_exit_log_table[rt3_exit_log_index].comm, tsk->comm, TASK_COMM_LEN);
		rt3_exit_log_table[rt3_exit_log_index].code = code;

		if (rt3_exit_log_index < (CONFIG_RT3_LOG_EXIT_TRACE_LOG_NUM - 1)) {
			rt3_exit_log_index++;
		} else {
			rt3_exit_log_index = 0;
		}

		if (rt3_exit_log_cnt < (CONFIG_RT3_LOG_EXIT_TRACE_LOG_NUM))
			rt3_exit_log_cnt++;
	}
	raw_local_irq_restore(flags);

}
#endif /* CONFIG_RT3_EXIT_TRACE_LOG */

/**
 * @brief rt3_log_user_event
 *
 * It calls the _TRC_usr_log to implement its function.
 *
 * @param  info  [in]  int   logdata.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_user_event(int info)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_USERLOG |
			rt3_time_get() | (info&0xff));
	}
	raw_local_irq_restore(flags);
}

/**
 * @brief rt3_log_user8_24_event
 *
 * It calls the _TRC_usr_log_ext to implement its function.
 *
 * @param  info1  [in]  int   logdata1.
 * @param  info2  [in]  int   logdata2.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */

static inline void rt3_log_user8_24_event(int info1, int info2)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_USERLOG8_24 |
			rt3_time_get() | (0xff & info1));
		rt3_log_event(0xff & (info2 >> 24));
		rt3_log_event(0xffffff & info2);
	}
	raw_local_irq_restore(flags);
}


#ifndef CONFIG_RT3_TRACE_DO_ENABLE
/**
 * @brief rt3_log_enable_event
 *
 * It calls the rt3_log_enable_event to implement its function.
 *
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */
static inline void rt3_log_enable_event(void)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(!rt3_trace_is_enabled())) {
		rt3_trace_enable();
		rt3_log_event(RT3_EVE_LOG_ENABLE |
			rt3_time_get());
	}
	raw_local_irq_restore(flags);
}

/**
 * @brief rt3_log_enable_event
 *
 * It calls the rt3_log_disable_event to implement its function.
 *
 * @param  info1  [in]  int   logdata1.
 * @param  info2  [in]  int   logdata2.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */
static inline void rt3_log_disable_event(pid_t pid)
{
	unsigned long flags;
	raw_local_irq_save(flags);
	if (likely(rt3_trace_is_enabled())) {
		rt3_log_event(RT3_EVE_LOG_DISABLE |
			rt3_time_get());
		rt3_log_event(0xffff & pid);
		rt3_trace_disable();
	}
	raw_local_irq_restore(flags);
}
#endif /* !CONFIG_RT3_TRACE_DO_ENABLE */
/**
 * @brief rt3_trace_switch_to
 *
 * It calls the context_switch to implement its function.
 *
 * @param  prev  [in]  task_struct   prev task.
 * @param  next  [in]  task_struct   next task.
 * @return none
 *
 * @attention
 * This function is reentrant.
 *
 */
static inline void rt3_trace_switch_to(struct task_struct *prev, struct task_struct *next)
{
	rt3_log_dispatch_event(prev->pid, next->pid);
}

#endif /************************* __ASSEMBLY__ *************************/

#else /* !CONFIG_RT3_TRACE */

#ifndef /*************************/ __ASSEMBLY__ /*************************/

#define rt3_trace_is_enabled()		0	/* always disabled */
#define rt3_trace_enable()		do {} while (0)
#define rt3_trace_disable()		do {} while (0)
#define _TRC_sta_log()			do {} while (0)
#define _TRC_stp_log()			do {} while (0)
#define _TRC_usr_log(...)		do {} while (0)
#define _TRC_usr_log_ext(...)		do {} while (0)

#endif /************************* __ASSEMBLY__ *************************/

#endif /* CONFIG_RT3_TRACE */

#endif /* __RT3_H__ */
