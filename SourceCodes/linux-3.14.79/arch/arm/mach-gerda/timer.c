/*
 * Panasonic SoC timer
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 *
 */

#include <linux/kernel.h>
#include <linux/bitops.h>
#include <linux/clk.h>
#include <linux/clockchips.h>
#include <linux/interrupt.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/spinlock.h>
#include <linux/sched_clock.h>

#ifdef CONFIG_RT3_TRACE
#include <asm/rt3.h>
#endif

#define TM16nMD(n)	(0x00 + (0x40 * (n)))
#define TM16nMD_CK		0x00000007U
#define TM16nMD_CK_PCLK		0x00000000U
#define TM16nMD_CK_PCLK_8	0x00000001U
#define TM16nMD_CK_UFLOW	0x00000002U
#define TM16nMD_LDE		0x00000040U
#define TM16nMD_CNE		0x00000080U
#define TM16nMD_UD		0x00000300U
#define TM16nMD_UD_UP		0x00000000U
#define TM16nMD_UD_DOWN		0x00000100U

#define TM16nMDAB(n)	(0x04 + (0x40 * (n)))
#define TM16nCA(n)	(0x08 + (0x40 * (n)))
#define TM16nCB(n)	(0x0c + (0x40 * (n)))
#define TM16nBC(n)	(0x10 + (0x40 * (n)))
#define TM16nPSCNT(n)	(0x14 + (0x40 * (n)))
#define TM16nMSK(n)	(0x20 + (0x40 * (n)))
#define TM16nMSK_CMP_B		0x00000001U
#define TM16nMSK_CMP_A		0x00000002U
#define TM16nMSK_UDFLOW		0x00000004U

#define TM16nSTS(n)	(0x24 + (0x40 * (n)))
#define TM16nCLR(n)	(0x28 + (0x40 * (n)))

static void __iomem *timer_base;

static u32 gerda_timer_read(void);
static u64 gerda_timer_sched_clock(void);
static cycle_t gerda_timer_clocksource_read(struct clocksource *c);
static void __init gerda_timer_init(struct device_node *np);

/**
 * Read Free-running timer value
 *
 * @return timer value (32-bit down count)
 */
static u32 gerda_timer_read(void)
{
	u16 upper0, upper1, lower;
	do {
		upper0 = (u16)readl((unsigned char *)timer_base + TM16nBC(1));
		lower  = (u16)readl((unsigned char *)timer_base + TM16nBC(0));
		upper1 = (u16)readl((unsigned char *)timer_base + TM16nBC(1));
	} while (upper0 != upper1);

	return ((u32)upper0 << 16) | lower;
}

/**
 * Get timer value for sched_clock
 *
 * @return  timer value (32-bit up count)
 *
 * @attention lower 32-bit of a return value is only used
 */
static u64 notrace gerda_timer_sched_clock(void)
{
	return (u64)~gerda_timer_read();
}

/**
 * Get timer value for clocksource
 *
 * @param c  clocksource struct
 * @return  timer value (32-bit up count)
 *
 * @attention lower 32-bit of a return value is only used
 */
static cycle_t gerda_timer_clocksource_read(struct clocksource *c)
{
	return (cycle_t)~gerda_timer_read();
}

#ifdef CONFIG_RT3_TRACE
/**
 * Read Free-running timer value for rt3
 *
 * @return timer value (32-bit down count)
 */
u32 gerda_timer_read_rt3(void)
{
	return gerda_timer_read();
}
#endif

/**
 * Initialize timer
 *
 * @param np  devicetree node
 */
static void __init gerda_timer_init(struct device_node *np)
{
	struct clk *clk;
	u32 t0, t1;

	timer_base = of_iomap(np, 0);
	if (timer_base == NULL)
		panic("%s: unable to map resource\n", np->name);

	clk = of_clk_get(np, 0);
	if (IS_ERR(clk))
		panic("%s: unable to get clk\n", np->name);
	clk_prepare_enable(clk);

	/* Setup timer as free-running clocksource */
	/* Initialize lower timer */
	t0 = TM16nMD_LDE | TM16nMD_CK_PCLK | TM16nMD_UD_DOWN;
	writel(t0, (unsigned char *)timer_base + TM16nMD(0));
	/* Unmask the underflow of a lower timer */
	writel(TM16nMSK_UDFLOW, (unsigned char *)timer_base + TM16nMSK(0));

	/* Initialize upper timer */
	t1 = TM16nMD_LDE | TM16nMD_CK_UFLOW | TM16nMD_UD_DOWN;
	writel(t1, (unsigned char *)timer_base + TM16nMD(1));

	/* Enable upper timer */
	t1 &= ~TM16nMD_LDE;
	t1 |= TM16nMD_CNE;
	writel(t1, (unsigned char *)timer_base + TM16nMD(1));
	/* Enable lower timer */
	t0 &= ~TM16nMD_LDE;
	t0 |= TM16nMD_CNE;
	writel(t0, (unsigned char *)timer_base + TM16nMD(0));

	clocksource_mmio_init(NULL, "gerda_clocksource",
			      clk_get_rate(clk), 300, 32,
			      gerda_timer_clocksource_read);
	sched_clock_register(gerda_timer_sched_clock, 32, clk_get_rate(clk));
}

CLOCKSOURCE_OF_DECLARE(gerda_timer, "panasonic,gerda-timer", gerda_timer_init);
