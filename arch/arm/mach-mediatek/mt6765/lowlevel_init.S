// SPDX-License-Identifier: GPL-2.0+
// Copyright (c) 2026 knukima <knukima@proton.me>

#include <linux/linkage.h>

ENTRY(save_boot_params)
	/* todo: write a proper mt6765 watchdog driver (or improve the existing one).
	 * the wdt options in Kconfig don't work on this soc, so disable it by hand.
	 */
	ldr	x9, =0x10007000
	ldr	x10, =0x22000000
	str	w10, [x9]

	b	save_boot_params_ret
ENDPROC(save_boot_params)
