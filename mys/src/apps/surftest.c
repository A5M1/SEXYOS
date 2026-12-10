/**
 * @file src/apps/surftest.c
 * @brief surface syscall smoke test
 */
#include "syscall.h"
#include "surface.h"
#include "lp/usyscall.h"

int main(void)
{
    SurfaceInfo info;
    long handle;
    UINT32 *pixels;
    UINT32 x, y;

    handle = __usys3(SYS_NT_SURFACE_CREATE, 320, 200, 0);
    if (handle < 0) {
        __usys3(SYS_WRITE, 1, (long)(UINTN)"surface: create failed\n", 23);
        return 1;
    }
    if (__usys3(SYS_NT_SURFACE_MAP, handle, (long)(UINTN)&info, 0) < 0) {
        __usys3(SYS_WRITE, 1, (long)(UINTN)"surface: map failed\n", 20);
        return 1;
    }

    pixels = (UINT32*)(UINTN)info.pixels;
    for (y = 0; y < info.height; ++y) {
        for (x = 0; x < info.width; ++x) {
            UINT32 r = (x * 255) / info.width;
            UINT32 g = (y * 255) / info.height;
            pixels[(UINT64)y * info.stride + x] = (r << 16) | (g << 8) | 0x40;
        }
    }

    __usys3(SYS_NT_SURFACE_PRESENT, handle, 40, 40);
    __usys3(SYS_WRITE, 1, (long)(UINTN)"surface: ok\n", 12);
    return 0;
}
