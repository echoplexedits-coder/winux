/* WINUX 11 — PCI device discovery (Phase 3)
 *
 * Config-space type-0/1 bus walk over ports 0xCF8/0xCFC, class-code based
 * identification, and a device registry the storage layer queries.
 * QEMU exposes: IDE (0x01/0x01), AHCI (0x01/0x06), NVMe (0x01/0x08),
 * E1000 net (0x02/0x00), QXL/VGA (0x03/0x00), USB (0x0C/0x03).
 * This module finds and lists them; per-device drivers live elsewhere.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "pci.h"
#include "kprintf.h"

#define PCI_ADDR 0xCF8
#define PCI_DATA 0xCFC

#define MAX_DEVICES 32

static struct pci_device devices[MAX_DEVICES];
static uint64_t device_count = 0;

static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile ("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static uint32_t config_read(uint8_t bus, uint8_t dev, uint8_t func, uint8_t off) {
    uint32_t addr = ((uint32_t)bus << 16)
                  | ((uint32_t)dev << 11)
                  | ((uint32_t)func << 8)
                  | (off & 0xFC)
                  | 0x80000000u;
    outl(PCI_ADDR, addr);
    return inl(PCI_DATA);
}

static uint16_t config_read16(uint8_t bus, uint8_t dev, uint8_t func, uint8_t off) {
    return (uint16_t)(config_read(bus, dev, func, off) >> (8 * (off & 2)));
}

static void probe_func(uint8_t bus, uint8_t dev, uint8_t func) {
    uint16_t vendor = config_read16(bus, dev, func, 0x00);
    if (vendor == 0xFFFF) {
        return;
    }
    if (device_count >= MAX_DEVICES) {
        return;
    }

    struct pci_device *d = &devices[device_count];
    d->bus = bus;
    d->dev = dev;
    d->func = func;
    d->vendor_id = vendor;
    d->device_id = config_read16(bus, dev, func, 0x02);
    uint32_t class_rev = config_read(bus, dev, func, 0x08);
    d->class_code = (class_rev >> 24) & 0xFF;
    d->subclass = (class_rev >> 16) & 0xFF;
    d->prog_if = (class_rev >> 8) & 0xFF;

    /* BAR0 (interrupt routing / MMIO comes per-driver later). */
    d->bar0 = config_read(bus, dev, func, 0x10);

    device_count++;

    const char *kind = "other";
    if (d->class_code == 0x01 && d->subclass == 0x01) kind = "IDE/ATA";
    else if (d->class_code == 0x01 && d->subclass == 0x06) kind = "AHCI";
    else if (d->class_code == 0x01 && d->subclass == 0x08) kind = "NVMe";
    else if (d->class_code == 0x02) kind = "network";
    else if (d->class_code == 0x03) kind = "display";
    else if (d->class_code == 0x0C && d->subclass == 0x03) kind = "USB";

    kprintf("  pci: %02x:%02x.%u %04x:%04x class %02x%02x%02x (%s)\n",
            bus, dev, func, d->vendor_id, d->device_id,
            d->class_code, d->subclass, d->prog_if, kind);
}

void pci_init(void) {
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t dev = 0; dev < 32; dev++) {
            for (uint8_t func = 0; func < 8; func++) {
                probe_func((uint8_t)bus, dev, func);
            }
        }
    }
    kprintf("  pci: %llu device(s) discovered\n",
            (unsigned long long)device_count);
}

const struct pci_device *pci_find(uint8_t class_code, uint8_t subclass, int index) {
    int seen = 0;
    for (uint64_t i = 0; i < device_count; i++) {
        if (devices[i].class_code == class_code && devices[i].subclass == subclass) {
            if (seen == index) {
                return &devices[i];
            }
            seen++;
        }
    }
    return NULL;
}

uint64_t pci_count(void) {
    return device_count;
}
