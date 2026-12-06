/* WINUX 11 — syscall interface (Phase 4)
 *
 * syscall/sysret user/kernel boundary. Number table:
 *   0 write(fd, buf, count)   -> stdout: console + serial
 *   1 read(fd, buf, count)    -> keyboard queue (yields while empty)
 *   2 yield()
 *   3 exit(code)
 *   4 getpid()
 *   5 uptime_ms()
 *
 * MSRs configured: LSTAR (entry RIP), STAR (SYSRET selectors), FMASK
 * (rflags mask, keeps IF behaviour sane across the boundary).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "syscall.h"
#include "task.h"
#include "timer.h"
#include "kprintf.h"
#include "serial.h"
#include "irq.h"
#include "console.h"
#include "string.h"

#define SYS_WRITE  0
#define SYS_READ   1
#define SYS_YIELD  2
#define SYS_EXIT   3
#define SYS_GETPID 4
#define SYS_UPTIME 5

extern void syscall_entry(void);   /* syscall_entry.s */

static inline void wrmsr(uint32_t msr, uint64_t val) {
    uint32_t lo = (uint32_t)val;
    uint32_t hi = (uint32_t)(val >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(msr));
}

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

void syscall_init(void) {
    /* STAR: SYSRET CS=0x08 selector base -> user CS 0x1B/SS 0x23 layout:
     * bits 63:48 = SYSRET CS/SS base (0x08 -> user 0x1B|3 / 0x23|3),
     * bits 47:32 = SYSCALL CS/SS base (0x08 -> kernel 0x08 / 0x10). */
    uint64_t star = ((uint64_t)0x08 << 48) | ((uint64_t)0x08 << 32);
    wrmsr(0xC0000081, star);            /* IA32_STAR */
    wrmsr(0xC0000082, (uint64_t)syscall_entry); /* IA32_LSTAR */
    wrmsr(0xC0000084, 0);               /* IA32_FMASK: no flag masking */

    /* Enable SCE (syscall/sysret) in EFER. */
    uint64_t efer = rdmsr(0xC0000080);
    wrmsr(0xC0000080, efer | 1);

    kprintf("  syscall: sysret/syscall interface enabled\n");
}

uint64_t syscall_dispatch(uint64_t nr, uint64_t a1, uint64_t a2, uint64_t a3) {
    switch (nr) {
    case SYS_WRITE: {
        if (a1 != 1) {
            return (uint64_t)-9; /* EBADF */
        }
        const char *buf = (const char *)a2;
        uint64_t n = 0;
        for (; n < a3; n++) {
            serial_putc(buf[n]);
            console_putchar(buf[n]);
        }
        return n;
    }
    case SYS_READ: {
        if (a1 != 0) {
            return (uint64_t)-9;
        }
        char *buf = (char *)a2;
        uint64_t got = 0;
        while (got < a3) {
            uint8_t sc = kbd_pop_scancode();
            if (sc == 0) {
                task_yield();
                continue;
            }
            buf[got++] = (char)sc;
        }
        return got;
    }
    case SYS_YIELD:
        task_yield();
        return 0;
    case SYS_EXIT:
        task_exit_current((int)a1);
        return 0; /* unreachable */
    case SYS_GETPID:
        return (uint64_t)task_current_pid();
    case SYS_UPTIME:
        return timer_millis();
    default:
        return (uint64_t)-38; /* ENOSYS */
    }
}
