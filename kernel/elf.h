/* WINUX 11 — ELF loader interface */

#ifndef WINUX_ELF_H
#define WINUX_ELF_H

#include <stdint.h>

int elf_load_user(const uint8_t *image, uint64_t image_len,
                  uint64_t *out_pml4, uint64_t *out_entry, uint64_t *out_stack);
const uint8_t *elf_find_module(const char *name, uint64_t *out_len);

#endif /* WINUX_ELF_H */
