/* WINUX 11 — kernel panic handler.
 * Prints the fault to serial first (safest channel), then to the framebuffer,
 * and halts. The test harness recognizes [WINUX-PANIC] as a hard failure.
 */

#include <stdint.h>
#include <stddef.h>

#include "panic.h"
#include "kprintf.h"
#include "serial.h"

void panic(const char *reason, uint64_t rip, uint64_t cs, uint64_t rflags) {
    serial_puts("\n[WINUX-PANIC] ");
    serial_puts(reason);
    serial_puts("\n");

    kprintf("\n*** KERNEL PANIC ***\n");
    kprintf("  %s\n", reason);
    if (rip) {
        kprintf("  rip=%llx cs=%llx rflags=%llx\n",
                (unsigned long long)rip, (unsigned long long)cs,
                (unsigned long long)rflags);
    }
    kprintf("[WINUX-PANIC] system halted\n");

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

void panicf(const char *fmt, ...) {
    /* Minimal for Phase 1: print the reason verbatim. Full % expansion joins
     * in Phase 2; callers use kprintf beforehand for detail. */
    panic(fmt, 0, 0, 0);
}
