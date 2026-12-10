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
#define TASKBAR_H   44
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
    int shared;
    UIWindowClick click;
    void *click_user;
} UiWindow;

typedef struct {
    const char *label;
    const UINT32 *pixels;
    UINTN w, h;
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
static int gLightMode;
static int gSharedLive;
static UICommand gTick;
static void *gTickUser;

static UINT32 *gScreenBase;
static UINTN gScreenStride, gScreenW, gScreenH;

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static void apply_theme(void)
{
    if (gLightMode) {
        cBg          = gfx_rgb(RGB_LIGHT_BG.r,        RGB_LIGHT_BG.g,        RGB_LIGHT_BG.b);
        cBg2         = gfx_rgb(RGB_LIGHT_BG2.r,       RGB_LIGHT_BG2.g,       RGB_LIGHT_BG2.b);
        cPanel       = gfx_rgb(RGB_LIGHT_PANEL.r,     RGB_LIGHT_PANEL.g,     RGB_LIGHT_PANEL.b);
        cPanel2      = gfx_rgb(RGB_LIGHT_PANEL2.r,    RGB_LIGHT_PANEL2.g,    RGB_LIGHT_PANEL2.b);
        cTitle       = gfx_rgb(RGB_LIGHT_TITLE.r,     RGB_LIGHT_TITLE.g,     RGB_LIGHT_TITLE.b);
        cTitleActive = gfx_rgb(RGB_LIGHT_TITLEACT.r,  RGB_LIGHT_TITLEACT.g,  RGB_LIGHT_TITLEACT.b);
        cText        = gfx_rgb(RGB_LIGHT_TEXT.r,      RGB_LIGHT_TEXT.g,      RGB_LIGHT_TEXT.b);
        cTextDim     = gfx_rgb(RGB_LIGHT_DIM.r,       RGB_LIGHT_DIM.g,       RGB_LIGHT_DIM.b);
        cAccent      = gfx_rgb(RGB_LIGHT_ACCENT.r,    RGB_LIGHT_ACCENT.g,    RGB_LIGHT_ACCENT.b);
        cShadow      = gfx_rgb(RGB_LIGHT_SHADOW.r,    RGB_LIGHT_SHADOW.g,    RGB_LIGHT_SHADOW.b);
        cBorder      = gfx_rgb(RGB_LIGHT_BORDER.r,    RGB_LIGHT_BORDER.g,    RGB_LIGHT_BORDER.b);
    } else {
        cBg          = gfx_rgb(RGB_OLED_BG.r,         RGB_OLED_BG.g,         RGB_OLED_BG.b);
        cBg2         = gfx_rgb(RGB_OLED_BG2.r,        RGB_OLED_BG2.g,        RGB_OLED_BG2.b);
        cPanel       = gfx_rgb(RGB_OLED_PANEL.r,      RGB_OLED_PANEL.g,      RGB_OLED_PANEL.b);
        cPanel2      = gfx_rgb(RGB_OLED_PANEL2.r,     RGB_OLED_PANEL2.g,     RGB_OLED_PANEL2.b);
        cTitle       = gfx_rgb(RGB_OLED_TITLE.r,      RGB_OLED_TITLE.g,      RGB_OLED_TITLE.b);
        cTitleActive = gfx_rgb(RGB_OLED_TITLEACT.r,   RGB_OLED_TITLEACT.g,   RGB_OLED_TITLEACT.b);
        cText        = gfx_rgb(RGB_OLED_TEXT.r,       RGB_OLED_TEXT.g,       RGB_OLED_TEXT.b);
        cTextDim     = gfx_rgb(RGB_OLED_DIM.r,        RGB_OLED_DIM.g,        RGB_OLED_DIM.b);
        cAccent      = gfx_rgb(RGB_OLED_ACCENT.r,     RGB_OLED_ACCENT.g,     RGB_OLED_ACCENT.b);
        cShadow      = gfx_rgb(RGB_OLED_SHADOW.r,     RGB_OLED_SHADOW.g,     RGB_OLED_SHADOW.b);
        cBorder      = gfx_rgb(RGB_OLED_BORDER.r,     RGB_OLED_BORDER.g,     RGB_OLED_BORDER.b);
    }
    cRed = gfx_rgb(RGB_RED_500.r, RGB_RED_500.g, RGB_RED_500.b);
}

LP_API UINTN ui_width(void)  { return gfx_width(); }
LP_API UINTN ui_height(void) { return gfx_height(); }

LP_API void ui_set_theme(int light)
{
    gLightMode = light ? 1 : 0;
    apply_theme();
    gDirty = 1;
}

LP_API int ui_get_theme(void)
{
    return gLightMode;
}

static void fill_round_rect(int x, int y, int w, int h, int radius, UINT32 color)
{
    int row;
    if (w <= 0 || h <= 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    for (row = 0; row < h; ++row) {
        int inset = 0;
        if (row < radius) {
            int dy = radius - row - 1;
            while (inset < radius && (radius - inset) * (radius - inset) + dy * dy > radius * radius)
                ++inset;
        } else if (row >= h - radius) {
            int dy = row - (h - radius);
            while (inset < radius && (radius - inset) * (radius - inset) + dy * dy > radius * radius)
                ++inset;
        }
        gfx_fill_rect((UINTN)(x + inset), (UINTN)(y + row),
                      (UINTN)(w - inset * 2), 1, color);
    }
}

static void fill_circle(int cx, int cy, int r, UINT32 color)
{
    int y;
    for (y = -r; y <= r; ++y) {
        int span = 0;
        while (span * span + y * y <= r * r) ++span;
        --span;
        if (span >= 0)
            gfx_fill_rect((UINTN)(cx - span), (UINTN)(cy + y),
                          (UINTN)(span * 2 + 1), 1, color);
    }
}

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
    apply_theme();
    gfx_get_target(&gScreenBase, &gScreenStride, &gScreenW, &gScreenH);
    return 0;
}

void ui_reset_target(void)
{
    gfx_set_target(gScreenBase, gScreenStride, gScreenW, gScreenH);
}

void ui_window_set_surface(int window, UINT32 *buf, UINTN w, UINTN h)
{
    UiWindow *win;
    if (window < 0 || window >= gWindowCount) return;
    win = &gWindows[window];
    if (win->shared) --gSharedLive;
    win->surface = buf;
    win->surf_w = w;
    win->surf_h = h;
    win->shared = buf ? 1 : 0;
    if (win->shared) ++gSharedLive;
    gDirty = 1;
}

void ui_window_clear_lines(int window)
{
    if (window < 0 || window >= gWindowCount) return;
    gWindows[window].line_count = 0;
    gDirty = 1;
}

int ui_window_info(int window, UIWindowInfo *info)
{
    UiWindow *win;
    if (!info || window < 0 || window >= gWindowCount) return -1;
    win = &gWindows[window];
    info->visible = win->visible;
    info->x = win->x;
    info->y = win->y;
    info->w = win->w;
    info->h = win->h;
    return 0;
}

void ui_window_on_click(int window, UIWindowClick fn, void *user)
{
    if (window < 0 || window >= gWindowCount) return;
    gWindows[window].click = fn;
    gWindows[window].click_user = user;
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

void ui_add_icon(const char *label, const UINT32 *pixels, UINTN w, UINTN h,
                 UICommand command, void *user)
{
    if (gIconCount >= MAX_ICONS) return;
    gIcons[gIconCount].label = label;
    gIcons[gIconCount].pixels = pixels;
    gIcons[gIconCount].w = w;
    gIcons[gIconCount].h = h;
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
    *w = 240;
    *h = count * START_ITEM_H + 48;
    *y = (int)gfx_height() - TASKBAR_H - *h - 4;
}

static void draw_icon(const UiIcon *icon, int index)
{
    int x, y;
    icon_rect(index, &x, &y);
    fill_round_rect(x + 3, y + 4, 54, 54, 12, cShadow);
    fill_round_rect(x + 1, y + 1, 54, 54, 12, cPanel);
    fill_round_rect(x + 1, y + 1, 54, 54, 12, cPanel2);
    fill_round_rect(x + 2, y + 2, 52, 52, 11, cPanel);
    if (icon->pixels && icon->w && icon->h) {
        int ix = x + 2 + (52 - (int)icon->w) / 2;
        int iy = y + 2 + (52 - (int)icon->h) / 2;
        gfx_draw_bitmap((UINTN)ix, (UINTN)iy, icon->pixels,
                        icon->w, icon->h, 0);
    }
    gfx_draw_text(x + 2, y + 60, icon->label, cText, 2);
}

static void draw_window(const UiWindow *w, int focused)
{
    int i;
    if (!w->visible) return;

    fill_round_rect(w->x + 7, w->y + 8, w->w, w->h, 14, cShadow);
    fill_round_rect(w->x, w->y, w->w, w->h, 14, cPanel);
    gfx_fill_rect(w->x + 2, w->y + 2, w->w - 4, 24, focused ? cTitleActive : cTitle);
    gfx_fill_rect(w->x + 2, w->y + 24, w->w - 4, 2, cBorder);
    gfx_draw_rect(w->x, w->y, w->w, w->h, focused ? cAccent : cBorder);
    gfx_draw_text(w->x + 12, w->y + 9, w->title, cText, 2);

    fill_circle(w->x + w->w - 18, w->y + 14, 6, cRed);
    gfx_draw_text(w->x + w->w - 20, w->y + 11, "x", cText, 2);
    fill_circle(w->x + w->w - 40, w->y + 14, 6, cPanel2);
    gfx_fill_rect(w->x + w->w - 44, w->y + 14, 9, 2, cTextDim);

    for (i = 0; i < w->line_count; ++i)
        gfx_draw_text(w->x + 14, w->y + 38 + i * 18, w->lines[i], cTextDim, 2);

    if (w->surface) {
        UINTN bw = w->w > 4 ? (UINTN)(w->w - 4) : 0;
        UINTN bh = w->h > 26 ? (UINTN)(w->h - 26) : 0;
        if (bw > w->surf_w) bw = w->surf_w;
        if (bh > w->surf_h) bh = w->surf_h;
        if (bw && bh)
            gfx_blit_screen(w->surface, w->surf_w, bw, bh, w->x + 2, w->y + 26);
    }

    {
        int gx = w->x + w->w - WIN_GRIP;
        int gy = w->y + w->h - WIN_GRIP;
        for (i = 0; i < 3; ++i) {
            gfx_fill_rect(gx + 4 + i * 4, gy + WIN_GRIP - 5, 2, 2, cTextDim);
            gfx_fill_rect(gx + WIN_GRIP - 5, gy + 4 + i * 4, 2, 2, cTextDim);
        }
    }
}

static void draw_scene(void)
{
    int i;
    UINTN W = gfx_width();
    UINTN H = gfx_height();

    gfx_clear(cBg);
    for (i = 32; i < (int)W; i += 96)
        gfx_fill_rect((UINTN)i, 0, 1, H, cBg2);
    for (i = 32; i < (int)H; i += 64)
        gfx_fill_rect(0, (UINTN)i, W, 1, cBg2);

    for (i = 0; i < gIconCount; ++i)
        draw_icon(&gIcons[i], i);

    for (i = 0; i < gWindowCount; ++i)
        draw_window(&gWindows[gOrder[i]], gOrder[i] == gFocus);

    gfx_fill_rect(0, H - TASKBAR_H, W, TASKBAR_H, cPanel);
    gfx_fill_rect(0, H - TASKBAR_H, W, 1, cBorder);
    fill_round_rect(8, (int)H - TASKBAR_H + 6, 92, TASKBAR_H - 12, 9, cPanel2);
    gfx_draw_text(20, (int)H - TASKBAR_H + 16, "SEXYOS", cText, 2);

    for (i = 0; i < gWindowCount; ++i) {
        int bx = 112 + i * 138;
        fill_round_rect(bx, (int)H - TASKBAR_H + 6, 128, TASKBAR_H - 12, 8,
                        gWindows[i].visible ? cTitleActive : cPanel2);
        gfx_draw_text(bx + 10, (int)H - TASKBAR_H + 16, gWindows[i].title,
                      gWindows[i].visible ? cText : cTextDim, 2);
    }

    if (gStartOpen) {
        int mx, my, mw, mh, si;
        start_rect(&mx, &my, &mw, &mh);
        fill_round_rect(mx + 5, my + 6, mw, mh, 14, cShadow);
        fill_round_rect(mx, my, mw, mh, 14, cPanel);
        gfx_draw_rect(mx, my, mw, mh, cBorder);
        gfx_draw_text(mx + 16, my + 12, "APPS", cTextDim, 2);
        for (si = 0; si < gStartCount; ++si) {
            int iy = my + 32 + si * START_ITEM_H;
            int hover = inside(gMouseX, gMouseY, mx + 6, iy, mw - 12, START_ITEM_H - 2);
            if (hover) fill_round_rect(mx + 6, iy, mw - 12, START_ITEM_H - 3, 6, cTitleActive);
            gfx_draw_text(mx + 18, iy + 8, gStartItems[si].label,
                          hover ? cText : cTextDim, 2);
        }
    }

    gfx_fill_triangle(gMouseX + 1, gMouseY + 1,
                      gMouseX + 1, gMouseY + 15,
                      gMouseX + 11, gMouseY + 10, cShadow);
    gfx_fill_triangle(gMouseX, gMouseY,
                      gMouseX, gMouseY + 14,
                      gMouseX + 10, gMouseY + 9, cText);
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

    if (hid_read_mouse(&m) != 0)
        return;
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
            if (inside(gMouseX, gMouseY, 8, (int)H - TASKBAR_H + 6, 92, TASKBAR_H - 12)) {
                gStartOpen = !gStartOpen;
                gDirty = 1;
                return;
            }
            if (gStartOpen) {
                int mx, my, mw, mh;
                start_rect(&mx, &my, &mw, &mh);
                if (inside(gMouseX, gMouseY, mx, my, mw, mh)) {
                    int idx = (gMouseY - (my + 32)) / START_ITEM_H;
                    if (idx >= 0 && idx < gStartCount && gStartItems[idx].command)
                        gStartItems[idx].command(gStartItems[idx].user);
                    gStartOpen = 0;
                    gDirty = 1;
                    return;
                }
            }
            for (i = 0; i < gWindowCount; ++i) {
                int bx = 112 + i * 138;
                if (inside(gMouseX, gMouseY, bx, (int)H - TASKBAR_H + 6, 128, TASKBAR_H - 12)) {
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
            if (inside(gMouseX, gMouseY, ix, iy, 56, 62)) {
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

            if (inside(gMouseX, gMouseY, w->x + w->w - 26, w->y + 6, 18, 18)) {
                w->visible = 0;
                gDirty = 1;
                return;
            }
            if (inside(gMouseX, gMouseY, w->x + w->w - 48, w->y + 6, 18, 18)) {
                w->visible = 0;
                gDirty = 1;
                return;
            }
            if (w->click && inside(gMouseX, gMouseY, w->x + 2, w->y + 26,
                                   w->w - 4, w->h - 28)) {
                int row = (gMouseY - (w->y + 26)) / 18;
                w->click(w->click_user, row);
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

void ui_set_tick(UICommand fn, void *user)
{
    gTick = fn;
    gTickUser = user;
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
        if (gTick) gTick(gTickUser);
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

        if (gSharedLive > 0) gDirty = 1;

        if (gDirty) {
            draw_scene();
            gDirty = 0;
        } else {
            cpu_idle();
        }
    }
    return 0;
}
