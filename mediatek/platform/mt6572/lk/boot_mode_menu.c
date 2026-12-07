/*This file implements MTK boot mode.*/

#include <sys/types.h>
#include <stdio.h>
#include <debug.h>
#include <err.h>
#include <reg.h>
#include <video.h>

#include <platform/mt_typedefs.h>
#include <platform/boot_mode.h>
#include <platform/mt_reg_base.h>
#include <platform/mtk_key.h>

#include <target/cust_key.h>

#define MODULE_NAME "[BOOT_MENU]"
extern char g_CMDLINE [];
bool g_boot_menu = false;

#if defined(MEM_PRESERVED_MODE_ENABLE)
extern void platform_mem_preserved_config(unsigned int enable);
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)

#ifdef PROJECT_J72_Z1
static const struct {
    const char *name;
    BOOTMODE mode;
} z1_boot_menu_entries[] = {
    { "Recovery", RECOVERY_BOOT },
#ifdef MTK_FASTBOOT_SUPPORT
    { "Fastboot", FASTBOOT },
#endif
    { "Normal Boot", NORMAL_BOOT },
};

#define Z1_BOOT_MENU_ENTRY_COUNT (sizeof(z1_boot_menu_entries) / sizeof(z1_boot_menu_entries[0]))

static void z1_draw_boot_menu(unsigned int selected)
{
    unsigned int i;
    char line[32];

    video_set_cursor(video_get_rows() / 2, 0);
    video_puts("Select Boot Mode:\nUp/Down: select\nOK: confirm\n\n");
    for (i = 0; i < Z1_BOOT_MENU_ENTRY_COUNT; ++i) {
        snprintf(line, sizeof(line), "%c %s\n", i == selected ? '>' : ' ', z1_boot_menu_entries[i].name);
        video_puts(line);
    }
}

void boot_mode_menu_select(void)
{
    unsigned int selected = 0;
    bool up_was_pressed = true;
    bool down_was_pressed = true;
    bool ok_was_pressed = true;

    g_boot_menu = true;
    video_clean_screen();
    z1_draw_boot_menu(selected);

    for (;;) {
        bool up_pressed = mtk_detect_key(MT65XX_BOOT_MENU_UP_KEY);
        bool down_pressed = mtk_detect_key(MT65XX_BOOT_MENU_DOWN_KEY);
        bool ok_pressed = mtk_detect_key(MT65XX_BOOT_MENU_OK_KEY);
        unsigned int previous = selected;

        if (ok_pressed && !ok_was_pressed)
            break;
        if (up_pressed && !up_was_pressed)
            selected = (selected + Z1_BOOT_MENU_ENTRY_COUNT - 1) % Z1_BOOT_MENU_ENTRY_COUNT;
        else if (down_pressed && !down_was_pressed)
            selected = (selected + 1) % Z1_BOOT_MENU_ENTRY_COUNT;
        if (selected != previous)
            z1_draw_boot_menu(selected);

        up_was_pressed = up_pressed;
        down_was_pressed = down_pressed;
        ok_was_pressed = ok_pressed;
        mdelay(20);
    }

    g_boot_mode = z1_boot_menu_entries[selected].mode;
    video_set_cursor(video_get_rows() / 2 + 8, 0);
}
#else
void boot_mode_menu_select()
{
          int select = 0;  // 0=recovery mode, 1=fastboot.  2=normal boot 3=normal boot + ftrace
          const char* title_msg = "Select Boot Mode:\n[VOLUME_UP to select.  VOLUME_DOWN is OK.]\n\n";
          video_clean_screen();
          video_set_cursor(video_get_rows()/2, 0);
          video_printf(title_msg);
          video_printf("[Recovery    Mode]         <<==\n");
#ifdef MTK_FASTBOOT_SUPPORT
          video_printf("[Fastboot    Mode]             \n");
#endif
          video_printf("[Normal      Boot]             \n");
#ifndef USER_BUILD
          video_printf("[Normal      Boot +ftrace]     \n");
#if defined(MEM_PRESERVED_MODE_ENABLE)
          video_printf("[Normal      No mem-pre]       \n");
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)
#endif
          while(1)
          {
             if(mtk_detect_key(MT65XX_MENU_SELECT_KEY))//VOL_UP
             {
                    g_boot_menu = true;
                    switch(select) {

                        case 0:
#ifdef MTK_FASTBOOT_SUPPORT
                            select = 1;

                            video_set_cursor(video_get_rows()/2, 0);
                            video_printf(title_msg);
                            video_printf("[Recovery    Mode]             \n");
                            video_printf("[Fastboot    Mode]         <<==\n");
                            video_printf("[Normal      Boot]             \n");
#ifndef USER_BUILD
                            video_printf("[Normal      Boot +ftrace]     \n");
#if defined(MEM_PRESERVED_MODE_ENABLE)
                            video_printf("[Normal      No mem-pre]       \n");
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)
#endif
                        break;
#endif
                        case 1:
                            select = 2;

                            video_set_cursor(video_get_rows()/2, 0);
                            video_printf(title_msg);
                            video_printf("[Recovery    Mode]             \n");
#ifdef MTK_FASTBOOT_SUPPORT
                            video_printf("[Fastboot    Mode]             \n");
#endif
                            video_printf("[Normal      Boot]         <<==\n");
#ifndef USER_BUILD
                            video_printf("[Normal      Boot +ftrace]     \n");
#if defined(MEM_PRESERVED_MODE_ENABLE)
                            video_printf("[Normal      No mem-pre]       \n");
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)
#endif
                        break;

                        case 2:
#ifdef USER_BUILD
                            select = 0;
#else
                            select = 3;
#endif

                            video_set_cursor(video_get_rows()/2, 0);
                            video_printf(title_msg);
#ifdef USER_BUILD
                            video_printf("[Recovery    Mode]         <<==\n");
#ifdef MTK_FASTBOOT_SUPPORT
                            video_printf("[Fastboot    Mode]             \n");
#endif
                            video_printf("[Normal      Boot]             \n");
#else
                            video_printf("[Recovery    Mode]             \n");
#ifdef MTK_FASTBOOT_SUPPORT
                            video_printf("[Fastboot    Mode]             \n");
#endif
                            video_printf("[Normal      Boot]             \n");
                            video_printf("[Normal      Boot +ftrace] <<==\n");
#if defined(MEM_PRESERVED_MODE_ENABLE)
                            video_printf("[Normal      No mem-pre]       \n");
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)
#endif
                        break;

#ifndef USER_BUILD
                        case 3:
#if defined(MEM_PRESERVED_MODE_ENABLE)
                            select = 4;
#else
                            select = 0;
#endif
                            video_set_cursor(video_get_rows()/2, 0);
                            video_printf(title_msg);
#if defined(MEM_PRESERVED_MODE_ENABLE)
                            video_printf("[Recovery    Mode]             \n");
#else
                            video_printf("[Recovery    Mode]         <<==\n");
#endif
#ifdef MTK_FASTBOOT_SUPPORT
                            video_printf("[Fastboot    Mode]             \n");
#endif
                            video_printf("[Normal      Boot]             \n");
                            video_printf("[Normal      Boot +ftrace]     \n");
#if defined(MEM_PRESERVED_MODE_ENABLE)
                            video_printf("[Normal      No mem-pre]   <<==\n");
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)
                        break;

#if defined(MEM_PRESERVED_MODE_ENABLE)
                        case 4:
                            select = 0;
                            video_set_cursor(video_get_rows()/2, 0);
                            video_printf(title_msg);
                            video_printf("[Recovery    Mode]         <<==\n");
#ifdef MTK_FASTBOOT_SUPPORT
                            video_printf("[Fastboot    Mode]             \n");
#endif
                            video_printf("[Normal      Boot]             \n");
                            video_printf("[Normal      Boot +ftrace]     \n");
                            video_printf("[Normal      No mem-pre]       \n");
                        break;
#endif  //#if defined(MEM_PRESERVED_MODE_ENABLE)
#endif  //#ifndef USER_BUILD
                        default:
                        break;
                    }
                    dprintf(0,  "[VOL_UP]Key Detect, current select:%d\n", select);
                    mdelay(300);
             }
             else if(mtk_detect_key(MT65XX_MENU_OK_KEY))//VOL_DOWN,
             {
                 //use for OK
                 break;
             }
             else
             {
                //pass
             }
          }
          if(select == 0)
          {
               g_boot_mode = RECOVERY_BOOT;
          }
          else if(select == 1)
          {
                g_boot_mode = FASTBOOT;
          }
          else if(select == 2)
          {
                g_boot_mode = NORMAL_BOOT;
          }
          else if(select == 3)
          {
                sprintf(g_CMDLINE, "%s trace_buf_size=11m boot_time_ftrace", g_CMDLINE);
                g_boot_mode = NORMAL_BOOT;
          }
#if defined(MEM_PRESERVED_MODE_ENABLE)
          else if(select == 4)
          {
                dprintf(0, "No memory preserved mode, current select:%d\n", select);
                //enable mem-preserved mode.
                platform_mem_preserved_config(0);
                g_boot_mode = NORMAL_BOOT;
          }
#endif //#if defined(MEM_PRESERVED_MODE_ENABLE)
          else{
                //pass
          }

          video_set_cursor(video_get_rows()/2 +8, 0);
          return;
}
#endif

BOOL boot_menu_key_trigger(void)
{
#if 1
	//wait
    ulong begin = get_timer(0);
    printf("\n%s Check  boot menu\n",MODULE_NAME);
    printf("%s Wait 50ms for special keys\n",MODULE_NAME);

    //let some case of recovery mode pass.
    if(unshield_recovery_detection())
    {
        return TRUE;
    }

    while(get_timer(begin)<50)
    {
		if(mtk_detect_key(MT65XX_BOOT_MENU_KEY))
		{
                           mtk_wdt_disable();
                           boot_mode_menu_select();
                           mtk_wdt_init();
                           return TRUE;
		}
    }
#endif
     return FALSE;
}

BOOL boot_menu_detection(void)
{
    return boot_menu_key_trigger();
}


int unshield_recovery_detection(void)
{
    //because recovery_check_command_trigger's BOOL is different from the BOOL in this file.
    //so use code like this type.
    return recovery_check_command_trigger()? TRUE:FALSE;
}

