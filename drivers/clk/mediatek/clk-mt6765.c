// SPDX-License-Identifier: GPL-2.0
// Copyright (c) 2026 knukima <knukima@proton.me>

#include <dm.h>
#include <asm/io.h>
#include <dt-bindings/clock/mt6765-clk.h>

#include "clk-mtk.h"

enum {
	CLK_PAD_CLK26M,
};

static const ulong ext_clock_rates[] = {
	[CLK_PAD_CLK26M] = 26 * MHZ,
};

#define FIXED_CLK0(_id, _rate)						\
	FIXED_CLK(_id, CLK_PAD_CLK26M, CLK_PARENT_EXT, _rate)

static const struct mtk_fixed_clk top_fixed_clks[] = {
	FIXED_CLK0(CLK_TOP_CLK26M, 26000000),
	FIXED_CLK0(CLK_TOP_UNIVPLL3_D4, 104000000),
};

static const struct mtk_parent usb_top_parents[] = {
	TOP_PARENT(CLK_TOP_CLK26M),
	TOP_PARENT(CLK_TOP_UNIVPLL3_D4),
};

static const struct mtk_composite top_muxes[] = {
    MUX_CLR_SET_UPD_FLAGS(CLK_TOP_MUX_USB_TOP, usb_top_parents,
		      0x90, 0x94, 0x98, 16, 1, 23,
		      0x004, 22, CLK_MUX_SETCLR_UPD),
};

static const struct mtk_gate_regs top1_cg_regs = {
	.sta_ofs = 0x104,
};

static const struct mtk_gate top_gates[] = {
	/* active-high enable bit in a plain register, no set/clr pair */
	GATE_FLAGS(CLK_TOP_USB20_48M_EN, CLK_TOP_CLK26M, &top1_cg_regs, 8,
		   CLK_GATE_NO_SETCLR_INV | CLK_PARENT_TOPCKGEN),
};

static const struct mtk_clk_tree mt6765_topckgen_clk_tree = {
	.ext_clk_rates = ext_clock_rates,
	.num_ext_clks = ARRAY_SIZE(ext_clock_rates),
	.muxes_offs = CLK_TOP_MUX_USB_TOP,
	.gates_offs = CLK_TOP_USB20_48M_EN,
	.fclks = top_fixed_clks,
	.muxes = top_muxes,
	.gates = top_gates,
	.num_fclks = ARRAY_SIZE(top_fixed_clks),
	.num_muxes = ARRAY_SIZE(top_muxes),
	.num_gates = ARRAY_SIZE(top_gates),
	.type = MTK_CLK_TREE_TOPCKGEN,
};

static const struct mtk_gate_regs infra0_cg_regs = {
	.set_ofs = 0x80,
	.clr_ofs = 0x84,
	.sta_ofs = 0x90,
};

#define GATE_INFRA0(_id, _parent, _shift) {			\
		.id = _id,					\
		.parent = _parent,				\
		.regs = &infra0_cg_regs,			\
		.shift = _shift,				\
		.flags = CLK_GATE_SETCLR | CLK_PARENT_TOPCKGEN,	\
	}

static const struct mtk_gate infra_clks[] = {
	GATE_INFRA0(CLK_INFRA_ICUSB, CLK_TOP_CLK26M, 8),
};

MTK_GATE_CLK_TREE(ext_clock_rates, mt6765_infracfg_tree, infra_clks);

static const struct udevice_id mt6765_clk_compat[] = {
	{
		.compatible = "mediatek,mt6765-topckgen",
		.data = (ulong)&mt6765_topckgen_clk_tree,
	},
	{
		.compatible = "mediatek,mt6765-infracfg",
		.data = (ulong)&mt6765_infracfg_tree,
	},
	{ }
};

U_BOOT_DRIVER(mt6765_clk) = {
	.name = "mt6765-clk",
	.id = UCLASS_CLK,
	.of_match = mt6765_clk_compat,
	.probe = mtk_clk_probe,
	.priv_auto = sizeof(struct mtk_clk_priv),
	.ops = &mtk_clk_ops,
	.flags = DM_FLAG_PRE_RELOC,
};
