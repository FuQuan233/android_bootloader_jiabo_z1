#ifndef __CUST_KEY_H__
#define __CUST_KEY_H__

/* MT6572 keypad hardware codes have a row stride of nine. */
#define MT65XX_RECOVERY_KEY   36       /* Follow-along: row 4, column 0 */
#define MT_CAMERA_KEY         38       /* Repeat: row 4, column 2 (Fastboot) */
#define MT65XX_BOOT_MENU_KEY  MT65XX_RECOVERY_KEY
#define MT65XX_BOOT_MENU_UP_KEY   28  /* Row 3, column 1 */
#define MT65XX_BOOT_MENU_DOWN_KEY 37  /* Row 4, column 1 */
#define MT65XX_BOOT_MENU_OK_KEY   19  /* Row 2, column 1 */
#define MT65XX_MENU_OK_KEY    MT_CAMERA_KEY
#define MT65XX_FACTORY_KEY    72
#define MT65XX_META_KEY       72

#endif
