/**
 * @file src/ui/ui.c
 * @brief ui module for SexyOS.
 */
#include "lp/gfx.h"
#include "lp/hal.h"
#include "lp/hid.h"
#include "lp/io.h"
#include "lp/ui.h"
#include "lp/color.h"

#define MAX_WINDOWS 8
#define MAX_ICONS   16
#define MAX_START   12
#define MAX_LINES   8
#define TASKBAR_H   40
#define ICON_CELL_W 92
#define ICON_CELL_H 78
#define START_ITEM_H 28

typedef struct {
    int x, y, w, h;
    const char *title;
    const char *lines[MAX_LINES];
    int line_count;
    int visible;
    UINT32 *surface;
    UINTN surf_w, surf_h;
} UiWindow;

typedef struct {
    const char *label;
    const UINT16 *mask;
    UICommand command;
    void *user;
} UiIcon;

typedef struct {
    const char *label;
    UICommand command;
    void *user;
} UiStartItem;

static UiWindow gWindows[MAX_WINDOWS];
static int gWindowCount;
static int gOrder[MAX_WINDOWS];
static int gFocus;

static UiIcon gIcons[MAX_ICONS];
static int gIconCount;

static UiStartItem gStartItems[MAX_START];
static int gStartCount;

static int gMouseX, gMouseY;
static int gPrevButtons;
static int gDrag = -1;
static int gDragDX, gDragDY;
static int gResize = -1;
static int gResizeW0, gResizeH0, gResizeX0, gResizeY0;

#define WIN_MIN_W 160
#define WIN_MIN_H 90
#define WIN_GRIP   16
static int gStartOpen;
static int gQuit;
static int gDirty = 1;

static UINT32 cBg, cBg2, cPanel, cPanel2, cTitle, cTitleActive;
static UINT32 cText, cTextDim, cAccent, cRed, cShadow, cBorder;

static UINT32 *gScreenBase;
static UINTN gScreenStride, gScreenW, gScreenH;

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

LP_API UINTN ui_width(void)  { return gfx_width(); }
LP_API UINTN ui_height(void) { return gfx_height(); }

static void bring_top(int idx)
{
    int i, j;
    for (i = 0; i < gWindowCount; ++i) {
        if (gOrder[i] == idx) {
            for (j = i; j < gWindowCount - 1; ++j) gOrder[j] = gOrder[j + 1];
            gOrder[gWindowCount - 1] = idx;
            break;
        }
    }
    gFocus = idx;
    gDirty = 1;
}

int ui_init(void)
{
    if (gfx_init() != 0) return -1;

    cBg          = gfx_rgb(RGB_UI_BG.r,         RGB_UI_BG.g,         RGB_UI_BG.b);
    cBg2         = gfx_rgb(RGB_UI_BG2.r,        RGB_UI_BG2.g,        RGB_UI_BG2.b);
    cPanel       = gfx_rgb(RGB_UI_PANEL.r,      RGB_UI_PANEL.g,      RGB_UI_PANEL.b);
    cPanel2      = gfx_rgb(RGB_UI_PANEL2.r,     RGB_UI_PANEL2.g,     RGB_UI_PANEL2.b);
    cTitle       = gfx_rgb(RGB_UI_TITLE.r,      RGB_UI_TITLE.g,      RGB_UI_TITLE.b);
    cTitleActive = gfx_rgb(RGB_UI_TITLEACT.r,   RGB_UI_TITLEACT.g,   RGB_UI_TITLEACT.b);
    cText        = gfx_rgb(RGB_UI_TEXT.r,       RGB_UI_TEXT.g,       RGB_UI_TEXT.b);
    cTextDim     = gfx_rgb(RGB_UI_TEXTDIM.r,    RGB_UI_TEXTDIM.g,    RGB_UI_TEXTDIM.b);
    cAccent      = gfx_rgb(RGB_UI_ACCENT.r,     RGB_UI_ACCENT.g,     RGB_UI_ACCENT.b);
    cRed         = gfx_rgb(RGB_UI_RED.r,        RGB_UI_RED.g,        RGB_UI_RED.b);
    cShadow      = gfx_rgb(RGB_UI_SHADOW.r,     RGB_UI_SHADOW.g,     RGB_UI_SHADOW.b);
    cBorder      = gfx_rgb(RGB_UI_BORDER.r,     RGB_UI_BORDER.g,     RGB_UI_BORDER.b);
    gfx_get_target(&gScreenBase, &gScreenStride, &gScreenW, &gScreenH);
    return 0;
}

void ui_reset_target(void)
{
    gfx_set_target(gScreenBase, gScreenStride, gScreenW, gScreenH);
}

int ui_window_surface(int window, UINT32 **buf, UINTN *w, UINTN *h)
{
    UiWindow *win;
    UINTN cw, ch;

    if (window < 0 || window >= gWindowCount) return -1;
    win = &gWindows[window];
    cw = win->w > 4 ? (UINTN)(win->w - 4) : 1;
    ch = win->h > 26 ? (UINTN)(win->h - 26) : 1;
    if (!win->surface) {
        win->surface = (UINT32*)alloc(cw * ch * sizeof(UINT32));
        if (!win->surface) return -1;
        win->surf_w = cw;
        win->surf_h = ch;
    }
    if (buf) *buf = win->surface;
    if (w) *w = win->surf_w;
    if (h) *h = win->surf_h;
    return 0;
}

int ui_create_window(const char *title, int x, int y, int w, int h)
{
    int id;
    if (gWindowCount >= MAX_WINDOWS) return -1;
    id = gWindowCount++;
    gWindows[id].x = x;
    gWindows[id].y = y;
    gWindows[id].w = w;
    gWindows[id].h = h;
    gWindows[id].title = title;
    gWindows[id].line_count = 0;
    gWindows[id].visible = 1;
    gOrder[id] = id;
    gFocus = id;
    gDirty = 1;
    return id;
}

void ui_window_line(int window, const char *text)
{
    UiWindow *w;
    if (window < 0 || window >= gWindowCount) return;
    w = &gWindows[window];
    if (w->line_count < MAX_LINES)
        w->lines[w->line_count++] = text;
}

void ui_window_show(int window, int visible)
{
    if (window < 0 || window >= gWindowCount) return;
    gWindows[window].visible = visible;
    if (visible) bring_top(window);
    gDirty = 1;
}

void ui_window_resize(int window, int w, int h)
{
    if (window < 0 || window >= gWindowCount) return;
    if (w < WIN_MIN_W) w = WIN_MIN_W;
    if (h < WIN_MIN_H) h = WIN_MIN_H;
    gWindows[window].w = w;
    gWindows[window].h = h;
    gDirty = 1;
}

void ui_add_icon(const char *label, const UINT16 *mask16, UICommand command, void *user)
{
    if (gIconCount >= MAX_ICONS) return;
    gIcons[gIconCount].label = label;
    gIcons[gIconCount].mask = mask16;
    gIcons[gIconCount].command = command;
    gIcons[gIconCount].user = user;
    gIconCount++;
}

void ui_add_start_item(const char *label, UICommand command, void *user)
{
    if (gStartCount >= MAX_START) return;
    gStartItems[gStartCount].label = label;
    gStartItems[gStartCount].command = command;
    gStartItems[gStartCount].user = user;
    gStartCount++;
}

static void icon_rect(int index, int *x, int *y)
{
    *x = 18 + (index & 1) * ICON_CELL_W;
    *y = 18 + (index >> 1) * ICON_CELL_H;
}

static void start_rect(int *x, int *y, int *w, int *h)
{
    int count = gStartCount ? gStartCount : 1;
    *x = 6;
    *w = 220;
    *h = count * START_ITEM_H + 12;
    *y = (int)gfx_height() - TASKBAR_H - *h - 4;
}

static void draw_icon(const UiIcon *icon, int index)
{
    int x, y;
    icon_rect(index, &x, &y);
    gfx_fill_rect(x + 3, y + 3, 48, 48, cShadow);
    gfx_fill_rect(x, y, 48, 48, cPanel);
    gfx_draw_rect(x, y, 48, 48, cAccent);
    if (icon->mask)
        gfx_draw_mask16(x + 8, y + 8, icon->mask, 16, 16, cTextDim, 2);
    gfx_draw_text(x, y + 53, icon->label, cText, 2);
}

static void draw_window(const UiWindow *w, int focused)
{
    int i;
    if (!w->visible) return;

    gfx_fill_rect(w->x + 5, w->y + 5, w->w, w->h, cShadow);
    gfx_fill_rect(w->x, w->y, w->w, w->h, cPanel);
    gfx_fill_rect(w->x, w->y, w->w, 21, focused ? cTitleActive : cTitle);
    gfx_draw_rect(w->x, w->y, w->w, w->h, focused ? cAccent : cBorder);
    gfx_draw_text(w->x + 8, w->y + 7, w->title, cText, 2);

    gfx_fill_rect(w->x + w->w - 19, w->y + 4, 15, 14, cRed);
    gfx_draw_text(w->x + w->w - 15, w->y + 7, "X", cText, 2);

    gfx_fill_rect(w->x + w->w - 39, w->y + 4, 15, 14, cPanel2);
    gfx_fill_rect(w->x + w->w - 35, w->y + 11, 7, 2, cText);
    gfx_fill_rect(w->x + 1, w->y + 22, w->w - 2, 2, cBorder);

    for (i = 0; i < w->line_count; ++i)
        gfx_draw_text(w->x + 10, w->y + 32 + i * 16, w->lines[i], cTextDim, 2);

    if (w->surface) {
        UINTN bw = w->w > 4 ? (UINTN)(w->w - 4) : 0;
        UINTN bh = w->h > 26 ? (UINTN)(w->h - 26) : 0;
        if (bw > w->surf_w) bw = w->surf_w;
        if (bh > w->surf_h) bh = w->surf_h;
        if (bw && bh)
            gfx_blit_screen(w->surface, w->surf_w, bw, bh, w->x + 2, w->y + 24);
    }

    {
        int gx = w->x + w->w - WIN_GRIP;
        int gy = w->y + w->h - WIN_GRIP;
        gfx_fill_rect(gx, gy, WIN_GRIP, WIN_GRIP, cPanel2);
        for (i = 0; i < 3; ++i) {
            gfx_fill_rect(gx + 3 + i * 5, gy + WIN_GRIP - 4, 3, 2, cTextDim);
            gfx_fill_rect(gx + WIN_GRIP - 4, gy + 3 + i * 5, 2, 3, cTextDim);
        }
    }
}

static void draw_scene(void)
{
    int i;
    UINTN W = gfx_width();
    UINTN H = gfx_height();

    gfx_clear(cBg);
    for (i = 0; i < 6; ++i)
        gfx_fill_rect(0, (H * (UINTN)i) / 6, W, 1, cBg2);

    for (i = 0; i < gIconCount; ++i)
        draw_icon(&gIcons[i], i);

    for (i = 0; i < gWindowCount; ++i)
        draw_window(&gWindows[gOrder[i]], gOrder[i] == gFocus);

    gfx_fill_rect(0, H - TASKBAR_H, W, TASKBAR_H, cPanel2);
    gfx_fill_rect(0, H - TASKBAR_H, W, 1, cAccent);
    gfx_fill_rect(6, H - TASKBAR_H + 5, 78, TASKBAR_H - 10, cAccent);
    gfx_draw_text(14, H - TASKBAR_H + 12, "SEXYOS", cText, 2);

    for (i = 0; i < gWindowCount; ++i) {
        int bx = 92 + i * 120;
        gfx_fill_rect(bx, H - TASKBAR_H + 5, 112, TASKBAR_H - 10,
                      gWindows[i].visible ? cTitleActive : cPanel);
        gfx_draw_text(bx + 6, H - TASKBAR_H + 12, gWindows[i].title, cText, 2);
    }

    if (gStartOpen) {
        int mx, my, mw, mh, si;
        start_rect(&mx, &my, &mw, &mh);
        gfx_fill_rect(mx + 4, my + 4, mw, mh, cShadow);
        gfx_fill_rect(mx, my, mw, mh, cPanel);
        gfx_draw_rect(mx, my, mw, mh, cAccent);
        for (si = 0; si < gStartCount; ++si) {
            int iy = my + 6 + si * START_ITEM_H;
            int hover = inside(gMouseX, gMouseY, mx + 4, iy, mw - 8, START_ITEM_H - 2);
            if (hover) gfx_fill_rect(mx + 4, iy, mw - 8, START_ITEM_H - 2, cAccent);
            gfx_draw_text(mx + 12, iy + 7, gStartItems[si].label,
                          hover ? cPanel2 : cTextDim, 2);
        }
    }

    gfx_fill_rect(gMouseX - 1, gMouseY - 7, 3, 15, cShadow);
    gfx_fill_rect(gMouseX - 7, gMouseY - 1, 15, 3, cShadow);
    gfx_fill_rect(gMouseX, gMouseY - 5, 1, 11, cText);
    gfx_fill_rect(gMouseX - 5, gMouseY, 11, 1, cText);
}

static void toggle_window(int idx)
{
    gWindows[idx].visible = !gWindows[idx].visible;
    if (gWindows[idx].visible) bring_top(idx);
    gDirty = 1;
}

static void handle_mouse(void)
{
    HIDMouse m;
    UINTN W = gfx_width();
    UINTN H = gfx_height();
    int pressed, released, i;

    if (hid_read_mouse(&m) != 0) {
        gPrevButtons = 0;
        return;
    }
    if (m.DeltaX || m.DeltaY) {
        gMouseX += m.DeltaX;
        gMouseY += m.DeltaY;
        if (gMouseX < 0) gMouseX = 0;
        if (gMouseY < 0) gMouseY = 0;
        if (gMouseX >= (int)W) gMouseX = (int)W - 1;
        if (gMouseY >= (int)H) gMouseY = (int)H - 1;
        gDirty = 1;
    }

    pressed = (m.Buttons & 1) && !(gPrevButtons & 1);
    released = !(m.Buttons & 1) && (gPrevButtons & 1);
    gPrevButtons = m.Buttons;
    if (released) { gDrag = -1; gResize = -1; }

    if (pressed) {
        if (gMouseY >= (int)H - TASKBAR_H) {
            if (inside(gMouseX, gMouseY, 6, (int)H - TASKBAR_H + 5, 78, TASKBAR_H - 10)) {
                gStartOpen = !gStartOpen;
                gDirty = 1;
                return;
            }
            if (gStartOpen) {
                int mx, my, mw, mh;
                start_rect(&mx, &my, &mw, &mh);
                if (inside(gMouseX, gMouseY, mx, my, mw, mh)) {
                    int idx = (gMouseY - (my + 6)) / START_ITEM_H;
                    if (idx >= 0 && idx < gStartCount && gStartItems[idx].command)
                        gStartItems[idx].command(gStartItems[idx].user);
                    gStartOpen = 0;
                    gDirty = 1;
                    return;
                }
            }
            for (i = 0; i < gWindowCount; ++i) {
                int bx = 92 + i * 120;
                if (inside(gMouseX, gMouseY, bx, (int)H - TASKBAR_H + 5, 112, TASKBAR_H - 10)) {
                    toggle_window(i);
                    return;
                }
            }
            gStartOpen = 0;
            gDirty = 1;
            return;
        }

        if (gStartOpen) { gStartOpen = 0; gDirty = 1; }

        for (i = 0; i < gIconCount; ++i) {
            int ix, iy;
            icon_rect(i, &ix, &iy);
            if (inside(gMouseX, gMouseY, ix, iy, 48, 60)) {
                if (gIcons[i].command) gIcons[i].command(gIcons[i].user);
                gDirty = 1;
                return;
            }
        }

        for (i = gWindowCount - 1; i >= 0; --i) {
            int idx = gOrder[i];
            UiWindow *w = &gWindows[idx];
            if (!w->visible) continue;
            if (!inside(gMouseX, gMouseY, w->x, w->y, w->w, w->h)) continue;

            if (inside(gMouseX, gMouseY, w->x + w->w - 19, w->y + 4, 15, 14)) {
                w->visible = 0;
                gDirty = 1;
                return;
            }
            if (inside(gMouseX, gMouseY, w->x + w->w - 39, w->y + 4, 15, 14)) {
                w->visible = 0;
                gDirty = 1;
                return;
            }
            if (inside(gMouseX, gMouseY, w->x + w->w - WIN_GRIP,
                       w->y + w->h - WIN_GRIP, WIN_GRIP, WIN_GRIP)) {
                bring_top(idx);
                gResize = idx;
                gResizeW0 = w->w;
                gResizeH0 = w->h;
                gResizeX0 = gMouseX;
                gResizeY0 = gMouseY;
                return;
            }
            bring_top(idx);
            if (inside(gMouseX, gMouseY, w->x, w->y, w->w, 21)) {
                gDrag = idx;
                gDragDX = gMouseX - w->x;
                gDragDY = gMouseY - w->y;
            }
            return;
        }
    }

    if (gDrag >= 0 && (m.Buttons & 1)) {
        UiWindow *w = &gWindows[gDrag];
        int nx = gMouseX - gDragDX;
        int ny = gMouseY - gDragDY;
        if (nx < 0) nx = 0;
        if (ny < 0) ny = 0;
        if (nx + w->w > (int)W) nx = (int)W - w->w;
        if (ny + w->h > (int)H - TASKBAR_H) ny = (int)H - TASKBAR_H - w->h;
        if (nx != w->x || ny != w->y) {
            w->x = nx;
            w->y = ny;
            gDirty = 1;
        }
    }

    if (gResize >= 0 && (m.Buttons & 1)) {
        UiWindow *w = &gWindows[gResize];
        int nw = gResizeW0 + (gMouseX - gResizeX0);
        int nh = gResizeH0 + (gMouseY - gResizeY0);
        if (nw < WIN_MIN_W) nw = WIN_MIN_W;
        if (nh < WIN_MIN_H) nh = WIN_MIN_H;
        if (w->x + nw > (int)W) nw = (int)W - w->x;
        if (w->y + nh > (int)H - TASKBAR_H) nh = (int)H - TASKBAR_H - w->y;
        if (nw != w->w || nh != w->h) {
            w->w = nw;
            w->h = nh;
            gDirty = 1;
        }
    }
}

void ui_quit(void)
{
    gQuit = 1;
}

LP_API void ui_invalidate(void)
{
    gDirty = 1;
}

int ui_run(void)
{
    UINTN W = gfx_width();
    UINTN H = gfx_height();
    int i;

    for (i = 0; i < gWindowCount; ++i)
        gOrder[i] = i;
    gFocus = gWindowCount ? 0 : -1;
    gMouseX = (int)W / 2;
    gMouseY = (int)H / 2;
    gPrevButtons = 0;
    gDrag = -1;
    gDirty = 1;

    for (;;) {
        HIDKey key;
        lp_yield();
        handle_mouse();
        if (gQuit) break;

        if (hid_read_key(&key) == 0) {
            if (key.Usage == HID_USAGE_ESCAPE || key.Usage == HID_USAGE_Q) break;
            if (key.Usage >= HID_USAGE_1 && key.Usage < HID_USAGE_1 + gWindowCount)
                toggle_window(key.Usage - HID_USAGE_1);
            else if (key.Usage == HID_USAGE_TAB) {
                for (i = 0; i < gWindowCount; ++i) {
                    int idx = (gFocus + 1 + i) % gWindowCount;
                    if (gWindows[idx].visible) { bring_top(idx); break; }
                }
            }
        }

        if (gDirty) {
            draw_scene();
            gDirty = 0;
        } else {
            cpu_idle();
        }
    }
    return 0;
}
