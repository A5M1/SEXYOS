/**
 * @file src/kernel/pmm.c
 * @brief physical page allocator with reclamation
 */
#include "pmm.h"
#include "kplatform.h"
#include "lp/hal.h"

#define PMM_MAX_RANGES 1024
#define PMM_PAGE_SIZE  0x1000ULL

typedef struct {
    UINT64 start;
    UINT64 end;
} PmmRange;

static PmmRange gRanges[PMM_MAX_RANGES];
static int gRangeCount;

static void range_remove(int index)
{
    int i;
    for (i = index; i + 1 < gRangeCount; ++i)
        gRanges[i] = gRanges[i + 1];
    --gRangeCount;
}

static int range_insert(UINT64 start, UINT64 end)
{
    int i;
    UINT64 begin = start;
    UINT64 finish = end;

    if (begin >= finish) return 0;
    i = 0;
    while (i < gRangeCount && gRanges[i].start < begin) ++i;
    if (i > 0 && gRanges[i - 1].end >= begin) {
        --i;
        begin = gRanges[i].start;
        if (gRanges[i].end > finish) finish = gRanges[i].end;
        range_remove(i);
    }
    while (i < gRangeCount && gRanges[i].start <= finish) {
        if (gRanges[i].end > finish) finish = gRanges[i].end;
        range_remove(i);
    }
    if (gRangeCount >= PMM_MAX_RANGES) return -1;
    for (i = gRangeCount; i > 0 && gRanges[i - 1].start > begin; --i)
        gRanges[i] = gRanges[i - 1];
    gRanges[i].start = begin;
    gRanges[i].end = finish;
    ++gRangeCount;
    return 0;
}

void pmm_init(void)
{
    gRangeCount = 0;
}

void *pmm_alloc_pages(UINTN pages)
{
    UINT64 bytes;
    int i;

    if (!pages) return 0;
    bytes = (UINT64)pages * PMM_PAGE_SIZE;
    for (i = 0; i < gRangeCount; ++i) {
        if (gRanges[i].end - gRanges[i].start >= bytes) {
            UINT64 addr = gRanges[i].start;
            gRanges[i].start += bytes;
            if (gRanges[i].start == gRanges[i].end)
                range_remove(i);
            return (void*)(UINTN)addr;
        }
    }
    return kplatform_alloc_pages(pages);
}

void pmm_free_pages(void *addr, UINTN pages)
{
    UINT64 start;

    if (!addr || !pages) return;
    start = (UINT64)(UINTN)addr;
    if (start & (PMM_PAGE_SIZE - 1)) return;
    range_insert(start, start + (UINT64)pages * PMM_PAGE_SIZE);
}

UINTN pmm_free_page_count(void)
{
    UINTN pages = 0;
    int i;
    for (i = 0; i < gRangeCount; ++i)
        pages += (UINTN)((gRanges[i].end - gRanges[i].start) / PMM_PAGE_SIZE);
    return pages;
}
