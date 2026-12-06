/**
 * @file src/boot/splash.c
 * @brief splash module for SexyOS.
 */
#include "efi_types.h"
#include "lp/font3x5.h"
#include "lp/color.h"
#include "asm.h"
#include "splash.h"

static EFI_SYSTEM_TABLE *gST;
static EFI_GRAPHICS_OUTPUT_PROTOCOL *gGop;
static UINT32 *gFb;
static UINTN gWidth, gHeight, gStride;
static UINT32 gRedMask, gGreenMask, gBlueMask;
static UINTN gRedShift, gGreenShift, gBlueShift;
static int gActive;

static EFI_GUID GopGuid = {0x9042a9de, 0x23dc, 0x4a38, {0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};

static UINT32 rgb(UINT8 r, UINT8 gr, UINT8 b)
{
    return ((r << gRedShift) & gRedMask) |
           ((gr << gGreenShift) & gGreenMask) |
           ((b << gBlueShift) & gBlueMask);
}

static void kdec(UINTN v)
{
    char buf[21];
    int i = 20;
    buf[i] = 0;
    if (!v) { serial_write("0"); return; }
    while (v && i > 0) { buf[--i] = (char)('0' + (v % 10)); v /= 10; }
    serial_write(&buf[i]);
}

static void fill(UINTN x, UINTN y, UINTN w, UINTN h, UINT32 color)
{
    UINTN i, j;
    if (!gActive) return;
    if (x >= gWidth || y >= gHeight) return;
    if (x + w > gWidth) w = gWidth - x;
    if (y + h > gHeight) h = gHeight - y;
    for (j = 0; j < h; ++j)
        for (i = 0; i < w; ++i)
            gFb[(y + j) * gStride + x + i] = color;
}

static void text(UINTN x, UINTN y, const char *s, UINT32 color, UINTN scale)
{
    while (*s) {
        const UINT8 *glyph = font3x5_glyph(*s++);
        UINTN row, col;
        for (row = 0; row < 5; ++row)
            for (col = 0; col < 3; ++col)
                if (glyph[row] & (1u << (2 - col)))
                    fill(x + col * scale, y + row * scale, scale, scale, color);
        x += 4 * scale;
    }
}

static UINTN text_width(const char *s, UINTN scale)
{
    UINTN n = 0;
    while (s[n]) n++;
    return n * 4 * scale;
}

static UINTN mask_shift(UINT32 mask, UINTN fallback)
{
    UINTN i;
    if (!mask) return fallback;
    for (i = 0; i < 32; ++i)
        if (mask & (1u << i)) return i;
    return fallback;
}

void splash_init(void *system_table)
{
    EFI_STATUS s;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info;

    serial_write("splash: init\n");
    gST = (EFI_SYSTEM_TABLE*)system_table;
    gActive = 0;
    if (!gST || !gST->BootServices) return;

    s = gST->BootServices->LocateProtocol(&GopGuid, 0, (void**)&gGop);
    if (EFI_ERROR(s) || !gGop || !gGop->Mode || !gGop->Mode->Info) {
        serial_write("splash: no GOP\n");
        return;
    }

    {
        UINT32 i, mode = ~0u, fallback = ~0u;
        static const UINT32 want[][2] = {
            { 1280, 720 }, { 1024, 768 }, { 800, 600 }, { 640, 480 }
        };
        UINTN w;
        for (i = 0; i < gGop->Mode->MaxMode; ++i) {
            EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *mi = 0;
            UINTN sz = 0;
            if (EFI_ERROR(gGop->QueryMode(gGop, i, &sz, &mi)) || !mi) continue;
            if (mi->PixelFormat != 1) continue;
            for (w = 0; w < sizeof(want) / sizeof(want[0]); ++w) {
                if (mi->HorizontalResolution == want[w][0] &&
                    mi->VerticalResolution == want[w][1]) {
                    if (w == 0 && mode == ~0u) mode = i;
                    if (w == 0) break;
                    if (fallback == ~0u) fallback = i;
                    break;
                }
            }
            if (mode != ~0u) break;
        }
        if (mode == ~0u) mode = fallback;
        if (mode != ~0u) gGop->SetMode(gGop, mode);
    }

    info = gGop->Mode->Info;
    if (info->PixelFormat != 1) {
        serial_write("splash: unsupported pixel format\n");
        return;
    }

    gFb = (UINT32*)(UINTN)gGop->Mode->FrameBufferBase;
    gWidth = info->HorizontalResolution;
    gHeight = info->VerticalResolution;
    gStride = info->PixelsPerScanLine;
    gRedMask = info->PixelInformation.RedMask;
    gGreenMask = info->PixelInformation.GreenMask;
    gBlueMask = info->PixelInformation.BlueMask;
    gRedShift = mask_shift(gRedMask, 16);
    gGreenShift = mask_shift(gGreenMask, 8);
    gBlueShift = mask_shift(gBlueMask, 0);
    if (!gRedMask) gRedMask = 0x00FF0000;
    if (!gGreenMask) gGreenMask = 0x0000FF00;
    if (!gBlueMask) gBlueMask = 0x000000FF;
    gActive = 1;
    serial_write("splash: framebuffer ready\n");
    serial_write("splash: "); kdec(gWidth); serial_write("x"); kdec(gHeight); serial_write("\n");

    fill(0, 0, gWidth, gHeight, rgb(RGB_DARK.r, RGB_DARK.g, RGB_DARK.b));
    fill(0, 0, gWidth, 4, rgb(RGB_ACCENT.r, RGB_ACCENT.g, RGB_ACCENT.b));
    fill(0, gHeight - 4, gWidth, 4, rgb(RGB_ACCENT.r, RGB_ACCENT.g, RGB_ACCENT.b));

    UINTN logo_scale = 8;
    if (text_width("SEXYOS", logo_scale) > gWidth / 2) logo_scale = 5;
    UINTN lx = (gWidth - text_width("SEXYOS", logo_scale)) / 2;
    UINTN ly = gHeight / 3;
    text(lx, ly, "SEXYOS", rgb(RGB_TEXT.r, RGB_TEXT.g, RGB_TEXT.b), logo_scale);

    UINTN bar_w = gWidth / 2;
    UINTN bar_x = (gWidth - bar_w) / 2;
    UINTN bar_y = (gHeight * 2) / 3;
    fill(bar_x - 2, bar_y - 2, bar_w + 4, 14, rgb(RGB_ACCENT.r, RGB_ACCENT.g, RGB_ACCENT.b));
    fill(bar_x, bar_y, bar_w, 10, rgb(RGB_BG.r, RGB_BG.g, RGB_BG.b));

    text(bar_x, bar_y + 24, "LOADING BOOT MANAGER", rgb(RGB_TEXT_DIM.r, RGB_TEXT_DIM.g, RGB_TEXT_DIM.b), 2);
    text(gWidth - 60, gHeight - 24, "V0.1", rgb(RGB_VERSION.r, RGB_VERSION.g, RGB_VERSION.b), 2);
}

void splash_stage(int stage)
{
    UINTN bar_w, bar_x, bar_y;
    if (!gActive) return;
    serial_write("splash: stage\n");

    bar_w = gWidth / 2;
    bar_x = (gWidth - bar_w) / 2;
    bar_y = (gHeight * 2) / 3;

    fill(bar_x, bar_y, bar_w, 10, rgb(RGB_BG.r, RGB_BG.g, RGB_BG.b));
    fill(bar_x, bar_y, (bar_w * (UINTN)stage) / 3, 10, rgb(RGB_ACCENT.r, RGB_ACCENT.g, RGB_ACCENT.b));
    fill(bar_x, bar_y + 24, bar_w, 10, rgb(RGB_DARK.r, RGB_DARK.g, RGB_DARK.b));

    if (stage <= 0) text(bar_x, bar_y + 24, "LOADING BOOT MANAGER", rgb(RGB_TEXT_DIM.r, RGB_TEXT_DIM.g, RGB_TEXT_DIM.b), 2);
    else if (stage == 1) text(bar_x, bar_y + 24, "LOADING KERNEL", rgb(RGB_TEXT_DIM.r, RGB_TEXT_DIM.g, RGB_TEXT_DIM.b), 2);
    else text(bar_x, bar_y + 24, "STARTING KERNEL", rgb(RGB_TEXT_DIM.r, RGB_TEXT_DIM.g, RGB_TEXT_DIM.b), 2);

    gST->BootServices->Stall(150000);
}

void splash_done(void)
{
    splash_stage(3);
}
