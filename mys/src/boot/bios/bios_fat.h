/**
 * @file src/boot/bios/bios_fat.h
 * @brief read-only FAT12/16/32 reader for the BIOS platform
 */
#ifndef SEXYOS_BIOS_FAT_H
#define SEXYOS_BIOS_FAT_H

#include "platform.h"

typedef struct {
    UINT32 part_lba;
    UINT32 fat_lba;
    UINT32 root_lba;
    UINT32 data_lba;
    UINT32 bytes_per_sector;
    UINT32 sectors_per_cluster;
    UINT32 num_fats;
    UINT32 fat_size;
    UINT32 root_entries;
    UINT32 root_cluster;
    int fat32;
} FatFs;

typedef void (*FatListCb)(const char *name, UINT32 size, void *ctx);

int fat_mount(FatFs *fs, UINT32 part_lba);
int fat_read_file(FatFs *fs, const char *name, void *buf, UINTN cap, UINTN *out_size);
int fat_file_size(FatFs *fs, const char *name, UINT32 *size);
int fat_list_root(FatFs *fs, FatListCb cb, void *ctx);

#endif
