/* WINUX 11 — legacy PIC + IRQ routing (Phase 2)
 *
 * Remaps the 8259 PICs to vectors 32-47 so hardware IRQs never collide
 * with CPU exceptions, registers the PIT (IRQ0) and PS/2 keyboard (IRQ1)
 * and COM1 (IRQ4) handlers, and enables interrupts for the first time.
 *
 * Phase 2 scope: the tick keeps time and the keyboard starts buffering.
 * The full input stack (mouse, layouts, keymap) is Phase 5–7 territory.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "irq.h"
#include "idt.h"
#include "timer.h"
#include "kprintf.h"
#include "serial.h"

#define PIC1_CMD 0x20
#define PIC1_DAT 0x21
#define PIC2_CMD 0xA0
#define PIC2_DAT 0xA1
#define PIC_EOI  0x20

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Keyboard scancode queue — consumed by the future terminal/console task. */
#define KBD_QUEUE_SZ 64
static volatile uint8_t kbd_queue[KBD_QUEUE_SZ];
static volatile uint64_t kbd_head = 0;
static volatile uint64_t kbd_tail = 0;

extern void *irq_stub_table[];      /* from irq_stubs.s, vectors 32..47 */

static void pic_remap(void) {
    uint8_t m1 = inb(PIC1_DAT), m2 = inb(PIC2_DAT);
    outb(PIC1_CMD, 0x11); outb(PIC2_CMD, 0x11);      /* ICW1: init, cascade */
    outb(PIC1_DAT, 0x20); outb(PIC2_DAT, 0x28);      /* ICW2: vectors 32, 40 */
    outb(PIC1_DAT, 0x04); outb(PIC2_DAT, 0x02);      /* ICW3: cascade lines */
    outb(PIC1_DAT, 0x01); outb(PIC2_DAT, 0x01);      /* ICW4: 8086 mode */
    outb(PIC1_DAT, m1);   outb(PIC2_DAT, m2);        /* restore masks */
}

void irq_init(void) {
    pic_remap();

    /* Register 16 IRQ stubs (32..47) into the existing IDT. */
    for (uint8_t i = 0; i < 16; i++) {
        idt_install_irq(32 + i, irq_stub_table[i]);
    }

    /* Unmask only IRQ0 (PIT) and IRQ1 (keyboard); COM1 (IRQ4) stays masked —
     * the serial logger is polling-based and needs no interrupt. */
    uint8_t mask = inb(PIC1_DAT);
    mask &= (uint8_t)~0x03;   /* enable IRQ0 + IRQ1 */
    outb(PIC1_DAT, mask);
    outb(PIC2_DAT, 0xFF);    /* slave fully masked for now */

    __asm__ volatile ("sti");
    kprintf("  irq: PIC remapped, interrupts enabled\n");
}

void irq_generic_handler(uint64_t vector) {
    uint64_t irq = vector - 32;
    switch (irq) {
    case 0:
        timer_tick();
        break;
    case 1: {
        uint8_t sc = inb(0x60);
        uint64_t next = (kbd_head + 1) % KBD_QUEUE_SZ;
        if (next != kbd_tail) {
            kbd_queue[kbd_head] = sc;
            kbd_head = next;
        }
        break;
    }
    default:
        /* Spurious/unhandled IRQs are acked silently; IRQ7/15 spurious
         * handling refined in the Phase-9 driver pass. */
        break;
    }

    if (irq >= 8) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

uint8_t kbd_pop_scancode(void) {
    if (kbd_tail == kbd_head) {
        return 0;
    }
    uint8_t sc = kbd_queue[kbd_tail];
    kbd_tail = (kbd_tail + 1) % KBD_QUEUE_SZ;
    return sc;
}
