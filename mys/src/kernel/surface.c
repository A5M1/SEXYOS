/**
 * @file src/kernel/surface.c
 * @brief kernel surface objects and framebuffer presentation
 */
#include "surface_kernel.h"
#include "paging.h"
#include "process.h"
#include "kernel_api.h"
#include "lp/hal.h"
#include "lp/gfx.h"

#define SURFACE_MAX_DIM 4096

struct Surface {
    UINT32 *pixels;
    UINT32 width;
    UINT32 height;
    UINT32 stride;
    UINTN  pages;
    int    id;
    int    refs;
    Surface *next;
};

static Surface *gSurfaces;
static int gNextSurfaceId = 1;

Surface *surface_create(UINT32 width, UINT32 height)
{
    Surface *surface;
    LPFramebuffer fb;
    UINT64 bytes;
    UINTN pages;

    if (!width || !height) {
        if (lp_framebuffer_info(&fb) != 0) return 0;
        if (!width) width = fb.Width;
        if (!height) height = fb.Height;
    }
    if (!width || !height || width > SURFACE_MAX_DIM || height > SURFACE_MAX_DIM)
        return 0;
    bytes = (UINT64)width * (UINT64)height * sizeof(UINT32);
    pages = (UINTN)((bytes + USER_PAGE_SIZE - 1) / USER_PAGE_SIZE);
    surface = (Surface*)kapi_alloc(sizeof(Surface));
    if (!surface) return 0;
    surface->pixels = (UINT32*)kapi_alloc_pages(pages, 0);
    if (!surface->pixels) {
        kapi_free(surface);
        return 0;
    }
    surface->width = width;
    surface->height = height;
    surface->stride = width;
    surface->pages = pages;
    surface->id = 0;
    surface->refs = 1;
    surface->next = 0;
    return surface;
}

int surface_publish(Surface *surface)
{
    if (!surface) return -1;
    if (surface->id > 0) return surface->id;
    surface->id = gNextSurfaceId++;
    surface->next = gSurfaces;
    gSurfaces = surface;
    return surface->id;
}

void surface_kernel_info(Surface *surface, SurfaceInfo *info)
{
    if (!surface || !info) return;
    info->pixels = (UINT64)(UINTN)surface->pixels;
    info->width = surface->width;
    info->height = surface->height;
    info->stride = surface->stride;
    info->reserved = 0;
}

Surface *surface_lookup(int id)
{
    Surface *s;
    for (s = gSurfaces; s; s = s->next)
        if (s->id == id) return s;
    return 0;
}

void surface_ref(Surface *surface)
{
    if (surface) ++surface->refs;
}

void surface_unref(Surface *surface)
{
    Surface **pp;
    if (!surface || --surface->refs > 0) return;
    for (pp = &gSurfaces; *pp; pp = &(*pp)->next) {
        if (*pp == surface) { *pp = surface->next; break; }
    }
    if (surface->pixels) kapi_free_pages(surface->pixels, surface->pages);
    kapi_free(surface);
}

void surface_destroy(void *obj)
{
    surface_unref((Surface*)obj);
}

int surface_map(Process *p, Surface *surface, SurfaceInfo *info)
{
    UINT64 va;
    UINT64 size;

    if (!p || !surface || !info) return -1;
    size = (UINT64)surface->pages * USER_PAGE_SIZE;
    va = p->mmap_next;
    if (va < USER_BASE || va >= USER_TOP || size > USER_TOP - va) return -1;
    if (process_map_region_ex(p, va, (UINT64)(UINTN)surface->pixels,
                              surface->pages,
                              PAGE_WRITE | PAGE_USER, 0) != 0)
        return -1;
    p->mmap_next = va + size;
    info->pixels = va;
    info->width = surface->width;
    info->height = surface->height;
    info->stride = surface->stride;
    info->reserved = 0;
    return 0;
}

int surface_present(Surface *surface, int x, int y)
{
    LPFramebuffer fb;
    int sx = 0, sy = 0;
    int w, h, row;

    if (!surface || !surface->pixels) return -1;
    if (lp_framebuffer_info(&fb) != 0 || !fb.Base) return -1;
    w = (int)surface->width;
    h = (int)surface->height;
    if (x < 0) { sx = -x; w += x; x = 0; }
    if (y < 0) { sy = -y; h += y; y = 0; }
    if (x >= (int)fb.Width || y >= (int)fb.Height) return 0;
    if (x + w > (int)fb.Width) w = (int)fb.Width - x;
    if (y + h > (int)fb.Height) h = (int)fb.Height - y;
    if (w <= 0 || h <= 0) return 0;

    for (row = 0; row < h; ++row) {
        memcpy((UINT32*)(UINTN)fb.Base +
                   (UINT64)(y + row) * fb.Stride + (UINT64)x,
               surface->pixels + (UINT64)(sy + row) * surface->stride + sx,
               (UINTN)w * sizeof(UINT32));
    }
    return 0;
}
