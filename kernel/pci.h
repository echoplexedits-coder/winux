/* WINUX 11 — PCI interface */

#ifndef WINUX_PCI_H
#define WINUX_PCI_H

#include <stdint.h>

struct pci_device {
    uint8_t  bus, dev, func;
    uint16_t vendor_id, device_id;
    uint8_t  class_code, subclass, prog_if;
    uint32_t bar0;
};

void pci_init(void);
const struct pci_device *pci_find(uint8_t class_code, uint8_t subclass, int index);
uint64_t pci_count(void);

#endif /* WINUX_PCI_H */
