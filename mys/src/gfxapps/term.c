/**
 * @file src/apps/term.c
 * @brief term module for SexyOS.
 */
#include "lp/lp.h"
#include "lp/hal.h"
#include "lp/color.h"
#include "lp/resource.h"

LP_APP_RESOURCE("Terminal", "terminal.bmp", 648, 512);

#define SCR_LINES   128
#define LINE_MAX    200
#define INPUT_MAX   160
#define SCALE       2
#define CHAR_W      (4 * SCALE)
#define LINE_H      (7 * SCALE)
#define PAD         12

static char gLines[SCR_LINES][LINE_MAX];
static int  gLineLen[SCR_LINES];
static int  gLineCount;
static char gInput[INPUT_MAX];
static int  gInputLen;
static int  gQuit;
static int  gCols;
static int  gRows;
static UINTN gW;
static UINTN gH;

static UINT32 cBg;
static UINT32 cFg;
static UINT32 cPrompt;

static void clear_lines(void)
{
    gLineCount = 0;
}

static void new_line(void)
{
    if (gLineCount >= SCR_LINES) {
        int i;
        for (i = 1; i < SCR_LINES; ++i) {
            int k;
            for (k = 0; k < LINE_MAX; ++k)
                gLines[i - 1][k] = gLines[i][k];
            gLineLen[i - 1] = gLineLen[i];
        }
        --gLineCount;
    }
    gLineLen[gLineCount] = 0;
    gLines[gLineCount][0] = 0;
    ++gLineCount;
}

static void out_char(char c)
{
    int len;
    if (c == '\r') return;
    if (c == '\n') { new_line(); return; }
    if (gLineCount == 0) new_line();
    len = gLineLen[gLineCount - 1];
    if (len >= gCols || len >= LINE_MAX - 1) {
        new_line();
        len = 0;
    }
    gLines[gLineCount - 1][len] = c;
    gLines[gLineCount - 1][len + 1] = 0;
    gLineLen[gLineCount - 1] = len + 1;
}

static void out_str(const char *s)
{
    while (s && *s) out_char(*s++);
}

static void LP_API out_hook(const CHAR16 *s)
{
    while (s && *s) {
        CHAR16 c = *s++;
        out_char(c < 128 ? (char)c : '?');
    }
}

static void draw_all(void)
{
    int i, start, y;
    int rows = gRows - 1;
    int prompt_x;
    UINTN cursor_x;

    gfx_fill_rect(0, 0, gW, gH, cBg);

    start = 0;
    if (gLineCount > rows) start = gLineCount - rows;

    y = PAD;
    for (i = start; i < gLineCount; ++i) {
        gfx_draw_text(PAD, (UINTN)y, gLines[i], cFg, SCALE);
        y += LINE_H;
    }

    y = (int)gH - PAD - LINE_H;
    gfx_draw_text(PAD, (UINTN)y, "sexyos> ", cPrompt, SCALE);
    prompt_x = PAD + 8 * CHAR_W;
    gfx_draw_text((UINTN)prompt_x, (UINTN)y, gInput, cFg, SCALE);
    cursor_x = (UINTN)(prompt_x + gInputLen * CHAR_W);
    gfx_fill_rect(cursor_x, (UINTN)y + 5 * SCALE, 3 * SCALE, SCALE, cFg);
    gfx_present();
}

static void list_programs(void)
{
    void *dir;
    CHAR16 name[128];
    int first = 1;

    dir = open_dir(L"/bin");
    if (!dir) { out_str("no /bin directory\n"); return; }
    out_str("programs:");
    while (read_dir(dir, name, 128)) {
        UINTN i;
        if (!first) out_char(' ');
        first = 0;
        for (i = 0; name[i] && name[i] != '.'; ++i)
            out_char((char)(name[i] & 0x7F));
    }
    close_dir(dir);
    out_char('\n');
}

static void to_wide(const char *src, CHAR16 *dst, UINTN cap)
{
    UINTN i = 0;
    while (src[i] && i + 1 < cap) {
        dst[i] = (CHAR16)(UINT8)src[i];
        ++i;
    }
    dst[i] = 0;
}

static int word_is(const char *text, const char *word)
{
    UINTN i = 0;
    while (word[i]) {
        if (text[i] != word[i]) return 0;
        ++i;
    }
    return text[i] == 0 || text[i] == ' ' || text[i] == '\t';
}

static void run_line(char *line)
{
    char *arg = line;
    char path[260];
    CHAR16 wpath[260];
    CHAR16 warg[260];
    int n = 0;
    int absolute;

    while (*arg == ' ' || *arg == '\t') ++arg;
    if (!*arg) return;

    if (word_is(arg, "exit") || word_is(arg, "quit")) {
        gQuit = 1;
        return;
    }

    while (arg[n] && arg[n] != ' ' && arg[n] != '\t') ++n;

    if (arg[n]) {
        arg[n] = 0;
        arg += n + 1;
        while (*arg == ' ' || *arg == '\t') ++arg;
    } else {
        arg = (char*)"";
    }

    absolute = (line[0] == '/' || line[0] == '\\');
    if (absolute) {
        UINTN i;
        for (i = 0; line[i] && i + 1 < sizeof(path); ++i)
            path[i] = line[i];
        path[i] = 0;
    } else {
        const char *pre = "/bin/";
        UINTN i = 0, k = 0;
        while (pre[i]) { path[i] = pre[i]; ++i; }
        while (line[k] && i + 1 < sizeof(path)) path[i++] = line[k++];
        path[i] = 0;
    }

    {
        UINTN len = 0;
        while (path[len]) ++len;
        if (len < 4 || path[len - 4] != '.' || path[len - 3] != 'e' ||
            path[len - 2] != 'l' || path[len - 1] != 'f') {
            if (len + 4 < sizeof(path)) {
                path[len++] = '.';
                path[len++] = 'e';
                path[len++] = 'l';
                path[len++] = 'f';
                path[len] = 0;
            }
        }
    }

    to_wide(path, wpath, 260);
    to_wide(arg, warg, 260);
    {
        void *check = open_file(wpath, LP_OPEN_READ);
        if (!check) {
            out_str("not found: ");
            out_str(line);
            out_char('\n');
            return;
        }
        close_file(check);
    }
    lp_spawn_arg(wpath, warg);
}

LP_API int main(CHAR16 *arg)
{
    int done = 0;
    (void)arg;

    if (gfx_init() != 0) {
        print(L"term: graphics unavailable\r\n");
        return -1;
    }

    gW = gfx_width();
    gH = gfx_height();
    gCols = (int)((gW - 2 * PAD) / CHAR_W);
    gRows = (int)((gH - 2 * PAD) / LINE_H);
    if (gCols < 16) gCols = 16;
    if (gRows < 4) gRows = 4;

    cBg    = gfx_rgb(RGB_TERM_BG.r,   RGB_TERM_BG.g,   RGB_TERM_BG.b);
    cFg    = gfx_rgb(RGB_TERM_FG.r,   RGB_TERM_FG.g,   RGB_TERM_FG.b);
    cPrompt= gfx_rgb(RGB_TERM_PROMPT.r, RGB_TERM_PROMPT.g, RGB_TERM_PROMPT.b);

    lp_set_print_hook(out_hook);
    out_str("SexyOS terminal");
    out_char('\n');
    list_programs();
    draw_all();

    while (!done) {
        HIDKey key;
        if (hid_read_key(&key) != 0) { cpu_idle(); continue; }

        if (key.Usage == HID_USAGE_ENTER || key.Unicode == 0x0D) {
            char cmd[INPUT_MAX];
            int i;
            for (i = 0; i < gInputLen; ++i)
                cmd[i] = gInput[i];
            cmd[gInputLen] = 0;
            out_str("sexyos> ");
            out_str(cmd);
            out_char('\n');
            gInputLen = 0;
            gInput[0] = 0;
            run_line(cmd);
            if (gQuit) done = 1;
        } else if (key.Usage == HID_USAGE_BACKSPACE || key.Unicode == 0x08) {
            if (gInputLen > 0) gInput[--gInputLen] = 0;
        } else if (key.Usage == HID_USAGE_ESCAPE) {
            done = 1;
        } else if (key.Unicode == 0x0C) {
            clear_lines();
        } else if (key.Unicode >= 32 && key.Unicode < 127) {
            if (gInputLen < INPUT_MAX - 1) {
                gInput[gInputLen++] = (char)key.Unicode;
                gInput[gInputLen] = 0;
            }
        }
        draw_all();
    }

    lp_set_print_hook(0);
    print(L"term: bye\r\n");
    return 0;
}
