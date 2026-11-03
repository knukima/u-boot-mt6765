// SPDX-License-Identifier: GPL-2.0+
// Copyright (c) 2026 knukima <knukima@proton.me>

#include <config.h>
#include <init.h>
#include <asm/global_data.h>
#include <asm/io.h>

DECLARE_GLOBAL_DATA_PTR;

#define TOPRGU_BASE		0x10007000
#define TOPRGU_WDT_SWRST	(TOPRGU_BASE + 0x1c)
#define TOPRGU_SWRST_KEY	0x1209

int dram_init(void)
{
	gd->ram_base = 0x40000000;
	gd->ram_size = 0x80000000;

	return 0;
}

int board_init(void)
{
	return 0;
}

int print_cpuinfo(void)
{
	u32 midr;

	asm volatile("mrc p15, 0, %0, c0, c0, 0" : "=r" (midr));
	printf("CPU:   MediaTek MT6765 / MT6762, 8x Cortex-A53 r%up%u\n",
	       (midr >> 20) & 0xf, midr & 0xf);

	return 0;
}

void reset_cpu(void)
{
	writel(TOPRGU_SWRST_KEY, TOPRGU_WDT_SWRST);
	while (1)
		;
}
