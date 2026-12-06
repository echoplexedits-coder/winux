/* WINUX 11 — ATA interface */

#ifndef WINUX_ATA_H
#define WINUX_ATA_H

#include <stdint.h>
#include <stdbool.h>

void    ata_init(void);
bool    ata_primary_present(void);
uint64_t ata_primary_size_sectors(void);
int     ata_read_sectors(uint64_t lba, uint8_t count, void *buf);
int     ata_write_sectors(uint64_t lba, uint8_t count, const void *buf);

#endif /* WINUX_ATA_H */
