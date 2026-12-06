/* WINUX 11 — physical memory manager (Phase 1: bitmap allocator)
 *
 * Builds a bitmap of 4096-byte pages from the Limine memory map. Allocates
 * linearly from the first free page and frees back to the bitmap. No
 * multiprocessor locking yet (single-CPU boot, no SMP in Phase 1).
 *
 * Limitations (documented per project rules):
 *   - first-fit only, no best-fit regions
 *   - bootloader-reclaimable memory treated as reserved until Phase 2
 *   - alignment beyond page granularity not supported yet
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "pmm.h"
#include "panic.h"
#include "kprintf.h"
#include "limine.h"

#define PAGE_SIZE 4096ULL

extern uint64_t g_hhdm_offset;
#define HHDM(x) ((uint64_t)(x) + g_hhdm_offset)

static uint8_t  *pmm_bitmap = NULL;      /* HHDM pointer */
static uint64_t  pmm_bitmap_pages = 0;   /* bitmap capacity in pages */
static uint64_t  pmm_last_free = 0;      /* rotation hint */
static uint64_t  pmm_total_usable = 0;   /* bytes */
static uint64_t  pmm_free_pages = 0;

static inline void bitmap_set(uint64_t page) {
    pmm_bitmap[page >> 3] |= (uint8_t)(1u << (page & 7));
}

static inline void bitmap_clear(uint64_t page) {
    pmm_bitmap[page >> 3] &= (uint8_t)~(1u << (page & 7));
}

static inline bool bitmap_test(uint64_t page) {
    return (pmm_bitmap[page >> 3] >> (page & 7)) & 1u;
}

static bool region_is_usable(uint64_t type) {
    return type == LIMINE_MEMMAP_USABLE ||
           type == LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE;
}

void pmm_init(struct limine_memmap_response *memmap, uint64_t hhdm_offset) {
    if (memmap == NULL || memmap->entry_count == 0) {
        panicf("pmm: empty memory map");
    }
    (void)hhdm_offset;

    /* Pass 1: total usable pages, so we can size the bitmap. */
    uint64_t total_pages = 0;
    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        struct limine_memmap_entry *e = memmap->entries[i];
        if (region_is_usable(e->type)) {
            total_pages += e->length / PAGE_SIZE;
            pmm_total_usable += e->length;
        }
    }
    if (total_pages == 0) {
        panicf("pmm: no usable memory in map");
    }

    /* Pass 2: find a usable region big enough for the bitmap; keep it. */
    uint64_t bitmap_bytes = (total_pages + 7) / 8;
    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        struct limine_memmap_entry *e = memmap->entries[i];
        if (region_is_usable(e->type) && e->length >= bitmap_bytes) {
            pmm_bitmap = (uint8_t *)HHDM(e->base);
            break;
        }
    }
    if (pmm_bitmap == NULL) {
        panicf("pmm: no region large enough for bitmap (%llu bytes)",
               (unsigned long long)bitmap_bytes);
    }

    /* Assume all pages used, then whitelist the usable ones. */
    memset(pmm_bitmap, 0xFF, bitmap_bytes);

    for (uint64_t i = 0; i < memmap->entry_count; i++) {
        struct limine_memmap_entry *e = memmap->entries[i];
        if (!region_is_usable(e->type)) {
            continue;
        }
        uint64_t count = e->length / PAGE_SIZE;
        uint64_t base_page = e->base / PAGE_SIZE;
        for (uint64_t p = 0; p < count; p++) {
            bitmap_clear(base_page + p);
            pmm_free_pages++;
        }
    }

    /* Consume the bitmap's own pages so nothing else gets them. */
    uint64_t bitmap_pages = (bitmap_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t bitmap_base_page = ((uint64_t)pmm_bitmap - g_hhdm_offset) / PAGE_SIZE;
    for (uint64_t p = 0; p < bitmap_pages; p++) {
        if (!bitmap_test(bitmap_base_page + p)) {
            bitmap_set(bitmap_base_page + p);
            pmm_free_pages--;
        }
    }

    kprintf("  pmm: %llu pages free (%llu KiB), bitmap at %llx\n",
            (unsigned long long)pmm_free_pages,
            (unsigned long long)(pmm_free_pages * PAGE_SIZE / 1024),
            (unsigned long long)(uint64_t)pmm_bitmap);

    if (pmm_free_pages == 0) {
        panicf("pmm: zero free pages after init");
    }
}

uint64_t pmm_alloc_page(void) {
    if (pmm_free_pages == 0) {
        panicf("pmm: out of memory");
    }
    uint64_t total = pmm_bitmap_pages;
    for (uint64_t i = 0; i < total; i++) {
        uint64_t page = (pmm_last_free + i) % total;
        if (!bitmap_test(page)) {
            bitmap_set(page);
            pmm_free_pages--;
            pmm_last_free = (page + 1) % total;
            return page * PAGE_SIZE;
        }
    }
    panicf("pmm: bitmap inconsistency");
    return 0;
}

void pmm_free_page(uint64_t phys) {
    if (phys % PAGE_SIZE != 0) {
        panicf("pmm: free of unaligned page %llx", (unsigned long long)phys);
    }
    uint64_t page = phys / PAGE_SIZE;
    if (page >= pmm_bitmap_pages) {
        panicf("pmm: free of out-of-range page %llx", (unsigned long long)phys);
    }
    if (!bitmap_test(page)) {
        panicf("pmm: double free of page %llx", (unsigned long long)phys);
    }
    bitmap_clear(page);
    pmm_free_pages++;
    pmm_last_free = page;
}

uint64_t pmm_usable_bytes(void) {
    return pmm_total_usable;
}

uint64_t pmm_free_bytes(void) {
    return pmm_free_pages * PAGE_SIZE;
}
