/**
 * @file src/include/lp/stdio.h
 * @brief stdio module for SexyOS.
 */
#ifndef LP_STDIO_H
#define LP_STDIO_H

#include "lp/types.h"
#include "sys/types.h"

int vsnprintf(char *buf, size_t size, const char *fmt, __builtin_va_list ap);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int vsprintf(char *buf, const char *fmt, __builtin_va_list ap);
int sprintf(char *buf, const char *fmt, ...);

#endif
