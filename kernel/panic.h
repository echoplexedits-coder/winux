/* WINUX 11 — panic interface */

#ifndef WINUX_PANIC_H
#define WINUX_PANIC_H

#include <stdint.h>

void panic(const char *reason, uint64_t rip, uint64_t cs, uint64_t rflags);
void panicf(const char *fmt, ...);

#endif /* WINUX_PANIC_H */
