/**
 * @file src/boot/bios/bios_kernel.c
 * @brief native BIOS kernel entry and shell
 */
#include "platform.h"
#include "bios_fat.h"
#include "kplatform.h"
#include "pmm.h"
#include "asm.h"
#include "gdt.h"
#include "paging.h"
#include "syscall.h"
#include "process.h"
#include "shell.h"
#include "lp/gfx.h"

static void print_u64(UINT64 value)
{
    char buf[24];
    int n = 0;
    if (!value) { platform_putc('0'); return; }
    while (value) { buf[n++] = (char)('0' + (value % 10)); value /= 10; }
    while (n--) platform_putc(buf[n]);
}

static void print_hex(UINT64 value)
{
    int i;
    platform_putc('0');
    platform_putc('x');
    for (i = 15; i >= 0; --i) {
        int d = (int)((value >> (i * 4)) & 0xF);
        platform_putc((char)(d < 10 ? ('0' + d) : ('a' + d - 10)));
    }
}

static void print2(int value)
{
    platform_putc((char)('0' + (value / 10) % 10));
    platform_putc((char)('0' + value % 10));
}

static void list_cb(const char *name, UINT32 size, void *ctx)
{
    (void)ctx;
    platform_write("  ");
    platform_write(name);
    platform_write("  ");
    print_u64(size);
    platform_write("\n");
}

static void cmd_mem(void)
{
    UINTN count = platform_memory_count();
    UINTN i;
    UINT64 usable = 0;
    for (i = 0; i < count; ++i) {
        const PlatformMemEntry *e = platform_memory_entry(i);
        if (e && e->type == PLATFORM_MEM_USABLE) usable += e->size;
    }
    platform_write("E820 entries: ");
    print_u64((UINT64)count);
    platform_write("\nUsable memory: ");
    print_u64(usable / (1024ULL * 1024ULL));
    platform_write(" MiB\n");
}

static void cmd_time(void)
{
    PlatformTime tm;
    if (platform_time(&tm) != 0) {
        platform_write("RTC: unavailable\n");
        return;
    }
    platform_write("RTC: ");
    print_u64((UINT64)tm.year);
    platform_putc('-');
    print2(tm.month);
    platform_putc('-');
    print2(tm.day);
    platform_putc(' ');
    print2(tm.hour);
    platform_putc(':');
    print2(tm.minute);
    platform_putc(':');
    print2(tm.second);
    platform_write("\n");
}

void bios_kernel_main(void)
{
    UINT8 sector[512];
    UINT32 part = 2048;

    platform_init();
    platform_clear();
    kplatform_init();
    pmm_init();
    kernel_symbols_init();

    cpu_cli();
    platform_write("BIOS core: intr\n");
    intr_init();
    platform_write("BIOS core: gdt\n");
    gdt_init();
    platform_write("BIOS core: paging\n");
    paging_init();
    platform_write("BIOS core: syscall\n");
    syscall_init();
    platform_write("BIOS core: process\n");
    process_init();
    platform_write("BIOS core: paging selftest\n");
    paging_selftest();
    platform_write("BIOS core: ring3 smoke\n");
    process_ring3_smoke();
    platform_write("BIOS core: ready\n");

    platform_write("SexyOS BIOS kernel: native platform (no UEFI)\n");

    cmd_mem();

    {
        PlatformFbInfo fb;
        if (platform_fb_info(&fb) == 0) {
            platform_write("VBE: ");
            print_u64(fb.width);
            platform_putc('x');
            print_u64(fb.height);
            platform_putc('x');
            print_u64(fb.bpp);
            platform_write(" base=");
            print_hex(fb.base);
            platform_write(" stride=");
            print_u64(fb.stride);
            platform_write("\n");
            if (fb.base) {
                volatile UINT32 *pixels = (volatile UINT32*)(UINTN)fb.base;
                pixels[0] = 0x00FF00FF;
                platform_write("FB rw: ");
                print_hex(pixels[0]);
                platform_write("\n");
            }
        } else {
            platform_write("VBE: unavailable\n");
        }
    }

    cmd_time();

    if (platform_disk_read(0, sector) == 0) {
        UINT32 sig = (UINT32)sector[510] | ((UINT32)sector[511] << 8);
        UINT32 p = (UINT32)sector[0x1BE + 8] |
                   ((UINT32)sector[0x1BE + 9] << 8) |
                   ((UINT32)sector[0x1BE + 10] << 16) |
                   ((UINT32)sector[0x1BE + 11] << 24);
        platform_write("ATA LBA0 sig: ");
        print_hex(sig);
        platform_write(" boot0: ");
        print_hex(sector[0]);
        platform_write("\n");
        if (p) part = p;
    } else {
        platform_write("ATA: unavailable\n");
    }

    {
        LPFramebuffer fb;
        if (gfx_init() == 0) {
            gfx_clear(gfx_rgb(20, 30, 45));
            gfx_fill_rect(0, 0, gfx_width(), 36, gfx_rgb(35, 45, 70));
            gfx_draw_text(16, 14, "SexyOS BIOS - VBE", gfx_rgb(240, 240, 240), 2);
            if (kplatform_fb_info(&fb) == 0 && fb.Base) {
                volatile UINT32 *pixels = (volatile UINT32*)(UINTN)fb.Base;
                platform_write("VBE gfx pixel: ");
                print_hex(pixels[0]);
                platform_write("\n");
            }
        } else {
            platform_write("VBE gfx: unavailable\n");
        }
    }

    {
        FatFs fs;
        if (fat_mount(&fs, part) == 0) {
            UINT32 asize;
            platform_write("root:\n");
            fat_list_root(&fs, list_cb, 0);
            if (fat_file_size(&fs, "posixtest.sexe", &asize) == 0) {
                int rc;
                platform_write("auto-run posixtest.sexe\n");
                rc = process_run_elf(L"posixtest.sexe");
                platform_write("run rc=");
                print_hex((UINT64)(INT64)rc);
                platform_write("\n");
            }
        }
    }
    kernel_shell(1);
    platform_halt();
}
