/* WINUX 11 — PMM interface */

#ifndef WINUX_PMM_H
#define WINUX_PMM_H

#include <stdint.h>

struct limine_memmap_response;

void     pmm_init(struct limine_memmap_response *memmap, uint64_t hhdm_offset);
uint64_t pmm_alloc_page(void);
void     pmm_free_page(uint64_t phys);
uint64_t pmm_usable_bytes(void);
uint64_t pmm_free_bytes(void);

#endif /* WINUX_PMM_H */
