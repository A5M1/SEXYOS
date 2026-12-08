/**
 * @file src/libc/format.c
 * @brief printf-family formatting
 */
#include "stdarg.h"
#include "lp/stdio.h"

#if defined(_WIN32)
int _fltused = 0;
#endif

#define F_LEFT   0x01
#define F_ZERO   0x02
#define F_PLUS   0x04
#define F_SPACE  0x08
#define F_HASH   0x10

typedef struct {
    char *buf;
    UINTN cap;
    UINTN len;
} Out;

static void out_ch(Out *o, char c)
{
    if (o->cap && o->len < o->cap - 1)
        o->buf[o->len] = c;
    o->len++;
}

static void out_pad(Out *o, char c, int n)
{
    while (n-- > 0) out_ch(o, c);
}

static const char *digits_for(int upper)
{
    return upper ? "0123456789ABCDEF" : "0123456789abcdef";
}

static void emit_uint(Out *o, UINT64 v, int base, int upper,
                      int width, int precision, int flags,
                      char sign, int prefix)
{
    char tmp[72];
    int n = 0, zeros, total, pad, left;
    const char *dig = digits_for(upper);

    if (v == 0) {
        if (precision != 0) tmp[n++] = '0';
    } else {
        while (v) { tmp[n++] = dig[v % (UINT64)base]; v /= (UINT64)base; }
    }

    zeros = precision > n ? precision - n : 0;
    if (precision >= 0) flags &= ~F_ZERO;
    left = (flags & F_LEFT) != 0;
    total = n + zeros + (sign ? 1 : 0) + prefix;
    pad = width > total ? width - total : 0;

    if (!left && !(flags & F_ZERO)) out_pad(o, ' ', pad);
    if (sign) out_ch(o, sign);
    if (prefix) { out_ch(o, '0'); out_ch(o, upper ? 'X' : 'x'); }
    if (!left && (flags & F_ZERO)) out_pad(o, '0', pad);
    out_pad(o, '0', zeros);
    while (n--) out_ch(o, tmp[n]);
    if (left) out_pad(o, ' ', pad);
}

static void emit_float(Out *o, double val, int width, int precision, int flags)
{
    char ipbuf[32], fpbuf[16];
    int n = 0, i, neg;
    UINT64 ip, fp, scale = 1;

    neg = val < 0.0;
    if (neg) val = -val;
    if (precision < 0) precision = 6;
    if (precision > 9) precision = 9;
    for (i = 0; i < precision; ++i) scale *= 10;

    ip = (UINT64)val;
    fp = (UINT64)((val - (double)ip) * (double)scale + 0.5);
    if (fp >= scale) { ip++; fp -= scale; }

    if (ip == 0) ipbuf[n++] = '0';
    else while (ip) { ipbuf[n++] = (char)('0' + (ip % 10)); ip /= 10; }

    for (i = precision - 1; i >= 0; --i) { fpbuf[i] = (char)('0' + (fp % 10)); fp /= 10; }

    {
        int total = n + (neg ? 1 : 0) + (precision > 0 ? 1 : 0) + precision;
        int pad = width > total ? width - total : 0;
        int left = (flags & F_LEFT) != 0;
        if (!left) out_pad(o, ' ', pad);
        if (neg) out_ch(o, '-');
        while (n--) out_ch(o, ipbuf[n]);
        if (precision > 0) out_ch(o, '.');
        for (i = 0; i < precision; ++i) out_ch(o, fpbuf[i]);
        if (left) out_pad(o, ' ', pad);
    }
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    Out o;
    const char *p = fmt;

    o.buf = buf;
    o.cap = size;
    o.len = 0;

    while (p && *p) {
        int flags = 0, width = 0, precision = -1, lmod = 0;
        char conv;

        if (*p != '%') { out_ch(&o, *p++); continue; }
        ++p;
        if (*p == '%') { out_ch(&o, '%'); ++p; continue; }

        for (;;) {
            if (*p == '-') { flags |= F_LEFT; ++p; }
            else if (*p == '0') { flags |= F_ZERO; ++p; }
            else if (*p == '+') { flags |= F_PLUS; ++p; }
            else if (*p == ' ') { flags |= F_SPACE; ++p; }
            else if (*p == '#') { flags |= F_HASH; ++p; }
            else break;
        }
        if (*p == '*') {
            width = va_arg(ap, int);
            if (width < 0) { flags |= F_LEFT; width = -width; }
            ++p;
        } else {
            while (*p >= '0' && *p <= '9') width = width * 10 + (*p++ - '0');
        }
        if (*p == '.') {
            ++p;
            if (*p == '*') {
                precision = va_arg(ap, int);
                if (precision < 0) precision = -1;
                ++p;
            } else {
                precision = 0;
                while (*p >= '0' && *p <= '9') precision = precision * 10 + (*p++ - '0');
            }
        }
        while (*p == 'h' || *p == 'l' || *p == 'z' || *p == 'j' || *p == 't') {
            if (*p == 'h') { lmod = (p[1] == 'h') ? 2 : 1; p += (lmod == 2) ? 2 : 1; }
            else if (*p == 'l') { lmod = (p[1] == 'l') ? 4 : 3; p += (lmod == 4) ? 2 : 1; }
            else if (*p == 'z') { lmod = 5; ++p; }
            else if (*p == 'j') { lmod = 6; ++p; }
            else { lmod = 7; ++p; }
        }

        conv = *p;
        if (!conv) break;
        ++p;

        switch (conv) {
        case 'd':
        case 'i': {
            INT64 sv;
            UINT64 uv;
            char sign;
            if (lmod == 1) sv = (short)va_arg(ap, int);
            else if (lmod == 2) sv = (signed char)va_arg(ap, int);
            else if (lmod == 3) sv = va_arg(ap, long);
            else if (lmod == 4 || lmod == 6) sv = va_arg(ap, long long);
            else if (lmod == 5 || lmod == 7) sv = (INT64)va_arg(ap, UINTN);
            else sv = va_arg(ap, int);
            uv = sv < 0 ? (UINT64)(-(sv + 1)) + 1 : (UINT64)sv;
            sign = sv < 0 ? '-' : (flags & F_PLUS ? '+' : (flags & F_SPACE ? ' ' : 0));
            emit_uint(&o, uv, 10, 0, width, precision, flags, sign, 0);
            break;
        }
        case 'u':
        case 'o':
        case 'x':
        case 'X': {
            UINT64 uv;
            int base = conv == 'u' ? 10 : (conv == 'o' ? 8 : 16);
            int upper = conv == 'X';
            if (lmod == 1) uv = (unsigned short)va_arg(ap, unsigned int);
            else if (lmod == 2) uv = (unsigned char)va_arg(ap, unsigned int);
            else if (lmod == 3) uv = va_arg(ap, unsigned long);
            else if (lmod == 4 || lmod == 6) uv = va_arg(ap, unsigned long long);
            else if (lmod == 5 || lmod == 7) uv = va_arg(ap, UINTN);
            else uv = va_arg(ap, unsigned int);
            emit_uint(&o, uv, base, upper, width, precision, flags, 0,
                      (flags & F_HASH) && base == 16 ? 1 : 0);
            break;
        }
        case 'p':
            emit_uint(&o, (UINT64)(UINTN)va_arg(ap, void*), 16, 0,
                      width, precision, flags, 0, 1);
            break;
        case 'c': {
            char c = (char)va_arg(ap, int);
            int pad = width > 1 ? width - 1 : 0;
            if (!(flags & F_LEFT)) out_pad(&o, ' ', pad);
            out_ch(&o, c);
            if (flags & F_LEFT) out_pad(&o, ' ', pad);
            break;
        }
        case 's': {
            const char *s = va_arg(ap, const char*);
            int n = 0, pad;
            if (!s) s = "(null)";
            while (s[n] && (precision < 0 || n < precision)) ++n;
            pad = width > n ? width - n : 0;
            if (!(flags & F_LEFT)) out_pad(&o, ' ', pad);
            for (int i = 0; i < n; ++i) out_ch(&o, s[i]);
            if (flags & F_LEFT) out_pad(&o, ' ', pad);
            break;
        }
        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G':
            emit_float(&o, va_arg(ap, double), width, precision, flags);
            break;
        default:
            out_ch(&o, '%');
            out_ch(&o, conv);
            break;
        }
    }

    if (o.cap) {
        UINTN end = o.len < o.cap ? o.len : o.cap - 1;
        o.buf[end] = 0;
    }
    return (int)o.len;
}

int snprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

int vsprintf(char *buf, const char *fmt, va_list ap)
{
    return vsnprintf(buf, (size_t)-1, fmt, ap);
}

int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, (size_t)-1, fmt, ap);
    va_end(ap);
    return n;
}
