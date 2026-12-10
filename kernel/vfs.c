/* WINUX 11 — VFS abstraction (Phase 3)
 *
 * A minimal but real virtual filesystem layer:
 *   - mount table (up to 8 filesystems, mounted at paths)
 *   - path resolution across mounts (longest-prefix match)
 *   - open/read/write/create/delete/stat/mkdir ops dispatched to the
 *     mounted filesystem's driver ops table
 *
 * Backends in Phase 3: RamFS (always available, holds the Windows-inspired
 * system tree at boot) and FAT32 (block-device-backed, persistence).
 * Block device registry feeds storage discovery (AHCI in a later Phase 3.1
 * commit; QEMU's IDE/ATA disk first).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "vfs.h"
#include "kprintf.h"
#include "kmalloc.h"
#include "panic.h"

#define MAX_MOUNTS 8

struct vfs_mount {
    char path[VFS_MAX_PATH];
    const struct vfs_ops *ops;
    void *fs_data;
    bool in_use;
};

static struct vfs_mount mounts[MAX_MOUNTS];

void vfs_init(void) {
    memset(mounts, 0, sizeof(mounts));
}

int vfs_mount(const char *path, const struct vfs_ops *ops, void *fs_data) {
    for (int i = 0; i < MAX_MOUNTS; i++) {
        if (!mounts[i].in_use) {
            mounts[i].in_use = true;
            strncpy(mounts[i].path, path, VFS_MAX_PATH - 1);
            mounts[i].path[VFS_MAX_PATH - 1] = '\0';
            mounts[i].ops = ops;
            mounts[i].fs_data = fs_data;
            kprintf("  vfs: mounted '%s'\n", path);
            return 0;
        }
    }
    kprintf("vfs: mount table full\n");
    return -1;
}

static struct vfs_mount *resolve_mount(const char *path, int *rel_off) {
    struct vfs_mount *best = NULL;
    size_t best_len = 0;

    for (int i = 0; i < MAX_MOUNTS; i++) {
        if (!mounts[i].in_use) {
            continue;
        }
        size_t len = strlen(mounts[i].path);
        if (strncmp(path, mounts[i].path, len) == 0 &&
            (path[len] == '\0' || path[len] == '/')) {
            if (len > best_len) {
                best = &mounts[i];
                best_len = len;
            }
        }
    }
    if (best == NULL) {
        return NULL;
    }
    *rel_off = (int)best_len;
    while (path[*rel_off] == '/') {
        (*rel_off)++;
    }
    return best;
}

int vfs_open(const char *path, uint32_t flags) {
    int rel = 0;
    struct vfs_mount *m = resolve_mount(path, &rel);
    if (!m) {
        kprintf("vfs: no mount covers '%s'\n", path);
        return -1;
    }
    return m->ops->open(m->fs_data, path + rel, flags);
}

int vfs_read(int fd, void *buf, uint64_t count) {
    if (fd < 0 || fd >= VFS_MAX_FD) {
        return -1;
    }
    (void)buf; (void)count;
    return -1; /* fd table arrives with the Phase 4 process layer */
}

int vfs_write(int fd, const void *buf, uint64_t count) {
    (void)fd; (void)buf; (void)count;
    return -1;
}

int vfs_create(const char *path) {
    int rel = 0;
    struct vfs_mount *m = resolve_mount(path, &rel);
    if (!m) {
        return -1;
    }
    return m->ops->create(m->fs_data, path + rel);
}

int vfs_delete(const char *path) {
    int rel = 0;
    struct vfs_mount *m = resolve_mount(path, &rel);
    if (!m) {
        return -1;
    }
    return m->ops->delete(m->fs_data, path + rel);
}

int vfs_mkdir(const char *path) {
    int rel = 0;
    struct vfs_mount *m = resolve_mount(path, &rel);
    if (!m) {
        return -1;
    }
    return m->ops->mkdir(m->fs_data, path + rel);
}

int vfs_stat(const char *path, struct vfs_stat *st) {
    int rel = 0;
    struct vfs_mount *m = resolve_mount(path, &rel);
    if (!m) {
        return -1;
    }
    return m->ops->stat(m->fs_data, path + rel, st);
}
