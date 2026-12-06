/* WINUX 11 — virtual memory manager (Phase 4)
 *
 * Layered on the PMM. Owns the kernel PML4 (HHDM as 2MiB huge pages) and,
 * since Phase 4, maps pages into *any* PML4 — the user-space builder for
 * per-process address spaces. All table access goes through the HHDM with
 * physical addresses; CR3 installs use physical addresses directly.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "vmm.h"
#include "pmm.h"
#include "panic.h"
#include "kprintf.h"

#define HUGE_SIZE    (2ULL * 1024 * 1024)
#define PRESENT      0x01ULL
#define WRITABLE     0x02ULL
#define USER         0x04ULL
#define HUGE         0x80ULL
#define ADDR_MASK    0x000FFFFFFFFFF000ULL

extern uint64_t g_hhdm_offset;

static uint64_t kernel_pml4_phys = 0;

static inline uint64_t hhdm(uint64_t phys) {
    return g_hhdm_offset + phys;
}

static inline void flush_tlb(uint64_t vaddr) {
    __asm__ volatile ("invlpg (%0)" : : "r"(vaddr) : "memory");
}

static void zero_table(uint64_t table_phys) {
    uint64_t *p = (uint64_t *)hhdm(table_phys);
    for (int i = 0; i < 512; i++) {
        p[i] = 0;
    }
}

static inline uint64_t entry_read(uint64_t table_phys, int idx) {
    return ((uint64_t *)hhdm(table_phys))[idx];
}

static inline void entry_write(uint64_t table_phys, int idx, uint64_t val) {
    ((uint64_t *)hhdm(table_phys))[idx] = val;
}

static int level_index(uint64_t vaddr, int level) {
    /* level 3 = PML4, 2 = PDPT, 1 = PD, 0 = PT */
    return (int)((vaddr >> (12 + 9 * level)) & 0x1FF);
}

static uint64_t walk_create(uint64_t table_phys, int idx) {
    uint64_t entry = entry_read(table_phys, idx);
    if (!(entry & PRESENT)) {
        uint64_t page = pmm_alloc_page();
        zero_table(page);
        entry_write(table_phys, idx, page | PRESENT | WRITABLE);
        entry = entry_read(table_phys, idx);
    }
    return entry & ADDR_MASK;
}

static uint64_t walk_probe(uint64_t table_phys, int idx) {
    uint64_t entry = entry_read(table_phys, idx);
    if (!(entry & PRESENT)) {
        return 0;
    }
    return entry & ADDR_MASK;
}

void vmm_init(void) {
    kernel_pml4_phys = pmm_alloc_page();
    zero_table(kernel_pml4_phys);

    for (uint64_t phys = 0; phys < (4ULL << 30); phys += HUGE_SIZE) {
        vmm_map_huge(g_hhdm_offset + phys, phys, VMM_FLAGS_KERNEL);
    }

    __asm__ volatile ("mov %0, %%cr3" : : "r"(kernel_pml4_phys) : "memory");

    kprintf("  vmm: kernel PML4 active (phys %llx), hhdm %llx\n",
            (unsigned long long)kernel_pml4_phys,
            (unsigned long long)g_hhdm_offset);
}

uint64_t vmm_kernel_pml4_phys_get(void) {
    return kernel_pml4_phys;
}

/* Map into an explicit address space (kernel if pml4==0). */
static uint64_t resolve_root(uint64_t pml4_phys) {
    return pml4_phys == 0 ? kernel_pml4_phys : pml4_phys;
}

void vmm_map_page(uint64_t vaddr, uint64_t paddr, uint64_t flags) {
    vmm_map_page_in(0, vaddr, paddr, flags);
}

void vmm_map_page_in(uint64_t pml4_phys, uint64_t vaddr, uint64_t paddr,
                     uint64_t flags) {
    if (vaddr & 0xFFF) { panicf("vmm: unaligned vaddr"); }
    if (paddr & 0xFFF) { panicf("vmm: unaligned paddr"); }

    uint64_t root = resolve_root(pml4_phys);
    uint64_t pdpt = walk_create(root, level_index(vaddr, 3));
    uint64_t pd   = walk_create(pdpt, level_index(vaddr, 2));
    uint64_t pt   = walk_create(pd,   level_index(vaddr, 1));

    entry_write(pt, level_index(vaddr, 0), paddr | PRESENT | WRITABLE | flags);
    flush_tlb(vaddr);
}

void vmm_map_huge(uint64_t vaddr, uint64_t paddr, uint64_t flags) {
    if (vaddr & 0x1FFFFF) { panicf("vmm: huge map unaligned vaddr"); }
    if (paddr & 0x1FFFFF) { panicf("vmm: huge map unaligned paddr"); }

    uint64_t pdpt = walk_create(kernel_pml4_phys, level_index(vaddr, 3));
    uint64_t pd   = walk_create(pdpt, level_index(vaddr, 2));

    entry_write(pd, level_index(vaddr, 1),
                paddr | PRESENT | WRITABLE | HUGE | flags);
    flush_tlb(vaddr);
}

bool vmm_is_mapped(uint64_t vaddr) {
    uint64_t pdpt = walk_probe(kernel_pml4_phys, level_index(vaddr, 3));
    if (!pdpt) return false;
    uint64_t pd = walk_probe(pdpt, level_index(vaddr, 2));
    if (!pd) return false;

    uint64_t entry = entry_read(pd, level_index(vaddr, 1));
    if (!(entry & PRESENT)) return false;
    if (entry & HUGE) return true;

    uint64_t pt = entry & ADDR_MASK;
    return (entry_read(pt, level_index(vaddr, 0)) & PRESENT) != 0;
}

uint64_t vmm_phys_to_virt(uint64_t paddr) {
    return g_hhdm_offset + paddr;
}
