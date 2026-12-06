/* WINUX 11 — kernel main (Phase 1)
 *
 * Responsibilities at this phase:
 *   - Validate the Limine boot protocol responses (framebuffer, memory map,
 *     HHDM, kernel command line).
 *   - Bring up the physical memory manager, framebuffer console, serial log,
 *     GDT/IDT, and emit the boot markers the automated tests assert on.
 *   - Panic cleanly on anything unexpected.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "kprintf.h"
#include "panic.h"
#include "pmm.h"
#include "console.h"
#include "gdt.h"
#include "idt.h"
#include "limine.h"

/* Limine requests. Statically linked magic/rev IDs must match the protocol. */

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} framebuffer_request = {
    .id = {LIMINE_FRAMEBUFFER_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} memmap_request = {
    .id = {LIMINE_MEMMAP_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} hhdm_request = {
    .id = {LIMINE_HHDM_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} cmdline_request = {
    .id = {LIMINE_EXECUTABLE_CMDLINE_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

/* HHDM offset, filled from the Limine response. */
uint64_t g_hhdm_offset = 0;

struct limine_framebuffer *g_fb = NULL;

static void validate_response(uint64_t response, const char *what) {
    if (response == 0) {
        panicf("Limine gave no response for %s", what);
    }
}

void kmain(uint64_t requests_addr) {
    (void)requests_addr; /* responses are walked via the request structs */

    serial_init();

    /* Framebuffer must exist; the whole Phase-5+ desktop depends on it. */
    validate_response(framebuffer_request.response, "framebuffer");
    struct limine_framebuffer_response *fb_resp =
        (struct limine_framebuffer_response *)framebuffer_request.response;
    if (fb_resp->framebuffer_count < 1) {
        panicf("no framebuffers provided");
    }
    g_fb = fb_resp->framebuffers[0];

    validate_response(hhdm_request.response, "higher-half direct map");
    struct limine_hhdm_response *hhdm_resp =
        (struct limine_hhdm_response *)hhdm_request.response;
    g_hhdm_offset = hhdm_resp->offset;

    /* Console comes first so panics are visible on screen. */
    console_init(g_fb);
    kprintf("WINUX 11 kernel booting (Phase 1)\n");
    kprintf("  framebuffer: %llux%llu, stride %llu, bpp %u\n",
            g_fb->width, g_fb->height, g_fb->pitch, g_fb->bpp);
    kprintf("  hhdm offset: %llx\n", g_hhdm_offset);

    /* Memory map must exist before the PMM can be built. */
    validate_response(memmap_request.response, "memory map");
    struct limine_memmap_response *mm_resp =
        (struct limine_memmap_response *)memmap_request.response;

    pmm_init(mm_resp, g_hhdm_offset);
    kprintf("  usable memory: %llu KiB\n", pmm_usable_bytes() / 1024);

    gdt_init();
    idt_init();
    kprintf("  gdt/idt loaded\n");

    /* Command line (optional response — installer/debug flags come later). */
    if (cmdline_request.response != 0) {
        struct limine_executable_cmdline_response *cl =
            (struct limine_executable_cmdline_response *)cmdline_request.response;
        if (cl->string != NULL && cl->string[0] != '\0') {
            kprintf("  cmdline: %s\n", cl->string);
        }
    }

    /* Automated boot-test markers. tests/ asserts these on the serial log. */
    kprintf("[WINUX-BOOT-OK] framebuffer pmm gdt idt\n");
    kprintf("[WINUX-BOOT-COMPLETE]\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
