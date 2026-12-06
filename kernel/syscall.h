/* WINUX 11 — syscall interface */

#ifndef WINUX_SYSCALL_H
#define WINUX_SYSCALL_H

#include <stdint.h>

void     syscall_init(void);
uint64_t syscall_dispatch(uint64_t nr, uint64_t a1, uint64_t a2, uint64_t a3);

#endif /* WINUX_SYSCALL_H */
