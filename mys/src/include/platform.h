/**
 * @file src/include/platform.h
 * @brief platform module for SexyOS.
 */
#ifndef SEXYOS_PLATFORM_H
#define SEXYOS_PLATFORM_H

#include "lp/types.h"

typedef struct {
    UINT64 base;
    UINT64 size;
    UINT32 type;
    UINT32 acpi;
} PlatformMemEntry;

#define PLATFORM_MEM_USABLE 1

typedef struct {
    UINT64 base;
    UINT32 width;
    UINT32 height;
    UINT32 stride;
    UINT32 bpp;
} PlatformFbInfo;

typedef struct {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
} PlatformTime;

void platform_init(void);

void platform_putc(char c);

void platform_vga_putc(char c);

void platform_write(const char *s);

void platform_clear(void);

UINTN platform_memory_count(void);

const PlatformMemEntry *platform_memory_entry(UINTN index);

int platform_fb_info(PlatformFbInfo *out);
int platform_time(PlatformTime *out);
int platform_disk_read(UINT64 lba, void *buf);
int platform_key_poll(void);
void platform_reboot(void);
void platform_halt(void);

#endif
