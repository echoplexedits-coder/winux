/* WINUX 11 — GDT (Phase 1: flat ring-0 code/data + ring-3 descriptors).
 * TSS comes in Phase 4 with usermode; until then a null TSS slot is reserved.
 */

#include <stdint.h>
#include <stddef.h>

#include "gdt.h"

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed));

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct gdt_entry g_gdt[6];
static struct gdt_ptr   g_gdtp;

extern void gdt_flush(uint64_t gdtp_addr);

void gdt_init(void) {
    g_gdt[0] = (struct gdt_entry){0};                 /* null */

    g_gdt[1] = (struct gdt_entry){                   /* kernel code, 64-bit */
        .access = 0x9A, .granularity = 0x20,
    };
    g_gdt[2] = (struct gdt_entry){                   /* kernel data */
        .access = 0x92, .granularity = 0x20,
    };
    g_gdt[3] = (struct gdt_entry){                   /* user code */
        .access = 0xFA, .granularity = 0x20,
    };
    g_gdt[4] = (struct gdt_entry){                   /* user data */
        .access = 0xF2, .granularity = 0x20,
    };
    g_gdt[5] = (struct gdt_entry){0};                 /* TSS placeholder */

    g_gdtp.limit = sizeof(g_gdt) - 1;
    g_gdtp.base  = (uint64_t)g_gdt;

    gdt_flush((uint64_t)&g_gdtp);
}
