/**
 * @file src/include/kernel_api.h
 * @brief kernel_api module for SexyOS.
 */
#ifndef LP_KERNEL_API_H
#define LP_KERNEL_API_H

#include "efi_types.h"

LP_API void  *kapi_load_file(const CHAR16 *path, UINTN *size);
LP_API void  *kapi_alloc_pages(UINTN pages, int type);
LP_API void   kapi_free_pages(void *addr, UINTN pages);
LP_API void  *kapi_alloc(UINTN size);
LP_API void   kapi_free(void *ptr);
LP_API void  *kapi_system_table(void);
LP_API void  *kapi_image_handle(void);
LP_API UINT64 kapi_epoch(void);
LP_API void   kapi_random(void *buf, UINTN len);
LP_API UINT64 kapi_memory_bytes(void);
LP_API UINT64 kapi_uptime_seconds(void);

#endif
