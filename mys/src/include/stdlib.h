/**
 * @file src/include/stdlib.h
 * @brief stdlib module for SexyOS.
 */
#ifndef SEXYOS_STDLIB_H
#define SEXYOS_STDLIB_H

#include "sys/types.h"

void  *malloc(size_t size);
void  *calloc(size_t nmemb, size_t size);
void  *realloc(void *ptr, size_t size);
void   free(void *ptr);

int    atoi(const char *s);
long   atol(const char *s);
long   strtol(const char *s, char **endptr, int base);
unsigned long strtoul(const char *s, char **endptr, int base);

int    abs(int v);
long   labs(long v);

void   qsort(void *base, size_t nmemb, size_t size,
             int (*cmp)(const void *, const void *));

void   exit(int status);
void   abort(void);
char  *getenv(const char *name);
int    rand(void);
void   srand(unsigned int seed);

#endif
