/* WINUX 11 — framebuffer text console (Phase 1)
 *
 * Renders boot text into the Limine-provided framebuffer with an 8x16 bitmap
 * font. Supports the RGB memory model QEMU/Bochs/OVMF expose (BGRx and RGBx
 * 32bpp, plus 24bpp). Wraps and scrolls. This console is the Phase-1 boot UI;
 * the Phase-5 graphics subsystem replaces it with the real renderer.
 *
 * Limitations: ASCII only, no UTF-8, no cursor blink yet, single framebuffer.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "console.h"
#include "font.h"
#include "kprintf.h"

struct limine_framebuffer *con_fb = NULL;

static uint64_t con_x = 0, con_y = 0;
static uint32_t con_fg = 0xFFFFFFFFu;   /* white */
static uint32_t con_bg = 0x00000000u;   /* black */

static void putpixel_raw(uint64_t x, uint64_t y, uint32_t color) {
    uint8_t bpp = con_fb->bpp;
    uint8_t *p = con_fb->address + y * con_fb->pitch + x * (bpp / 8);
    if (bpp == 32) {
        *(uint32_t *)p = color;
    } else if (bpp == 24) {
        p[0] = color & 0xFF;
        p[1] = (color >> 8) & 0xFF;
        p[2] = (color >> 16) & 0xFF;
    }
}

static void scroll_up(void) {
    uint64_t line_bytes = con_fb->pitch * 16;
    uint8_t *base = con_fb->address;
    uint64_t total = con_fb->pitch * con_fb->height;
    for (uint64_t off = 0; off + line_bytes < total; off++) {
        base[off] = base[off + line_bytes];
    }
    for (uint64_t off = total - line_bytes; off < total; off++) {
        base[off] = 0x00; /* clear new line (black) */
    }
    con_y--;
}

void console_init(struct limine_framebuffer *fb) {
    if (fb == NULL || fb->address == NULL) {
        panicf("console: no framebuffer");
    }
    if (fb->memory_model != 1 || (fb->bpp != 32 && fb->bpp != 24)) {
        /* Don't panic — log via serial and continue headless-capable. */
        kprintf("console: unsupported fb (model %u bpp %u), text to serial only\n",
                fb->memory_model, fb->bpp);
        con_fb = NULL;
        return;
    }
    con_fb = fb;
    for (uint64_t y = 0; y < fb->height; y++) {
        for (uint64_t x = 0; x < fb->width; x++) {
            putpixel_raw(x, y, con_bg);
        }
    }
}

void console_putchar(char c) {
    if (con_fb == NULL) {
        return; /* serial-only fallback */
    }
    if (c == '\n') {
        con_x = 0;
        con_y++;
        if (con_y >= con_fb->height / 16) {
            scroll_up();
        }
        return;
    }
    if (c == '\r') {
        con_x = 0;
        return;
    }
    if ((uint8_t)c < 32 || (uint8_t)c > 126) {
        c = '?';
    }
    if (con_x >= con_fb->width / 8) {
        console_putchar('\n');
    }
    const uint8_t *glyph = font_glyph((uint8_t)c);
    for (uint8_t row = 0; row < 16; row++) {
        uint8_t bits = glyph[row];
        for (uint8_t col = 0; col < 8; col++) {
            uint32_t color = (bits & (0x80u >> col)) ? con_fg : con_bg;
            putpixel_raw(con_x * 8 + col, con_y * 16 + row, color);
        }
    }
    con_x++;
}

void console_puts(const char *s) {
    while (*s) {
        console_putchar(*s++);
    }
}

void console_clear(void) {
    if (con_fb == NULL) return;
    for (uint64_t y = 0; y < con_fb->height; y++) {
        for (uint64_t x = 0; x < con_fb->width; x++) {
            putpixel_raw(x, y, con_bg);
        }
    }
    con_x = 0;
    con_y = 0;
}
