// SPDX-License-Identifier: GPL-2.0+
// Copyright (c) 2026 knukima <knukima@proton.me>

#include <env.h>
#include <asm/io.h>
#include <linux/string.h>
#include <linux/types.h>

#define MTK_EFUSE_HRID0_ADDR	0x11C50140UL
#define MTK_EFUSE_HRID1_ADDR	0x11C50144UL
#define MTK_SERIAL_KEY_MT6765	0x1A6DU
#define MTK_SERIAL_MAX_LEN	19U
#define MTK_DEFAULT_SERIAL	"0123456789ABCDEF"

static inline u16 mtk_ror16(u16 val, u32 shift)
{
	shift &= 0xFU;
	if (shift == 0U)
		return val;

	return (u16)((val >> shift) | (val << (16U - shift)));
}

static void mtk_encode_serialno(u32 rid0, u32 rid1, u32 key, char *out)
{
	static const char alphabet[32] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ456789";
	u32 s[4];
	u16 w[4];
	size_t i;

	s[0] = key % 10U;
	s[1] = (key / 10U) % 10U;
	s[2] = (key / 100U) % 10U;
	s[3] = (key / 1000U) % 10U;

	w[0] = mtk_ror16((u16)(rid0 & 0xFFFFU), s[0]);
	w[1] = mtk_ror16((u16)((rid0 >> 16) & 0xFFFFU), s[1]);
	w[2] = mtk_ror16((u16)(rid1 & 0xFFFFU), s[2]);
	w[3] = mtk_ror16((u16)((rid1 >> 16) & 0xFFFFU), s[3]);

	for (i = 0; i < 4U; i++) {
		out[i * 4U + 0U] = alphabet[w[i] & 0x1FU];
		out[i * 4U + 1U] = alphabet[(w[i] >> 3) & 0x1FU];
		out[i * 4U + 2U] = alphabet[(w[i] >> 8) & 0x1FU];
		out[i * 4U + 3U] = alphabet[(w[i] >> 11) & 0x1FU];
	}
	out[16] = '\0';
}

void mtk_setup_serialno(void)
{
	char serial[MTK_SERIAL_MAX_LEN + 1];
	u32 hrid0 = readl(MTK_EFUSE_HRID0_ADDR);
	u32 hrid1 = readl(MTK_EFUSE_HRID1_ADDR);

	if (hrid0 == 0U && hrid1 == 0U) {
		const char *fallback = env_get("MTK_DEVICE_ID");

		if (!fallback || !*fallback)
			fallback = MTK_DEFAULT_SERIAL;

		strlcpy(serial, fallback, sizeof(serial));
	} else {
		mtk_encode_serialno(hrid0, hrid1, MTK_SERIAL_KEY_MT6765, serial);
	}

	env_set("serial#", serial);
}
