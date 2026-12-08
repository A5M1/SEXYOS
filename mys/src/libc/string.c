/**
 * @file src/libc/string.c
 * @brief POSIX string functions
 */
#include "string.h"
#include "stdlib.h"

char *strstr(const char *haystack, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0) return (char*)haystack;
    for (; *haystack; ++haystack)
        if (strncmp(haystack, needle, n) == 0)
            return (char*)haystack;
    return 0;
}

char *strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = (char*)malloc(n);
    if (!p) return 0;
    memcpy(p, s, n);
    return p;
}
