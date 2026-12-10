/**
 * @file src/apps/settings.c
 * @brief appearance settings
 */
#include "lp/color.h"
#include "lp/hal.h"
#include "lp/lp.h"
#include "lp/resource.h"


LP_APP_RESOURCE("Settings", "settings.bmp", 640, 380);

static int inside(int x, int y, int rx, int ry, int rw, int rh) {
	return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static void draw_settings(void) {
	int light = ui_get_theme();
	UINTN w = gfx_width();
	UINTN h = gfx_height();
	UINT32 bg = light ? gfx_rgb(RGB_LIGHT_BG.r, RGB_LIGHT_BG.g, RGB_LIGHT_BG.b)
					  : gfx_rgb(RGB_OLED_BG.r, RGB_OLED_BG.g, RGB_OLED_BG.b);
	UINT32 panel = light ? gfx_rgb(RGB_LIGHT_PANEL.r, RGB_LIGHT_PANEL.g, RGB_LIGHT_PANEL.b)
						 : gfx_rgb(RGB_OLED_PANEL.r, RGB_OLED_PANEL.g, RGB_OLED_PANEL.b);
	UINT32 text = light ? gfx_rgb(RGB_LIGHT_TEXT.r, RGB_LIGHT_TEXT.g, RGB_LIGHT_TEXT.b)
						: gfx_rgb(RGB_OLED_TEXT.r, RGB_OLED_TEXT.g, RGB_OLED_TEXT.b);
	UINT32 dim = light ? gfx_rgb(RGB_LIGHT_DIM.r, RGB_LIGHT_DIM.g, RGB_LIGHT_DIM.b)
					   : gfx_rgb(RGB_OLED_DIM.r, RGB_OLED_DIM.g, RGB_OLED_DIM.b);
	UINT32 accent = light ? gfx_rgb(RGB_LIGHT_ACCENT.r, RGB_LIGHT_ACCENT.g, RGB_LIGHT_ACCENT.b)
						  : gfx_rgb(RGB_OLED_ACCENT.r, RGB_OLED_ACCENT.g, RGB_OLED_ACCENT.b);
	UINT32 border = light ? gfx_rgb(RGB_LIGHT_BORDER.r, RGB_LIGHT_BORDER.g, RGB_LIGHT_BORDER.b)
						  : gfx_rgb(RGB_OLED_BORDER.r, RGB_OLED_BORDER.g, RGB_OLED_BORDER.b);
	int tx = (int)w - 116;
	int ty = 92;

	gfx_fill_rect(0, 0, w, h, bg);
	gfx_draw_text(20, 18, "APPEARANCE", text, 3);
	gfx_draw_text(20, 48, "Display and theme", dim, 2);

	gfx_fill_rect(12, 72, (UINTN)(w - 24), 78, panel);
	gfx_draw_rect(12, 72, (UINTN)(w - 24), 78, border);
	gfx_draw_text(28, 92, "Light mode", text, 2);
	gfx_draw_text(28, 114, light ? "Enabled" : "OLED greyscale", dim, 2);

	gfx_fill_rect((UINTN)tx, (UINTN)ty, 72, 32, light ? accent : border);
	if (light)
		gfx_fill_rect((UINTN)(tx + 42), (UINTN)(ty + 4), 24, 24, bg);
	else
		gfx_fill_rect((UINTN)(tx + 6), (UINTN)(ty + 4), 24, 24, text);
	gfx_draw_text(20, (UINTN)(h - 30), "Click the toggle. Esc closes.", dim, 1);
}

LP_API int main(CHAR16 *arg) {
	int done = 0;
	int mx, my;
	int prev = 0;
	(void)arg;

	if (gfx_init() != 0) {
		print(L"settings: graphics unavailable\r\n");
		return -1;
	}
	mx = (int)gfx_width() / 2;
	my = (int)gfx_height() / 2;

	draw_settings();
	while (!done) {
		HIDMouse mouse;
		HIDKey key;

		if (hid_read_mouse(&mouse) == 0) {
			int tx = (int)gfx_width() - 116;
			int ty = 92;
			int pressed;
			if (mouse.DeltaX || mouse.DeltaY) {
				mx += mouse.DeltaX;
				my += mouse.DeltaY;
				if (mx < 0)
					mx = 0;
				if (my < 0)
					my = 0;
				if (mx >= (int)gfx_width())
					mx = (int)gfx_width() - 1;
				if (my >= (int)gfx_height())
					my = (int)gfx_height() - 1;
			}
			pressed = (mouse.Buttons & 1) && !(prev & 1);
			prev = mouse.Buttons;
			if (pressed && inside(mx, my, tx, ty, 72, 32)) {
				ui_set_theme(!ui_get_theme());
				draw_settings();
			}
		}

		if (hid_read_key(&key) == 0) {
			if (key.Usage == HID_USAGE_ESCAPE || key.Usage == HID_USAGE_Q)
				done = 1;
			else if (key.Usage == HID_USAGE_ENTER || key.Usage == HID_USAGE_SPACE) {
				ui_set_theme(!ui_get_theme());
				draw_settings();
			}
		}
		cpu_idle();
	}
	return 0;
}
