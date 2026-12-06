/* WINUX 11 — kprintf: kernel printf writing to serial and framebuffer console.
 * Supports %s %c %x %llx %llu %u %d %p and %% only — this is deliberately not
 * a full libc printf; it is a boot-safe formatter with no allocation.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "kprintf.h"
#include "serial.h"
#include "console.h"

static void emit(char c) {
    serial_putc(c);
    console_putchar(c);
}

static void emit_str(const char *s) {
    while (*s) {
        emit(*s++);
    }
}

static const char hex_digits[] = "0123456789abcdef";

static void emit_u64(uint64_t v, unsigned base, bool pad_zero, int width) {
    char buf[24];
    int i = 0;
    if (v == 0) {
        buf[i++] = '0';
    }
    while (v > 0) {
        buf[i++] = hex_digits[v % base];
        v /= base;
    }
    while (i < width) {
        buf[i++] = pad_zero ? '0' : ' ';
    }
    while (i > 0) {
        emit(buf[--i]);
    }
}

static void emit_i64(int64_t v) {
    if (v < 0) {
        emit('-');
        emit_u64((uint64_t)(-v), 10, false, 0);
    } else {
        emit_u64((uint64_t)v, 10, false, 0);
    }
}

void kprintf(const char *fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);

    for (const char *p = fmt; *p; p++) {
        if (*p != '%') {
            emit(*p);
            continue;
        }
        p++;
        bool pad_zero = false;
        int width = 0;
        if (*p == '0') {
            pad_zero = true;
            p++;
        }
        while (*p >= '0' && *p <= '9') {
            width = width * 10 + (*p - '0');
            p++;
        }
        bool long_long = false;
        if (*p == 'l') {
            long_long = true;
            p++;
            if (*p == 'l') p++;
        }
        switch (*p) {
        case 's':
            emit_str(__builtin_va_arg(ap, const char *));
            break;
        case 'c':
            emit((char)__builtin_va_arg(ap, int));
            break;
        case 'x':
        case 'X': {
            uint64_t v = long_long ? __builtin_va_arg(ap, uint64_t)
                                   : (uint64_t)__builtin_va_arg(ap, unsigned int);
            emit_u64(v, 16, pad_zero, width);
            break;
        }
        case 'p': {
            emit_str("0x");
            emit_u64((uint64_t)__builtin_va_arg(ap, void *), 16, true, 16);
            break;
        }
        case 'u': {
            uint64_t v = long_long ? __builtin_va_arg(ap, uint64_t)
                                   : (uint64_t)__builtin_va_arg(ap, unsigned int);
            emit_u64(v, 10, false, 0);
            break;
        }
        case 'd':
        case 'i': {
            int64_t v = long_long ? __builtin_va_arg(ap, int64_t)
                                  : (int64_t)__builtin_va_arg(ap, int);
            emit_i64(v);
            break;
        }
        case '%':
            emit('%');
            break;
        default:
            emit('%');
            emit(*p);
            break;
        }
    }
    __builtin_va_end(ap);
}
