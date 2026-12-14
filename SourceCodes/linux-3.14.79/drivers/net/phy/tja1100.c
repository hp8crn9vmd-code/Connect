/*
 * drivers/net/phy/tja1100.c
 *
 * Driver for TJA1100 PHYs
 *
 *
 */


#include <linux/module.h>
#include <linux/phy.h>
#include <linux/netdevice.h>
#include <linux/printk.h>

#define EMAC_BASE0 0x6C158000
#define EMAC_BASE1 0x6C15C000
#define GPIO_PERI0_BASE 0x6C016000
#define GPIO_PERI1_BASE 0x6C056000

/* MII / MDIO ch 0, 1 pin switching (FSEL setting) */
#define PHY_GPIO_BASE 0x6c016130
#define FSEL4_ADDR 0
#define FSEL5_ADDR FSEL4_ADDR + 4
#define FSEL6_ADDR FSEL5_ADDR + 4
#define FSEL7_ADDR FSEL6_ADDR + 4
#define FSEL_END PHY_GPIO_BASE + 16

/* Clock Setting */
#define GEMCLKSEL_BASE 0x6C0110b4
#define GEMCLKSEL 0
#define CGCTRL6 GEMCLKSEL + 4

/* Reset release */
#define RSTCNT_BASE 0x6C010000
#define RSTCNT_RSTCTRL1  0x4
#define RSTCNT_RSTCTRL29 0x10c
#define RSTCNT_RSTCTRL30 0x110
#define RSTCNT_RSTCTRL34 0x120
#define RSTCNT_RSTCTRL35 0x124
#define RSTCNT_END RSTCNT_BASE + RSTCNT_RSTCTRL35 + 4


#if 1
//Š„‚èž‚Ý‹–‰ÂE•s‹–‰Â
static int tja1100_config_intr(struct phy_device *phydev)
{
printk(KERN_ERR "TJA1100 tja1100_config_intr---------------------\n");
	return 0;
}

//Š„‚èž‚Ýó‘ÔŽæ“¾
static int tja1100_ack_interrupt(struct phy_device *phydev)
{
printk(KERN_ERR "TJA1100 tja1100_ack_interrupt---------------------\n");
	return 0;
}
#endif

static int tja1100_phy_config_init(struct phy_device *phydev)
{
	u32 features;
	uint16_t phy_dt;

	int ret=0;

	features = (SUPPORTED_TP | SUPPORTED_MII
			| SUPPORTED_AUI);

	features |= SUPPORTED_Autoneg;
	features |= SUPPORTED_100baseT_Full;

	phydev->supported = features;
	phydev->advertising = features;

	// extended config register access enable
	phy_dt = mdiobus_read(phydev->bus, 0, 17);
	phy_dt |= 0x0004;
	ret = mdiobus_write(phydev->bus, 0, 17, phy_dt);
	printk("mdiobus_write ret:%x\n");

	// APO enable(normal mode)
	phy_dt = mdiobus_read(phydev->bus, 0, 18);
	phy_dt |= 0x4000;
	ret = mdiobus_write(phydev->bus, 0, 18, phy_dt);
	printk("mdiobus_write ret:%x\n");

	return 0;
}

/*
 */
static int tja1100_read_status(struct phy_device *phydev)
{
	int link_ctrl,status;

	phydev->speed = 100;
	phydev->duplex = 1; /* full duplex */
	phydev->link = 0;

	/* status register read */
	status = phy_read(phydev, 23);
	/* link up ? */
	if( status & 0x8000 ){
		phydev->link = 1;
	}else{
		phydev->link = 0;
	}

	/* extended control register: link control en/dis */
	link_ctrl = phy_read(phydev, 17);
	if (link_ctrl & 0x8000){
		/* PHY STATE */
		if( (status & 0x000F) != 4 ){
			phydev->link = 0;
		}
	}else{
		phydev->link = 0;
	}

	phydev->pause = 1;
	phydev->asym_pause = 0;

	return 0;
}

int probe_gerdacdash_tja1100(void)
{
    void __iomem *clk_regmap = NULL;
    void __iomem *rst_regmap = NULL;
    void __iomem *io_regmap = NULL;
    uint32_t rstctrl1,val32;

    /*
     Ethernet PHY enable initialization processing.
     Interim version.
     */

    // PHY CONIFG AREA ---------------------------------------------------
    if(!request_mem_region(GPIO_PERI0_BASE, (GPIO_PERI0_BASE + 0x13C + 5) - GPIO_PERI0_BASE, "PHY PERI0 CONFIG")) {
        printk(KERN_ERR  "PHY CONIFG region request4 error, aborting\n");
        return -1;
    }
    if(!request_mem_region(GPIO_PERI1_BASE + 0x064, (GPIO_PERI1_BASE + 0x088 + 1) - (GPIO_PERI1_BASE + 0x064), "PHY PERI1 CONFIG")) {
        printk(KERN_ERR  "PHY CONIFG region request5 error, aborting\n");
        return -1;
    }

#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    // CONFIG SETTING ETH0 ALL LOW
    /* GPIO56-59,61 PULL DOWN REG-ADD 59=HIGH */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0A4, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x08000000;
    val32 &= 0xD8FFFFFF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* GPIO56-59,61 OUT ENABLE */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x084, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x2F000000;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    /* GPIO56-59,61 PIN LOW CONFIG1=59=HIGH*/
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x064, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x08000000;
    val32 &= 0xD8FFFFFF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
#endif

#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    // CONFIG SETTING ETH1 ALL LOW CONFIG3
    /* GPIO42-47 PULL DOWN REG-ADD 45=PULL UP */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0A4, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x2000;
    val32 &= 0xFFFF63FD;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    /* GPIO42-47 OUT ENABLE */
    io_regmap = ioremap_nocache(GPIO_PERI1_BASE + 0x084, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x0000BC02;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    /* GPIO42-47 PIN LOW CONFIG1=45=HIGH */
    io_regmap = ioremap_nocache(GPIO_PERI1_BASE + 0x064, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x2000;
    val32 &= 0xFFFF63FD;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
#endif

    release_mem_region(GPIO_PERI0_BASE, (GPIO_PERI0_BASE + 0x13C + 5) - GPIO_PERI0_BASE);
    release_mem_region(GPIO_PERI1_BASE + 0x064, (GPIO_PERI1_BASE + 0x088 + 1) - (GPIO_PERI1_BASE + 0x064));

#ifdef CONFIG_GDC_BEFOR_REMAKE
    printk(KERN_ERR "%s entered, OLD(JUMPER) boad PHY init ----------------\n", __func__ );

    /* VBAT ACCESS FSEL 0 GPIO125,127 */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x15C , 4 + 1, "PHY VBAT FSEL")) {
        printk(KERN_ERR  "PHY VBAT region request7 error, aborting\n");
        return -1;
    }
    /* FSEL CHANGE FSEL=0 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x15C, 4 + 1);
    val32 = ioread32(io_regmap);
    /* GPIO125,127 */
    val32 &= 0x0F0FFFFF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x15C, 4 + 1);

    // GPIO FSEL AREA ---------------------------------------------------
    /* RST-EN ACCESS FSEL 0 GPIO105,106,107,109 */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x154, 4 + 1, "PHY RST-EN FSEL")) {
        printk(KERN_ERR  "PHY RST-EN region request6 error, aborting\n");
        return -1;
    }
    /* FSEL CHANGE FSEL=0 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x154, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 &= 0xFFFF0F0F;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 &= 0xFF0FF0FF;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x154, 4 + 1);

    // GPIO PULLUP ENABLE AREA ---------------------------------------------------
    /* PULLUP GPIO105-109,125,127 */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x0AC, 4 + 1, "PHY PULLUP")) {
        printk(KERN_ERR  "PHY PULLUP region request8 error, aborting\n");
        return -1;
    }
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0AC, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x20000A00;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x80002400;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x0AC, 4 + 1);

    /* ENABLE GPIO105-109,125,127 ALL PERI0  */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x8C, 4 + 1, "PHY PERI0 ENABLE")) {
        printk(KERN_ERR  "PHY PULLUP region request9 error, aborting\n");
        return -1;
    }
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x8C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x20000A00;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x80002400;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x8C, 4 + 1);


    // DATA OUT AREA ---------------------------------------------------
    /* DATA OUT GPIO105-109,125,127 ALL PERI0  */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x6C, 4 + 1, "PHY PERI0 DTOUT REGION")) {
        printk(KERN_ERR  "PHY region request10 error, aborting\n");
        return -1;
    }

    /* 2 VBAT HIGH GPIO125,127 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x6C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x20000000;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x80000000;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* 4 RST_N HIGH GPIO107,109 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x6C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x00000800;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x00002000;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* 5 EN HIGH GPIO105,106 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x6C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x00000200;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x00000400;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    release_mem_region(GPIO_PERI0_BASE + 0x6C, 4 + 1);
#else
    /* BaseBoad Refine version --------------------------------------------------*/
    printk(KERN_ERR "%s entered, ReMake boad PHY init ----------------\n", __func__ );

    /* VBAT ACCESS FSEL 0 GPIO91 DVI0R7 */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x14C , 4 + 1, "PHY VBAT FSEL")) {
        printk(KERN_ERR  "PHY VBAT region request7 error, aborting\n");
        return -1;
    }
    /* FSEL CHANGE FSEL=0 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x14C, 4 + 1);
    val32 = ioread32(io_regmap);
    /* GPIO91 DVI0R7 */
    val32 &= 0xFFFF0FFF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x14C, 4 + 1);

    // GPIO FSEL AREA ---------------------------------------------------
    /* RST-EN ACCESS FSEL 0 GPIO105,106,107,109 */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x154, 4 + 1, "PHY RST-EN FSEL")) {
        printk(KERN_ERR  "PHY RST-EN region request6 error, aborting\n");
        return -1;
    }
    /* FSEL CHANGE FSEL=0 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x154, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 &= 0xFFFF0F0F;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 &= 0xFF0FF0FF;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x154, 4 + 1);

    // GPIO PULLUP ENABLE AREA ---------------------------------------------------
    /* PULLUP GPIO105-109 */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x0A8, 8 + 1, "PHY PULLUP")) {
        printk(KERN_ERR  "PHY PULLUP region request8 error, aborting\n");
        return -1;
    }
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0AC, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x00000A00;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x00002400;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* PULLUP GPIO91 VBAT */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0A8, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x08000000;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x0A8, 8 + 1);

    /* ENABLE GPIO105-109 ALL PERI0  */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x88, 8 + 1, "PHY PERI0 ENABLE")) {
        printk(KERN_ERR  "PHY PULLUP region request9 error, aborting\n");
        return -1;
    }
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x8C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x00000A00;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x00002400;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* ENABLE VBAT GPIO91 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x88, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x08000000;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    release_mem_region(GPIO_PERI0_BASE + 0x88, 8 + 1);

    // DATA OUT AREA ---------------------------------------------------
    /* DATA OUT GPIO105-109,125,127 ALL PERI0  */
    if(!request_mem_region(GPIO_PERI0_BASE + 0x68, 8 + 1, "PHY PERI0 DTOUT REGION")) {
        printk(KERN_ERR  "PHY region request10 error, aborting\n");
        return -1;
    }

    /* 2 VBAT HIGH GPIO91 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x68, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x08000000;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* 4 RST_N HIGH GPIO107,109 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x6C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x00000800;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x00002000;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* 5 EN HIGH GPIO105,106 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x6C, 4 + 1);
    val32 = ioread32(io_regmap);
#ifdef CONFIG_TJA1100_PHY_CH0_ENABLE
    val32 |= 0x00000200;
#endif
#ifdef CONFIG_TJA1100_PHY_CH1_ENABLE
    val32 |= 0x00000400;
#endif
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    release_mem_region(GPIO_PERI0_BASE + 0x68, 8 + 1);

#endif
	return 0;
}

static struct phy_driver tja1100_phy_driver = {
	.phy_id		= 0x0180dc48, /* OUI=0x00800f, Model#=0x0a */
	.phy_id_mask	= 0xffffffff,
	.name		= "tja1100",

	.features	= (PHY_BASIC_FEATURES | SUPPORTED_Pause),
	.flags		= PHY_HAS_INTERRUPT,

	/* basic functions */
	/* advertisement and resets autonego */
	.config_aneg	= genphy_config_aneg,
	.read_status	= tja1100_read_status,
	.config_init	= tja1100_phy_config_init,
	.suspend	= genphy_suspend,
	.resume		= genphy_resume,

	/* IRQ related : set interrupts en/dis */
	.ack_interrupt	= tja1100_ack_interrupt,
	/* get interrupts status */
	.config_intr	= tja1100_config_intr,

	.driver		= { 
		.owner = THIS_MODULE, 
	}
};

static int __init tja1100_init(void)
{
	int rc;

	// Setting of PHY control line on Gerda C-Dash
	rc = probe_gerdacdash_tja1100();

	rc = phy_driver_register(&tja1100_phy_driver);

	return rc;
}

static void __exit tja1100_exit(void)
{
	phy_driver_unregister(&tja1100_phy_driver);
}

MODULE_DESCRIPTION("tja1100 PHY driver");
MODULE_AUTHOR("Panasonic");
MODULE_LICENSE("NOGPL");

module_init(tja1100_init);
module_exit(tja1100_exit);

static struct mdio_device_id __maybe_unused tja1100_tbl[] = {
	{ 0x0180dc48, 0xffffffff },
	{ 0x0180dc48, 0xffffffff },
	{ }
};

MODULE_DEVICE_TABLE(mdio, tja1100_tbl);
