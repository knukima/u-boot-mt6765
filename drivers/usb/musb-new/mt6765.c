// SPDX-License-Identifier: GPL-2.0
/*
 * MediaTek MT6765 / MT6762 "glue layer"
 *
 * Based on the MediaTek MT85xx U-Boot glue and the Linux MediaTek
 * MUSB glue layer (drivers/usb/musb/mediatek.c).
 *
 * This file is part of the Inventra Controller Driver for Linux.
 */

#include <clk.h>
#include <dm.h>
#include <generic-phy.h>
#include <mapmem.h>
#include <dm/device_compat.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/printk.h>
#include <linux/usb/musb.h>
#include <usb.h>
#include <asm/io.h>
#include "linux-compat.h"
#include "musb_core.h"
#include "musb_gadget.h"
#include "musb_uboot.h"

/*
 * MediaTek controller data toggle registers.  These live in the
 * "USB 2.0 function" register window and are not part of the generic
 * Mentor register set, hence the local definitions.
 */
#define MUSB_RXTOG		0x80
#define MUSB_RXTOGEN		0x82
#define MUSB_TXTOG		0x84
#define MUSB_TXTOGEN		0x86
#define MTK_TOGGLE_EN		0xffff

/* MediaTek wrapper interrupt status/mask registers */
#define USB_L1INTS		0xa0
#define USB_L1INTM		0xa4
#define TX_INT_STATUS		BIT(0)
#define RX_INT_STATUS		BIT(1)
#define USBCOM_INT_STATUS	BIT(2)

/*
 * TOPCKGEN clock gates/muxes.  MT6765 has no U-Boot clock driver, so
 * the handful of gates needed by USB are programmed directly.
 */
#define TOPCKGEN_BASE		0x10000000
#define TOPCKGEN_CLK_CFG_5	0x90
#define TOPCKGEN_CLK_CFG_5_SET	0x94
#define TOPCKGEN_CLK_CFG_5_CLR	0x98
#define TOPCKGEN_CLK_CFG_UPD	0x004
#define TOPCKGEN_USB20_48M_EN	0x104

/* CLK_CFG_5: usb_top_sel (mux bit 16, width 1, gate bit 23, upd bit 22) */
#define USB_TOP_SEL_MUX_SHIFT	16
#define USB_TOP_SEL_GATE_SHIFT	23
#define USB_TOP_SEL_UPD_SHIFT	22
/* usb_top_sel parent 1 == univpll3_d4 */
#define USB_TOP_SEL_PARENT_UNIVPLL3_D4	1

/* TOP1 gate: usb20_48m_en is bit 8 of 0x104 (active high) */
#define USB20_48M_EN_SHIFT	8

/* INFRACFG clock gates */
#define INFRACFG_BASE		0x10001000
#define INFRACFG_ICUSB_CLR	0x84
#define ICUSB_GATE_SHIFT	8

struct mt6765_musb_glue {
	struct musb_host_data mdata;
	struct device dev;
	struct phy phy;
	void __iomem *topckgen;
	void __iomem *infracfg;
	bool phy_on;
};

#define to_mt6765_musb_glue(d)	container_of(d, struct mt6765_musb_glue, dev)

static void mt6765_musb_clocks_enable(struct mt6765_musb_glue *glue)
{
	/*
	 * Select univpll3_d4 as the USB controller clock and un-gate it.
	 * The mux gate is active low: writing 1 to the clear register
	 * clears the gate bit (enable) and the mux bit, then the set
	 * register is used to program the mux to parent 1.
	 */
	writel(BIT(USB_TOP_SEL_MUX_SHIFT) | BIT(USB_TOP_SEL_GATE_SHIFT),
	       glue->topckgen + TOPCKGEN_CLK_CFG_5_CLR);
	writel(USB_TOP_SEL_PARENT_UNIVPLL3_D4 << USB_TOP_SEL_MUX_SHIFT,
	       glue->topckgen + TOPCKGEN_CLK_CFG_5_SET);
	writel(BIT(USB_TOP_SEL_UPD_SHIFT),
	       glue->topckgen + TOPCKGEN_CLK_CFG_UPD);

	/* Enable the 48 MHz reference clock feeding the USB2 PHY */
	setbits_le32(glue->topckgen + TOPCKGEN_USB20_48M_EN,
		     BIT(USB20_48M_EN_SHIFT));

	/* Enable the ICUSB AXI bus clock (clear the gate) */
	writel(BIT(ICUSB_GATE_SHIFT), glue->infracfg + INFRACFG_ICUSB_CLR);

	udelay(100);
}

static irqreturn_t mt6765_musb_interrupt(int irq, void *__hci)
{
	struct musb *musb = __hci;
	irqreturn_t retval = IRQ_NONE;
	u8 int_usb;
	u16 int_tx, int_rx;

	if (!musb)
		return IRQ_NONE;

	/*
	 * This UDC is polled, so there is no IRQ line to gate the
	 * interrupt sources for us.  In particular MUSB_INTRUSB keeps
	 * reporting SOF even though it is masked in INTRUSBE; without
	 * honouring the enable registers the poll loop would spin on
	 * every (micro)frame and starve the bulk endpoints.
	 */
	int_usb = musb_readb(musb->mregs, MUSB_INTRUSB) &
		  musb_readb(musb->mregs, MUSB_INTRUSBE);
	int_tx = musb_readw(musb->mregs, MUSB_INTRTX) &
		 musb_readw(musb->mregs, MUSB_INTRTXE);
	int_rx = musb_readw(musb->mregs, MUSB_INTRRX) &
		 musb_readw(musb->mregs, MUSB_INTRRXE);

	if (!int_usb && !int_tx && !int_rx)
		return IRQ_NONE;

	/* read and flush interrupts */
	musb->int_usb = int_usb;
	if (int_usb)
		musb_writeb(musb->mregs, MUSB_INTRUSB, int_usb);

	musb->int_tx = int_tx;
	if (int_tx)
		musb_writew(musb->mregs, MUSB_INTRTX, int_tx);

	musb->int_rx = int_rx;
	if (int_rx)
		musb_writew(musb->mregs, MUSB_INTRRX, int_rx);

	retval = musb_interrupt(musb);

	return retval;
}

static int mt6765_musb_init(struct musb *musb)
{
	struct mt6765_musb_glue *glue = to_mt6765_musb_glue(musb->controller);
	int ret;

	mt6765_musb_clocks_enable(glue);

	ret = generic_phy_init(&glue->phy);
	if (ret) {
		dev_err(musb->controller, "failed to init USB PHY: %d\n", ret);
		return ret;
	}

	/* Enable TX/RX data toggle tracking in the MediaTek wrapper */
	musb_writew(musb->mregs, MUSB_TXTOGEN, MTK_TOGGLE_EN);
	musb_writew(musb->mregs, MUSB_RXTOGEN, MTK_TOGGLE_EN);

	/* Unmask the wrapper interrupt sources (used by polling too) */
	musb_writel(musb->mregs, USB_L1INTM,
		    TX_INT_STATUS | RX_INT_STATUS | USBCOM_INT_STATUS);

	musb->isr = mt6765_musb_interrupt;

	return 0;
}

static int mt6765_musb_exit(struct musb *musb)
{
	struct mt6765_musb_glue *glue = to_mt6765_musb_glue(musb->controller);

	if (glue->phy_on) {
		generic_phy_power_off(&glue->phy);
		glue->phy_on = false;
	}

	return generic_phy_exit(&glue->phy);
}

static int mt6765_musb_enable(struct musb *musb)
{
	struct mt6765_musb_glue *glue = to_mt6765_musb_glue(musb->controller);
	int ret;

	if (glue->phy_on)
		return 0;

	ret = generic_phy_power_on(&glue->phy);
	if (ret) {
		dev_err(musb->controller, "failed to power on USB PHY: %d\n",
			ret);
		return ret;
	}

	ret = generic_phy_set_mode(&glue->phy, PHY_MODE_USB_DEVICE, 0);
	if (ret) {
		dev_err(musb->controller, "failed to set USB device mode: %d\n",
			ret);
		generic_phy_power_off(&glue->phy);
		return ret;
	}

	glue->phy_on = true;

	return 0;
}

static void mt6765_musb_disable(struct musb *musb)
{
	struct mt6765_musb_glue *glue = to_mt6765_musb_glue(musb->controller);

	if (!glue->phy_on)
		return;

	generic_phy_power_off(&glue->phy);
	glue->phy_on = false;
}

static const struct musb_platform_ops mt6765_musb_ops = {
	.init		= mt6765_musb_init,
	.exit		= mt6765_musb_exit,
	.enable		= mt6765_musb_enable,
	.disable	= mt6765_musb_disable,
};

/* MT6765 OTG supports up to 7 endpoints (plus EP0) */
#define MT6765_MUSB_MAX_EP_NUM	8
#define MT6765_MUSB_RAM_BITS	11

static struct musb_fifo_cfg mt6765_musb_mode_cfg[] = {
	MUSB_EP_FIFO_SINGLE(1, FIFO_TX, 512),
	MUSB_EP_FIFO_SINGLE(1, FIFO_RX, 512),
	MUSB_EP_FIFO_SINGLE(2, FIFO_TX, 512),
	MUSB_EP_FIFO_SINGLE(2, FIFO_RX, 512),
	MUSB_EP_FIFO_SINGLE(3, FIFO_TX, 512),
	MUSB_EP_FIFO_SINGLE(3, FIFO_RX, 512),
	MUSB_EP_FIFO_SINGLE(4, FIFO_TX, 512),
	MUSB_EP_FIFO_SINGLE(4, FIFO_RX, 512),
	MUSB_EP_FIFO_SINGLE(5, FIFO_TX, 512),
	MUSB_EP_FIFO_SINGLE(5, FIFO_RX, 512),
	MUSB_EP_FIFO_SINGLE(6, FIFO_TX, 1024),
	MUSB_EP_FIFO_SINGLE(6, FIFO_RX, 1024),
	MUSB_EP_FIFO_SINGLE(7, FIFO_TX, 512),
	MUSB_EP_FIFO_SINGLE(7, FIFO_RX, 64),
};

static struct musb_hdrc_config mt6765_musb_config = {
	.fifo_cfg	= mt6765_musb_mode_cfg,
	.fifo_cfg_size	= ARRAY_SIZE(mt6765_musb_mode_cfg),
	.multipoint	= true,
	.dyn_fifo	= true,
	.num_eps	= MT6765_MUSB_MAX_EP_NUM,
	.ram_bits	= MT6765_MUSB_RAM_BITS,
};

static int mt6765_musb_probe(struct udevice *dev)
{
	struct mt6765_musb_glue *glue = dev_get_priv(dev);
	struct musb_host_data *host = &glue->mdata;
	struct musb_hdrc_platform_data pdata;
	void *base = dev_read_addr_ptr(dev);
	int ret;

	if (!base)
		return -EINVAL;

	glue->topckgen = map_sysmem(TOPCKGEN_BASE, 0x1000);
	glue->infracfg = map_sysmem(INFRACFG_BASE, 0x1000);
	if (!glue->topckgen || !glue->infracfg)
		return -ENOMEM;

	ret = generic_phy_get_by_name(dev, "usb", &glue->phy);
	if (ret) {
		dev_err(dev, "failed to get USB PHY: %d\n", ret);
		return ret;
	}

	memset(&pdata, 0, sizeof(pdata));
	pdata.power = 250;
	pdata.platform_ops = &mt6765_musb_ops;
	pdata.config = &mt6765_musb_config;
	pdata.mode = MUSB_PERIPHERAL;

	host->host = musb_init_controller(&pdata, &glue->dev, base);
	if (!host->host)
		return -EIO;

	ret = usb_add_gadget_udc((struct device *)dev, &host->host->g);
	if (ret) {
		dev_err(dev, "failed to add USB gadget UDC: %d\n", ret);
		musb_stop(host->host);
		free(host->host);
		host->host = NULL;
		return ret;
	}

	printf("MediaTek MT6765 MUSB (Peripheral)\n");

	return 0;
}

static int mt6765_musb_remove(struct udevice *dev)
{
	struct mt6765_musb_glue *glue = dev_get_priv(dev);
	struct musb_host_data *host = &glue->mdata;

	if (!host->host)
		return 0;

	usb_del_gadget_udc(&host->host->g);
	musb_stop(host->host);
	free(host->host);
	host->host = NULL;

	return 0;
}

static int mt6765_musb_gadget_handle_interrupts(struct udevice *dev)
{
	struct mt6765_musb_glue *glue = dev_get_priv(dev);

	if (glue->mdata.host)
		glue->mdata.host->isr(0, glue->mdata.host);

	return 0;
}

static const struct usb_gadget_generic_ops mt6765_musb_gadget_ops = {
	.handle_interrupts	= mt6765_musb_gadget_handle_interrupts,
};

static const struct udevice_id mt6765_musb_ids[] = {
	{ .compatible = "mediatek,mt6765-musb" },
	{ }
};

U_BOOT_DRIVER(mt6765_musb) = {
	.name		= "mt6765-musb",
	.id		= UCLASS_USB_GADGET_GENERIC,
	.of_match	= mt6765_musb_ids,
	.probe		= mt6765_musb_probe,
	.remove		= mt6765_musb_remove,
	.ops		= &mt6765_musb_gadget_ops,
	.plat_auto	= sizeof(struct usb_plat),
	.priv_auto	= sizeof(struct mt6765_musb_glue),
};
