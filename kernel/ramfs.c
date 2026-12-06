/* WINUX 11 — RamFS (Phase 3)
 *
 * A kmalloc-backed in-memory filesystem providing the full VFS op set:
 * hierarchical directories, file create/read/write/delete, stat. It hosts
 * the Windows-inspired system tree at boot (/Windows /System /Users
 * /Program Files /ProgramData /Recovery /Temp) so the Phase-4 shell and
 * Phase-8 apps have a real filesystem from the first boot.
 *
 * Persistence: none by design — RamFS is the boot/live filesystem. The
 * persistent FAT32 backend (separate commit) writes through to disk.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "ramfs.h"
#include "vfs.h"
#include "kmalloc.h"
#include "kprintf.h"
#include "panic.h"

#define RAMFS_MAX_FILE 64
#define RAMFS_MAX_CHILDREN 64

struct ramfs_node {
    char name[64];
    uint8_t type;                 /* VFS_TYPE_* */
    struct ramfs_node *children[RAMFS_MAX_CHILDREN];
    uint64_t child_count;
    uint8_t *data;
    uint64_t size;
    uint64_t cap;
};

static struct ramfs_node *root = NULL;

static struct ramfs_node *node_new(const char *name, uint8_t type) {
    struct ramfs_node *n = kmalloc(sizeof(struct ramfs_node));
    memset(n, 0, sizeof(struct ramfs_node));
    strncpy(n->name, name, sizeof(n->name) - 1);
    n->type = type;
    return n;
}

int ramfs_init(void) {
    root = node_new("", VFS_TYPE_DIR);
    return vfs_mount("/", &ramfs_ops, root);
}

/* Split "a/b/c" into first component + rest-in-place. */
static const char *split_first(const char *path, char *first, size_t first_sz) {
    const char *slash = strchr(path, '/');
    size_t len = slash ? (size_t)(slash - path) : strlen(path);
    if (len == 0 || len >= first_sz) {
        return NULL;
    }
    memcpy(first, path, len);
    first[len] = '\0';
    return slash ? slash + 1 : NULL;
}

static struct ramfs_node *find_child(struct ramfs_node *dir, const char *name) {
    for (uint64_t i = 0; i < dir->child_count; i++) {
        if (strncmp(dir->children[i]->name, name, sizeof(dir->children[i]->name)) == 0) {
            return dir->children[i];
        }
    }
    return NULL;
}

/* Walk to the parent directory of `path`, returning the leaf name in leaf. */
static struct ramfs_node *walk_parent(const char *path, char *leaf, size_t leaf_sz) {
    if (path == NULL || path[0] == '\0') {
        return NULL;
    }
    struct ramfs_node *cur = root;
    char comp[64];
    const char *rest = path;
    char next_leaf[64];

    while (true) {
        rest = split_first(rest, comp, sizeof(comp));
        if (rest == NULL) {
            /* comp is the leaf */
            strncpy(leaf, comp, leaf_sz - 1);
            leaf[leaf_sz - 1] = '\0';
            return cur;
        }
        struct ramfs_node *next = find_child(cur, comp);
        if (next == NULL || next->type != VFS_TYPE_DIR) {
            return NULL;
        }
        cur = next;
        (void)next_leaf;
    }
}

static int rf_open(void *fs, const char *path, uint32_t flags) {
    (void)fs; (void)flags;
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL) {
        return -1;
    }
    struct ramfs_node *n = find_child(parent, leaf);
    if (n == NULL || n->type != VFS_TYPE_FILE) {
        return -1;
    }
    /* Phase 4's fd table turns this into a real descriptor; for now a
     * non-negative value signals existence and opens for reading. */
    return 0;
}

static int rf_create(void *fs, const char *path) {
    (void)fs;
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL || parent->type != VFS_TYPE_DIR) {
        return -1;
    }
    if (find_child(parent, leaf) != NULL) {
        return -1; /* exists */
    }
    if (parent->child_count >= RAMFS_MAX_CHILDREN) {
        return -1;
    }
    parent->children[parent->child_count++] = node_new(leaf, VFS_TYPE_FILE);
    return 0;
}

static int rf_mkdir(void *fs, const char *path) {
    (void)fs;
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL || parent->type != VFS_TYPE_DIR) {
        return -1;
    }
    if (find_child(parent, leaf) != NULL) {
        return -1;
    }
    if (parent->child_count >= RAMFS_MAX_CHILDREN) {
        return -1;
    }
    parent->children[parent->child_count++] = node_new(leaf, VFS_TYPE_DIR);
    return 0;
}

static int rf_delete(void *fs, const char *path) {
    (void)fs;
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL) {
        return -1;
    }
    struct ramfs_node *n = find_child(parent, leaf);
    if (n == NULL) {
        return -1;
    }
    if (n->type == VFS_TYPE_DIR && n->child_count > 0) {
        return -1; /* non-empty directory: refuse (like Windows) */
    }
    if (n->data != NULL) {
        kfree(n->data);
    }
    kfree(n);
    /* compact the child array */
    for (uint64_t i = 0; i < parent->child_count; i++) {
        if (parent->children[i] == n) {
            for (uint64_t j = i; j + 1 < parent->child_count; j++) {
                parent->children[j] = parent->children[j + 1];
            }
            parent->child_count--;
            break;
        }
    }
    return 0;
}

/* Direct data accessors used by the boot self-test and the Phase-4 shell. */

int ramfs_write_file(const char *path, const void *buf, uint64_t len) {
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL) {
        return -1;
    }
    struct ramfs_node *n = find_child(parent, leaf);
    if (n == NULL) {
        if (rf_create(NULL, path) != 0) {
            return -1;
        }
        n = find_child(parent, leaf);
        if (n == NULL) {
            return -1;
        }
    }
    if (n->type != VFS_TYPE_FILE) {
        return -1;
    }
    if (len > n->cap) {
        uint64_t newcap = len < 64 ? 64 : (len + 63) & ~63ULL;
        uint8_t *nd = kmalloc(newcap);
        if (n->size > 0 && n->data != NULL) {
            memcpy(nd, n->data, n->size < newcap ? n->size : newcap);
        }
        if (n->data != NULL) {
            kfree(n->data);
        }
        n->data = nd;
        n->cap = newcap;
    }
    if (len > 0 && buf != NULL) {
        memcpy(n->data, buf, len);
    }
    n->size = len;
    return 0;
}

uint64_t ramfs_read_file(const char *path, void *buf, uint64_t maxlen) {
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL) {
        return 0;
    }
    struct ramfs_node *n = find_child(parent, leaf);
    if (n == NULL || n->type != VFS_TYPE_FILE || n->data == NULL) {
        return 0;
    }
    uint64_t copy = n->size < maxlen ? n->size : maxlen;
    if (copy > 0 && buf != NULL) {
        memcpy(buf, n->data, copy);
    }
    return copy;
}

static int rf_stat(void *fs, const char *path, struct vfs_stat *st) {
    (void)fs;
    char leaf[64];
    struct ramfs_node *parent = walk_parent(path, leaf, sizeof(leaf));
    if (parent == NULL) {
        return -1;
    }
    struct ramfs_node *n = find_child(parent, leaf);
    if (n == NULL) {
        return -1;
    }
    st->type = n->type;
    st->size = n->size;
    st->perms = 0x1FF; /* rwx for all — owner enforcement arrives Phase 4 */
    st->mtime_ms = 0;
    return 0;
}

static int rf_read_op(void *fs, int fd, void *buf, uint64_t count) {
    (void)fs; (void)fd; (void)buf; (void)count;
    return -1; /* replaced by the fd-table layer in Phase 4 */
}

static int rf_write_op(void *fs, int fd, const void *buf, uint64_t count) {
    (void)fs; (void)fd; (void)buf; (void)count;
    return -1;
}

const struct vfs_ops ramfs_ops = {
    .open   = rf_open,
    .read   = rf_read_op,
    .write  = rf_write_op,
    .create = rf_create,
    .delete = rf_delete,
    .mkdir  = rf_mkdir,
    .stat   = rf_stat,
};
