/**
 * @file src/include/surface_kernel.h
 * @brief kernel surface objects
 */
#ifndef SEXYOS_SURFACE_KERNEL_H
#define SEXYOS_SURFACE_KERNEL_H

#include "surface.h"

struct Process;

typedef struct Surface Surface;

LP_API Surface *surface_create(UINT32 width, UINT32 height);
LP_API void surface_destroy(void *surface);
LP_API int surface_map(struct Process *p, Surface *surface, SurfaceInfo *info);
LP_API int surface_present(Surface *surface, int x, int y);
LP_API int surface_publish(Surface *surface);
LP_API Surface *surface_lookup(int id);
LP_API void surface_ref(Surface *surface);
LP_API void surface_unref(Surface *surface);
LP_API void surface_kernel_info(Surface *surface, SurfaceInfo *info);
LP_API void surface_set_owner(Surface *surface, int pid);
LP_API int surface_owner(Surface *surface);
LP_API int surface_published(Surface *surface);

#endif
