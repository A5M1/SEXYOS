/**
 * @file src/apps/desktop.c
 * @brief desktop module for SexyOS.
 */
#include "lp/lp.h"
#include "lp/ui.h"
#include "lp/gfx.h"
#include "lp/color.h"
#include "lp/resource.h"

#define MAX_APPS 16
#define RES_SCAN_BYTES (96 * 1024)

typedef struct {
    char label[32];
    CHAR16 exec[96];
    UINT32 icon[32 * 32];
    int icon_w, icon_h;
    int has_icon;
    int w, h;
} AppEntry;

static AppEntry gApps[MAX_APPS];
static int gAppCount;
static UINT8 gResScan[RES_SCAN_BYTES];
static UINT8 gIconScan[4096];

typedef struct {
    int window;
    int pid;
    int surface;
} AppWindow;

static AppWindow gWinApps[16];
static int gWinAppCount;
static int gTaskmanWin = -1;
static int gTaskRows[16];
static int gTaskRowCount;
static int gTickCount;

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

static void copy_path(CHAR16 *dst, UINTN cap, const CHAR16 *src)
{
    UINTN i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = 0;
}

static int ends_with16(const CHAR16 *s, const CHAR16 *suffix)
{
    UINTN n = strlen16(s);
    UINTN m = strlen16(suffix);
    if (m > n) return 0;
    return strcmp16(s + n - m, suffix) == 0;
}

static int load_bmp(AppEntry *app, const UINT8 *bmp, UINTN avail)
{
    UINT32 off, file_size;
    INT32 width, height;
    UINT16 bpp, compression;
    UINTN stride, x, y;

    if (!bmp || avail < 54) return 0;
    if (bmp[0] != 'B' || bmp[1] != 'M') return 0;
    memcpy(&file_size, bmp + 2, 4);
    memcpy(&off, bmp + 10, 4);
    memcpy(&width, bmp + 18, 4);
    memcpy(&height, bmp + 22, 4);
    memcpy(&bpp, bmp + 28, 2);
    memcpy(&compression, bmp + 30, 2);
    if (file_size > avail || off >= avail) return 0;
    if (width <= 0 || height <= 0 || width > 32 || height > 32) return 0;
    if (bpp != 24 || compression != 0) return 0;
    stride = ((UINTN)width * 3 + 3) & ~(UINTN)3;
    if (off + stride * (UINTN)height > avail) return 0;

    for (y = 0; y < (UINTN)height; ++y) {
        const UINT8 *row = bmp + off + stride * ((UINTN)height - 1 - y);
        for (x = 0; x < (UINTN)width; ++x) {
            UINT8 b = row[x * 3 + 0];
            UINT8 g = row[x * 3 + 1];
            UINT8 r = row[x * 3 + 2];
            app->icon[y * 32 + x] = (r == 0 && g == 0 && b == 0)
                                    ? 0 : ((UINT32)r << 16) | ((UINT32)g << 8) | b;
        }
    }
    app->icon_w = (int)width;
    app->icon_h = (int)height;
    app->has_icon = 1;
    return 1;
}

static int load_icon_file(AppEntry *app, const char *icon)
{
    void *file;
    CHAR16 path[96];
    UINTN i = 0;
    UINTN size;

    strcpy16(path, L"/icons/");
    while (icon && icon[i] && i < 32) {
        CHAR16 ch[2];
        ch[0] = (CHAR16)(UINT8)icon[i];
        ch[1] = 0;
        strcat16(path, ch);
        ++i;
    }
    file = open_file(path, LP_OPEN_READ);
    if (!file) return 0;
    size = read_file(file, gIconScan, sizeof(gIconScan));
    close_file(file);
    return load_bmp(app, gIconScan, size);
}

static void add_app(const LPAppResource *res, const CHAR16 *path)
{
    AppEntry *app;
    if (gAppCount >= MAX_APPS) return;
    if (!(res->flags & LP_RES_UI)) return;
    app = &gApps[gAppCount];
    copy_text(app->label, sizeof(app->label), res->name);
    copy_path(app->exec, sizeof(app->exec) / sizeof(app->exec[0]), path);
    app->w = res->preferred_w;
    app->h = res->preferred_h;
    app->has_icon = load_icon_file(app, res->icon);
    ++gAppCount;
}

static void scan_apps(void)
{
    void *dir;
    CHAR16 name[128];
    CHAR16 path[192];

    dir = open_dir(L"/bin");
    if (!dir) return;
    while (read_dir(dir, name, 128)) {
        void *file;
        UINTN size;
        UINTN i;

        if (!ends_with16(name, L".sexe")) continue;
        if (strcmp16(name, L"desktop.sexe") == 0) continue;
        strcpy16(path, L"/bin/");
        strcat16(path, name);
        file = open_file(path, LP_OPEN_READ);
        if (!file) continue;
        size = read_file(file, gResScan, sizeof(gResScan));
        close_file(file);
        if (size < sizeof(LPAppResource)) continue;

        for (i = 0; i + sizeof(LPAppResource) <= size; ++i) {
            LPAppResource res;
            if (memcmp(gResScan + i, LP_RES_MAGIC, 4) != 0) continue;
            memcpy(&res, gResScan + i, sizeof(res));
            if (res.version == LP_RES_VERSION && res.format == LP_RES_META) {
                add_app(&res, path);
                break;
            }
        }
    }
    close_dir(dir);
}

static int is_sync_app(const CHAR16 *path)
{
    return strcmp16(path, L"/bin/sysinfo.sexe") == 0 ||
           strcmp16(path, L"/bin/settings.sexe") == 0 ||
           strcmp16(path, L"\\bin\\sysinfo.sexe") == 0 ||
           strcmp16(path, L"\\bin\\settings.sexe") == 0;
}

static void remember_window(int window, int pid, int surface)
{
    if (gWinAppCount >= 16) return;
    gWinApps[gWinAppCount].window = window;
    gWinApps[gWinAppCount].pid = pid;
    gWinApps[gWinAppCount].surface = surface;
    ++gWinAppCount;
}

static LP_API void launch_app(void *user)
{
    int index = (int)(INTN)user;
    int W, H, w, h, x, y, id, pid = -1, surface = -1;
    UINT32 *surf = 0;
    UINTN sw = 0, sh = 0, stride = 0;

    if (index < 0 || index >= gAppCount) return;

    W = (int)gfx_width();
    H = (int)gfx_height();
    w = gApps[index].w > 0 ? gApps[index].w : 648;
    h = gApps[index].h > 0 ? gApps[index].h : 512;
    if (w > W - 40) w = W - 40;
    if (h > H - 60) h = H - 60;
    if (w < 200) w = 200;
    if (h < 160) h = 160;
    x = (W - w) / 2;
    y = (H - h) / 2;

    id = ui_create_window(gApps[index].label, x, y, w, h);
    if (id < 0) return;

    if (is_sync_app(gApps[index].exec)) {
        if (ui_window_surface(id, &surf, &sw, &sh) == 0 && surf) {
            gfx_set_target(surf, sw, sw, sh);
            gfx_clear(0);
        }
        lp_spawn_sync(gApps[index].exec);
        ui_reset_target();
        ui_invalidate();
        return;
    }

    surface = lp_window_open(w - 4, h - 26, &surf, &sw, &sh, &stride);
    if (surface >= 0 && surf) {
        ui_window_set_surface(id, surf, sw, sh);
        pid = lp_spawn_window(gApps[index].exec, surface);
    }
    if (pid < 0 && surface >= 0) {
        lp_window_close(surface);
        ui_window_set_surface(id, 0, 0, 0);
        surface = -1;
    }
    if (pid > 0) {
        remember_window(id, pid, surface);
        lp_set_focus(pid);
    }
    ui_invalidate();
}

static int pid_alive(int pid)
{
    LPTaskInfo list[8];
    int n = lp_task_list(list, 8);
    int i;
    for (i = 0; i < n; ++i)
        if (list[i].pid == pid) return 1;
    return 0;
}

static void close_app_window(AppWindow *a)
{
    if (a->pid > 0) lp_task_kill(a->pid);
    if (a->surface >= 0) lp_window_close(a->surface);
    ui_window_set_surface(a->window, 0, 0, 0);
    ui_window_show(a->window, 0);
    a->pid = 0;
    a->surface = -1;
    lp_set_focus(0);
}

static void append_str(char *line, UINTN cap, const char *text)
{
    UINTN n = 0, i = 0;
    while (n < cap && line[n]) ++n;
    while (text[i] && n + 1 < cap) line[n++] = text[i++];
    line[n] = 0;
}

static void append_int(char *line, UINTN cap, int value)
{
    char tmp[12];
    int n = 0, i;
    if (value < 0) { append_str(line, cap, "-"); value = -value; }
    if (value == 0) tmp[n++] = '0';
    while (value > 0 && n < 11) { tmp[n++] = (char)('0' + value % 10); value /= 10; }
    for (i = n - 1; i >= 0; --i) {
        char one[2];
        one[0] = tmp[i];
        one[1] = 0;
        append_str(line, cap, one);
    }
}

static void refresh_taskman(void)
{
    LPTaskInfo list[8];
    int n, i;
    if (gTaskmanWin < 0) return;
    n = lp_task_list(list, 8);
    ui_window_clear_lines(gTaskmanWin);
    ui_window_line(gTaskmanWin, "PID  NAME             MEM     STATE");
    for (i = 0; i < n && i < 7; ++i) {
        char line[72];
        line[0] = 0;
        append_int(line, sizeof(line), list[i].pid);
        append_str(line, sizeof(line), "    ");
        append_str(line, sizeof(line), list[i].name);
        append_str(line, sizeof(line), "   ");
        append_int(line, sizeof(line), (int)(list[i].pages / 4));
        append_str(line, sizeof(line), " KiB  ");
        append_str(line, sizeof(line), list[i].state == 2 ? "RUN" : "READY");
        ui_window_line(gTaskmanWin, line);
        gTaskRows[i] = list[i].pid;
    }
    gTaskRowCount = i;
}

static LP_API void taskman_click(void *user, int row)
{
    (void)user;
    if (row < 1 || row > gTaskRowCount) return;
    lp_task_kill(gTaskRows[row - 1]);
    refresh_taskman();
}

static LP_API void open_taskman(void *user)
{
    (void)user;
    if (gTaskmanWin >= 0) {
        ui_window_show(gTaskmanWin, 1);
        ui_invalidate();
        return;
    }
    gTaskmanWin = ui_create_window("Task Manager", 820, 80, 420, 320);
    if (gTaskmanWin < 0) return;
    ui_window_on_click(gTaskmanWin, taskman_click, 0);
    refresh_taskman();
    ui_invalidate();
}

static LP_API void app_tick(void *user)
{
    int i;
    (void)user;
    ++gTickCount;

    for (i = 0; i < gWinAppCount; ++i) {
        AppWindow *a = &gWinApps[i];
        UIWindowInfo info;
        if (a->pid <= 0) continue;
        if (ui_window_info(a->window, &info) != 0) continue;
        if (!info.visible || !pid_alive(a->pid))
            close_app_window(a);
    }

    if (gTaskmanWin >= 0 && (gTickCount % 30) == 0)
        refresh_taskman();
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

    scan_apps();
    lp_debug("desktop apps=");
    lp_debug_dec((UINT64)gAppCount);
    lp_debug("\n");

    for (i = 0; i < gAppCount; ++i)
        ui_add_icon(gApps[i].label, gApps[i].icon,
                    (UINTN)gApps[i].icon_w, (UINTN)gApps[i].icon_h,
                    launch_app, (void*)(INTN)i);

    for (i = 0; i < gAppCount; ++i)
        ui_add_start_item(gApps[i].label, launch_app, (void*)(INTN)i);

    ui_add_start_item("Task Manager", open_taskman, 0);
    ui_add_start_item("Shell", quit_desktop, 0);
    ui_set_tick(app_tick, 0);

    {
        int id = ui_create_window("Welcome", 420, 120, 380, 190);
        if (id >= 0) {
            ui_window_line(id, "Double-click an icon to launch an app.");
            ui_window_line(id, "Drag the title bar to move this window.");
            ui_window_line(id, "Drag the bottom-right grip to resize.");
            ui_window_line(id, "Click _ to minimize, X to close.");
            ui_window_line(id, "Use the Start menu for installed apps.");
        }
    }

    print(L"desktop: ready\r\n");
    ui_run();
    print(L"desktop: bye\r\n");
    return 0;
}
