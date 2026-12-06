/* WINUX 11 — GDT interface */

#ifndef WINUX_GDT_H
#define WINUX_GDT_H

#include <stdint.h>

#define SEL_KCODE 0x08
#define SEL_KDATA 0x10
#define SEL_UCODE 0x18
#define SEL_UDATA 0x20

void gdt_init(void);
void gdt_flush(uint64_t gdtp_addr);

#endif /* WINUX_GDT_H */
