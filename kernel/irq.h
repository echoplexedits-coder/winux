/* WINUX 11 — IRQ interface */

#ifndef WINUX_IRQ_H
#define WINUX_IRQ_H

#include <stdint.h>

void    irq_init(void);
void    irq_generic_handler(uint64_t vector);
uint8_t kbd_pop_scancode(void);

#endif /* WINUX_IRQ_H */
