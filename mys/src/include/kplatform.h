/**
 * @file src/include/kplatform.h
 * @brief kernel platform interface (console, files, input, time, memory)
 */
#ifndef SEXYOS_KPLATFORM_H
#define SEXYOS_KPLATFORM_H

#include "lp/types.h"
#include "lp/gfx.h"

typedef struct {
    UINT8 usage;
    UINT8 modifiers;
    CHAR16 unicode;
    UINT16 scancode;
} KPlatformKey;

void kplatform_init(void);
void *kplatform_alloc_pages(UINTN pages);
void kplatform_free_pages(void *addr, UINTN pages);
void *kplatform_alloc(UINTN size);
void kplatform_free(void *ptr);
void *kplatform_load_file(const CHAR16 *path, UINTN *size);
void *kplatform_load_file8(const char *path, UINTN *size);
void *kplatform_open_dir(const CHAR16 *path);
int kplatform_read_dir(void *handle, CHAR16 *name, UINTN maxlen);
void kplatform_close_dir(void *handle);
void kplatform_console_write(const CHAR16 *s);
void kplatform_idle(void);
int kplatform_read_key(KPlatformKey *key);
UINT64 kplatform_epoch(void);
UINT64 kplatform_memory_bytes(void);
int kplatform_fb_info(LPFramebuffer *out);

#endif
