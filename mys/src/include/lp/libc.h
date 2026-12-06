/**
 * @file src/include/lp/libc.h
 * @brief libc module for SexyOS.
 */
#ifndef LP_LIBC_H
#define LP_LIBC_H

#include "lp/types.h"

LP_API UINTN   strlen16(const CHAR16 *s);
LP_API int     strcmp16(const CHAR16 *a, const CHAR16 *b);
LP_API CHAR16 *strcpy16(CHAR16 *dst, const CHAR16 *src);
LP_API CHAR16 *strcat16(CHAR16 *dst, const CHAR16 *src);

LP_API void *memcpy(void *dst, const void *src, UINTN n);
LP_API void *memset(void *dst, int c, UINTN n);
LP_API void *memmove(void *dst, const void *src, UINTN n);
LP_API int   memcmp(const void *a, const void *b, UINTN n);

LP_API void print(const CHAR16 *s);
LP_API void print_char(CHAR16 c);
LP_API void print_hex_byte(UINT8 byte);
LP_API void print_hex_64(UINT64 value);
LP_API void lp_debug(const char *s);
LP_API void lp_debug_hex(UINT64 value);
LP_API void lp_debug_dec(UINT64 value);

LP_API int read_key(CHAR16 *unicode, UINT16 *scancode);
LP_API void lp_set_print_hook(void (LP_API *hook)(const CHAR16 *s));

#endif
