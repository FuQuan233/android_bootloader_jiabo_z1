#include <string.h>
#include "lcm_drv.h"

#define DELAY 0xfe

struct panel_command {
	unsigned char command;
	unsigned char count;
	unsigned char data[28];
};

static LCM_UTIL_FUNCS lcm_util;

/* Factory J72_Z1 LK command table at file offset 0x396d0. */
static struct panel_command init_commands[] = {
	{ 0x11, 1, { 0x00 } },
	{ DELAY, 120 },
	{ 0x36, 2, { 0x00, 0x00 } },
	{ 0x3a, 2, { 0x00, 0x06 } },
	{ 0xb0, 2, { 0x00, 0x10 } },
	{ 0xb2, 10, { 0x00, 0x0c, 0x00, 0x0c, 0x00, 0x00, 0x00, 0x33, 0x00, 0x33 } },
	{ 0xb7, 2, { 0x00, 0x35 } },
	{ 0xbb, 2, { 0x00, 0x29 } },
	{ 0xc0, 2, { 0x00, 0x2c } },
	{ 0xc2, 2, { 0x00, 0x01 } },
	{ 0xc3, 2, { 0x00, 0x15 } },
	{ 0xc4, 2, { 0x00, 0x20 } },
	{ 0xc6, 2, { 0x00, 0x0f } },
	{ 0xd0, 4, { 0x00, 0xa4, 0x00, 0xa1 } },
	{ 0xd6, 2, { 0x00, 0xa1 } },
	{ 0xe0, 28, { 0x00, 0xd0, 0x00, 0x09, 0x00, 0x0f, 0x00, 0x09,
		       0x00, 0x09, 0x00, 0x16, 0x00, 0x35, 0x00, 0x44,
		       0x00, 0x4d, 0x00, 0x28, 0x00, 0x13, 0x00, 0x13,
		       0x00, 0x2d, 0x00, 0x30 } },
	{ 0xe1, 28, { 0x00, 0xd0, 0x00, 0x06, 0x00, 0x0c, 0x00, 0x0b,
		       0x00, 0x09, 0x00, 0x05, 0x00, 0x35, 0x00, 0x33,
		       0x00, 0x4d, 0x00, 0x3a, 0x00, 0x18, 0x00, 0x17,
		       0x00, 0x2d, 0x00, 0x2f } },
	{ 0x21, 1, { 0x00 } },
	{ 0x29, 1, { 0x00 } },
	{ 0x2c, 1, { 0x00 } },
	{ DELAY, 20 },
};

static void lcm_set_util_funcs(const LCM_UTIL_FUNCS *util)
{
	lcm_util = *util;
}

static void lcm_get_params(LCM_PARAMS *params)
{
	memset(params, 0, sizeof(*params));
	params->type = LCM_TYPE_DSI;
	params->width = 240;
	params->height = 320;
	params->dsi.mode = SYNC_EVENT_VDO_MODE;
	params->dsi.LANE_NUM = LCM_ONE_LANE;
	params->dsi.data_format.format = LCM_DSI_FORMAT_RGB666;
	params->dsi.intermediat_buffer_num = 2;
	params->dsi.PS = LCM_PACKED_PS_18BIT_RGB666;
	params->dsi.word_count = 720;
	params->dsi.packet_size = 256;
	params->dsi.vertical_sync_active = 3;
	params->dsi.vertical_backporch = 6;
	params->dsi.vertical_frontporch = 8;
	params->dsi.vertical_active_line = 320;
	params->dsi.horizontal_sync_active = 2;
	params->dsi.horizontal_backporch = 20;
	params->dsi.horizontal_frontporch = 20;
	params->dsi.horizontal_active_pixel = 240;
	params->dsi.PLL_CLOCK = 70;
}

static void lcm_init(void)
{
	unsigned int i;

	lcm_util.set_reset_pin(1);
	lcm_util.mdelay(20);
	lcm_util.set_reset_pin(0);
	lcm_util.mdelay(20);
	lcm_util.set_reset_pin(1);
	lcm_util.mdelay(120);

	for (i = 0; i < ARY_SIZE(init_commands); i++) {
		struct panel_command *entry = &init_commands[i];

		if (entry->command == DELAY)
			lcm_util.mdelay(entry->count);
		else
			lcm_util.dsi_set_cmdq_V2(entry->command, entry->count,
						  entry->data, 1);
	}
}

static void lcm_suspend(void)
{
	unsigned char zero = 0;

	lcm_util.dsi_set_cmdq_V2(0x28, 1, &zero, 1);
	lcm_util.mdelay(120);
	lcm_util.dsi_set_cmdq_V2(0x10, 1, &zero, 1);
	lcm_util.mdelay(120);
}

/* Board builds a single panel; no probe is needed to select it. */
static LCM_DRIVER st7785m_qvga_dsi_vdo_hsd = {
	.name = "st7785m_qvga_dsi_vdo_hsd",
	.set_util_funcs = lcm_set_util_funcs,
	.get_params = lcm_get_params,
	.init = lcm_init,
	.suspend = lcm_suspend,
	.resume = lcm_init,
};

LCM_DRIVER *lcm_driver_list[] = { &st7785m_qvga_dsi_vdo_hsd };
unsigned int lcm_count = ARY_SIZE(lcm_driver_list);
