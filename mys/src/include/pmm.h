/**
 * @file src/include/pmm.h
 * @brief physical page allocator with reclamation
 */
#ifndef SEXYOS_PMM_H
#define SEXYOS_PMM_H

#include "lp/types.h"

LP_API void   pmm_init(void);
LP_API void  *pmm_alloc_pages(UINTN pages);
LP_API void   pmm_free_pages(void *addr, UINTN pages);
LP_API UINTN  pmm_free_page_count(void);

#endif
