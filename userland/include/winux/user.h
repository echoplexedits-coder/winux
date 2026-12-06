/* WINUX 11 userland — freestanding syscall ABI header.
 * User programs are static ELF64, freestanding (no libc), and talk to the
 * kernel purely through the syscall instruction. -mno-sse/-mno-sse2 match
 * the kernel's "no FPU context switching yet" Phase-4 limitation.
 */

#ifndef WINUX_USER_H
#define WINUX_USER_H

#include <stdint.h>

static inline long wsys(long nr, long a1, long a2, long a3) {
    long ret;
    __asm__ volatile (
        "syscall"
        : "=a"(ret)
        : "a"(nr), "D"(a1), "S"(a2), "d"(a3)
        : "rcx", "r11", "memory");
    return ret;
}

#define wwrite(fd, buf, n) wsys(0, fd, (long)buf, n)
#define wread(fd, buf, n)  wsys(1, fd, (long)buf, n)
#define wyield()           wsys(2, 0, 0, 0)
#define wexit(code)       wsys(3, code, 0, 0)
#define wgetpid()          wsys(4, 0, 0, 0)
#define wuptime()          wsys(5, 0, 0, 0)

#endif /* WINUX_USER_H */
