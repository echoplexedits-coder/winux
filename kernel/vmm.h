/* WINUX 11 — VMM interface */

#ifndef WINUX_VMM_H
#define WINUX_VMM_H

#include <stdint.h>
#include <stdbool.h>

#define VMM_FLAGS_KERNEL 0
#define VMM_FLAGS_USER   4  /* present|writable|user */

void     vmm_init(void);
uint64_t vmm_kernel_pml4_phys_get(void);
void     vmm_map_page(uint64_t vaddr, uint64_t paddr, uint64_t flags);
void     vmm_map_page_in(uint64_t pml4_phys, uint64_t vaddr, uint64_t paddr,
                         uint64_t flags);
void     vmm_map_huge(uint64_t vaddr, uint64_t paddr, uint64_t flags);
bool     vmm_is_mapped(uint64_t vaddr);
uint64_t vmm_phys_to_virt(uint64_t paddr);

#endif /* WINUX_VMM_H */
