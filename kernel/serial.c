/* WINUX 11 — serial port logger (COM1, 115200 8N1).
 * Primary channel for automated boot tests: tests assert on markers
 * emitted here, since QEMU -serial captures it deterministically.
 */

#include <stdint.h>
#include <stdbool.h>

#include "serial.h"

#define COM1 0x3F8

static bool serial_ready = false;

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

void serial_init(void) {
    outb(COM1 + 1, 0x00);   /* disable interrupts */
    outb(COM1 + 3, 0x80);   /* DLAB on */
    outb(COM1 + 0, 0x01);   /* divisor 1 -> 115200 */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8N1 */
    outb(COM1 + 2, 0xC7);   /* FIFO, clear */
    outb(COM1 + 4, 0x0B);   /* RTS/DSR */
    serial_ready = true;
}

void serial_putc(char c) {
    if (!serial_ready) {
        return;
    }
    if (c == '\n') {
        serial_putc('\r');
    }
    while (!(inb(COM1 + 5) & 0x20)) {
        /* wait for transmit holding empty */
    }
    outb(COM1, (uint8_t)c);
}

void serial_puts(const char *s) {
    while (*s) {
        serial_putc(*s++);
    }
}
