/* WINUX 11 — IDT (Phase 2: exceptions + IRQ registration)
 *
 * All 32 CPU exceptions stubbed (Phase 1), plus a public idt_install_irq()
 * so Phase 2's PIC layer can register vectors 32-47 without rebuilding the
 * table layout. Every exception still panics loudly.
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "idt.h"
#include "panic.h"
#include "kprintf.h"

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_entry g_idt[256];
static struct idt_ptr   g_idtp;

extern void idt_load(uint64_t idtp_addr);
extern void *isr_stub_table[];   /* built in exceptions.s */

static const char *exception_names[32] = {
    "Divide Error", "Debug", "NMI", "Breakpoint", "Overflow", "BOUND Range",
    "Invalid Opcode", "Device Not Available", "Double Fault", "Coproc Seg",
    "Invalid TSS", "Segment Not Present", "Stack Fault", "General Protection",
    "Page Fault", "x87 FPU", "Alignment Check", "Machine Check", "SIMD FP",
    "Virtualization", "Reserved 20", "Reserved 21", "Reserved 22", "Reserved 23",
    "Reserved 24", "Reserved 25", "Reserved 26", "Reserved 27", "Reserved 28",
    "Reserved 29", "Security", "Reserved 31",
};

/* Common C handler for all CPU exceptions. */
void isr_general_handler(uint64_t vector, uint64_t err, uint64_t rip) {
    const char *name = vector < 32 ? exception_names[vector] : "Unknown";
    if (vector == 3) { /* breakpoint: informational, not fatal */
        kprintf("  breakpoint at %llx\n", (unsigned long long)rip);
        return;
    }
    kprintf("  exception: %s\n", name);
    kprintf("  vector=%llu err=%llx rip=%llx\n",
            (unsigned long long)vector, (unsigned long long)err,
            (unsigned long long)rip);
    panic("CPU exception", rip, 0, 0);
}

static void set_gate(uint8_t vector, void *handler) {
    uint64_t addr = (uint64_t)handler;
    g_idt[vector].offset_low  = addr & 0xFFFF;
    g_idt[vector].selector    = 0x08;
    g_idt[vector].ist         = 0;
    g_idt[vector].type_attr   = 0x8E; /* present, ring 0, interrupt gate */
    g_idt[vector].offset_mid  = (addr >> 16) & 0xFFFF;
    g_idt[vector].offset_high = (addr >> 32) & 0xFFFFFFFF;
    g_idt[vector].zero        = 0;
}

void idt_install_irq(uint8_t vector, void *handler) {
    set_gate(vector, handler);
}

void idt_init(void) {
    memset(g_idt, 0, sizeof(g_idt));
    for (uint8_t v = 0; v < 32; v++) {
        set_gate(v, isr_stub_table[v]);
    }
    g_idtp.limit = sizeof(g_idt) - 1;
    g_idtp.base  = (uint64_t)g_idt;
    idt_load((uint64_t)&g_idtp);
}
