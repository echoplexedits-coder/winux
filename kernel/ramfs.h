/* WINUX 11 — RamFS interface */

#ifndef WINUX_RAMFS_H
#define WINUX_RAMFS_H

#include <stdint.h>
#include <stddef.h>

#include "vfs.h"

extern const struct vfs_ops ramfs_ops;

int      ramfs_init(void);
int      ramfs_write_file(const char *path, const void *buf, uint64_t len);
uint64_t ramfs_read_file(const char *path, void *buf, uint64_t maxlen);

#endif /* WINUX_RAMFS_H */
