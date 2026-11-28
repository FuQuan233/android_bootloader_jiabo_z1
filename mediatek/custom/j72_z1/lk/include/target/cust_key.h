#ifndef __CUST_KEY_H__
#define __CUST_KEY_H__

/* MT6572 keypad hardware codes have a row stride of nine. */
#define MT65XX_RECOVERY_KEY    9       /* Volume up */
#define MT_CAMERA_KEY          0       /* Volume down */
#define MT65XX_BOOT_MENU_KEY  72       /* No separate boot menu key */
#define MT65XX_MENU_SELECT_KEY MT65XX_RECOVERY_KEY
#define MT65XX_MENU_OK_KEY    MT_CAMERA_KEY
#define MT65XX_FACTORY_KEY    72
#define MT65XX_META_KEY       72

#endif
