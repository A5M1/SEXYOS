/**
 * @file src/include/paging.h
 * @brief paging module for SexyOS.
 */
#ifndef SEXYOS_PAGING_H
#define SEXYOS_PAGING_H

#include "lp/types.h"

#define PAGE_SIZE_4K  0x1000ULL
#define PAGE_WRITE    0x1
#define PAGE_USER     0x2
#define PAGE_NX       0x4

#define USER_BASE     0x0000008000000000ULL
#define USER_TOP      0x0000010000000000ULL

#define USER_PAGE_SIZE        0x1000ULL
#define USER_IMAGE_MIN        (USER_BASE + 0x01000000ULL)
#define USER_IMAGE_LIMIT      (USER_BASE + 0x30000000ULL)
#define USER_STACK_MIN        (USER_BASE + 0x40000000ULL)
#define USER_STACK_LIMIT      (USER_BASE + 0x50000000ULL)
#define USER_MMAP_MIN         (USER_BASE + 0x60000000ULL)
#define USER_MMAP_LIMIT       (USER_BASE + 0x70000000ULL)
#define USER_STACK_PAGES      4
#define USER_IMAGE_ALIGN      0x200000ULL
#define USER_STACK_ALIGN      0x10000ULL
#define USER_MMAP_ALIGN       0x10000ULL

LP_API void   paging_init(void);
LP_API UINT64 paging_kernel_cr3(void);

LP_API UINT64 paging_create_user(void);
LP_API void   paging_destroy_user(UINT64 cr3);

LP_API int    paging_map_user(UINT64 cr3, UINT64 va, UINT64 pa, UINTN size, int flags);
LP_API int    paging_unmap(UINT64 cr3, UINT64 va, UINTN size);
LP_API void   paging_switch(UINT64 cr3);

LP_API UINT64 paging_query(UINT64 cr3, UINT64 va);
LP_API void   paging_selftest(void);

#endif
