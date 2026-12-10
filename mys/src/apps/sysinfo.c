/**
 * @file src/apps/sysinfo.c
 * @brief windowed system information
 */
#include "lp/lp.h"
#include "lp/color.h"
#include "lp/logo.h"
#include "lp/resource.h"

LP_APP_RESOURCE("Sysinfo", "sysinfo.bmp", 760, 420);
#include "stdio.h"

static void draw_logo(int x, int y, int scale, UINT32 color)
{
    UINTN row, col;
    for (row = 0; row < SEXYOS_LOGO_LINES; ++row) {
        const char *p = gSexyosLogo[row];
        for (col = 0; p[col]; ++col) {
            if (p[col] != '.' && p[col] != ' ')
                gfx_fill_rect((UINTN)(x + (int)col * scale),
                              (UINTN)(y + (int)row * scale),
                              (UINTN)scale, (UINTN)scale, color);
        }
    }
}

static void line(int x, int y, const char *label, const char *value,
                 UINT32 dim, UINT32 text)
{
    gfx_draw_text((UINTN)x, (UINTN)y, label, dim, 1);
    gfx_draw_text((UINTN)(x + 92), (UINTN)y, value, text, 1);
}

LP_API int main(CHAR16 *arg)
{
    LPSysInfo info;
    char text[128];
    UINT32 bg, border, dim, fg, accent;

    (void)arg;
    if (gfx_init() != 0) {
        printf("sysinfo: graphics unavailable\n");
        return -1;
    }

    lp_sysinfo(&info);
    bg = gfx_rgb(RGB_OLED_BG.r, RGB_OLED_BG.g, RGB_OLED_BG.b);
    border = gfx_rgb(RGB_OLED_BORDER.r, RGB_OLED_BORDER.g, RGB_OLED_BORDER.b);
    dim = gfx_rgb(RGB_OLED_DIM.r, RGB_OLED_DIM.g, RGB_OLED_DIM.b);
    fg = gfx_rgb(RGB_OLED_TEXT.r, RGB_OLED_TEXT.g, RGB_OLED_TEXT.b);
    accent = gfx_rgb(RGB_OLED_ACCENT.r, RGB_OLED_ACCENT.g, RGB_OLED_ACCENT.b);

    gfx_clear(bg);
    gfx_draw_text(196, 20, "SYSTEM", fg, 3);
    gfx_draw_text(196, 48, "SexyOS system information", dim, 1);
    draw_logo(12, 40, 2, accent);
    gfx_fill_rect(184, 24, 1, 264, border);
    gfx_draw_text(196, 76, "DETAILS", dim, 1);

    line(196, 96, "OS", "SexyOS", dim, fg);
    snprintf(text, sizeof(text), "%s %s", info.os_name, info.os_version);
    line(196, 114, "Version", text, dim, fg);
    line(196, 132, "Arch", info.arch, dim, fg);
    line(196, 150, "CPU", info.cpu_brand, dim, fg);
    snprintf(text, sizeof(text), "%u", info.cpu_cores);
    line(196, 168, "Cores", text, dim, fg);
    snprintf(text, sizeof(text), "%llu MiB", info.memory_bytes / (1024ULL * 1024ULL));
    line(196, 186, "Memory", text, dim, fg);
    snprintf(text, sizeof(text), "%ux%u", info.screen_width, info.screen_height);
    line(196, 204, "Display", text, dim, fg);
    snprintf(text, sizeof(text), "%llus", info.uptime_seconds);
    line(196, 222, "Uptime", text, dim, fg);
    line(196, 240, "Entropy", "/dev/urandom", dim, fg);
    line(196, 258, "ABI", "SexyOS ELF", dim, fg);

    gfx_fill_rect(16, 292, gfx_width() - 32, 1, border);
    gfx_draw_text(24, 306, "SYSTEM SERVICES ONLINE", accent, 1);

    {
        UINTN i;
        for (i = 0; i < SEXYOS_LOGO_LINES; ++i)
            printf("%s\n", gSexyosLogo[i]);
    }
    printf("sysinfo: os=%s %s arch=%s\n", info.os_name, info.os_version, info.arch);
    printf("sysinfo: cpu=%s cores=%u memory=%llu MiB\n",
           info.cpu_brand, info.cpu_cores,
           info.memory_bytes / (1024ULL * 1024ULL));
    printf("sysinfo: display=%ux%u uptime=%llus\n",
           info.screen_width, info.screen_height, info.uptime_seconds);
    return 0;
}
