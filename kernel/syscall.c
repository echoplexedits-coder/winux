/* WINUX 11 — syscall interface (Phase 4, part 1)
 *
 * syscall/sysret-based user/kernel boundary. Number table:
 *   0 write(fd, buf, count)   -> serial/console for now
 *   1 read(fd, buf, count)    -> keyboard queue (blocking yield)
 *   2 yield()
 *   3 exit(code)
 *   4 getpid()
 *   5 uptime_ms()
 *
 * Phase 4 part 1 registers the dispatcher and validates syscall args in the
 * kernel; the ring-3 ELF loader (next commit) makes user processes use it.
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

#define SYS_WRITE 0
#define SYS_READ  1
#define SYS_YIELD 2
#define SYS_EXIT  3
#define SYS_GETPID 4
#define SYS_UPTIME 5

static bool enabled = false;

void syscall_init(void) {
    uint64_t efer;
    __asm__ volatile ("rdmsr" : "=a"(efer) : "c"(0xC0000080));
    (void)efer;
    /* Enable SCE (bit 0) in EFER. */
    __asm__ volatile (
        "mov $0xC0000080, %%ecx\n"
        "rdmsr\n"
        "or $1, %%eax\n"
        "wrmsr\n"
        ::: "rax", "rdx", "rcx");
    enabled = true;
    kprintf("  syscall: sysret/syscall interface enabled\n");
}

/* Entry from user mode: rcx=rip, r11=rflags, rax=nr, args in rdi/rsi/rdx. */
uint64_t syscall_dispatch(uint64_t nr, uint64_t a1, uint64_t a2, uint64_t a3) {
    switch (nr) {
    case SYS_WRITE: {
        /* fd 1 = stdout (console+serial), others rejected. */
        if (a1 != 1) {
            return (uint64_t)-9; /* EBADF */
        }
        const char *buf = (const char *)a2;
        uint64_t n = 0;
        for (; n < a3 && buf[n] != '\0'; n++) {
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
                task_yield();          /* block until a key arrives */
                continue;
            }
            /* Break key for now; the scancode->ASCII map joins with the
             * Phase 5 input stack. */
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
