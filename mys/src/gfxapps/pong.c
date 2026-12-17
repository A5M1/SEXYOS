/**
 * @file src/gfxapps/pong.c
 * @brief pong module for SexyOS.
 */
#include "lp/color.h"
#include "lp/gfx.h"
#include "lp/hal.h"
#include "lp/io.h"
#include "lp/lp.h"
#include "lp/resource.h"

LP_APP_RESOURCE("Pong", "pong.bmp", 648, 512);

#define PADDLE_W 10
#define PADDLE_H 80
#define PADDLE_MARGIN 20
#define BALL_SIZE 8
#define PADDLE_STEP 6

LP_API int main(CHAR16 *arg) {
	(void)arg;
	if (gfx_init() != 0) {
		print(L"pong: graphics unavailable\r\n");
		return -1;
	}

	UINT32 black = gfx_rgb(RGB_BLACK.r, RGB_BLACK.g, RGB_BLACK.b);
	UINT32 white = gfx_rgb(RGB_WHITE.r, RGB_WHITE.g, RGB_WHITE.b);
	UINT32 dim = gfx_rgb(70, 70, 70);

	UINTN screen_w = gfx_width();
	UINTN screen_h = gfx_height();

	int left_x = PADDLE_MARGIN, left_y = (int)(screen_h / 2 - PADDLE_H / 2);
	int right_x = (int)(screen_w - PADDLE_MARGIN - PADDLE_W), right_y = (int)(screen_h / 2 - PADDLE_H / 2);
	int ball_x = (int)(screen_w / 2 - BALL_SIZE / 2), ball_y = (int)(screen_h / 2 - BALL_SIZE / 2);
	int ball_vx = 3, ball_vy = 1;
	int score_left = 0, score_right = 0;
	char score_text[32];

	print(L"pong: gfx initialized, W/S vs Up/Down, q/Esc quits\r\n");

	for (;;) {
		if (lp_window_should_close())
			break;
		gfx_clear(black);
		{
			UINTN net_x = screen_w / 2;
			UINTN seg;
			for (seg = 0; seg + 12 <= screen_h; seg += 24)
				gfx_fill_rect(net_x, seg, 2, 12, dim);
		}

		gfx_fill_rect((UINTN)left_x, (UINTN)left_y, PADDLE_W, PADDLE_H, white);
		gfx_fill_rect((UINTN)right_x, (UINTN)right_y, PADDLE_W, PADDLE_H, white);
		gfx_fill_rect((UINTN)ball_x, (UINTN)ball_y, BALL_SIZE, BALL_SIZE, white);

		score_text[0] = (char)('0' + score_left % 10);
		score_text[1] = ' ';
		score_text[2] = '-';
		score_text[3] = ' ';
		score_text[4] = (char)('0' + score_right % 10);
		score_text[5] = 0;
		gfx_draw_text(screen_w / 2 - 24, 8, score_text, dim, 3);

		HIDKey key;
		if (hid_read_key(&key) == 0) {
			if (key.Usage == HID_USAGE_W)
				left_y -= PADDLE_STEP;
			else if (key.Usage == HID_USAGE_S)
				left_y += PADDLE_STEP;
			if (key.Usage == HID_USAGE_UP)
				right_y -= PADDLE_STEP;
			else if (key.Usage == HID_USAGE_DOWN)
				right_y += PADDLE_STEP;
			if (key.Usage == HID_USAGE_Q || key.Usage == HID_USAGE_ESCAPE)
				break;
		}

		if (left_y < 0)
			left_y = 0;
		if (left_y > (int)screen_h - PADDLE_H)
			left_y = (int)screen_h - PADDLE_H;
		if (right_y < 0)
			right_y = 0;
		if (right_y > (int)screen_h - PADDLE_H)
			right_y = (int)screen_h - PADDLE_H;

		ball_x += ball_vx;
		ball_y += ball_vy;

		if (ball_y <= 0) {
			ball_y = 0;
			ball_vy = -ball_vy;
		}
		if (ball_y + BALL_SIZE >= (int)screen_h) {
			ball_y = (int)screen_h - BALL_SIZE;
			ball_vy = -ball_vy;
		}

		if (ball_x <= left_x + PADDLE_W && ball_y + BALL_SIZE >= left_y && ball_y <= left_y + PADDLE_H)
			ball_vx = -ball_vx;
		if (ball_x + BALL_SIZE >= right_x && ball_y + BALL_SIZE >= right_y && ball_y <= right_y + PADDLE_H)
			ball_vx = -ball_vx;

		if (ball_x < 0) {
			++score_right;
			ball_x = (int)(screen_w / 2 - BALL_SIZE / 2);
			ball_y = (int)(screen_h / 2 - BALL_SIZE / 2);
			ball_vx = 3;
			ball_vy = 1;
		} else if (ball_x > (int)screen_w) {
			++score_left;
			ball_x = (int)(screen_w / 2 - BALL_SIZE / 2);
			ball_y = (int)(screen_h / 2 - BALL_SIZE / 2);
			ball_vx = -3;
			ball_vy = 1;
		}

		gfx_present();
	}

	print(L"pong: bye\r\n");
	return 0;
}
