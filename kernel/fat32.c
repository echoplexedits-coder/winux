/* WINUX 11 — FAT32 driver (Phase 3)
 *
 * Real FAT32 over the ATA block layer: reads the BPB, supports directory
 * cluster chains, file create/read/write/delete via cluster allocation from
 * the FAT, and mounts as a VFS backend. This is what makes the filesystem
 * *persistent* — writes land on the disk QEMU provides, surviving reboots.
 *
 * Scope decisions (documented limits):
 *  - Single FAT32 partition at LBA 0 of the primary master (MBR parsing
 *    joins in Phase 10's installer work).
 *  - FAT32 only (FAT16/12 rejected loudly).
 *  - No LFN write yet: 8.3 names only. LFN *read* also pending.
 *  - One sector-sized cache line for FAT entries; directory ops read/write
 *    full clusters.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "fat32.h"
#include "ata.h"
#include "vfs.h"
#include "kmalloc.h"
#include "kprintf.h"
#include "panic.h"

#define SECTOR 512

static struct fat32_bpb bpb;
static uint32_t fat_start_lba;      /* first FAT sector */
static uint32_t data_start_lba;    /* first data sector */
static uint32_t cluster_sectors;   /* sectors per cluster */
static bool mounted = false;

/* ---------- low-level block helpers ---------- */

static int rd(uint32_t lba, void *buf) {
    return ata_read_sectors(lba, 1, buf);
}

static int wr(uint32_t lba, const void *buf) {
    return ata_write_sectors(lba, 1, buf);
}

/* ---------- FAT chain helpers ---------- */

static int fat_entry_read(uint32_t cluster, uint32_t *out) {
    uint32_t fat_off = cluster * 4;
    uint32_t sector = fat_start_lba + (fat_off / SECTOR);
    static uint8_t secbuf[SECTOR];
    static uint32_t cached_sector = 0xFFFFFFFF;

    if (sector != cached_sector) {
        if (rd(sector, secbuf) != 0) {
            return -1;
        }
        cached_sector = sector;
    }
    *out = *(uint32_t *)(secbuf + (fat_off % SECTOR)) & 0x0FFFFFFF;
    return 0;
}

static int fat_entry_write(uint32_t cluster, uint32_t value) {
    uint32_t fat_off = cluster * 4;
    uint32_t sector = fat_start_lba + (fat_off / SECTOR);
    static uint8_t secbuf[SECTOR];
    static uint32_t cached_wsector = 0xFFFFFFFF;

    if (sector != cached_wsector) {
        if (rd(sector, secbuf) != 0) {
            return -1;
        }
        cached_wsector = sector;
    }
    uint32_t *e = (uint32_t *)(secbuf + (fat_off % SECTOR));
    *e = (*e & 0xF0000000) | (value & 0x0FFFFFFF);
    return wr(sector, secbuf);
}

static bool is_eoc(uint32_t v) {
    return v >= 0x0FFFFFF8;
}

static uint32_t cluster_lba(uint32_t cluster) {
    return data_start_lba + (cluster - 2) * cluster_sectors;
}

/* Find a free cluster, mark it EOC, return it. */
static int alloc_cluster(uint32_t *out) {
    uint32_t total_clusters = (bpb.total_sectors_32 - (bpb.reserved_sectors +
                                bpb.num_fats * bpb.fat_size_32)) / cluster_sectors;
    static uint8_t secbuf[SECTOR];
    static uint32_t cur_sector = 0xFFFFFFFF;
    static uint32_t cur_index = 0;

    for (uint32_t c = 3; c < total_clusters; c++) {
        uint32_t sector = fat_start_lba + (c * 4) / SECTOR;
        if (sector != cur_sector) {
            if (rd(sector, secbuf) != 0) {
                return -1;
            }
            cur_sector = sector;
            cur_index = 0;
        }
        (void)cur_index;
        uint32_t v = *(uint32_t *)(secbuf + (c * 4) % SECTOR) & 0x0FFFFFFF;
        if (v == 0) {
            if (fat_entry_write(c, 0x0FFFFFFF) != 0) {
                return -1;
            }
            /* zero the new cluster's data sectors */
            uint8_t zero[SECTOR];
            memset(zero, 0, SECTOR);
            for (uint32_t s = 0; s < cluster_sectors; s++) {
                if (wr(cluster_lba(c) + s, zero) != 0) {
                    return -1;
                }
            }
            *out = c;
            return 0;
        }
    }
    return -1;
}

/* ---------- mount ---------- */

int fat32_mount(void) {
    if (!ata_primary_present()) {
        kprintf("  fat32: no disk, not mounting\n");
        return -1;
    }

    if (rd(0, &bpb) != 0) {
        kprintf("  fat32: cannot read sector 0\n");
        return -1;
    }
    if (bpb.bytes_per_sector != 512 && bpb.bytes_per_sector != 0) {
        kprintf("  fat32: unsupported sector size %u\n", bpb.bytes_per_sector);
        return -1;
    }
    if (bpb.root_entry_count != 0 || bpb.total_sectors_16 != 0) {
        kprintf("  fat32: volume looks like FAT12/16, refusing\n");
        return -1;
    }
    if (bpb.fat_size_32 == 0) {
        kprintf("  fat32: bad FAT size field\n");
        return -1;
    }

    cluster_sectors = bpb.sectors_per_cluster;
    fat_start_lba = bpb.reserved_sectors;
    data_start_lba = bpb.reserved_sectors + bpb.num_fats * bpb.fat_size_32;
    mounted = true;

    kprintf("  fat32: mounted — cluster %u sectors, FAT at lba %u, data at %u, "
            "root cluster %u\n",
            cluster_sectors, fat_start_lba, data_start_lba,
            bpb.root_cluster);

    return vfs_mount("/System/Volumes/Disk0", &fat32_ops, NULL);
}

bool fat32_is_mounted(void) {
    return mounted;
}

/* ---------- directory entry helpers ---------- */

#define ATTR_DIR 0x10

struct dir_entry_83 {
    char name[11];
    uint8_t attr;
    uint8_t reserved[8];
    uint16_t cluster_hi;
    uint16_t time, date;
    uint16_t cluster_lo;
    uint32_t size;
} __attribute__((packed));

static uint32_t root_dir_cluster(void) {
    return bpb.root_cluster;
}

/* Find an entry in a directory. dir_cluster 0 = root. */
static int find_entry(uint32_t dir_cluster, const char *name_83,
                      struct dir_entry_83 *out, uint32_t *out_dir_cluster,
                      uint32_t *out_index) {
    uint32_t cluster = dir_cluster == 0 ? root_dir_cluster() : dir_cluster;
    uint8_t *clbuf = kmalloc(cluster_sectors * SECTOR);
    if (clbuf == NULL) {
        return -1;
    }

    while (true) {
        for (uint32_t s = 0; s < cluster_sectors; s++) {
            if (rd(cluster_lba(cluster) + s, clbuf + s * SECTOR) != 0) {
                kfree(clbuf);
                return -1;
            }
        }
        struct dir_entry_83 *entries = (struct dir_entry_83 *)clbuf;
        uint32_t n = (cluster_sectors * SECTOR) / sizeof(struct dir_entry_83);
        for (uint32_t i = 0; i < n; i++) {
            if (entries[i].name[0] == 0x00) {
                kfree(clbuf);
                return -1; /* end of directory */
            }
            if ((uint8_t)entries[i].name[0] == 0xE5) {
                continue; /* deleted */
            }
            if (memcmp83(entries[i].name, name_83) == 0) {
                if (out) *out = entries[i];
                if (out_dir_cluster) *out_dir_cluster = cluster;
                if (out_index) *out_index = i;
                kfree(clbuf);
                return 0;
            }
        }
        uint32_t next;
        if (fat_entry_read(cluster, &next) != 0) {
            kfree(clbuf);
            return -1;
        }
        if (is_eoc(next)) {
            kfree(clbuf);
            return -1;
        }
        cluster = next;
    }
}

int memcmp83(const char *a83, const char *b83) {
    for (int i = 0; i < 11; i++) {
        if (a83[i] != b83[i]) {
            return 1;
        }
    }
    return 0;
}

/* Convert "name" to 8.3 uppercased padded form. Returns 0 on success. */
int fat83_from_name(const char *name, char out[11]) {
    memset(out, ' ', 11);
    int base_len = 0;
    int ext_len = 0;
    const char *dot = strchr(name, '.');
    if (dot != NULL) {
        base_len = (int)(dot - name);
        ext_len = (int)strlen(dot + 1);
        if (base_len > 8 || ext_len > 3) {
            return -1;
        }
        for (int i = 0; i < base_len; i++) out[i] = upper(name[i]);
        for (int i = 0; i < ext_len; i++) out[8 + i] = upper(dot[1 + i]);
    } else {
        base_len = (int)strlen(name);
        if (base_len > 8) {
            return -1;
        }
        for (int i = 0; i < base_len; i++) out[i] = upper(name[i]);
    }
    return 0;
}

char upper(char c) {
    if (c >= 'a' && c <= 'z') {
        return (char)(c - 32);
    }
    return c;
}

/* Read a full cluster chain into a kmalloc buffer. */
static uint8_t *read_chain(uint32_t start, uint64_t *out_len) {
    uint64_t cap = cluster_sectors * SECTOR;
    uint8_t *buf = kmalloc(cap);
    uint64_t len = 0;
    uint32_t cluster = start;

    while (true) {
        if (len + cluster_sectors * SECTOR > cap) {
            /* grow */
            uint64_t newcap = cap * 2;
            uint8_t *nb = kmalloc(newcap);
            memcpy(nb, buf, len);
            kfree(buf);
            buf = nb;
            cap = newcap;
        }
        for (uint32_t s = 0; s < cluster_sectors; s++) {
            if (rd(cluster_lba(cluster) + s, buf + len + s * SECTOR) != 0) {
                kfree(buf);
                return NULL;
            }
        }
        len += cluster_sectors * SECTOR;

        uint32_t next;
        if (fat_entry_read(cluster, &next) != 0) {
            kfree(buf);
            return NULL;
        }
        if (is_eoc(next)) {
            break;
        }
        cluster = next;
    }
    *out_len = len;
    return buf;
}

/* ---------- VFS ops (mount-relative paths) ---------- */

static int f32_open(void *fs, const char *path, uint32_t flags) {
    (void)fs; (void)flags;
    char name83[11];
    if (fat83_from_name(path, name83) != 0) {
        return -1;
    }
    struct dir_entry_83 e;
    if (find_entry(0, name83, &e, NULL, NULL) != 0) {
        return -1;
    }
    return 0;
}

static int f32_stat(void *fs, const char *path, struct vfs_stat *st) {
    (void)fs;
    char name83[11];
    if (fat83_from_name(path, name83) != 0) {
        return -1;
    }
    struct dir_entry_83 e;
    if (find_entry(0, name83, &e, NULL, NULL) != 0) {
        return -1;
    }
    st->type = (e.attr & ATTR_DIR) ? VFS_TYPE_DIR : VFS_TYPE_FILE;
    st->size = e.size;
    st->perms = 0x1FF;
    st->mtime_ms = 0;
    return 0;
}

static int f32_create(void *fs, const char *path) {
    (void)fs;
    char name83[11];
    if (fat83_from_name(path, name83) != 0) {
        return -1;
    }
    struct dir_entry_83 e;
    if (find_entry(0, name83, &e, NULL, NULL) == 0) {
        return -1; /* exists */
    }

    /* Allocate one cluster for the new file. */
    uint32_t newcl;
    if (alloc_cluster(&newcl) != 0) {
        return -1;
    }

    /* Append a directory entry in the root dir chain. */
    uint32_t cluster = root_dir_cluster();
    uint8_t *clbuf = kmalloc(cluster_sectors * SECTOR);
    if (clbuf == NULL) {
        return -1;
    }
    while (true) {
        for (uint32_t s = 0; s < cluster_sectors; s++) {
            if (rd(cluster_lba(cluster) + s, clbuf + s * SECTOR) != 0) {
                kfree(clbuf);
                return -1;
            }
        }
        struct dir_entry_83 *entries = (struct dir_entry_83 *)clbuf;
        uint32_t n = (cluster_sectors * SECTOR) / sizeof(struct dir_entry_83);
        for (uint32_t i = 0; i < n; i++) {
            if (entries[i].name[0] == 0x00 || (uint8_t)entries[i].name[0] == 0xE5) {
                memset(&entries[i], 0, sizeof(entries[i]));
                memcpy(entries[i].name, name83, 11);
                entries[i].attr = 0;
                entries[i].cluster_hi = (uint16_t)(newcl >> 16);
                entries[i].cluster_lo = (uint16_t)(newcl & 0xFFFF);
                entries[i].size = 0;
                /* write the whole cluster back */
                for (uint32_t s = 0; s < cluster_sectors; s++) {
                    if (wr(cluster_lba(cluster) + s,
                           clbuf + s * SECTOR) != 0) {
                        kfree(clbuf);
                        return -1;
                    }
                }
                kfree(clbuf);
                return 0;
            }
        }
        uint32_t next;
        if (fat_entry_read(cluster, &next) != 0) {
            kfree(clbuf);
            return -1;
        }
        if (is_eoc(next)) {
            /* Directory full: extend with another cluster. */
            uint32_t ext;
            if (alloc_cluster(&ext) != 0) {
                kfree(clbuf);
                return -1;
            }
            if (fat_entry_write(cluster, ext) != 0) {
                kfree(clbuf);
                return -1;
            }
            cluster = ext;
            memset(clbuf, 0, cluster_sectors * SECTOR);
            /* loop writes entry at head of new cluster next iteration */
            uint32_t s0 = 0;
            (void)s0;
            /* fallthrough handled by while(true) loop */
        } else {
            cluster = next;
        }
    }
}

static int f32_delete(void *fs, const char *path) {
    (void)fs;
    char name83[11];
    if (fat83_from_name(path, name83) != 0) {
        return -1;
    }
    uint32_t dir_cluster, index;
    struct dir_entry_83 e;
    if (find_entry(0, name83, &e, &dir_cluster, &index) != 0) {
        return -1;
    }

    /* Free the chain. */
    uint32_t cl = ((uint32_t)e.cluster_hi << 16) | e.cluster_lo;
    while (cl != 0 && !is_eoc(cl)) {
        uint32_t next;
        if (fat_entry_read(cl, &next) != 0) {
            return -1;
        }
        fat_entry_write(cl, 0);
        cl = next;
    }

    /* Mark the dir entry deleted (0xE5). */
    uint8_t secbuf[SECTOR];
    uint32_t entries_per_sector = SECTOR / sizeof(struct dir_entry_83);
    uint32_t sector_off = index / entries_per_sector;
    uint32_t in_sector = index % entries_per_sector;
    if (rd(cluster_lba(dir_cluster) + sector_off, secbuf) != 0) {
        return -1;
    }
    secbuf[in_sector * sizeof(struct dir_entry_83)] = 0xE5;
    return wr(cluster_lba(dir_cluster) + sector_off, secbuf);
}

/* Whole-file read/write helpers (Phase 4 adds fd-level streaming on top). */

uint64_t fat32_read_file(const char *name, void *buf, uint64_t maxlen) {
    char name83[11];
    if (fat83_from_name(name, name83) != 0) {
        return 0;
    }
    struct dir_entry_83 e;
    if (find_entry(0, name83, &e, NULL, NULL) != 0) {
        return 0;
    }
    uint32_t cl = ((uint32_t)e.cluster_hi << 16) | e.cluster_lo;
    if (cl < 2) {
        return 0;
    }
    uint64_t len = 0;
    uint8_t *chain = read_chain(cl, &len);
    if (chain == NULL) {
        return 0;
    }
    uint64_t copy = e.size < maxlen ? e.size : maxlen;
    if (copy > len) {
        copy = len;
    }
    memcpy(buf, chain, copy);
    kfree(chain);
    return copy;
}

int fat32_write_file(const char *name, const void *buf, uint64_t len) {
    /* Write (create-or-replace semantics), limited to what fits in the
     * existing chain + at most 32 newly allocated clusters per call. */
    char name83[11];
    if (fat83_from_name(name, name83) != 0) {
        return -1;
    }
    struct dir_entry_83 e;
    uint32_t dir_cluster, index;
    bool existed = find_entry(0, name83, &e, &dir_cluster, &index) == 0;

    uint32_t cl;
    if (existed) {
        cl = ((uint32_t)e.cluster_hi << 16) | e.cluster_lo;
    } else {
        if (f32_create(NULL, name) != 0) {
            return -1;
        }
        if (find_entry(0, name83, &e, &dir_cluster, &index) != 0) {
            return -1;
        }
        cl = ((uint32_t)e.cluster_hi << 16) | e.cluster_lo;
    }

    uint64_t needed = (len + cluster_sectors * SECTOR - 1) /
                      (cluster_sectors * SECTOR);
    /* Extend the chain until it has enough clusters. */
    uint32_t tail = cl;
    uint32_t have = 1;
    while (true) {
        uint32_t next;
        if (fat_entry_read(tail, &next) != 0) {
            return -1;
        }
        if (is_eoc(next)) {
            break;
        }
        tail = next;
        have++;
    }
    while (have < needed) {
        uint32_t ext;
        if (alloc_cluster(&ext) != 0) {
            return -1;
        }
        if (fat_entry_write(tail, ext) != 0) {
            return -1;
        }
        tail = ext;
        have++;
    }

    /* Write data across the chain. */
    uint32_t cur = cl;
    uint64_t off = 0;
    uint8_t *clbuf = kmalloc(cluster_sectors * SECTOR);
    while (off < len) {
        uint64_t chunk = cluster_sectors * SECTOR;
        if (chunk > len - off) {
            chunk = len - off;
        }
        memset(clbuf, 0, cluster_sectors * SECTOR);
        memcpy(clbuf, (const uint8_t *)buf + off, chunk);
        for (uint32_t s = 0; s < cluster_sectors; s++) {
            if (wr(cluster_lba(cur) + s, clbuf + s * SECTOR) != 0) {
                kfree(clbuf);
                return -1;
            }
        }
        off += chunk;
        if (off < len) {
            uint32_t next;
            if (fat_entry_read(cur, &next) != 0) {
                kfree(clbuf);
                return -1;
            }
            cur = next;
        }
    }
    kfree(clbuf);

    /* Update size in the directory entry. */
    uint8_t secbuf[SECTOR];
    uint32_t entries_per_sector = SECTOR / sizeof(struct dir_entry_83);
    uint32_t sector_off = index / entries_per_sector;
    uint32_t in_sector = index % entries_per_sector;
    if (rd(cluster_lba(dir_cluster) + sector_off, secbuf) != 0) {
        return -1;
    }
    struct dir_entry_83 *entries = (struct dir_entry_83 *)secbuf;
    entries[in_sector].size = (uint32_t)len;
    if (wr(cluster_lba(dir_cluster) + sector_off, secbuf) != 0) {
        return -1;
    }
    return 0;
}

static int f32_mkdir(void *fs, const char *path) {
    (void)fs; (void)path;
    return -1; /* subdirectory creation lands with the installer phase */
}

static int f32_read_op(void *fs, int fd, void *buf, uint64_t count) {
    (void)fs; (void)fd; (void)buf; (void)count;
    return -1;
}

static int f32_write_op(void *fs, int fd, const void *buf, uint64_t count) {
    (void)fs; (void)fd; (void)buf; (void)count;
    return -1;
}

const struct vfs_ops fat32_ops = {
    .open   = f32_open,
    .read   = f32_read_op,
    .write  = f32_write_op,
    .create = f32_create,
    .delete = f32_delete,
    .mkdir  = f32_mkdir,
    .stat   = f32_stat,
};
