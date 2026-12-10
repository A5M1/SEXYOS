/**
 * @file src/include/lp/gfx.h
 * @brief gfx module for SexyOS.
 */
#ifndef LP_GFX_H
#define LP_GFX_H

#include "lp/types.h"

typedef struct {
    UINT32 *framebuffer;
    UINTN   fb_size;
    UINTN   width;
    UINTN   height;
    UINTN   stride;
    UINTN   bpp;
    UINTN   red_mask;
    UINTN   green_mask;
    UINTN   blue_mask;
    UINTN   red_shift;
    UINTN   green_shift;
    UINTN   blue_shift;
} GFX_Context;

typedef struct {
    UINT64 Base;
    UINTN  Size;
    UINT32 Width;
    UINT32 Height;
    UINT32 Stride;
    UINT32 PixelFormat;
    UINT32 RedMask;
    UINT32 GreenMask;
    UINT32 BlueMask;
} LPFramebuffer;

LP_API int    lp_framebuffer_info(LPFramebuffer *info);
LP_API int    gfx_init(void);
LP_API void   gfx_present(void);
LP_API void   gfx_set_target(UINT32 *base, UINTN stride, UINTN w, UINTN h);
LP_API void   gfx_get_target(UINT32 **base, UINTN *stride, UINTN *w, UINTN *h);
LP_API void   gfx_blit_screen(const UINT32 *src, UINTN src_stride, UINTN w,
                              UINTN h, int dx, int dy);
LP_API UINTN  gfx_width(void);
LP_API UINTN  gfx_height(void);
LP_API void   gfx_clear(UINT32 color);
LP_API void   gfx_set_clip(int x, int y, int w, int h);
LP_API void   gfx_reset_clip(void);
LP_API void   gfx_set_pixel(UINTN x, UINTN y, UINT32 color);
LP_API void   gfx_draw_line(int x0, int y0, int x1, int y1, UINT32 color);
LP_API void   gfx_draw_rect(UINTN x, UINTN y, UINTN w, UINTN h, UINT32 color);
LP_API void   gfx_fill_rect(UINTN x, UINTN y, UINTN w, UINTN h, UINT32 color);
LP_API void   gfx_draw_text(UINTN x, UINTN y, const char *s, UINT32 color, UINTN scale);
LP_API void   gfx_draw_mask16(UINTN x, UINTN y, const UINT16 *rows, UINTN w, UINTN h,
                              UINT32 color, UINTN scale);
LP_API void   gfx_draw_bitmap(UINTN x, UINTN y, const UINT32 *pixels, UINTN w, UINTN h,
                              UINT32 transparent);
LP_API void   gfx_draw_triangle(int x0, int y0, int x1, int y1, int x2, int y2, UINT32 color);
LP_API void   gfx_fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, UINT32 color);
LP_API UINT32 gfx_rgb(UINT8 r, UINT8 g, UINT8 b);

#endif
