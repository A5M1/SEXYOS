/**
 * @file src/include/kernel_api.h
 * @brief kernel_api module for SexyOS.
 */
#ifndef LP_KERNEL_API_H
#define LP_KERNEL_API_H

#include "efi_types.h"
#include "lp/gfx.h"

KAPI_API void  *kapi_load_file(const CHAR16 *path, UINTN *size);
KAPI_API void  *kapi_alloc_pages(UINTN pages, int type);
KAPI_API void   kapi_free_pages(void *addr, UINTN pages);
KAPI_API void  *kapi_alloc(UINTN size);
KAPI_API void   kapi_free(void *ptr);
KAPI_API void  *kapi_system_table(void);
KAPI_API void  *kapi_image_handle(void);
KAPI_API UINT64 kapi_epoch(void);
KAPI_API void   kapi_random(void *buf, UINTN len);
KAPI_API UINT64 kapi_memory_bytes(void);
KAPI_API UINT64 kapi_uptime_seconds(void);
KAPI_API void   kapi_print(const CHAR16 *s);
KAPI_API int    kapi_read_key(CHAR16 *unicode, UINT16 *scancode);
KAPI_API int    kapi_framebuffer_info(LPFramebuffer *out);

KAPI_API void  *kapi_open_file(const CHAR16 *path, UINT64 mode);
KAPI_API UINTN  kapi_get_file_size(void *handle);
KAPI_API UINTN  kapi_read_file(void *handle, void *buffer, UINTN size);
KAPI_API UINTN  kapi_write_file(void *handle, const void *buffer, UINTN size);
KAPI_API void   kapi_close_file(void *handle);
KAPI_API UINT64 kapi_get_file_position(void *handle);
KAPI_API void   kapi_set_file_position(void *handle, UINT64 pos);
KAPI_API void   kapi_flush_file(void *handle);
KAPI_API void  *kapi_open_dir(const CHAR16 *path);
KAPI_API int    kapi_read_dir(void *handle, CHAR16 *name, UINTN maxlen);
KAPI_API void   kapi_close_dir(void *handle);
KAPI_API void  *kapi_create_file(const CHAR16 *path);
KAPI_API void   kapi_delete_file(const CHAR16 *path);

KAPI_API int    kernel_spawn_task(const CHAR16 *path);
KAPI_API int    kernel_spawn_task_arg(const CHAR16 *path, const CHAR16 *arg);
KAPI_API void   kernel_yield(void);

#endif
