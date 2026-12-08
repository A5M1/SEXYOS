/**
 * @file src/libc/stdlib.c
 * @brief POSIX allocation and conversion functions
 */
#include "stdlib.h"
#include "string.h"
#include "errno.h"
#include "sys/mman.h"
#include "syscall.h"
#include "lp/usyscall.h"

typedef struct {
    size_t total;
    size_t pad;
} Block;

void *malloc(size_t size)
{
    Block *b;
    long r;

    if (!size) size = 1;
    b = (Block*)0;
    r = __usys6(SYS_MMAP, 0, (long)(size + sizeof(Block)),
                PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (r < 0) { errno = (int)-r; return 0; }
    b = (Block*)(UINTN)r;
    b->total = size + sizeof(Block);
    return (void*)(b + 1);
}

void free(void *ptr)
{
    Block *b;
    if (!ptr) return;
    b = (Block*)ptr - 1;
    __usys3(SYS_MUNMAP, (long)(UINTN)b, (long)b->total, 0);
}

void *calloc(size_t nmemb, size_t size)
{
    size_t n = nmemb * size;
    void *p;
    if (size && n / size != nmemb) { errno = ENOMEM; return 0; }
    p = malloc(n);
    if (p) memset(p, 0, n);
    return p;
}

void *realloc(void *ptr, size_t size)
{
    Block *b;
    size_t old;
    void *p;

    if (!ptr) return malloc(size);
    if (!size) { free(ptr); return 0; }

    b = (Block*)ptr - 1;
    old = b->total - sizeof(Block);
    p = malloc(size);
    if (!p) return 0;
    memcpy(p, ptr, old < size ? old : size);
    free(ptr);
    return p;
}

int atoi(const char *s) { return (int)strtol(s, 0, 10); }
long atol(const char *s) { return strtol(s, 0, 10); }

long strtol(const char *s, char **endptr, int base)
{
    unsigned long v = strtoul(s, endptr, base);
    return (long)v;
}

unsigned long strtoul(const char *s, char **endptr, int base)
{
    unsigned long v = 0;
    int neg = 0, any = 0;

    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
    if (*s == '-') { neg = 1; ++s; }
    else if (*s == '+') ++s;

    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16; s += 2;
    } else if (base == 0 && s[0] == '0') {
        base = 8;
    } else if (base == 0) {
        base = 10;
    }

    for (;; ++s) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
        else break;
        if (d >= base) break;
        v = v * (unsigned long)base + (unsigned long)d;
        any = 1;
    }
    if (endptr) *endptr = (char*)(any ? s : (const char*)s);
    return neg ? (unsigned long)(-(long)v) : v;
}

int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }

static void swap_bytes(unsigned char *a, unsigned char *b, size_t n)
{
    while (n--) { unsigned char t = *a; *a++ = *b; *b++ = t; }
}

void qsort(void *base, size_t nmemb, size_t size,
           int (*cmp)(const void *, const void *))
{
    unsigned char *b = (unsigned char*)base;
    size_t i, j;

    for (i = 1; i < nmemb; ++i) {
        j = i;
        while (j > 0 && cmp(b + (j - 1) * size, b + j * size) > 0) {
            swap_bytes(b + (j - 1) * size, b + j * size, size);
            --j;
        }
    }
}

void exit(int status)
{
    __usys3(SYS_EXIT, status, 0, 0);
    for (;;) { }
}

void abort(void)
{
    exit(134);
}

char *getenv(const char *name)
{
    (void)name;
    return 0;
}

static unsigned long gRand = 1;

int rand(void)
{
    gRand = gRand * 1103515245u + 12345u;
    return (int)((gRand >> 16) & 0x7FFFFFFF);
}

void srand(unsigned int seed)
{
    gRand = seed;
}
