// SPDX-License-Identifier: GPL-2.0+
// Copyright (C) 2026 knukima <knukima@proton.me>

#include <dm.h>
#include <input.h>
#include <keyboard.h>
#include <log.h>
#include <asm/io.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/input.h>
#include <linux/string.h>
#include <power/mt6357.h>
#include <power/pmic.h>

#define KPD_BASE		0x10010000UL
#define KP_MEM1			(KPD_BASE + 0x0004)

#define GPIO_MODE11		0x100053b0UL
#define GPIO94_MODE_MASK	GENMASK(27, 24)
#define GPIO94_MODE_KPCOL1	BIT(24)
#define IOCFG_IES_SET		0x10002834UL
#define IOCFG_PUPD_CLR		0x10002858UL
#define IOCFG_R0_SET		0x10002874UL

#define KPD_COMBO_DELAY_MS	60

struct mt6765_keypad_priv {
	struct udevice *pmic;
	bool vol_up_pressed;
	bool vol_down_pressed;
	bool both_pressed;
	bool pwr_pressed;
};

static bool mt6765_keypad_power_pressed(struct mt6765_keypad_priv *priv)
{
	int val;

	if (!priv->pmic)
		return false;

	val = pmic_reg_read(priv->pmic, MT6357_TOPSTATUS);
	if (val < 0)
		return false;

	// power key is active-low on TOPSTATUS bit 1
	return !(val & MT6357_TOPSTATUS_PWRKEY_MASK);
}

static void mt6765_keypad_scan(bool *vol_up, bool *vol_down)
{
	u16 reg = readw((void *)KP_MEM1);

	*vol_up = !(reg & BIT(0));
	*vol_down = !(reg & BIT(1));
}

static void mt6765_keypad_pinmux(void)
{
	clrsetbits_le32((void *)GPIO_MODE11, GPIO94_MODE_MASK,
			GPIO94_MODE_KPCOL1);
	writel(BIT(18), (void *)IOCFG_IES_SET);	// input enable
	writel(BIT(1), (void *)IOCFG_PUPD_CLR);	// pull-up
	writel(BIT(1), (void *)IOCFG_R0_SET);	// enable resistor
}

static int mt6765_keypad_read_keys(struct input_config *input)
{
	struct mt6765_keypad_priv *priv = dev_get_priv(input->dev);
	bool vol_up, vol_down, pwr;

	mt6765_keypad_scan(&vol_up, &vol_down);
	pwr = mt6765_keypad_power_pressed(priv);

	if (pwr != priv->pwr_pressed) {
		priv->pwr_pressed = pwr;
		input_add_keycode(input, KEY_ENTER, !pwr);
	}

	if (priv->both_pressed) {
		if (!vol_up && !vol_down)
			priv->both_pressed = false;
		return 0;
	}

	if (vol_up != vol_down && !priv->vol_up_pressed &&
	    !priv->vol_down_pressed) {
		bool first_up = vol_up, first_down = vol_down;

		mdelay(KPD_COMBO_DELAY_MS);
		mt6765_keypad_scan(&vol_up, &vol_down);

		if (!vol_up && !vol_down) {
			int key = first_up ? KEY_UP : KEY_DOWN;

			input_add_keycode(input, key, false);
			input_add_keycode(input, key, true);
			return 0;
		}

		vol_up |= first_up;
		vol_down |= first_down;
	}

	if (vol_up && vol_down) {
		if (priv->vol_up_pressed)
			input_add_keycode(input, KEY_UP, true);
		if (priv->vol_down_pressed)
			input_add_keycode(input, KEY_DOWN, true);

		input_add_keycode(input, KEY_ENTER, false);
		input_add_keycode(input, KEY_ENTER, true);

		priv->vol_up_pressed = false;
		priv->vol_down_pressed = false;
		priv->both_pressed = true;
		return 0;
	}

	if (vol_up != priv->vol_up_pressed) {
		priv->vol_up_pressed = vol_up;
		input_add_keycode(input, KEY_UP, !vol_up);
	}

	if (vol_down != priv->vol_down_pressed) {
		priv->vol_down_pressed = vol_down;
		input_add_keycode(input, KEY_DOWN, !vol_down);
	}

	return 0;
}

static const struct keyboard_ops mt6765_keypad_ops = {
	// nothing to init in hardware
};

static int mt6765_keypad_probe(struct udevice *dev)
{
	struct keyboard_priv *uc_priv = dev_get_uclass_priv(dev);
	struct mt6765_keypad_priv *priv = dev_get_priv(dev);
	struct stdio_dev *sdev = &uc_priv->sdev;
	struct input_config *input = &uc_priv->input;
	int ret;

	ret = uclass_get_device(UCLASS_PMIC, 0, &priv->pmic);
	if (ret) {
		log_warning("%s: PMIC not found, power key disabled\n",
			    __func__);
		priv->pmic = NULL;
	}

	mt6765_keypad_pinmux();

	input_init(input, false);
	input_add_tables(input, false);

	input->dev = dev;
	input->read_keys = mt6765_keypad_read_keys;

	strcpy(sdev->name, "mt6765-keypad");

	ret = input_stdio_register(sdev);
	if (ret) {
		debug("%s: input_stdio_register() failed\n", __func__);
		return ret;
	}

	return 0;
}

U_BOOT_DRIVER(mt6765_keypad) = {
	.name		= "mt6765_keypad",
	.id		= UCLASS_KEYBOARD,
	.ops		= &mt6765_keypad_ops,
	.priv_auto	= sizeof(struct mt6765_keypad_priv),
	.probe		= mt6765_keypad_probe,
};

U_BOOT_DRVINFO(mt6765_keypad) = {
	.name = "mt6765_keypad"
};
