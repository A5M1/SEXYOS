/**
 * @file src/apps/pong.c
 * @brief pong module for SexyOS.
 */
#include "lp/lp.h"
#include "lp/hal.h"
#include "lp/color.h"
#include "lp/resource.h"

LP_APP_RESOURCE("Pong", "pong.bmp", 648, 512);

#define SCREEN_W 640
#define SCREEN_H 480
#define PADDLE_W 10
#define PADDLE_H 80
#define BALL_SIZE 8

LP_API int main(CHAR16 *arg)
{
    (void)arg;
    if (gfx_init() != 0) {
        print(L"pong: graphics unavailable\r\n");
        return -1;
    }

    UINT32 black = gfx_rgb(RGB_BLACK.r, RGB_BLACK.g, RGB_BLACK.b);
    UINT32 white = gfx_rgb(RGB_WHITE.r, RGB_WHITE.g, RGB_WHITE.b);

    int left_x = 20, left_y = SCREEN_H / 2 - PADDLE_H / 2;
    int right_x = SCREEN_W - 20 - PADDLE_W, right_y = SCREEN_H / 2 - PADDLE_H / 2;
    int ball_x = SCREEN_W / 2 - BALL_SIZE / 2, ball_y = SCREEN_H / 2 - BALL_SIZE / 2;
    int ball_vx = 3, ball_vy = 1;

    gfx_clear(black);
    print(L"pong: gfx initialized, q/Esc quits\r\n");

    for (;;) {
        gfx_fill_rect(left_x, left_y, PADDLE_W, PADDLE_H, white);
        gfx_fill_rect(right_x, right_y, PADDLE_W, PADDLE_H, white);
        gfx_fill_rect(ball_x, ball_y, BALL_SIZE, BALL_SIZE, white);

        HIDKey key;
        if (hid_read_key(&key) == 0) {
            if (key.Usage == HID_USAGE_W) left_y -= 5;
            else if (key.Usage == HID_USAGE_S) left_y += 5;
            if (key.Usage == HID_USAGE_UP) right_y -= 5;
            else if (key.Usage == HID_USAGE_DOWN) right_y += 5;
            if (key.Usage == HID_USAGE_Q || key.Usage == HID_USAGE_ESCAPE) break;
        }

        if (left_y < 0) left_y = 0;
        if (left_y > SCREEN_H - PADDLE_H) left_y = SCREEN_H - PADDLE_H;
        if (right_y < 0) right_y = 0;
        if (right_y > SCREEN_H - PADDLE_H) right_y = SCREEN_H - PADDLE_H;

        gfx_fill_rect(ball_x, ball_y, BALL_SIZE, BALL_SIZE, black);

        ball_x += ball_vx;
        ball_y += ball_vy;

        if (ball_y <= 0 || ball_y + BALL_SIZE >= SCREEN_H)
            ball_vy = -ball_vy;

        if (ball_x <= left_x + PADDLE_W && ball_y + BALL_SIZE >= left_y && ball_y <= left_y + PADDLE_H)
            ball_vx = -ball_vx;
        if (ball_x + BALL_SIZE >= right_x && ball_y + BALL_SIZE >= right_y && ball_y <= right_y + PADDLE_H)
            ball_vx = -ball_vx;

        if (ball_x < 0 || ball_x > SCREEN_W) {
            ball_x = SCREEN_W / 2 - BALL_SIZE / 2;
            ball_y = SCREEN_H / 2 - BALL_SIZE / 2;
            ball_vx = 3;
            ball_vy = 1;
        }

        gfx_present();
        cpu_idle();
    }

    print(L"pong: bye\r\n");
    return 0;
}
