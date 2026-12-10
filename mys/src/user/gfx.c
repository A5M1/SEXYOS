/**
 * @file src/user/gfx.c
 * @brief user-surface graphics client
 */
#include "lp/gfx.h"
#include "lp/hal.h"
#include "lp/font3x5.h"
#include "lp/usyscall.h"
#include "syscall.h"
#include "surface.h"

static GFX_Context g_gfx;
static int g_gfx_initialized = 0;
static int gClipActive;
static int gClipX, gClipY, gClipW, gClipH;

static UINT32 *gTarget;
static UINTN gTargetStride, gTargetW, gTargetH;

static long gSurfaceHandle;
static int gAttached;

int gfx_init(void)
{
    SurfaceInfo info;
    long h, win;

    if (g_gfx_initialized) return 0;
    win = __usys3(SYS_NT_WINDOW_ID, 0, 0, 0);
    if (win > 0) {
        h = __usys3(SYS_NT_SURFACE_ATTACH, win, (long)(UINTN)&info, 0);
        if (h < 0) return -1;
        gAttached = 1;
    } else {
        h = __usys3(SYS_NT_SURFACE_CREATE, 0, 0, 0);
        if (h < 0) return -1;
        if (__usys3(SYS_NT_SURFACE_MAP, h, (long)(UINTN)&info, 0) < 0)
            return -1;
    }
    gSurfaceHandle = h;
    g_gfx.framebuffer = (UINT32*)(UINTN)info.pixels;
    g_gfx.fb_size = (UINTN)info.stride * info.height * sizeof(UINT32);
    g_gfx.width = info.width;
    g_gfx.height = info.height;
    g_gfx.stride = info.stride;
    g_gfx.bpp = 32;
    g_gfx.red_mask = 0x00FF0000;
    g_gfx.green_mask = 0x0000FF00;
    g_gfx.blue_mask = 0x000000FF;
    g_gfx.red_shift = 16;
    g_gfx.green_shift = 8;
    g_gfx.blue_shift = 0;
    g_gfx_initialized = 1;
    gTarget = g_gfx.framebuffer;
    gTargetStride = g_gfx.stride;
    gTargetW = g_gfx.width;
    gTargetH = g_gfx.height;
    return 0;
}

void gfx_present(void)
{
    if (gAttached || gSurfaceHandle <= 0) return;
    __usys3(SYS_NT_SURFACE_PRESENT, gSurfaceHandle, 0, 0);
}

void gfx_set_target(UINT32 *base, UINTN stride, UINTN w, UINTN h)
{
    if (base && w && h) {
        gTarget = base;
        gTargetStride = stride;
        gTargetW = w;
        gTargetH = h;
    } else {
        gTarget = g_gfx.framebuffer;
        gTargetStride = g_gfx.stride;
        gTargetW = g_gfx.width;
        gTargetH = g_gfx.height;
    }
    gClipActive = 0;
}

void gfx_get_target(UINT32 **base, UINTN *stride, UINTN *w, UINTN *h)
{
    if (base) *base = gTarget;
    if (stride) *stride = gTargetStride;
    if (w) *w = gTargetW;
    if (h) *h = gTargetH;
}

void gfx_blit_screen(const UINT32 *src, UINTN src_stride, UINTN w, UINTN h,
                     int dx, int dy)
{
    UINTN x, y;
    if (!g_gfx_initialized || !src) return;
    for (y = 0; y < h; ++y) {
        int sy = dy + (int)y;
        if (sy < 0 || sy >= (int)g_gfx.height) continue;
        for (x = 0; x < w; ++x) {
            int sx = dx + (int)x;
            if (sx < 0 || sx >= (int)g_gfx.width) continue;
            g_gfx.framebuffer[(UINTN)sy * g_gfx.stride + (UINTN)sx] =
                src[y * src_stride + x];
        }
    }
}

UINT32 gfx_rgb(UINT8 r, UINT8 g, UINT8 b)
{
    return ((r << g_gfx.red_shift) & g_gfx.red_mask) |
           ((g << g_gfx.green_shift) & g_gfx.green_mask) |
           ((b << g_gfx.blue_shift) & g_gfx.blue_mask);
}

UINTN gfx_width(void)
{
    return gClipActive ? (UINTN)gClipW : gTargetW;
}

UINTN gfx_height(void)
{
    return gClipActive ? (UINTN)gClipH : gTargetH;
}

void gfx_set_clip(int x, int y, int w, int h)
{
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    gClipActive = 1;
    gClipX = x;
    gClipY = y;
    gClipW = w;
    gClipH = h;
}

void gfx_reset_clip(void)
{
    gClipActive = 0;
}

void gfx_draw_text(UINTN x, UINTN y, const char *s, UINT32 color, UINTN scale)
{
    if (!scale) scale = 1;
    while (*s) {
        const UINT8 *glyph = font3x5_glyph(*s++);
        UINTN row, col;
        for (row = 0; row < 5; ++row) {
            for (col = 0; col < 3; ++col) {
                if (glyph[row] & (1u << (2 - col)))
                    gfx_fill_rect(x + col * scale, y + row * scale, scale, scale, color);
            }
        }
        x += 4 * scale;
    }
}

void gfx_draw_mask16(UINTN x, UINTN y, const UINT16 *rows, UINTN w, UINTN h,
                     UINT32 color, UINTN scale)
{
    UINTN row, col;
    if (!scale) scale = 1;
    for (row = 0; row < h; ++row) {
        UINT16 bits = rows[row];
        for (col = 0; col < w; ++col) {
            if (bits & (1u << (15 - col)))
                gfx_fill_rect(x + col * scale, y + row * scale, scale, scale, color);
        }
    }
}

void gfx_draw_bitmap(UINTN x, UINTN y, const UINT32 *pixels, UINTN w, UINTN h,
                     UINT32 transparent)
{
    UINTN row, col;
    for (row = 0; row < h; ++row) {
        for (col = 0; col < w; ++col) {
            UINT32 p = pixels[row * w + col];
            if (p != transparent)
                gfx_set_pixel(x + col, y + row, p);
        }
    }
}

void gfx_set_pixel(UINTN x, UINTN y, UINT32 color)
{
    if (!g_gfx_initialized) return;
    if (gClipActive) {
        if ((int)x < 0 || (int)y < 0 || (int)x >= gClipW || (int)y >= gClipH) return;
        x = (UINTN)(gClipX + (int)x);
        y = (UINTN)(gClipY + (int)y);
    }
    if (x >= gTargetW || y >= gTargetH) return;
    gTarget[y * gTargetStride + x] = color;
}

void gfx_clear(UINT32 color)
{
    if (!g_gfx_initialized) return;
    if (gClipActive) {
        gfx_fill_rect(0, 0, (UINTN)gClipW, (UINTN)gClipH, color);
        return;
    }
    asm_clear(gTarget, gTargetStride, gTargetW, gTargetH, color);
}

static void swap_int(int *a, int *b) { int t = *a; *a = *b; *b = t; }

void gfx_draw_line(int x0, int y0, int x1, int y1, UINT32 color)
{
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx > dy ? dx : dy);
    if (steps < 0) steps = -steps;
    int i;
    for (i = 0; i <= steps; ++i) {
        int x = x0 + i * dx / (steps + 1);
        int y = y0 + i * dy / (steps + 1);
        gfx_set_pixel(x, y, color);
    }
}

void gfx_draw_rect(UINTN x, UINTN y, UINTN w, UINTN h, UINT32 color)
{
    UINTN i;
    for (i = 0; i < w; ++i) { gfx_set_pixel(x+i, y, color); gfx_set_pixel(x+i, y+h-1, color); }
    for (i = 0; i < h; ++i) { gfx_set_pixel(x, y+i, color); gfx_set_pixel(x+w-1, y+i, color); }
}

void gfx_fill_rect(UINTN x, UINTN y, UINTN w, UINTN h, UINT32 color)
{
    if (!g_gfx_initialized) return;
    if (gClipActive) {
        if ((int)x >= gClipW || (int)y >= gClipH) return;
        if ((int)x < 0) {
            w = (UINTN)((int)w + (int)x);
            x = 0;
            if ((int)w <= 0) return;
        }
        if ((int)y < 0) {
            h = (UINTN)((int)h + (int)y);
            y = 0;
            if ((int)h <= 0) return;
        }
        if ((int)(x + w) > gClipW) w = (UINTN)(gClipW - (int)x);
        if ((int)(y + h) > gClipH) h = (UINTN)(gClipH - (int)y);
        x = (UINTN)(gClipX + (int)x);
        y = (UINTN)(gClipY + (int)y);
    } else {
        if (x >= gTargetW || y >= gTargetH) return;
        if (x + w > gTargetW) w = gTargetW - x;
        if (y + h > gTargetH) h = gTargetH - y;
    }
    asm_fill_rect(gTarget, gTargetStride, x, y, w, h, color);
}

void gfx_draw_triangle(int x0, int y0, int x1, int y1, int x2, int y2, UINT32 color)
{
    gfx_draw_line(x0, y0, x1, y1, color);
    gfx_draw_line(x1, y1, x2, y2, color);
    gfx_draw_line(x2, y2, x0, y0, color);
}

void gfx_fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, UINT32 color)
{
    if (y0 > y1) { swap_int(&y0, &y1); swap_int(&x0, &x1); }
    if (y1 > y2) { swap_int(&y1, &y2); swap_int(&x1, &x2); }
    if (y0 > y1) { swap_int(&y0, &y1); swap_int(&x0, &x1); }

    int dx01 = x1 - x0, dy01 = y1 - y0;
    int dx02 = x2 - x0, dy02 = y2 - y0;
    int dx12 = x2 - x1, dy12 = y2 - y1;

    int y;
    for (y = y0; y <= y2; ++y) {
        int xa, xb;
        if (y < y1) {
            xa = x0 + dx01 * (y - y0) / dy01;
            xb = x0 + dx02 * (y - y0) / dy02;
        } else {
            xa = x1 + dx12 * (y - y1) / dy12;
            xb = x0 + dx02 * (y - y0) / dy02;
        }
        if (xa > xb) swap_int(&xa, &xb);
        int x;
        for (x = xa; x <= xb; ++x) gfx_set_pixel(x, y, color);
    }
}
