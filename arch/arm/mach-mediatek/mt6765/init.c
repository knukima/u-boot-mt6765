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

DECLARE_GLOBAL_DATA_PTR;

#define TOPRGU_BASE		0x10007000
#define TOPRGU_WDT_SWRST	(TOPRGU_BASE + 0x1c)
#define TOPRGU_SWRST_KEY	0x1209

#define FB_BASE		0x7ec50000
#define FB_SIZE		0x00fb0000
#define FB_END		(FB_BASE + FB_SIZE)	// 0x7fe00000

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
	writel(TOPRGU_SWRST_KEY, TOPRGU_WDT_SWRST);
	while (1)
		;
}
