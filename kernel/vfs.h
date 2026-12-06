/* WINUX 11 — VFS interface */

#ifndef WINUX_VFS_H
#define WINUX_VFS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define VFS_MAX_PATH 256
#define VFS_MAX_FD   64

/* File types */
#define VFS_TYPE_FILE 1
#define VFS_TYPE_DIR  2

/* Open flags */
#define VFS_O_RDONLY 0x1
#define VFS_O_WRONLY 0x2
#define VFS_O_RDWR   0x4

struct vfs_stat {
    uint8_t  type;      /* VFS_TYPE_* */
    uint64_t size;
    uint64_t mtime_ms;
    uint32_t perms;     /* unix-style rwx bits, enforced by FAT32 wrapper */
};

/* Each filesystem backend provides these. All paths are mount-relative. */
struct vfs_ops {
    int (*open)(void *fs, const char *path, uint32_t flags);
    int (*read)(void *fs, int fd, void *buf, uint64_t count);
    int (*write)(void *fs, int fd, const void *buf, uint64_t count);
    int (*create)(void *fs, const char *path);
    int (*delete)(void *fs, const char *path);
    int (*mkdir)(void *fs, const char *path);
    int (*stat)(void *fs, const char *path, struct vfs_stat *st);
};

void vfs_init(void);
int  vfs_mount(const char *path, const struct vfs_ops *ops, void *fs_data);
int  vfs_open(const char *path, uint32_t flags);
int  vfs_read(int fd, void *buf, uint64_t count);
int  vfs_write(int fd, const void *buf, uint64_t count);
int  vfs_create(const char *path);
int  vfs_delete(const char *path);
int  vfs_mkdir(const char *path);
int  vfs_stat(const char *path, struct vfs_stat *st);

#endif /* WINUX_VFS_H */
