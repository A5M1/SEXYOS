/**
 * @file src/apps/desktop.c
 * @brief desktop module for SexyOS.
 */
#include "lp/lp.h"
#include "lp/ui.h"
#include "lp/gfx.h"
#include "lp/icons.h"
#include "lp/color.h"

#define MAX_APPS 12

typedef struct {
    char label[32];
    CHAR16 exec[96];
    const UINT16 *icon;
} AppEntry;

static AppEntry gApps[MAX_APPS];
static int gAppCount;

static const UINT16 *icon_for(const char *name)
{
    if (!name) return gIconShell;
    if (name[0] == 'p' && name[1] == 'o' && name[2] == 'n' && name[3] == 'g' && !name[4]) return gIconPong;
    if (name[0] == 'm' && name[1] == 'o' && name[2] == 'u' && name[3] == 's' && name[4] == 'e' && !name[5]) return gIconMouse;
    if (name[0] == 'f' && name[1] == 'i' && name[2] == 'l' && name[3] == 'e' && name[4] == 's' && !name[5]) return gIconFiles;
    if (name[0] == 's' && name[1] == 'y' && name[2] == 's' && name[3] == 't' && name[4] == 'e' && name[5] == 'm' && !name[6]) return gIconSystem;
    return gIconShell;
}

static void copy_text(char *dst, UINTN cap, const char *src)
{
    UINTN i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = 0;
}

static void copy_path(CHAR16 *dst, UINTN cap, const char *src)
{
    UINTN i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = (CHAR16)(UINT8)src[i];
        ++i;
    }
    dst[i] = 0;
}

static void trim(char **text)
{
    char *p = *text;
    while (*p == ' ' || *p == '\t') ++p;
    *text = p;
}

static void add_app(char *label, char *exec, char *icon)
{
    AppEntry *app;
    trim(&label);
    trim(&exec);
    trim(&icon);
    if (!*label || !*exec || gAppCount >= MAX_APPS) return;
    app = &gApps[gAppCount];
    copy_text(app->label, sizeof(app->label), label);
    copy_path(app->exec, sizeof(app->exec) / sizeof(app->exec[0]), exec);
    app->icon = icon_for(icon);
    ++gAppCount;
}

static void load_desktop(void)
{
    void *file;
    char buf[2048];
    UINTN size;
    char *line;

    file = open_file(L"/etc/desktop.conf", LP_OPEN_READ);
    if (!file) {
        print(L"desktop: /etc/desktop.conf not found\r\n");
        return;
    }
    size = read_file(file, buf, sizeof(buf) - 1);
    close_file(file);
    buf[size] = 0;

    line = buf;
    while (*line) {
        char *next = line;
        char *part[3];
        int count = 0;
        char *p;

        while (*next && *next != '\n') ++next;
        if (*next == '\n') {
            if (next > line && next[-1] == '\r') next[-1] = 0;
            *next++ = 0;
        }

        trim(&line);
        if (*line && *line != '#') {
            part[count++] = line;
            for (p = line; *p && count < 3; ++p) {
                if (*p == '|') {
                    *p = 0;
                    part[count++] = p + 1;
                }
            }
            if (count >= 2)
                add_app(part[0], part[1], count >= 3 ? part[2] : 0);
        }
        line = next;
    }
}

static LP_API void launch_app(void *user)
{
    int index = (int)(INTN)user;
    int W, H, w, h, x, y, id;
    UINT32 *surf = 0;
    UINTN sw = 0, sh = 0;

    if (index < 0 || index >= gAppCount) return;

    W = (int)gfx_width();
    H = (int)gfx_height();
    w = 648;
    h = 512;
    if (w > W - 40) w = W - 40;
    if (h > H - 60) h = H - 60;
    if (w < 200) w = 200;
    if (h < 160) h = 160;
    x = (W - w) / 2;
    y = (H - h) / 2;

    id = ui_create_window(gApps[index].label, x, y, w, h);
    if (id < 0) return;

    if (ui_window_surface(id, &surf, &sw, &sh) == 0 && surf) {
        gfx_set_target(surf, sw, sw, sh);
        gfx_clear(0);
    }

    lp_spawn(gApps[index].exec);

    ui_reset_target();
    ui_invalidate();
}

static LP_API void quit_desktop(void *user)
{
    (void)user;
    ui_quit();
}

LP_API int main(CHAR16 *arg)
{
    int i;

    (void)arg;
    if (ui_init() != 0) {
        print(L"desktop: graphics unavailable\r\n");
        return -1;
    }

    load_desktop();

    for (i = 0; i < gAppCount; ++i)
        ui_add_icon(gApps[i].label, gApps[i].icon, launch_app, (void*)(INTN)i);

    for (i = 0; i < gAppCount; ++i)
        ui_add_start_item(gApps[i].label, launch_app, (void*)(INTN)i);

    ui_add_start_item("Shell", quit_desktop, 0);

    {
        int id = ui_create_window("Welcome", 40, 40, 340, 160);
        if (id >= 0) {
            ui_window_line(id, "Drag the title bar to move this window.");
            ui_window_line(id, "Drag the bottom-right grip to resize.");
            ui_window_line(id, "Click _ to minimize, X to close.");
            ui_window_line(id, "Click the taskbar entry to restore.");
            ui_window_line(id, "Icons and the Start menu launch apps.");
        }
    }

    print(L"desktop: ready\r\n");
    ui_run();
    print(L"desktop: bye\r\n");
    return 0;
}
