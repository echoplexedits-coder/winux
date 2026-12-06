/* WINUX 11 — kernel heap (Phase 2: free-list allocator)
 *
 * kmalloc/kfree for the kernel. Grows on demand by mapping PMM pages into a
 * fixed kernel heap window (0xFFFFFE0000000000). Blocks are 16-byte aligned,
 * minimum size 32 bytes, with a header carrying size + free flag.
 *
 * This is a simple first-fit free-list allocator — deterministic, debuggable,
 * and enough for Phase 2–4 needs. A slab layer can join later for hot
 * structures without changing this interface.
 *
 * Known limitation: no coalescing with adjacent free blocks yet (Phase 2.1
 * candidate); fragmentation is bounded because blocks round to 16 bytes.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "kmalloc.h"
#include "vmm.h"
#include "pmm.h"
#include "panic.h"
#include "kprintf.h"

#define HEAP_BASE   0xFFFFFE0000000000ULL
#define HEAP_MAX    (64ULL * 1024 * 1024)   /* 64 MiB cap for now */
#define MIN_BLOCK   32
#define ALIGNMENT   16

struct block {
    uint64_t size;        /* payload size, multiple of ALIGNMENT */
    uint64_t free;
    struct block *next;
    struct block *prev;
};

static struct block *head = NULL;
static uint64_t heap_brk = HEAP_BASE;   /* next virtual page to map */
static uint64_t heap_used = 0;

static uint64_t round_up(uint64_t v, uint64_t align) {
    return (v + align - 1) & ~(align - 1);
}

static struct block *split_block(struct block *b, uint64_t need) {
    if (b->size >= need + MIN_BLOCK) {
        struct block *rest = (struct block *)((uint8_t *)b + sizeof(struct block) + need);
        rest->size = b->size - need - sizeof(struct block);
        rest->free = 1;
        rest->next = b->next;
        rest->prev = b;
        if (b->next) {
            b->next->prev = rest;
        }
        b->next = rest;
        b->size = need;
    }
    return b;
}

static void grow(uint64_t min_payload) {
    /* Map fresh pages until at least min_payload (+header) fits. */
    uint64_t want = round_up(min_payload + sizeof(struct block), 4096);
    if (heap_brk + (want) > HEAP_BASE + HEAP_MAX) {
        panicf("kmalloc: heap exhausted");
    }
    for (uint64_t off = 0; off < want; off += 4096) {
        uint64_t page = pmm_alloc_page();
        vmm_map_page(heap_brk + off, page, VMM_FLAGS_KERNEL);
        memset((void *)(heap_brk + off), 0, 4096);
    }
    heap_brk += want;
}

void kmalloc_init(void) {
    grow(8192);
    head = (struct block *)HEAP_BASE;
    head->size = heap_brk - HEAP_BASE - sizeof(struct block);
    head->free = 1;
    head->next = NULL;
    head->prev = NULL;
    kprintf("  kmalloc: heap ready, first block %llu bytes\n",
            (unsigned long long)head->size);
}

void *kmalloc(uint64_t size) {
    if (size == 0) {
        return NULL;
    }
    uint64_t need = round_up(size, ALIGNMENT);

    for (struct block *b = head; b != NULL; b = b->next) {
        if (b->free && b->size >= need) {
            split_block(b, need);
            b->free = 0;
            heap_used += b->size;
            return (uint8_t *)b + sizeof(struct block);
        }
    }

    /* Nothing fits — grow by enough for this request and retry once. */
    grow(need);
    for (struct block *b = head; b != NULL; b = b->next) {
        if (b->free && b->size >= need) {
            split_block(b, need);
            b->free = 0;
            heap_used += b->size;
            return (uint8_t *)b + sizeof(struct block);
        }
    }
    panicf("kmalloc: allocation of %llu bytes failed after grow",
           (unsigned long long)size);
    return NULL;
}

void kfree(void *ptr) {
    if (ptr == NULL) {
        return;
    }
    struct block *b = (struct block *)((uint8_t *)ptr - sizeof(struct block));
    if (b->free) {
        panicf("kfree: double free at %llx", (unsigned long long)(uint64_t)ptr);
    }
    b->free = 1;
    heap_used -= b->size;

    /* Merge with a free successor (simple coalescing, forward only). */
    while (b->next && b->next->free) {
        struct block *n = b->next;
        b->size += sizeof(struct block) + n->size;
        b->next = n->next;
        if (b->next) {
            b->next->prev = b;
        }
    }
}

uint64_t kmalloc_used_bytes(void) {
    return heap_used;
}
