// SPDX-License-Identifier: GPL-2.0+
// Copyright (c) 2026 knukima <knukima@proton.me>

#include <config.h>
#include <env.h>
#include <init.h>
#include <asm/armv8/cpu.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <asm/system.h>
#include <dm/device.h>
#include <linux/delay.h>

DECLARE_GLOBAL_DATA_PTR;

#define TOPRGU_BASE		0x10007000UL
#define TOPRGU_WDT_MODE		(TOPRGU_BASE + 0x00)
#define TOPRGU_WDT_RESTART	(TOPRGU_BASE + 0x08)
#define TOPRGU_WDT_STATUS	(TOPRGU_BASE + 0x0c)
#define TOPRGU_WDT_SWRST	(TOPRGU_BASE + 0x14)
#define TOPRGU_REBOOT_MODE	(TOPRGU_BASE + 0x24)
#define TOPRGU_REG48		(TOPRGU_BASE + 0x48)

#define WDT_MODE_KEY		0x22000000U
#define WDT_MODE_EXRST_EN	(1U << 2)
#define WDT_MODE_IRQ_EN		(1U << 3)
#define WDT_MODE_AUTO_START	(1U << 4)
#define WDT_MODE_DUAL_EN	(1U << 6)

#define WDT_RESTART_KEY		0x1971U
#define WDT_SWRST_KEY		0x1209U

#define REBOOT_MODE_BIT13	(1U << 13)
#define REG48_BIT17		(1U << 17)
#define REG48_KEY		0x95000000U

#define FB_BASE		0x7ec50000
#define FB_SIZE		0x00fb0000
#define FB_END		(FB_BASE + FB_SIZE)	// 0x7ec50000

void mtk_setup_serialno(void);

int dram_init(void)
{
	gd->ram_base = 0x40000000;
	gd->ram_size = 0x80000000;

	return 0;
}

int dram_init_banksize(void)
{
	// bank 0: start of dram up to the framebuffer
    gd->dram[0].start = 0x40000000;
	gd->dram[0].size  = FB_BASE - 0x40000000;

	// bank 1: from the end of the framebuffer to the end of dram
	gd->dram[1].start = FB_END;
	gd->dram[1].size  = 0xc0000000 - FB_END;

	return 0;
}

int board_init(void)
{
	return 0;
}

int board_late_init(void)
{
	mtk_setup_serialno();

	if (of_machine_is_compatible("xiaomi,blossom"))
		env_set("board", "xiaomi-blossom");

	return 0;
}

int print_cpuinfo(void)
{
	u32 midr = read_midr();

	printf("CPU:   MediaTek MT6765 / MT6762, 8x Cortex-A53 r%up%u (EL%u)\n",
	       (midr >> 20) & 0xf, midr & 0xf, current_el());

	return 0;
}

void reset_cpu(void)
{
	u32 val;

	writel(WDT_RESTART_KEY, TOPRGU_WDT_RESTART);

	val = readl(TOPRGU_WDT_MODE);
	val &= ~(WDT_MODE_IRQ_EN | WDT_MODE_AUTO_START | WDT_MODE_DUAL_EN);
	val |= WDT_MODE_KEY | WDT_MODE_EXRST_EN;
	writel(val, TOPRGU_WDT_MODE);

	val = readl(TOPRGU_REBOOT_MODE);
	val |= REBOOT_MODE_BIT13;
	writel(val, TOPRGU_REBOOT_MODE);

	if (readl(TOPRGU_WDT_STATUS) == 0) {
		val = readl(TOPRGU_REG48);
		val &= ~REG48_BIT17;
		val |= REG48_KEY;
		writel(val, TOPRGU_REG48);
	}

	mdelay(100);
	writel(WDT_SWRST_KEY, TOPRGU_WDT_SWRST);

	for (;;)
		;
}
