/* WINUX 11 — virtual memory manager (Phase 2: PML4 paging)
 *
 * Layered on the PMM. Owns a kernel PML4 that permanently keeps the Limine
 * higher-half direct map (all physical memory at HHDM offset) and can map
 * arbitrary (virt -> phys) 2MiB-page regions for kernel use. User address
 * spaces arrive in Phase 4 (per-process PML4 + copy-on-write later).
 *
 * Design notes:
 *  - 4-level paging, 2MiB pages (huge pages) for kernel regions.
 *  - The kernel HHDM never changes after boot: it is the direct map.
 *  - Activates a *new* PML4 built by us rather than trusting the bootloader's
 *    tables to persist — this makes later VMM features additive, not breaks.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "vmm.h"
#include "pmm.h"
#include "panic.h"
#include "kprintf.h"

#define PAGE_SIZE    4096ULL
#define HUGE_SIZE    (2 * 1024 * 1024ULL)
#define PRESENT      0x01ULL
#define WRITABLE     0x02ULL
#define HUGE         0x80ULL
#define USER         0x04ULL

extern uint64_t g_hhdm_offset;

static uint64_t *kernel_pml4 = NULL;   /* HHDM pointer */

static inline uint64_t *entry_ptr(uint64_t *table, uint64_t idx) {
    /* Tables live in physical pages; access them through the HHDM. */
    return (uint64_t *)(g_hhdm_offset + ((uint64_t)table & 0x000FFFFFFFFFF000ULL)
                        + idx * 8);
}

static inline void flush_tlb(uint64_t vaddr) {
    __asm__ volatile ("invlpg (%0)" : : "r"(vaddr) : "memory");
}

static void zero_table(uint64_t *table) {
    uint64_t *p = (uint64_t *)(g_hhdm_offset + ((uint64_t)table & 0x000FFFFFFFFFF000ULL));
    for (int i = 0; i < 512; i++) {
        p[i] = 0;
    }
}

void vmm_init(void) {
    kernel_pml4 = (uint64_t *)pmm_alloc_page();
    zero_table(kernel_pml4);

    /* Identity-map nothing; the kernel runs entirely in the higher half.
     * Recreate the HHDM: all physical memory mapped at g_hhdm_offset with
     * huge pages. We walk the PMM's usable range conservatively: map the
     * first 4 GiB of physical memory via 512 huge pages (QEMU test setups
     * are well under this; physical ranges beyond it are not touched here).
     */
    for (uint64_t phys = 0; phys < (4ULL << 30); phys += HUGE_SIZE) {
        vmm_map_huge(g_hhdm_offset + phys, phys, VMM_FLAGS_KERNEL);
    }

    /* Load our PML4 and keep the HHDM valid from here on. */
    __asm__ volatile (
        "mov %0, %%cr3\n"
        : : "r"((uint64_t)kernel_pml4) : "memory");
    (void)flush_tlb;

    kprintf("  vmm: kernel PML4 active at phys %llx, hhdm %llx\n",
            (unsigned long long)(uint64_t)kernel_pml4,
            (unsigned long long)g_hhdm_offset);
}

static int level_index(uint64_t vaddr, int level) {
    /* level 3 = PML4, 2 = PDPT, 1 = PD, 0 = PT */
    return (int)((vaddr >> (12 + 9 * level)) & 0x1FF);
}

static uint64_t *walk_create(uint64_t *table, int idx, uint64_t flags) {
    uint64_t *entry = entry_ptr(table, idx);
    if (!(*entry & PRESENT)) {
        uint64_t page = pmm_alloc_page();
        zero_table((uint64_t *)page);
        *entry = page | PRESENT | WRITABLE | flags;
    }
    return (uint64_t *)(*entry & 0x000FFFFFFFFFF000ULL);
}

void vmm_map_page(uint64_t vaddr, uint64_t paddr, uint64_t flags) {
    if (vaddr & 0xFFF) { panicf("vmm: unaligned vaddr %llx", (unsigned long long)vaddr); }
    if (paddr & 0xFFF) { panicf("vmm: unaligned paddr %llx", (unsigned long long)paddr); }

    uint64_t *pml4 = kernel_pml4;
    uint64_t *pdpt = walk_create(pml4, level_index(vaddr, 3), 0);
    uint64_t *pd   = walk_create(pdpt, level_index(vaddr, 2), 0);
    uint64_t *pt   = walk_create(pd,   level_index(vaddr, 1), 0);

    uint64_t *entry = entry_ptr(pt, level_index(vaddr, 0));
    *entry = paddr | PRESENT | WRITABLE | flags;
    flush_tlb(vaddr);
}

void vmm_map_huge(uint64_t vaddr, uint64_t paddr, uint64_t flags) {
    if (vaddr & 0x1FFFFF) { panicf("vmm: huge map unaligned vaddr"); }
    if (paddr & 0x1FFFFF) { panicf("vmm: huge map unaligned paddr"); }

    uint64_t *pml4 = kernel_pml4;
    uint64_t *pdpt = walk_create(pml4, level_index(vaddr, 3), 0);
    uint64_t *pd   = walk_create(pdpt, level_index(vaddr, 2), 0);

    uint64_t *entry = entry_ptr(pd, level_index(vaddr, 1));
    *entry = paddr | PRESENT | WRITABLE | HUGE | flags;
    flush_tlb(vaddr);
}

bool vmm_is_mapped(uint64_t vaddr) {
    uint64_t *pml4 = kernel_pml4;
    uint64_t *pdpt = walk_probe(pml4, level_index(vaddr, 3));
    if (!pdpt) return false;
    uint64_t *pd = walk_probe(pdpt, level_index(vaddr, 2));
    if (!pd) return false;
    uint64_t *entry = entry_ptr(pd, level_index(vaddr, 1));
    if (!(*entry & PRESENT)) return false;
    if (*entry & HUGE) return true;
    uint64_t *pt = (uint64_t *)(*entry & 0x000FFFFFFFFFF000ULL);
    uint64_t *leaf = entry_ptr(pt, level_index(vaddr, 0));
    return (*leaf & PRESENT) != 0;
}

static uint64_t *walk_probe(uint64_t *table, int idx) {
    uint64_t *entry = entry_ptr(table, idx);
    if (!(*entry & PRESENT)) return NULL;
    return (uint64_t *)(*entry & 0x000FFFFFFFFFF000ULL);
}
