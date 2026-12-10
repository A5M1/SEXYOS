/**
 * @file src/apps/mouse.c
 * @brief mouse module for SexyOS.
 */
#include "lp/lp.h"
#include "lp/color.h"
#include "lp/resource.h"

LP_APP_RESOURCE("Mouse", "mouse.bmp", 648, 512);

int main(CHAR16 *arg)
{
    (void)arg;
    if (gfx_init() != 0) {
        print(L"mouse: graphics unavailable\r\n");
        return -1;
    }

    UINT32 black = gfx_rgb(RGB_BLACK.r, RGB_BLACK.g, RGB_BLACK.b);
    UINT32 white = gfx_rgb(RGB_WHITE.r, RGB_WHITE.g, RGB_WHITE.b);
    int x = 320, y = 240;
    int old_x = x, old_y = y;

    gfx_clear(black);
    print(L"mouse: move the pointer, left button paints, q/Esc quits\r\n");

    for (;;) {
        HIDMouse mouse;
        if (hid_read_mouse(&mouse) == 0 && (mouse.DeltaX || mouse.DeltaY || mouse.Buttons)) {
            old_x = x;
            old_y = y;
            x += mouse.DeltaX;
            y += mouse.DeltaY;
            if (x < 6) x = 6;
            if (y < 6) y = 6;
            if (x > 633) x = 633;
            if (y > 473) y = 473;

            gfx_fill_rect(old_x - 6, old_y - 6, 13, 13, black);
            if (mouse.Buttons & 1) {
                gfx_fill_rect(x - 2, y - 2, 4, 4, white);
            } else {
                gfx_fill_rect(x - 1, y - 6, 2, 13, white);
                gfx_fill_rect(x - 6, y - 1, 13, 2, white);
            }
            gfx_present();
        }

        HIDKey key;
        if (hid_wait_key(&key, 1) == 0) {
            if (key.Usage == HID_USAGE_Q || key.Usage == HID_USAGE_ESCAPE)
                break;
        }
    }

    print(L"mouse: bye\r\n");
    return 0;
}
