/**
 * @file src/kernel/paging.c
 * @brief user address spaces and page tables
 */
#include "paging.h"
#include "kernel_api.h"
#include "lp/hal.h"

#define PTE_P    0x001ULL
#define PTE_RW   0x002ULL
#define PTE_US   0x004ULL
#define PTE_PS   0x080ULL
#define PTE_NX   (1ULL << 63)

static UINT64 gKernelCr3;

static UINT64 *phys_to_ptr(UINT64 pa)
{
    return (UINT64*)(UINTN)pa;
}

static UINT64 ptr_to_phys(const void *p)
{
    return (UINT64)(UINTN)p;
}

static UINT64 *table_alloc(void)
{
    UINT64 *t = (UINT64*)kapi_alloc_pages(1, 0);
    UINTN i;
    if (!t) return 0;
    for (i = 0; i < 512; ++i) t[i] = 0;
    return t;
}

static UINT64 *table_next(UINT64 *entry)
{
    UINT64 e = *entry;
    UINT64 *t;

    if (e & PTE_P) {
        if (e & PTE_PS) return 0;
        return phys_to_ptr(e & ~0xFFFULL);
    }
    t = table_alloc();
    if (!t) return 0;
    *entry = ptr_to_phys(t) | PTE_P | PTE_RW | PTE_US;
    return t;
}

void paging_init(void)
{
    gKernelCr3 = cpu_cr3_phys();
    serial_write("paging: ready\n");
}

UINT64 paging_kernel_cr3(void)
{
    return gKernelCr3;
}

UINT64 paging_create_user(void)
{
    UINT64 *kpml4;
    UINT64 *pml4;
    UINTN i;

    if (!gKernelCr3) gKernelCr3 = cpu_cr3_phys();
    kpml4 = phys_to_ptr(gKernelCr3);
    pml4 = table_alloc();
    if (!pml4) return 0;
    for (i = 0; i < 512; ++i) {
        pml4[i] = kpml4[i];
        if (i != 1) pml4[i] &= ~PTE_US;
    }

    pml4[1] = 0;
    serial_write("paging: kernel isolation on\n");
    return ptr_to_phys(pml4);
}

static void free_user_tables(UINT64 *table, int level)
{
    UINTN i;
    if (!table) return;
    for (i = 0; i < 512; ++i) {
        UINT64 e = table[i];
        if (!(e & PTE_P) || (e & PTE_PS)) continue;
        if (level > 1)
            free_user_tables(phys_to_ptr(e & ~0xFFFULL), level - 1);
    }
    kapi_free_pages(table, 1);
}

void paging_destroy_user(UINT64 cr3)
{
    UINT64 *pml4;
    if (!cr3 || cr3 == gKernelCr3) return;
    pml4 = phys_to_ptr(cr3);
    if (pml4[1] & PTE_P)
        free_user_tables(phys_to_ptr(pml4[1] & ~0xFFFULL), 3);
    kapi_free_pages(pml4, 1);
}

int paging_map_user(UINT64 cr3, UINT64 va, UINT64 pa, UINTN size, int flags)
{
    UINT64 pte_flags;
    UINTN off;

    if (!cr3 || (cr3 & 0xFFF)) return -1;
    if ((va & 0xFFF) || (pa & 0xFFF) || (size & 0xFFF)) return -1;
    if (va < USER_BASE || va >= USER_TOP) return -1;
    if (size > USER_TOP - va) return -1;

    pte_flags = pa | PTE_P;
    if (flags & PAGE_WRITE) pte_flags |= PTE_RW;
    if (flags & PAGE_USER)  pte_flags |= PTE_US;
    if (flags & PAGE_NX)    pte_flags |= PTE_NX;

    for (off = 0; off < size; off += USER_PAGE_SIZE) {
        UINT64 addr = va + off;
        UINT64 *pml4 = phys_to_ptr(cr3);
        UINT64 *pdpt, *pd, *pt;
        UINTN i4 = (UINTN)((addr >> 39) & 0x1FF);
        UINTN i3 = (UINTN)((addr >> 30) & 0x1FF);
        UINTN i2 = (UINTN)((addr >> 21) & 0x1FF);
        UINTN i1 = (UINTN)((addr >> 12) & 0x1FF);

        if (i4 == 0) return -1;
        pdpt = table_next(&pml4[i4]);
        if (!pdpt) return -1;
        pd = table_next(&pdpt[i3]);
        if (!pd) return -1;
        pt = table_next(&pd[i2]);
        if (!pt) return -1;
        pt[i1] = pte_flags + off;
    }
    return 0;
}

int paging_unmap(UINT64 cr3, UINT64 va, UINTN size)
{
    UINTN off;
    int done = 0;

    if (!cr3 || (va & 0xFFF) || (size & 0xFFF)) return -1;
    for (off = 0; off < size; off += USER_PAGE_SIZE) {
        UINT64 addr = va + off;
        UINT64 *pml4 = phys_to_ptr(cr3);
        UINT64 *pdpt, *pd, *pt;
        UINTN i4 = (UINTN)((addr >> 39) & 0x1FF);
        UINTN i3 = (UINTN)((addr >> 30) & 0x1FF);
        UINTN i2 = (UINTN)((addr >> 21) & 0x1FF);
        UINTN i1 = (UINTN)((addr >> 12) & 0x1FF);

        if (i4 == 0) continue;
        if (!(pml4[i4] & PTE_P)) continue;
        pdpt = phys_to_ptr(pml4[i4] & ~0xFFFULL);
        if (!(pdpt[i3] & PTE_P)) continue;
        pd = phys_to_ptr(pdpt[i3] & ~0xFFFULL);
        if (!(pd[i2] & PTE_P) || (pd[i2] & PTE_PS)) continue;
        pt = phys_to_ptr(pd[i2] & ~0xFFFULL);
        if (pt[i1] & PTE_P) {
            pt[i1] = 0;
            if (cr3 == cpu_cr3_phys())
                cpu_invlpg((void*)(UINTN)addr);
            ++done;
        }
    }
    return done ? 0 : -1;
}

void paging_switch(UINT64 cr3)
{
    if (cr3) cpu_write_cr3(cr3);
}

UINT64 paging_query(UINT64 cr3, UINT64 va)
{
    UINT64 *pml4, *pdpt, *pd, *pt;

    if (!cr3) return 0;
    pml4 = phys_to_ptr(cr3);
    if (!(pml4[(va >> 39) & 0x1FF] & PTE_P)) return 0;
    pdpt = phys_to_ptr(pml4[(va >> 39) & 0x1FF] & ~0xFFFULL);
    if (!(pdpt[(va >> 30) & 0x1FF] & PTE_P)) return 0;
    pd = phys_to_ptr(pdpt[(va >> 30) & 0x1FF] & ~0xFFFULL);
    if (!(pd[(va >> 21) & 0x1FF] & PTE_P)) return 0;
    if (pd[(va >> 21) & 0x1FF] & PTE_PS) return pd[(va >> 21) & 0x1FF];
    pt = phys_to_ptr(pd[(va >> 21) & 0x1FF] & ~0xFFFULL);
    return pt[(va >> 12) & 0x1FF];
}

void paging_selftest(void)
{
    UINT64 cr3;
    void *page;
    UINT64 pte;

    cr3 = paging_create_user();
    page = kapi_alloc_pages(1, 0);
    if (!cr3 || !page) {
        serial_write("paging selftest: alloc failed\n");
        return;
    }
    if (paging_map_user(cr3, USER_BASE, ptr_to_phys(page), 0x1000,
                        PAGE_WRITE | PAGE_USER) != 0) {
        serial_write("paging selftest: map failed\n");
        return;
    }
    pte = paging_query(cr3, USER_BASE);
    if ((pte & PTE_P) && (pte & PTE_US))
        serial_write("paging selftest: ok\n");
    else
        serial_write("paging selftest: bad pte\n");

    paging_unmap(cr3, USER_BASE, 0x1000);
    kapi_free_pages(page, 1);
    paging_destroy_user(cr3);
}
