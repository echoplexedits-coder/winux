/* WINUX 11 — kmalloc interface */

#ifndef WINUX_KMALLOC_H
#define WINUX_KMALLOC_H

#include <stdint.h>

void     kmalloc_init(void);
void    *kmalloc(uint64_t size);
void     kfree(void *ptr);
uint64_t kmalloc_used_bytes(void);

#endif /* WINUX_KMALLOC_H */
