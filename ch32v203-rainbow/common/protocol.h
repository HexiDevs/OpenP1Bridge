#ifndef CH32V203_RAINBOW_PROTOCOL_H
#define CH32V203_RAINBOW_PROTOCOL_H

/*
 * Shared layout between the USB bootloader, the app and the host tool.
 *
 * The bootloader lives in the first 16 KiB of flash.  The last 256-byte
 * page of that region (0x08003F00) is reserved for a tiny metadata page,
 * so the bootloader code itself may only grow to 0x3F00.
 *
 * App region: 0x08004000 .. end of flash.
 * The app is linked at the alias address 0x00004000.
 */

#define BL_APP_BASE       0x00004000u
#define BL_APP_BASE_PHYS  0x08004000u

/* Override with -DBL_APP_MAX=... for smaller parts (e.g. 0x4000 on 32K). */
#ifndef BL_APP_MAX
#define BL_APP_MAX        0x0000C000u   /* 48 KiB on a 64 KiB part */
#endif

#define BL_META_ADDR      0x08003F00u
#define BL_META_MAGIC     0x41505031u   /* "APP1" */
#define BL_BOOT_MAGIC     0xB007u       /* app asks for bootloader */
#define BL_APP_BOOT_MAGIC 0xA007u       /* bootloader asks for a clean app reset */
#define BL_PAGE_SIZE      256u
#define BL_PAGE_COUNT     (BL_APP_MAX / BL_PAGE_SIZE)

/* How long the bootloader waits for a host after a normal reset. */
#define BL_BOOT_WINDOW_MS 1000

#endif
