/* WINUX 11 — kernel main (Phase 2)
 *
 * Boot order (each step validated, each failure loud):
 *   serial -> framebuffer -> HHDM -> PMM -> GDT/IDT -> VMM -> heap ->
 *   PIC/IRQ -> PIT timer -> self-tests -> boot markers.
 *
 * Phase 2 self-tests run on every boot (and in CI): the VMM must map and
 * read a fresh page, the heap must round-trip allocations, and the timer
 * must actually tick forward. A failure panics before the markers print,
 * so a green CI boot proves all three subsystems work on real hardware
 * emulation — no claims without evidence.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "kprintf.h"
#include "panic.h"
#include "pmm.h"
#include "vmm.h"
#include "kmalloc.h"
#include "console.h"
#include "gdt.h"
#include "idt.h"
#include "irq.h"
#include "timer.h"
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
        panicf("Limine gave no response for");
        (void)what;
    }
}

static void selftest_vmm(void) {
    /* Map a fresh page at a scratch higher-half address and prove
     * read/write works through the new tables. */
    const uint64_t test_vaddr = 0xFFFFFD0000000000ULL;
    uint64_t paddr = pmm_alloc_page();
    vmm_map_page(test_vaddr, paddr, VMM_FLAGS_KERNEL);
    if (!vmm_is_mapped(test_vaddr)) {
        panicf("vmm selftest: mapping reported absent");
    }
    volatile uint64_t *slot = (volatile uint64_t *)test_vaddr;
    *slot = 0x1234ABCD;
    if (*slot != 0x1234ABCDULL) {
        panicf("vmm selftest: readback mismatch");
    }
    pmm_free_page(paddr);
    kprintf("  selftest: vmm map/read/write ok\n");
}

static void selftest_kmalloc(void) {
    /* Round-trip a few sizes, including one that forces a heap grow. */
    for (int i = 0; i < 8; i++) {
        uint64_t sizes[3] = {32, 512, 65536};
        void *ptrs[3];
        for (int s = 0; s < 3; s++) {
            ptrs[s] = kmalloc(sizes[s]);
            if (ptrs[s] == NULL) {
                panicf("kmalloc selftest: null alloc");
            }
            memset(ptrs[s], 0xA5, sizes[s]);
        }
        for (int s = 2; s >= 0; s--) {
            kfree(ptrs[s]);
        }
    }
    kprintf("  selftest: kmalloc round-trip ok\n");
}

static void selftest_timer(void) {
    /* The PIT must advance the millisecond counter while we hlt. */
    uint64_t start = timer_millis();
    while (timer_millis() - start < 50) {
        __asm__ volatile ("hlt");
    }
    uint64_t elapsed = timer_millis() - start;
    /* 50 ms requested; QEMU timing can drift, so accept >= 25 ms as proof
     * the IRQ path works at all. A dead timer would show ~0 ms. */
    if (elapsed < 25) {
        panicf("timer selftest: PIT not advancing");
    }
    kprintf("  selftest: timer ticked %llu ms\n", (unsigned long long)elapsed);
}

void kmain(uint64_t requests_addr) {
    (void)requests_addr; /* responses are walked via the request structs */

    serial_init();

    /* Framebuffer must exist; the whole Phase-5+ desktop depends on it. */
    validate_response(framebuffer_request.response, 0);
    struct limine_framebuffer_response *fb_resp =
        (struct limine_framebuffer_response *)framebuffer_request.response;
    if (fb_resp->framebuffer_count < 1) {
        panicf("no framebuffers provided");
    }
    g_fb = fb_resp->framebuffers[0];

    validate_response(hhdm_request.response, 0);
    struct limine_hhdm_response *hhdm_resp =
        (struct limine_hhdm_response *)hhdm_request.response;
    g_hhdm_offset = hhdm_resp->offset;

    /* Console comes first so panics are visible on screen. */
    console_init(g_fb);
    kprintf("WINUX 11 kernel booting (Phase 2)\n");
    kprintf("  framebuffer: %llux%llu, stride %llu, bpp %u\n",
            g_fb->width, g_fb->height, g_fb->pitch, g_fb->bpp);
    kprintf("  hhdm offset: %llx\n", g_hhdm_offset);

    /* Memory map must exist before the PMM can be built. */
    validate_response(memmap_request.response, 0);
    struct limine_memmap_response *mm_resp =
        (struct limine_memmap_response *)memmap_request.response;

    pmm_init(mm_resp, g_hhdm_offset);
    kprintf("  usable memory: %llu KiB\n", pmm_usable_bytes() / 1024);

    gdt_init();
    idt_init();
    kprintf("  gdt/idt loaded\n");

    vmm_init();
    kmalloc_init();

    timer_init();
    irq_init();

    /* Command line (optional response — installer/debug flags come later). */
    if (cmdline_request.response != 0) {
        struct limine_executable_cmdline_response *cl =
            (struct limine_executable_cmdline_response *)cmdline_request.response;
        if (cl->string != NULL && cl->string[0] != '\0') {
            kprintf("  cmdline: %s\n", cl->string);
        }
    }

    /* Phase 2 self-tests — a green boot marker proves these passed. */
    selftest_vmm();
    selftest_kmalloc();
    selftest_timer();

    /* Automated boot-test markers. tests/ asserts these on the serial log. */
    kprintf("[WINUX-BOOT-OK] framebuffer pmm gdt idt vmm kmalloc timer irq\n");
    kprintf("[WINUX-BOOT-COMPLETE]\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
