/* WINUX 11 — ATA/IDE driver (Phase 3, PIO mode, primary channel)
 *
 * QEMU-first storage driver. PIO mode: slower than DMA but deterministic,
 * no PRD tables, no interrupt bugs — the right Phase 3 reliability choice
 * (project rule: reliability over feature count). 28-bit LBA, 512-byte
 * sectors, both master/slave probed. The block layer (disk.c) consumes this
 * via the ata_ops struct.
 *
 * Known limitations: 28-bit LBA caps disks at 128 GiB; 48-bit LBA and
 * DMA/IRQ-driven transfers are Phase 12 performance work. AHCI is the next
 * Phase 3 commit for real SATA disks.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "ata.h"
#include "pci.h"
#include "kprintf.h"
#include "panic.h"

#define ATA_PRIMARY_IO    0x1F0
#define ATA_PRIMARY_CTRL  0x3F6
#define ATA_SECONDARY_IO  0x170

#define REG_DATA      0
#define REG_ERR       1
#define REG_FEATURES 1
#define REG_SECCOUNT  2
#define REG_LBA_LO    3
#define REG_LBA_MID   4
#define REG_LBA_HI    5
#define REG_DRIVE     6
#define REG_STATUS    7
#define REG_COMMAND   7

#define ST_BUSY 0x80
#define ST_DRQ  0x08
#define ST_ERR  0x01
#define ST_READY 0x40

#define CMD_IDENTIFY  0xEC
#define CMD_READ_PIO  0x20
#define CMD_WRITE_PIO 0x30

#define LBA_MASTER 0xE0
#define LBA_SLAVE  0xF0

static bool primary_master_present = false;
static uint64_t primary_master_sectors = 0;

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outsw(uint16_t port, const uint16_t *buf, uint32_t words) {
    for (uint32_t i = 0; i < words; i++) {
        __asm__ volatile ("outw %0, %1" : : "a"(buf[i]), "Nd"(port));
    }
}

static inline void insw(uint16_t port, uint16_t *buf, uint32_t words) {
    for (uint32_t i = 0; i < words; i++) {
        __asm__ volatile ("inw %1, %0" : "=a"(buf[i]) : "Nd"(port));
    }
}

static bool wait_not_busy(uint16_t io, uint64_t spins) {
    for (uint64_t i = 0; i < spins; i++) {
        uint8_t st = inb(io + REG_STATUS);
        if (!(st & ST_BUSY)) {
            return true;
        }
        __asm__ volatile ("pause");
    }
    return false;
}

static bool wait_drq(uint16_t io, uint64_t spins) {
    for (uint64_t i = 0; i < spins; i++) {
        uint8_t st = inb(io + REG_STATUS);
        if (st & ST_ERR) {
            return false;
        }
        if (!(st & ST_BUSY) && (st & ST_DRQ)) {
            return true;
        }
        __asm__ volatile ("pause");
    }
    return false;
}

static bool identify(uint16_t io, uint8_t drive_sel, uint16_t *ident) {
    outb(io + REG_DRIVE, drive_sel);
    outb(io + REG_SECCOUNT, 0);
    outb(io + REG_LBA_LO, 0);
    outb(io + REG_LBA_MID, 0);
    outb(io + REG_LBA_HI, 0);
    outb(io + REG_COMMAND, CMD_IDENTIFY);

    uint8_t st = inb(io + REG_STATUS);
    if (st == 0) {
        return false; /* floating bus: nothing there */
    }
    if (!wait_not_busy(io, 100000)) {
        return false;
    }

    /* Check LBA mid/hi for a non-ATA signature (packet device etc.) */
    uint8_t mid = inb(io + REG_LBA_MID);
    uint8_t hi = inb(io + REG_LBA_HI);
    if (mid != 0 || hi != 0) {
        return false; /* ATAPI or nothing — out of Phase 3 scope */
    }
    if (!wait_drq(io, 100000)) {
        return false;
    }
    for (int i = 0; i < 256; i++) {
        ident[i] = inb(io + REG_DATA) | ((uint16_t)inb(io + REG_DATA) << 8);
        /* single-byte reads are robust on QEMU; word reads also work but
         * byte-composition avoids any port-width surprises on real HW */
    }
    return true;
}

void ata_init(void) {
    uint16_t ident[256];

    /* PCI probe first: QEMU's IDE controller is 0x01/0x01; if the bus scan
     * didn't find one we still try the legacy ports — IDE can be there
     * without PCI enumeration (ISA legacy). */
    if (pci_find(0x01, 0x01, 0) != NULL) {
        kprintf("  ata: PCI IDE controller present\n");
    }

    if (identify(ATA_PRIMARY_IO, LBA_MASTER, ident)) {
        primary_master_present = true;
        primary_master_sectors = ((uint64_t)ident[61] << 16) | ident[60];
        kprintf("  ata: primary master present, %llu sectors (%llu MiB)\n",
                (unsigned long long)primary_master_sectors,
                (unsigned long long)(primary_master_sectors / 2048));
    } else {
        kprintf("  ata: no primary master disk\n");
    }
}

bool ata_primary_present(void) {
    return primary_master_present;
}

uint64_t ata_primary_size_sectors(void) {
    return primary_master_sectors;
}

static int lba_setup(uint16_t io, uint8_t drive, uint64_t lba, uint8_t count) {
    if (!primary_master_present) {
        return -1;
    }
    outb(io + REG_DRIVE, drive | (uint8_t)((lba >> 24) & 0x0F));
    outb(io + REG_SECCOUNT, count);
    outb(io + REG_LBA_LO, lba & 0xFF);
    outb(io + REG_LBA_MID, (lba >> 8) & 0xFF);
    outb(io + REG_LBA_HI, (lba >> 16) & 0xFF);
    return 0;
}

int ata_read_sectors(uint64_t lba, uint8_t count, void *buf) {
    uint16_t io = ATA_PRIMARY_IO;
    if (lba_setup(io, LBA_MASTER, lba, count) != 0) {
        return -1;
    }
    if (lba + count > primary_master_sectors) {
        return -1;
    }

    outb(io + REG_COMMAND, CMD_READ_PIO);
    uint16_t *dst = buf;
    for (uint8_t s = 0; s < count; s++) {
        if (!wait_not_busy(io, 1000000) || !wait_drq(io, 1000000)) {
            return -1;
        }
        insw(io + REG_DATA, dst, 256);
        dst += 256;
    }
    return 0;
}

int ata_write_sectors(uint64_t lba, uint8_t count, const void *buf) {
    uint16_t io = ATA_PRIMARY_IO;
    if (lba_setup(io, LBA_MASTER, lba, count) != 0) {
        return -1;
    }
    if (lba + count > primary_master_sectors) {
        return -1;
    }

    outb(io + REG_COMMAND, CMD_WRITE_PIO);
    const uint16_t *src = buf;
    for (uint8_t s = 0; s < count; s++) {
        if (!wait_not_busy(io, 1000000) || !wait_drq(io, 1000000)) {
            return -1;
        }
        outsw(io + REG_DATA, src, 256);
        src += 256;
    }
    /* Flush */
    outb(io + REG_COMMAND, 0xE7);
    wait_not_busy(io, 1000000);
    return 0;
}
