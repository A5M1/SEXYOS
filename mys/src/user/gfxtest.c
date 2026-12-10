/**
 * @file src/apps/gfxtest.c
 * @brief user-surface graphics client test
 */
#include "lp/gfx.h"
#include "lp/usyscall.h"
#include "syscall.h"

int main(void)
{
    UINTN w, h;

    if (gfx_init() != 0) {
        __usys3(SYS_WRITE, 1, (long)(UINTN)"gfxtest: init failed\\n", 21);
        return 1;
    }
    w = gfx_width();
    h = gfx_height();
    gfx_clear(gfx_rgb(18, 24, 38));
    gfx_fill_rect(20, 20, w - 40, h - 40, gfx_rgb(40, 60, 100));
    gfx_fill_rect(60, 60, w / 2, h / 3, gfx_rgb(220, 120, 40));
    gfx_draw_text(80, 80, "SEXYOS USER GFX", gfx_rgb(240, 240, 240), 3);
    gfx_present();
    __usys3(SYS_WRITE, 1, (long)(UINTN)"gfxtest: ok\\n", 12);
    return 0;
}
