/**
 * @file src/boot/bios/kplatform_bios.c
 * @brief BIOS backend for the kernel platform interface
 */
#include "kplatform.h"
#include "platform.h"
#include "bios_fat.h"
#include "lp/hid.h"

#define LOAD_ARENA      0x200000UL
#define LOAD_ARENA_SIZE 0x100000UL
#define FAT_PART_LBA    2048
#define HEAP_BASE       0x800000UL
#define HEAP_SIZE       0x3000000UL

static FatFs gFs;
static int gMounted;
static UINTN gArenaUsed;
static UINTN gHeapUsed;

static const char gKeys[128] = {
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
    [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
    [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
    [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd', [0x21] = 'f',
    [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
    [0x26] = 'l', [0x27] = ';', [0x28] = '\'', [0x29] = '`',
    [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c',
    [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n', [0x32] = 'm',
    [0x33] = ',', [0x34] = '.', [0x35] = '/', [0x39] = ' ',
};

void kplatform_init(void)
{
    gArenaUsed = 0;
    gHeapUsed = 0;
    gMounted = (fat_mount(&gFs, FAT_PART_LBA) == 0);
}

void *kplatform_alloc_pages(UINTN pages)
{
    void *p;

    gHeapUsed = (gHeapUsed + 0xFFF) & ~0xFFFUL;
    if (gHeapUsed + pages * 4096 > HEAP_SIZE) return 0;
    p = (void*)(UINTN)(HEAP_BASE + gHeapUsed);
    gHeapUsed += pages * 4096;
    return p;
}

void kplatform_free_pages(void *addr, UINTN pages)
{
    (void)addr;
    (void)pages;
}

void *kplatform_alloc(UINTN size)
{
    void *p;

    if (!size) size = 1;
    gHeapUsed = (gHeapUsed + 0xF) & ~0xFUL;
    if (gHeapUsed + size > HEAP_SIZE) return 0;
    p = (void*)(UINTN)(HEAP_BASE + gHeapUsed);
    gHeapUsed += size;
    return p;
}

void kplatform_free(void *ptr)
{
    (void)ptr;
}

void kplatform_console_write(const CHAR16 *s)
{
    while (s && *s) platform_vga_putc((char)(UINT8)*s++);
}

void kplatform_idle(void)
{
    volatile UINTN i;
    for (i = 0; i < 100000; ++i) { }
}

static void path_to_ascii(const CHAR16 *path, char *out, int cap)
{
    const CHAR16 *base = path;
    const CHAR16 *p;
    int n = 0;

    if (!path) { if (cap) out[0] = 0; return; }
    for (p = path; *p; ++p)
        if (*p == L'\\' || *p == L'/') base = p + 1;
    while (*base && n < cap - 1) {
        CHAR16 c = *base++;
        out[n++] = (c > 127) ? '?' : (char)c;
    }
    out[n] = 0;
}

void *kplatform_load_file8(const char *path, UINTN *size)
{
    UINT32 fsize;
    void *buf;

    if (!gMounted || !path) return 0;
    if (fat_file_size(&gFs, path, &fsize) != 0) return 0;
    if (gArenaUsed + fsize > LOAD_ARENA_SIZE) return 0;
    buf = (void*)(UINTN)(LOAD_ARENA + gArenaUsed);
    if (fat_read_file(&gFs, path, buf, fsize, size) < 0) return 0;
    gArenaUsed += (fsize + 15) & ~15UL;
    if (size) *size = fsize;
    return buf;
}

void *kplatform_load_file(const CHAR16 *path, UINTN *size)
{
    char name[64];
    path_to_ascii(path, name, sizeof(name));
    return kplatform_load_file8(name, size);
}

typedef struct {
    int index;
    int current;
    int found;
    char name[128];
    UINT32 size;
} BiosDir;

static void dir_entry_cb(const char *name, UINT32 size, void *ctx)
{
    BiosDir *d = (BiosDir*)ctx;
    int i;

    if (d->found) return;
    if (d->current++ != d->index) return;
    for (i = 0; name[i] && i < (int)sizeof(d->name) - 1; ++i)
        d->name[i] = name[i];
    d->name[i] = 0;
    d->size = size;
    d->found = 1;
}

void *kplatform_open_dir(const CHAR16 *path)
{
    BiosDir *d;

    (void)path;
    if (!gMounted) return 0;
    d = (BiosDir*)kplatform_alloc(sizeof(BiosDir));
    if (!d) return 0;
    d->index = 0;
    d->current = 0;
    d->found = 0;
    d->name[0] = 0;
    d->size = 0;
    return d;
}

int kplatform_read_dir(void *handle, CHAR16 *name, UINTN maxlen)
{
    BiosDir *d = (BiosDir*)handle;
    UINTN i;

    if (!d || !name || !maxlen) return 0;
    d->current = 0;
    d->found = 0;
    if (fat_list_root(&gFs, dir_entry_cb, d) != 0 || !d->found) return 0;
    d->index++;
    for (i = 0; d->name[i] && i + 1 < maxlen; ++i)
        name[i] = (CHAR16)(UINT8)d->name[i];
    name[i] = 0;
    return 1;
}

void kplatform_close_dir(void *handle)
{
    if (handle) kplatform_free(handle);
}

int kplatform_read_key(KPlatformKey *out)
{
    int sc = platform_key_poll();
    char c;

    if (!out || sc < 0) return -1;
    out->usage = 0;
    out->modifiers = 0;
    out->unicode = 0;
    out->scancode = (UINT16)sc;

    if (sc == 0x1C) { out->usage = HID_USAGE_ENTER; out->unicode = 0x0D; return 0; }
    if (sc == 0x0E) { out->usage = HID_USAGE_BACKSPACE; out->unicode = 0x08; return 0; }
    if (sc == 0x01) { out->usage = HID_USAGE_ESCAPE; return 0; }
    if (sc & 0x80) return -1;
    c = (sc < 128) ? gKeys[sc] : 0;
    if (!c) return -1;
    out->unicode = (CHAR16)(UINT8)c;
    return 0;
}

UINT64 kplatform_epoch(void)
{
    PlatformTime tm;
    UINT64 days = 0;
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int y, m;

    if (platform_time(&tm) != 0) return 0;
    for (y = 1970; y < tm.year; ++y)
        days += ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 366 : 365;
    for (m = 1; m < tm.month && m <= 12; ++m) {
        days += mdays[m - 1];
        if (m == 2 && ((tm.year % 4 == 0 && tm.year % 100 != 0) || tm.year % 400 == 0))
            days++;
    }
    if (tm.day > 0) days += (UINT64)(tm.day - 1);
    return days * 86400ULL + (UINT64)tm.hour * 3600 + (UINT64)tm.minute * 60 +
           (UINT64)tm.second;
}

int kplatform_fb_info(LPFramebuffer *out)
{
    PlatformFbInfo fb;

    if (!out || platform_fb_info(&fb) != 0) return -1;
    if (fb.bpp != 32) return -2;

    out->Base = fb.base;
    out->Size = (UINTN)fb.stride * fb.height;
    out->Width = fb.width;
    out->Height = fb.height;
    out->Stride = fb.stride / (fb.bpp / 8);
    out->PixelFormat = 1;
    out->RedMask = 0x00FF0000;
    out->GreenMask = 0x0000FF00;
    out->BlueMask = 0x000000FF;
    return 0;
}

UINT64 kplatform_memory_bytes(void)
{
    UINTN count = platform_memory_count();
    UINTN i;
    UINT64 total = 0;
    for (i = 0; i < count; ++i) {
        const PlatformMemEntry *e = platform_memory_entry(i);
        if (e && e->type == PLATFORM_MEM_USABLE) total += e->size;
    }
    return total;
}
