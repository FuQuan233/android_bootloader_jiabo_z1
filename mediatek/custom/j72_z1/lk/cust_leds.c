#include <cust_leds.h>
#include <mt_pwm.h>

/* Factory LED GPIOs and PWM configuration from LK at file offset 0x3ac60. */
static struct cust_mt65xx_led leds[MT65XX_LED_TYPE_TOTAL] = {
	{ "red",               MT65XX_LED_MODE_GPIO, 141, { 0 } },
	{ "green",             MT65XX_LED_MODE_GPIO, 144, { 0 } },
	{ "blue",              MT65XX_LED_MODE_GPIO, 136, { 0 } },
	{ "jogball-backlight", MT65XX_LED_MODE_NONE,  -1, { 0 } },
	{ "keyboard-backlight", MT65XX_LED_MODE_NONE, -1, { 0 } },
	{ "button-backlight",  MT65XX_LED_MODE_NONE,  -1, { 0 } },
	{ "lcd-backlight",     MT65XX_LED_MODE_PWM, PWM2, { 1, 1 } },
};

struct cust_mt65xx_led *get_cust_led_list(void)
{
	return leds;
}
