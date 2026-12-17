/**
 * @file src/include/lp/ui.h
 * @brief ui module for SexyOS.
 */
#ifndef LP_UI_H
#define LP_UI_H

#include "lp/types.h"

typedef void(LP_API *UICommand)(void *user);
typedef void(LP_API *UIWindowClick)(void *user, int row);

typedef struct {
	int visible;
	int x, y, w, h;
} UIWindowInfo;

LP_API int ui_init(void);
LP_API UINTN ui_width(void);
LP_API UINTN ui_height(void);
LP_API void ui_set_theme(int light);
LP_API int ui_get_theme(void);

LP_API int ui_create_window(const char *title, int x, int y, int w, int h);
LP_API void ui_window_line(int window, const char *text);
LP_API void ui_window_show(int window, int visible);
LP_API void ui_window_resize(int window, int w, int h);
LP_API int ui_window_surface(int window, UINT32 **buf, UINTN *w, UINTN *h);
LP_API void ui_window_set_surface(int window, UINT32 *buf, UINTN w, UINTN h);
LP_API void ui_window_clear_lines(int window);
LP_API int ui_window_info(int window, UIWindowInfo *info);
LP_API void ui_window_on_click(int window, UIWindowClick fn, void *user);
LP_API void ui_window_on_close(int window, UICommand fn, void *user);
LP_API void ui_reset_target(void);

LP_API void ui_add_icon(const char *label, const UINT32 *pixels, UINTN w, UINTN h, UICommand command, void *user);
LP_API void ui_add_start_item(const char *label, UICommand command, void *user);

LP_API void ui_set_tick(UICommand fn, void *user);
LP_API int ui_run(void);
LP_API void ui_quit(void);
LP_API void ui_invalidate(void);

#endif
