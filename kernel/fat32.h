/* WINUX 11 — FAT32 interface */

#ifndef WINUX_FAT32_H
#define WINUX_FAT32_H

#include <stdint.h>
#include <stdbool.h>

#include "vfs.h"

/* FAT32 BPB (subset we consume). */
struct fat32_bpb {
    uint8_t  jump[3];
    char     oem[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  num_fats;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint8_t  media;
    uint16_t fat_size_16;
    uint16_t sectors_per_track;
    uint16_t num_heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;
    uint32_t fat_size_32;
    uint16_t ext_flags;
    uint16_t fs_version;
    uint32_t root_cluster;
    uint16_t fs_info;
    uint16_t backup_boot;
    uint8_t  reserved[12];
    uint8_t  drive_num;
    uint8_t  nt_reserved;
    uint8_t  boot_sig;
    uint32_t volume_id;
    char     volume_label[11];
    char     fs_type[8];
} __attribute__((packed));

extern const struct vfs_ops fat32_ops;

int      fat32_mount(void);
bool     fat32_is_mounted(void);
uint64_t fat32_read_file(const char *name, void *buf, uint64_t maxlen);
int      fat32_write_file(const char *name, const void *buf, uint64_t len);
int      memcmp83(const char *a83, const char *b83);
int      fat83_from_name(const char *name, char out[11]);
char     upper(char c);

#endif /* WINUX_FAT32_H */
