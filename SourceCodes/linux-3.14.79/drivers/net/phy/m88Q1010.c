/*
 * drivers/net/phy/m88Q1010.c
 *
 * Driver for Marvell 88Q1010 PHY
 */


#include <linux/module.h>
#include <linux/phy.h>
#include <linux/netdevice.h>
#include <linux/printk.h>

#define GPIO_PERI0_BASE 0x6C016000
#define GPIO_PERI1_BASE 0x6C056000
#define PHY_FSEL7       0x6C01613C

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

static int m88Q1010_config_intr(struct phy_device *phydev)
{
printk(KERN_ERR "m88Q1010_config_intr---------------------\n");
	return 0;
}

static int m88Q1010_ack_interrupt(struct phy_device *phydev)
{
printk(KERN_ERR "m88Q1010_ack_interrupt---------------------\n");
	return 0;
}

static int m88Q1010_phy_config_init(struct phy_device *phydev)
{
	u32 features;
	uint16_t phy_dt;

printk(KERN_ERR "----- m88Q1010_phy_config_init -----\n");
	features = (SUPPORTED_TP | SUPPORTED_MII
			| SUPPORTED_AUI);

	features |= SUPPORTED_Autoneg;
	features |= (SUPPORTED_10baseT_Half | SUPPORTED_10baseT_Full | SUPPORTED_100baseT_Half);
	features |= (SUPPORTED_100baseT_Full);

	phydev->supported = features;
	phydev->advertising = features;

	/* phy address */
	phydev->addr = 0x3;

	// extended config register access enable
	// RGMII TCLK=1 RGMII RCLK=1 = RGMII mode 2
	phy_dt  = 0x0004; /* device no */
	mdiobus_write(phydev->bus, 3, 13, phy_dt);
	phy_dt = 0x8000; /* register address */
	mdiobus_write(phydev->bus, 3, 14, phy_dt);
	phy_dt  = 0x4004; /* device no */
	mdiobus_write(phydev->bus, 3, 13, phy_dt);
	phy_dt = 0x0008; /* register data */
	mdiobus_write(phydev->bus, 3, 14, phy_dt);

	// PHY soft reset
	phy_dt  = 0x4004; /* device no */
	mdiobus_write(phydev->bus, 3, 13, phy_dt);
	phy_dt = 0x8000; /* register data */
	mdiobus_write(phydev->bus, 3, 14, phy_dt);

	return 0;
}

/*
 */
static int m88Q1010_read_status(struct phy_device *phydev)
{
	int bmcr,err;

printk(KERN_ERR "----- m88Q1010_read_status -----\n");
	/* Update the link, but return if there
	 * was an error */
	err = genphy_update_link(phydev);
	if (err)
		return err;

	/* link speed */
	bmcr = phy_read(phydev, MII_BMCR);
	if (bmcr < 0)
		return bmcr;

	if (bmcr & BMCR_SPEED1000)
		phydev->speed = SPEED_1000;
	else if (bmcr & BMCR_SPEED100)
		phydev->speed = SPEED_100;
	else
		phydev->speed = SPEED_10;

	phydev->duplex = DUPLEX_FULL; /* full duplex */
	phydev->pause = 1;
	phydev->asym_pause = 0;

	return 0;
}

int probe_gerdacdash_lite_m88Q1010(void)
{
    void __iomem *clk_regmap = NULL;
    void __iomem *rst_regmap = NULL;
    void __iomem *io_regmap = NULL;
    uint32_t rstctrl1,val32;
	int lop;

    /*
     Ethernet PHY enable initialization processing.
     Interim version.
     */

    if(!request_mem_region(GPIO_PERI0_BASE, (GPIO_PERI0_BASE + 0x0C4 + 5) - GPIO_PERI0_BASE, "PHY PERI0 CONFIG")) {
        printk(KERN_ERR  "m88Q1010 PHY PERI0_BASE region request error, aborting\n");
        return -1;
    }

    /* ------ BR_RST(RESETn),BR_ENABLE GPIO37,38 ------- */
    /* OUT ENABLE */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x084, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x00000060;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    /* DATA OUT 37=Lo, 38=Hi */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x064, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x00000040;
    val32 &= 0xFFFFFFDF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* ------ Hardware Configuration ------ */
    io_regmap = ioremap_nocache(PHY_FSEL7, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 &= 0xFFFFFF00;
    val32 |= 0x000000dd;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* PHYADDR Setting, Master/Slave Setting, Mode Setting */

#if 0
    /* GPIO56-59,61 OUT ENABLE */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x084, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x2F000000;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
#endif

    /* GPIO56-59,61 PULL UP/DOWN ON */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0A4, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x2F000000;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* GPIO56-59,61 PULL DOWN 56,57,58,59,61 */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0C4, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 &= 0xD0FFFFFF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

#if 0
    /* GPIO56,57,61=LO 58,59=LO */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x064, 4 + 1);
    val32 = ioread32(io_regmap);
//    val32 |= 0x23000000;
    val32 &= 0xD0FFFFFF;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
#endif

    for(lop = 0; lop < 10000; lop++ )
		;

    /* ----- BR_RST(RESETn) GPIO37 ------ */
    /* DATA OUT Hi */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x064, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x00000020;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);

    /* GPIO38 */
#if 0
    /* PULL UP/DOWN */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x0A4, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x00000040;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    /* OUT ENABLE */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x084, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x00000040;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
    /* DATA OUT Hi */
    io_regmap = ioremap_nocache(GPIO_PERI0_BASE + 0x064, 4 + 1);
    val32 = ioread32(io_regmap);
    val32 |= 0x00000040;
    iowrite32(val32, io_regmap);
    iounmap(io_regmap);
#endif

    release_mem_region(GPIO_PERI0_BASE, (GPIO_PERI0_BASE + 0x0C4 + 5) - GPIO_PERI0_BASE);

printk(KERN_ERR "----- M88Q1010 PHY init END -----\n");

	return 0;
}

static struct phy_driver m88Q1010_phy_driver = {
	.phy_id		= 0x002B0B31, /* OUI=0x00800f, Model#=0x0a */
	.phy_id_mask	= 0xffffffff,
	.name		= "m88Q1010",

	.features	= (PHY_BASIC_FEATURES | SUPPORTED_Pause),
	.flags		= PHY_HAS_INTERRUPT,

	/* basic functions */
	/* advertisement and resets autonego */
	.config_aneg	= genphy_config_aneg,
	.read_status	= m88Q1010_read_status,
	.config_init	= m88Q1010_phy_config_init,
	.suspend	= genphy_suspend,
	.resume		= genphy_resume,

	/* IRQ related : set interrupts en/dis */
	.ack_interrupt	= m88Q1010_ack_interrupt,
	/* get interrupts status */
	.config_intr	= m88Q1010_config_intr,

	.driver		= { 
		.owner = THIS_MODULE, 
	}
};

static int __init m88Q1010_init(void)
{
	int rc;

	// Setting of PHY control line on B0 board
	probe_gerdacdash_lite_m88Q1010();

	rc = phy_driver_register(&m88Q1010_phy_driver);

	return rc;
}

static void __exit m88Q1010_exit(void)
{
	phy_driver_unregister(&m88Q1010_phy_driver);
}

MODULE_DESCRIPTION("m88Q1010 PHY driver");
MODULE_AUTHOR("Panasonic");
MODULE_LICENSE("NOGPL");

module_init(m88Q1010_init);
module_exit(m88Q1010_exit);

static struct mdio_device_id __maybe_unused m88Q1010_tbl[] = {
	{ 0x002B0B31, 0xffffffff },
	{ 0x002B0B31, 0xffffffff },
	{ }
};

MODULE_DEVICE_TABLE(mdio, m88Q1010_tbl);
