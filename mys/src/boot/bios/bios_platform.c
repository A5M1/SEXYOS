/**
 * @file src/boot/bios/bios_platform.c
 * @brief native BIOS platform backend
 */
#include "platform.h"

extern void bios_serial_putc(int c);
extern void bios_serial_write(const char *s);
extern void bios_halt(void);
extern UINT8 bios_inb(UINT16 port);
extern void bios_outb(UINT16 port, UINT8 value);
extern UINT16 bios_inw(UINT16 port);
extern void bios_outw(UINT16 port, UINT16 value);

#define VBE_FLAG (*(volatile UINT8*)0x5FF0)
#define VBE_INFO ((volatile UINT8*)0x5700)

#define VGA_BASE   0xB8000UL
#define VGA_COLS   80
#define VGA_ROWS   25
#define VGA_POS    (*(volatile UINT32*)0x5800UL)

#define E820_COUNT (*(volatile UINT32*)0x5000UL)
#define E820_BASE  ((const PlatformMemEntry*)0x5010UL)

static void vga_scroll(void)
{
    volatile UINT16 *vga = (volatile UINT16*)VGA_BASE;
    UINTN i;
    for (i = 0; i < (VGA_COLS * (VGA_ROWS - 1)); ++i)
        vga[i] = vga[i + VGA_COLS];
    for (i = (VGA_COLS * (VGA_ROWS - 1)); i < (VGA_COLS * VGA_ROWS); ++i)
        vga[i] = 0x0720;
    VGA_POS = VGA_COLS * (VGA_ROWS - 1);
}

static void vga_putc(char c)
{
    volatile UINT16 *vga = (volatile UINT16*)VGA_BASE;

    if (c == '\n') {
        VGA_POS += VGA_COLS - (VGA_POS % VGA_COLS);
    } else if (c == '\r') {
        VGA_POS -= VGA_POS % VGA_COLS;
    } else {
        vga[VGA_POS] = (UINT16)((0x07 << 8) | (UINT8)c);
        VGA_POS++;
    }
    if (VGA_POS >= VGA_COLS * VGA_ROWS)
        vga_scroll();
}

void platform_init(void)
{
    VGA_POS = 0;
}

void platform_putc(char c)
{
    bios_serial_putc((int)c);
    vga_putc(c);
}

void platform_vga_putc(char c)
{
    vga_putc(c);
}

void platform_write(const char *s)
{
    while (s && *s) platform_putc(*s++);
}

void platform_clear(void)
{
    volatile UINT16 *vga = (volatile UINT16*)VGA_BASE;
    UINTN i;
    for (i = 0; i < (VGA_COLS * VGA_ROWS); ++i)
        vga[i] = 0x0720;
    VGA_POS = 0;
}

UINTN platform_memory_count(void)
{
    UINT32 n = E820_COUNT;
    return n > 64 ? 64 : (UINTN)n;
}

const PlatformMemEntry *platform_memory_entry(UINTN index)
{
    if (index >= platform_memory_count()) return 0;
    return &E820_BASE[index];
}

int platform_fb_info(PlatformFbInfo *out)
{
    if (!out || VBE_FLAG != 1) return -1;
    out->base = *(volatile UINT32*)(VBE_INFO + 0x28);
    out->stride = *(volatile UINT16*)(VBE_INFO + 0x10);
    out->width = *(volatile UINT16*)(VBE_INFO + 0x12);
    out->height = *(volatile UINT16*)(VBE_INFO + 0x14);
    out->bpp = *(volatile UINT8*)(VBE_INFO + 0x19);
    return 0;
}

static UINT8 cmos_read(UINT8 reg)
{
    bios_outb(0x70, (UINT8)(reg | 0x80));
    return bios_inb(0x71);
}

static int bcd_to_bin(int v)
{
    return (v >> 4) * 10 + (v & 0x0F);
}

int platform_time(PlatformTime *out)
{
    int sec, min, hour, day, mon, year, regb;
    int i;

    if (!out) return -1;
    for (i = 0; i < 10000; ++i) {
        if (!(cmos_read(0x0A) & 0x80)) break;
    }

    sec = cmos_read(0x00);
    min = cmos_read(0x02);
    hour = cmos_read(0x04);
    day = cmos_read(0x07);
    mon = cmos_read(0x08);
    year = cmos_read(0x09);
    regb = cmos_read(0x0B);

    if (!(regb & 0x04)) {
        int pm = hour & 0x80;
        hour &= 0x7F;
        sec = bcd_to_bin(sec);
        min = bcd_to_bin(min);
        hour = bcd_to_bin(hour);
        day = bcd_to_bin(day);
        mon = bcd_to_bin(mon);
        year = bcd_to_bin(year);
        if (!(regb & 0x02)) {
            if (pm && hour != 12) hour += 12;
            if (!pm && hour == 12) hour = 0;
        }
    }

    out->year = 2000 + year;
    out->month = mon;
    out->day = day;
    out->hour = hour;
    out->minute = min;
    out->second = sec;
    return 0;
}

static int ata_wait_ready(void)
{
    int guard = 1000000;
    while (guard-- > 0) {
        UINT8 status = bios_inb(0x1F7);
        if (!(status & 0x80) && (status & 0x08)) return 0;
        if (status & 0x01) return -1;
    }
    return -1;
}

int platform_disk_read(UINT64 lba, void *buf)
{
    UINT16 *words = (UINT16*)buf;
    int i;

    if (!buf) return -1;
    bios_outb(0x1F6, (UINT8)(0xE0 | ((lba >> 24) & 0x0F)));
    bios_outb(0x1F2, 1);
    bios_outb(0x1F3, (UINT8)(lba & 0xFF));
    bios_outb(0x1F4, (UINT8)((lba >> 8) & 0xFF));
    bios_outb(0x1F5, (UINT8)((lba >> 16) & 0xFF));
    bios_outb(0x1F7, 0x20);

    if (ata_wait_ready() != 0) return -1;
    for (i = 0; i < 256; ++i)
        words[i] = bios_inw(0x1F0);
    return 0;
}

int platform_key_poll(void)
{
    UINT8 status = bios_inb(0x64);
    if (!(status & 0x01)) return -1;
    if (status & 0x20) {
        (void)bios_inb(0x60);
        return -1;
    }
    return bios_inb(0x60);
}

void platform_reboot(void)
{
    bios_outb(0x64, 0xFE);
    for (;;) bios_halt();
}

void platform_halt(void)
{
    bios_halt();
}
