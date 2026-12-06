/* WINUX 11 — Limine boot protocol structures (extended for Phase 4).
 * Subset written to match the Limine boot protocol spec (v8 binary branch).
 */

#ifndef WINUX_LIMINE_H
#define WINUX_LIMINE_H

#include <stdint.h>
#include <stddef.h>

#define LIMINE_COMMON_MAGIC_0 0xc7b1d30eu
#define LIMINE_COMMON_MAGIC_1 0x809dc966u

#define LIMINE_FRAMEBUFFER_REQUEST_MAGIC 0x9d582b5cu
#define LIMINE_MEMMAP_REQUEST_MAGIC      0x67cf3d9du
#define LIMINE_EXECUTABLE_CMDLINE_REQUEST_MAGIC 0x51968709u
#define LIMINE_HHDM_REQUEST_MAGIC        0x48dcf1cbu
#define LIMINE_MODULE_REQUEST_MAGIC       0x3e63e2c5u
#define LIMINE_KERNEL_ADDRESS_REQUEST_MAGIC 0x0d1f69a6u

#define LIMINE_MEMMAP_USABLE                 0
#define LIMINE_MEMMAP_RESERVED               1
#define LIMINE_MEMMAP_ACPI_RECLAIMABLE       2
#define LIMINE_MEMMAP_ACPI_NVS               3
#define LIMINE_MEMMAP_BAD_MEMORY             4
#define LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE 5
#define LIMINE_MEMMAP_EXECUTABLE_AND_MODULES 6

struct limine_framebuffer {
    uint8_t *address;
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint16_t bpp;
    uint8_t memory_model; /* 1 = RGB */
    uint8_t red_mask_size;
    uint8_t red_mask_shift;
    uint8_t green_mask_size;
    uint8_t green_mask_shift;
    uint8_t blue_mask_size;
    uint8_t blue_mask_shift;
    uint8_t _reserved[7];
    uint64_t edid_size;
    uint8_t *edid;
};

struct limine_framebuffer_response {
    uint64_t revision;
    uint64_t framebuffer_count;
    struct limine_framebuffer **framebuffers;
};

struct limine_memmap_entry {
    uint64_t base;
    uint64_t length;
    uint64_t type;
};

struct limine_memmap_response {
    uint64_t revision;
    uint64_t entry_count;
    struct limine_memmap_entry **entries;
};

struct limine_hhdm_response {
    uint64_t revision;
    uint64_t offset;
};

struct limine_executable_cmdline_response {
    uint64_t revision;
    char *string;
};

struct limine_module {
    uint64_t revision;
    uint64_t address;    /* physical */
    uint64_t size;
    char *path;
    char *cmdline;
};

struct limine_module_response {
    uint64_t revision;
    uint64_t module_count;
    struct limine_module **modules;
};

struct limine_kernel_address_response {
    uint64_t revision;
    uint64_t physical_base;
    uint64_t virtual_base;
};

#endif /* WINUX_LIMINE_H */
