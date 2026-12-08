/**
 * @file src/libc/console.c
 * @brief console and debug helpers over syscalls
 */
#include "unistd.h"
#include "string.h"
#include "syscall.h"
#include "lp/types.h"
#include "lp/usyscall.h"

static void (LP_API *gPrintHook)(const CHAR16 *s);

static void write_wide(const CHAR16 *s)
{
    char buf[128];
    UINTN used = 0;

    if (!s) return;
    while (*s) {
        CHAR16 c = *s++;
        buf[used++] = (c < 0x80) ? (char)c : '?';
        if (used == sizeof(buf)) {
            write(1, buf, used);
            used = 0;
        }
    }
    if (used) write(1, buf, used);
}

void print(const CHAR16 *s)
{
    if (gPrintHook) { gPrintHook(s); return; }
    write_wide(s);
}

void print_char(CHAR16 c)
{
    CHAR16 buf[2];
    buf[0] = c;
    buf[1] = 0;
    print(buf);
}

void print_hex_byte(UINT8 byte)
{
    static const CHAR16 hex[] = L"0123456789ABCDEF";
    print_char(hex[(byte >> 4) & 0xF]);
    print_char(hex[byte & 0xF]);
}

void print_hex_64(UINT64 value)
{
    int i;
    for (i = 15; i >= 0; --i)
        print_hex_byte((UINT8)(value >> (i * 4)));
}

void lp_debug(const char *s)
{
    if (s) write(2, s, strlen(s));
}

void lp_debug_hex(UINT64 value)
{
    char buf[19];
    int i;
    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = "0123456789abcdef"[(value >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    lp_debug(buf);
}

void lp_debug_dec(UINT64 value)
{
    char buf[21];
    int i = 20;
    buf[i] = 0;
    if (!value) { lp_debug("0"); return; }
    while (value && i > 0) {
        buf[--i] = (char)('0' + (value % 10));
        value /= 10;
    }
    lp_debug(&buf[i]);
}

int read_key(CHAR16 *unicode, UINT16 *scancode)
{
    long r = __usys3(SYS_NT_READ_KEY, (long)(UINTN)unicode,
                     (long)(UINTN)scancode, 0);
    return (int)r;
}

void lp_set_print_hook(void (LP_API *hook)(const CHAR16 *s))
{
    gPrintHook = hook;
}

void lp_yield(void)
{
    __usys0(SYS_YIELD);
}
