/* WINUX 11 — timer subsystem (Phase 2: PIT, 1000 Hz tick)
 *
 * Programs the 8253/8254 PIT to 1000 Hz (1 ms ticks), routes IRQ0 through
 * the PIC remap, and keeps a monotonic milliseconds counter. APIC/HPET come
 * in Phase 9's hardening pass; QEMU always exposes a PIT, so this is the
 * most reliable Phase-2 choice (project rule: QEMU compatibility first).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "timer.h"
#include "kprintf.h"

#define PIT_CH0_DATA 0x40
#define PIT_CH2_DATA 0x42
#define PIT_MODE    0x43
#define PIT_FREQ    1193182ULL
#define TARGET_HZ   1000ULL

static volatile uint64_t timer_ms = 0;

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Set by irq.c when IRQ0 fires; declared weak so the link is Phase-2-safe. */
void timer_tick(void);

void timer_init(void) {
    uint64_t divisor = PIT_FREQ / TARGET_HZ;   /* 1193 */
    if (divisor == 0) divisor = 1;

    outb(PIT_MODE, 0x36);               /* ch0, lobyte/hibyte, rate gen */
    outb(PIT_CH0_DATA, divisor & 0xFF);
    outb(PIT_CH0_DATA, (divisor >> 8) & 0xFF);

    kprintf("  timer: PIT ticking at %llu Hz\n", (unsigned long long)TARGET_HZ);
}

void timer_tick(void) {
    timer_ms++;
}

uint64_t timer_millis(void) {
    return timer_ms;
}

void timer_sleep_ms(uint64_t ms) {
    /* Polling sleep: interrupts must be enabled by the caller. */
    uint64_t start = timer_ms;
    while (timer_ms - start < ms) {
        __asm__ volatile ("hlt");
    }
}
