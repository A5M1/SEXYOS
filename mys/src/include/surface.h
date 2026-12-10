/**
 * @file src/include/surface.h
 * @brief user drawable surface interface
 */
#ifndef SEXYOS_SURFACE_H
#define SEXYOS_SURFACE_H

#include "lp/types.h"

typedef struct {
    UINT64 pixels;
    UINT32 width;
    UINT32 height;
    UINT32 stride;
    UINT32 reserved;
} SurfaceInfo;

#endif
