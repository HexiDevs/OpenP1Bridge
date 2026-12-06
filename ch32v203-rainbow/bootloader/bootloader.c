/*
 * Tiny USB-CDC bootloader for the CH32V203.
 *
 * First flash: BOOT0=1 + WCHISPTool/wchisp (factory ROM bootloader).
 * Afterwards:  the app asks for a reboot into this bootloader through a
 *              backup register, and the host tool streams the new app over
 *              USB-C.
 *
 * Protocol (ASCII, one command per line):
 *   I                      -> "BOOT1 <app_max> <page_size>"
 *   E                      -> erase metadata + app region, "OK"
 *   W <page> <512 hex>     -> write one 256-byte page, "OK"
 *   D <length>             -> write metadata, "OK", then boot the app
 *   J                      -> boot the app
 */

#include "ch32fun.h"
#include "fsusb.h"
#include "usb_cdc.h"
#include "protocol.h"
#include "ch20x_30x_flash.h"

#include <stdio.h>
#include <string.h>

static volatile int stay_in_bootloader;
static uint32_t     page_buf[BL_PAGE_SIZE / 4];

static int app_valid(void)
{
    const uint32_t *meta = (const uint32_t *)BL_META_ADDR;

    if (meta[0] != BL_META_MAGIC) {
        return 0;
    }
    if (meta[1] < 4 || meta[1] > BL_APP_MAX) {
        return 0;
    }

    /* ch32fun's first instruction at the app base is a JAL to handle_reset. */
    uint32_t first = *(const uint32_t *)BL_APP_BASE;
    if ((first & 0x7Fu) != 0x6Fu) {
        return 0;
    }

    return 1;
}

static int boot_requested(void)
{
    RCC->APB1PCENR |= RCC_APB1Periph_PWR | RCC_APB1Periph_BKP;
    PWR->CTLR |= PWR_CTLR_DBP;

    if (BKP->DATAR1 == BL_BOOT_MAGIC) {
        BKP->DATAR1 = 0;
        return 1;
    }

    return 0;
}

static int app_boot_requested(void)
{
    RCC->APB1PCENR |= RCC_APB1Periph_PWR | RCC_APB1Periph_BKP;
    PWR->CTLR |= PWR_CTLR_DBP;

    if (BKP->DATAR2 == BL_APP_BOOT_MAGIC) {
        BKP->DATAR2 = 0;
        return 1;
    }

    return 0;
}

/* Direct jump, used only on the early boot path where USB was never set up. */
static void jump_to_app(void)
{
    if (!app_valid()) {
        return;
    }

    __disable_irq();

    void (*app)(void) = (void (*)(void))BL_APP_BASE;
    app();

    while (1) {
    }
}

/*
 * Clean handoff: reset the chip with a flag, then the early boot path jumps
 * to the app before usb_cdc_init(). This lets the app initialize the USB
 * peripheral from a real reset state instead of inheriting the bootloader's
 * USB state.
 */
static void reset_to_app(void)
{
    if (!app_valid()) {
        return;
    }

    RCC->APB1PCENR |= RCC_APB1Periph_PWR | RCC_APB1Periph_BKP;
    PWR->CTLR |= PWR_CTLR_DBP;
    BKP->DATAR2 = BL_APP_BOOT_MAGIC;
    (void)BKP->DATAR2;

    NVIC_SystemReset();

    while (1) {
    }
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void reply(const char *s)
{
    usb_cdc_write(s, (uint32_t)strlen(s));
}

static uint32_t erase_app(void)
{
    uint32_t err = ch20x_30x_flash_cmd_erase(BL_META_ADDR, BL_PAGE_SIZE);

    for (uint32_t i = 0; !err && i < BL_PAGE_COUNT; i++) {
        err = ch20x_30x_flash_cmd_erase(
            BL_APP_BASE_PHYS + i * BL_PAGE_SIZE, BL_PAGE_SIZE);
        /* Let the USB interrupt run between page erases. */
        Delay_Ms(1);
    }

    return err;
}

static void on_line(const char *line)
{
    stay_in_bootloader = 1;

    if (line[0] == 'I' && line[1] == 0) {
        char buf[40];
        int n = snprintf(buf, sizeof(buf), "BOOT1 %u %u\n",
                         (unsigned)BL_APP_MAX, (unsigned)BL_PAGE_SIZE);
        if (n > 0) {
            usb_cdc_write(buf, (uint32_t)n);
        }
        return;
    }

    if (line[0] == 'E' && line[1] == 0) {
        uint32_t err = erase_app();
        reply(err ? "ERR\n" : "OK\n");
        return;
    }

    if (line[0] == 'W' && line[1] == ' ') {
        uint32_t page = 0;
        int i = 2;

        if (line[i] < '0' || line[i] > '9') {
            reply("ERR\n");
            return;
        }
        while (line[i] >= '0' && line[i] <= '9') {
            page = page * 10 + (uint32_t)(line[i] - '0');
            i++;
        }
        if (line[i] != ' ' || page >= BL_PAGE_COUNT) {
            reply("ERR\n");
            return;
        }
        i++;

        if (strlen(line + i) != BL_PAGE_SIZE * 2) {
            reply("ERR\n");
            return;
        }

        uint8_t *pb = (uint8_t *)page_buf;
        for (uint32_t b = 0; b < BL_PAGE_SIZE; b++) {
            int hi = hexval(line[i + b * 2]);
            int lo = hexval(line[i + b * 2 + 1]);
            if (hi < 0 || lo < 0) {
                reply("ERR\n");
                return;
            }
            pb[b] = (uint8_t)((hi << 4) | lo);
        }

        uint32_t addr = BL_APP_BASE_PHYS + page * BL_PAGE_SIZE;
        uint32_t err = ch20x_30x_flash_cmd_write(
            addr, (const uint8_t *)page_buf, BL_PAGE_SIZE);
        if (!err) {
            err = ch20x_30x_flash_cmd_verify(
                addr, (uint8_t *)page_buf, BL_PAGE_SIZE);
        }

        reply(err ? "ERR\n" : "OK\n");
        return;
    }

    if (line[0] == 'D' && line[1] == ' ') {
        uint32_t len = 0;
        int i = 2;

        if (line[i] < '0' || line[i] > '9') {
            reply("ERR\n");
            return;
        }
        while (line[i] >= '0' && line[i] <= '9') {
            len = len * 10 + (uint32_t)(line[i] - '0');
            i++;
        }
        if (line[i] != 0 || len == 0 || len > BL_APP_MAX) {
            reply("ERR\n");
            return;
        }

        memset(page_buf, 0, sizeof(page_buf));
        page_buf[0] = BL_META_MAGIC;
        page_buf[1] = len;

        uint32_t err = ch20x_30x_flash_cmd_erase(BL_META_ADDR, BL_PAGE_SIZE);
        if (!err) {
            err = ch20x_30x_flash_cmd_write(
                BL_META_ADDR, (const uint8_t *)page_buf, BL_PAGE_SIZE);
        }
        if (!err) {
            err = ch20x_30x_flash_cmd_verify(
                BL_META_ADDR, (uint8_t *)page_buf, BL_PAGE_SIZE);
        }

        reply(err ? "ERR\n" : "OK\n");

        if (!err) {
            Delay_Ms(100);
            reset_to_app();
        }
        return;
    }

    if (line[0] == 'J' && line[1] == 0) {
        reset_to_app();
        return;
    }

    reply("ERR\n");
}

int main(void)
{
    SystemInit();
    funGpioInitAll();

    int early_app = app_boot_requested();
    int force = boot_requested();
    int valid = app_valid();

    /*
     * If the previous bootloader run asked for a clean app start, jump now,
     * before usb_cdc_init(). The app then sees a reset USB peripheral.
     */
    if (early_app && valid) {
        jump_to_app();
    }

    usb_cdc_init();
    usb_cdc_set_line_handler(on_line);

    if (force || !valid) {
        /* A host asked for the bootloader, or there is nothing to boot. */
        stay_in_bootloader = 1;
    } else {
        /* Short window so a normal reset can still be caught by the host. */
        for (int i = 0; i < BL_BOOT_WINDOW_MS; i++) {
            usb_cdc_poll();
            if (stay_in_bootloader) {
                break;
            }
            Delay_Ms(1);
        }
        if (!stay_in_bootloader) {
            reset_to_app();
        }
    }

    while (1) {
        usb_cdc_poll();
    }
}
