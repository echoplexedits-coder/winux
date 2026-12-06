/* WINUX 11 — IDT interface */

#ifndef WINUX_IDT_H
#define WINUX_IDT_H

#include <stdint.h>

void idt_init(void);
void idt_load(uint64_t idtp_addr);
void idt_install_irq(uint8_t vector, void *handler);
void isr_general_handler(uint64_t vector, uint64_t err, uint64_t rip);

#endif /* WINUX_IDT_H */
