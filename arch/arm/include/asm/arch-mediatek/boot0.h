// SPDX-License-Identifier: GPL-2.0+
// Copyright (c) 2026 knukima <knukima@proton.me>

#if defined(CONFIG_TARGET_MT6765) && !defined(CONFIG_XPL_BUILD)

	.word	0xe59f0034
	.word	0xe3a01422
	.word	0xe5801000
	.word	0xe59fd02c
	.word	0xe59f002c
	.word	0xe59f102c
	.word	0xe3a02000
	.word	0xe3a03000
	.word	0xe3a04001
	.word	0xe3a05000
	.word	0xe3a06000
	.word	0xe3a07000
	.word	0xe1600070
	.word	0xe320f003
	.word	0xeafffffd

	.word	0x10007000
	.word	0x4800f000
	.word	0x82000115	// MTK_SIP_KERNEL_BOOT64
	.word	CONFIG_TEXT_BASE + 0x10000	// aarch64 reset entry

	.space	0xffe0 - (. - _start), 0
#else
	b	reset
#endif
