/**
 * @file src/include/stdio.h
 * @brief stdio module for SexyOS.
 */
#ifndef SEXYOS_STDIO_H
#define SEXYOS_STDIO_H

#include "sys/types.h"
#include "stdarg.h"
#include "lp/stdio.h"

#define EOF (-1)

typedef struct __sFILE FILE;

extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;

int    printf(const char *fmt, ...);
int    vprintf(const char *fmt, va_list ap);
int    fprintf(FILE *stream, const char *fmt, ...);
int    vfprintf(FILE *stream, const char *fmt, va_list ap);

int    puts(const char *s);
int    putchar(int c);
int    getchar(void);
int    fputc(int c, FILE *stream);
int    fgetc(FILE *stream);

FILE  *fopen(const char *path, const char *mode);
int    fclose(FILE *stream);
size_t fread(void *ptr, size_t size, size_t nmemb, FILE *stream);
size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream);
int    fflush(FILE *stream);
int    fileno(FILE *stream);

#endif
