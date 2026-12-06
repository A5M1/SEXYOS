/**
 * @file src/include/lp/ui.h
 * @brief ui module for SexyOS.
 */
#ifndef LP_UI_H
#define LP_UI_H

#include "lp/types.h"

typedef void (LP_API *UICommand)(void *user);

LP_API int  ui_init(void);
LP_API UINTN ui_width(void);
LP_API UINTN ui_height(void);

LP_API int  ui_create_window(const char *title, int x, int y, int w, int h);
LP_API void ui_window_line(int window, const char *text);
LP_API void ui_window_show(int window, int visible);
LP_API void ui_window_resize(int window, int w, int h);
LP_API int  ui_window_surface(int window, UINT32 **buf, UINTN *w, UINTN *h);
LP_API void ui_reset_target(void);

LP_API void ui_add_icon(const char *label, const UINT16 *mask16, UICommand command, void *user);
LP_API void ui_add_start_item(const char *label, UICommand command, void *user);

LP_API int  ui_run(void);
LP_API void ui_quit(void);
LP_API void ui_invalidate(void);

#endif
