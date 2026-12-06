/* WINUX 11 — ELF64 loader (Phase 4)
 *
 * Loads static ELF64 executables into a fresh user address space:
 *  - own PML4: kernel higher half shared (via copying the kernel's PML4
 *    upper 256 entries), user pages mapped USER|RW
 *  - zeroed bss handling, PT_LOAD segment copy from the file image
 *  - user stack (4 pages) at a fixed low address
 *  - ring-3 entry via a constructed iretq frame
 *
 * Where do user binaries come from? Phase 4 part 1 embeds a tiny static
 * "hello" test user program image (built by userland/hello) into the ISO
 * via Limine modules; the loader pulls it from module memory. A general
 * "load from /Program Files" path arrives with the app registry (Phase 8).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "elf.h"
#include "vmm.h"
#include "pmm.h"
#include "kmalloc.h"
#include "kprintf.h"
#include "panic.h"
#include "task.h"
#include "gdt.h"
#include "limine.h"

#define USER_STACK_TOP   0x0000700000000000ULL
#define USER_STACK_PAGES 4

/* Extra Limine request: modules (user binaries arrive as boot modules). */
__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} module_request = {
    .id = {LIMINE_MODULE_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

extern uint64_t g_hhdm_offset;
extern uint64_t vmm_kernel_pml4_phys_get(void);

struct elf64_ehdr {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff;
    uint32_t e_flags, e_ehsize, e_phentsize, e_phnum;
    uint32_t e_shentsize, e_shnum, e_shstrndx;
} __attribute__((packed));

struct elf64_phdr {
    uint32_t p_type, p_flags;
    uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} __attribute__((packed));

#define PT_LOAD 1
#define ELF_CLASS_64 2
#define EM_X86_64   62

/* Copy the kernel's upper-half entries into a fresh PML4 so kernel code
 * stays mapped in user address spaces (needed for syscalls/interrupts). */
static uint64_t user_pml4_clone_kernel(void) {
    uint64_t pml4_phys = pmm_alloc_page();
    uint64_t *dst = (uint64_t *)(g_hhdm_offset + pml4_phys);
    uint64_t kernel_pml4 = vmm_kernel_pml4_phys_get();
    uint64_t *src = (uint64_t *)(g_hhdm_offset + kernel_pml4);

    memset(dst, 0, 4096);
    for (int i = 256; i < 512; i++) {
        dst[i] = src[i];
    }
    return pml4_phys;
}

/* Map one user page (allocates physical + clears). */
static void map_user_page(uint64_t pml4_phys, uint64_t vaddr) {
    uint64_t paddr = pmm_alloc_page();
    vmm_map_page_in(pml4_phys, vaddr, paddr, VMM_FLAGS_USER);
    memset((void *)(g_hhdm_offset + paddr), 0, 4096);
}

int elf_load_user(const uint8_t *image, uint64_t image_len,
                  uint64_t *out_pml4, uint64_t *out_entry, uint64_t *out_stack) {
    if (image_len < sizeof(struct elf64_ehdr)) {
        return -1;
    }
    const struct elf64_ehdr *eh = (const struct elf64_ehdr *)image;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L'  || eh->e_ident[3] != 'F') {
        kprintf("elf: bad magic\n");
        return -1;
    }
    if (eh->e_ident[4] != ELF_CLASS_64 || eh->e_machine != EM_X86_64) {
        kprintf("elf: not x86_64 ELF64\n");
        return -1;
    }
    if (eh->e_phnum == 0 || eh->e_phoff == 0) {
        return -1;
    }

    uint64_t pml4 = user_pml4_clone_kernel();

    /* Load every PT_LOAD segment into user pages. */
    const struct elf64_phdr *ph =
        (const struct elf64_phdr *)(image + eh->e_phoff);
    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD) {
            continue;
        }
        if (ph[i].p_vaddr >= 0x0000800000000000ULL) {
            kprintf("elf: segment vaddr out of user range\n");
            return -1;
        }
        /* Map pages covering [vaddr, vaddr+memsz). */
        uint64_t start = ph[i].p_vaddr & ~0xFFFULL;
        uint64_t end = (ph[i].p_vaddr + ph[i].p_memsz + 0xFFF) & ~0xFFFULL;
        for (uint64_t v = start; v < end; v += 4096) {
            map_user_page(pml4, v);
        }
        /* Copy file data; bss is already zeroed by map_user_page. */
        uint8_t *dst = (uint8_t *)ph[i].p_vaddr;
        /* NOTE: dst is a user address — valid only after CR3 switch. For
         * Phase 4 we copy through the loader's temporary window: the
         * simplest correct route is switching CR3 during the copy. */
        uint64_t saved_cr3;
        __asm__ volatile ("mov %%cr3, %0" : "=r"(saved_cr3));
        __asm__ volatile ("mov %0, %%cr3" : : "r"(pml4) : "memory");
        memcpy(dst, image + ph[i].p_offset, ph[i].p_filesz);
        __asm__ volatile ("mov %0, %%cr3" : : "r"(saved_cr3) : "memory");
    }

    /* User stack: map pages below USER_STACK_TOP. */
    for (int i = 0; i < USER_STACK_PAGES; i++) {
        map_user_page(pml4, USER_STACK_TOP - (i + 1) * 4096);
    }

    *out_pml4 = pml4;
    *out_entry = eh->e_entry;
    *out_stack = USER_STACK_TOP - 16;  /* below the guard alignment */
    return 0;
}

/* Find a boot module by name prefix. */
const uint8_t *elf_find_module(const char *name, uint64_t *out_len) {
    if (module_request.response == 0) {
        return NULL;
    }
    struct limine_module_response *resp =
        (struct limine_module_response *)module_request.response;
    for (uint64_t i = 0; i < resp->module_count; i++) {
        struct limine_module *m = resp->modules[i];
        if (strncmp(m->path, name, strlen(name)) == 0) {
            *out_len = m->size;
            return (const uint8_t *)m->address;
        }
    }
    return NULL;
}
