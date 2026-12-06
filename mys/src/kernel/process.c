/**
 * @file src/kernel/process.c
 * @brief process objects and ring-3 ELF loading
 */
#include "process.h"
#include "elf.h"
#include "paging.h"
#include "gdt.h"
#include "ring3.h"
#include "syscall.h"
#include "kernel_api.h"
#include "pmm.h"
#include "lp/hal.h"

extern int  kernel_spawn_process_task(void *p, UINT64 cr3, UINT64 rsp0);
extern void kernel_task_exit(void);

static Process gProcs[PROC_MAX];
static int     gNextPid = 1;
static Process *gCurrent;

void process_init(void)
{
    int i;
    for (i = 0; i < PROC_MAX; ++i) {
        gProcs[i].pid = 0;
        gProcs[i].state = 0;
        gProcs[i].cr3 = 0;
    }
    gCurrent = 0;
}

Process *process_current(void) { return gCurrent; }

void process_set_current(Process *p) { gCurrent = p; }

extern void kernel_yield(void);

void process_set_exit(int code)
{
    if (gCurrent) gCurrent->exit_code = code;
}

int process_wait(Process *p)
{
    if (!p) return -1;
    while (p->state != 3)
        kernel_yield();
    return p->exit_code;
}

Process *process_create(void)
{
    int i;
    Process *p = 0;

    for (i = 0; i < PROC_MAX; ++i) {
        if (gProcs[i].state == 0) { p = &gProcs[i]; break; }
    }
    if (!p) return 0;

    memset(p, 0, sizeof(*p));
    p->pid = gNextPid++;
    p->mmap_next = USER_BASE + 0x10000000ULL;
    p->cr3 = paging_create_user();
    if (!p->cr3) return 0;
    handle_table_init(&p->handles);
    p->kstack = kapi_alloc_pages(16, 0);
    if (!p->kstack) { paging_destroy_user(p->cr3); p->cr3 = 0; return 0; }
    p->kstack_top = (UINT64)(UINTN)p->kstack + 16 * 0x1000 - 16;
    p->state = 1;
    return p;
}

static int region_find(Process *p, UINT64 va, UINTN pages)
{
    int i;
    for (i = 0; i < p->region_count; ++i) {
        if (p->regions[i].va == va && p->regions[i].pages == pages)
            return i;
    }
    return -1;
}

int process_map_region(Process *p, UINT64 va, UINT64 pa, UINTN pages, int flags)
{
    ProcessRegion *r;

    if (!p || !pages || p->region_count >= PROC_MAX_REGIONS) return -1;
    if (paging_map_user(p->cr3, va, pa, pages * 0x1000, flags) != 0)
        return -1;
    r = &p->regions[p->region_count++];
    r->va = va;
    r->pa = pa;
    r->pages = pages;
    r->flags = flags;
    return 0;
}

int process_unmap_region(Process *p, UINT64 va, UINTN pages)
{
    int i, j;

    if (!p) return -1;
    i = region_find(p, va, pages);
    if (i < 0) return -1;
    if (paging_unmap(p->cr3, va, pages * 0x1000) != 0)
        return -1;
    pmm_free_pages((void*)(UINTN)p->regions[i].pa, pages);
    for (j = i; j + 1 < p->region_count; ++j)
        p->regions[j] = p->regions[j + 1];
    --p->region_count;
    return 0;
}

HANDLE process_fd_get(Process *p, int fd)
{
    if (!p || fd < 0 || fd >= PROC_MAX_FDS) return HANDLE_INVALID;
    return p->fds[fd];
}

int process_fd_set(Process *p, int fd, HANDLE h)
{
    if (!p || fd < 0 || fd >= PROC_MAX_FDS) return -1;
    p->fds[fd] = h;
    return 0;
}

void process_fd_clear(Process *p, int fd)
{
    if (!p || fd < 0 || fd >= PROC_MAX_FDS) return;
    p->fds[fd] = HANDLE_INVALID;
}

void process_destroy(Process *p)
{
    int i;

    if (!p) return;
    for (i = 0; i < p->region_count; ++i)
        pmm_free_pages((void*)(UINTN)p->regions[i].pa, p->regions[i].pages);
    p->region_count = 0;
    handle_close_all(&p->handles);
    for (i = 0; i < PROC_MAX_FDS; ++i)
        p->fds[i] = HANDLE_INVALID;
    if (p->cr3) paging_destroy_user(p->cr3);
    p->cr3 = 0;
    p->state = 0;
    if (p->kstack) { kapi_free_pages(p->kstack, 16); p->kstack = 0; }
    if (p->image) { kapi_free(p->image); p->image = 0; }
    if (gCurrent == p) gCurrent = 0;
}

void process_user_fault(struct InterruptFrame *f)
{
    (void)f;
    serial_write("user fault: terminating process\n");
    if (gCurrent) gCurrent->exit_code = -1;
    ring3_leave(0xDEAD);
}

static UINT64 file_offset_for_va(const UINT8 *data, UINTN size,
                                 const Elf64_Ehdr *eh, UINT64 va)
{
    const Elf64_Phdr *ph = (const Elf64_Phdr*)(data + eh->e_phoff);
    UINTN i;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_LOAD && va >= ph[i].p_vaddr &&
            va < ph[i].p_vaddr + ph[i].p_filesz)
            return ph[i].p_offset + (va - ph[i].p_vaddr);
    }
    return ~0ULL;
}

static int apply_relocations(const UINT8 *data, UINTN size,
                             const Elf64_Ehdr *eh, UINT8 *image, UINT64 minv,
                             UINT64 image_size)
{
    const Elf64_Phdr *ph = (const Elf64_Phdr*)(data + eh->e_phoff);
    UINT64 rela = 0, relasz = 0, off;
    const Elf64_Rela *r;
    UINTN i, n;

    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type != PT_DYNAMIC) continue;
        {
            const Elf64_Dyn *d = (const Elf64_Dyn*)(data + ph[i].p_offset);
            UINTN count = (UINTN)(ph[i].p_filesz / sizeof(Elf64_Dyn));
            UINTN k;
            for (k = 0; k < count; ++k) {
                if (d[k].d_tag == DT_NULL) break;
                if (d[k].d_tag == DT_RELA) rela = d[k].d_un.d_val;
                if (d[k].d_tag == DT_RELASZ) relasz = d[k].d_un.d_val;
            }
        }
        break;
    }
    if (!rela || !relasz) return 0;

    off = file_offset_for_va(data, size, eh, rela);
    if (off == ~0ULL) return -1;
    r = (const Elf64_Rela*)(data + off);
    n = (UINTN)(relasz / sizeof(Elf64_Rela));

    for (i = 0; i < n; ++i) {
        UINT32 type = (UINT32)(r[i].r_info & 0xFFFFFFFF);
        UINT64 target;
        if (type != R_X86_64_RELATIVE) {
            serial_write("process: external relocation rejected\n");
            return -1;
        }
        if (r[i].r_offset < minv) return -1;
        target = r[i].r_offset - minv;
        if (target + sizeof(UINT64) > image_size) return -1;
        *(UINT64*)(image + target) = USER_BASE + (UINT64)r[i].r_addend;
    }
    return 0;
}

static int load_image(Process *p, const UINT8 *data, UINTN size,
                      const Elf64_Ehdr *eh)
{
    const Elf64_Phdr *ph;
    UINT64 minv = ~0ULL, maxv = 0;
    UINTN i, pages;
    UINT8 *image;

    if (eh->e_phentsize != sizeof(Elf64_Phdr) ||
        eh->e_phoff + (UINT64)eh->e_phnum * eh->e_phentsize > size)
        return -1;
    ph = (const Elf64_Phdr*)(data + eh->e_phoff);

    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type != PT_LOAD || ph[i].p_memsz == 0) continue;
        if (ph[i].p_offset + ph[i].p_filesz > size) return -1;
        if (ph[i].p_vaddr < minv) minv = ph[i].p_vaddr;
        if (ph[i].p_vaddr + ph[i].p_memsz > maxv) maxv = ph[i].p_vaddr + ph[i].p_memsz;
    }
    if (minv == ~0ULL) return -1;
    minv &= ~0xFFFULL;
    maxv = (maxv + 0xFFF) & ~0xFFFULL;
    pages = (UINTN)((maxv - minv) / 0x1000);
    if (!pages) return -1;

    image = (UINT8*)kapi_alloc_pages(pages, 0);
    if (!image) return -1;
    memset(image, 0, pages * 0x1000);

    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type != PT_LOAD || ph[i].p_filesz == 0) continue;
        if (ph[i].p_vaddr < minv) { kapi_free_pages(image, pages); return -1; }
        memcpy(image + (ph[i].p_vaddr - minv), data + ph[i].p_offset,
               (UINTN)ph[i].p_filesz);
    }

    if (apply_relocations(data, size, eh, image, minv,
                          (UINT64)pages * 0x1000) != 0) {
        kapi_free_pages(image, pages);
        return -1;
    }
    if (process_map_region(p, USER_BASE + minv, (UINT64)(UINTN)image,
                           pages, PAGE_WRITE | PAGE_USER) != 0) {
        kapi_free_pages(image, pages);
        return -1;
    }
    return 0;
}

static Process *process_load(const CHAR16 *path)
{
    UINTN size = 0;
    void *data;
    Process *p;
    const Elf64_Ehdr *eh;
    void *stack;
    UINT64 ustack_va = USER_BASE + 0x100000ULL;

    p = process_create();
    if (!p) { serial_write("process: create failed\n"); return 0; }

    data = kapi_load_file(path, &size);
    if (!data) { serial_write("process: load failed\n"); process_destroy(p); return 0; }

    eh = (const Elf64_Ehdr*)data;
    if (size < sizeof(Elf64_Ehdr) || eh->e_ident[0] != 0x7f ||
        eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') {
        serial_write("process: not an ELF\n");
        kapi_free(data); process_destroy(p); return 0;
    }

    p->image = data;
    p->image_size = size;

    if (load_image(p, (const UINT8*)data, size, eh) != 0) {
        serial_write("process: load/map failed\n");
        process_destroy(p); return 0;
    }

    stack = kapi_alloc_pages(4, 0);
    if (!stack) {
        serial_write("process: stack alloc failed\n");
        process_destroy(p); return 0;
    }
    memset(stack, 0, 4 * 0x1000);
    if (process_map_region(p, ustack_va, (UINT64)(UINTN)stack,
                           4, PAGE_WRITE | PAGE_USER) != 0) {
        serial_write("process: stack map failed\n");
        kapi_free_pages(stack, 4);
        process_destroy(p); return 0;
    }

    p->entry = USER_BASE + eh->e_entry;

    p->ustack_top = ustack_va + 4 * 0x1000 - 8;
    p->state = 1;
    return p;
}

int process_run_elf(const CHAR16 *path)
{
    Process *p;
    UINT64 kernel_cr3;
    int code;

    p = process_load(path);
    if (!p) return -1;

    p->state = 2;
    process_set_current(p);
    intr_set_user_fault_handler(process_user_fault);
    tss_set_rsp0(p->kstack_top);

    kernel_cr3 = cpu_cr3_phys();
    serial_write("process: entering CPL3 ELF\n");
    paging_switch(p->cr3);
    ring3_enter((void*)(UINTN)p->entry, (void*)(UINTN)p->ustack_top, 0);
    paging_switch(kernel_cr3);
    process_set_current(0);

    code = p->exit_code;
    p->state = 3;
    process_destroy(p);
    serial_write("process: ELF returned\n");
    return code;
}

void process_task_entry(void *arg)
{
    Process *p = (Process*)arg;

    if (!p) { kernel_task_exit(); return; }
    p->is_task = 1;
    p->state = 2;
    process_set_current(p);
    intr_set_user_fault_handler(process_user_fault);
    tss_set_rsp0(p->kstack_top);

    serial_write("process: task entering CPL3\n");
    ring3_enter((void*)(UINTN)p->entry, (void*)(UINTN)p->ustack_top, 0);

    serial_write("process: task returned\n");
    p->state = 3;
    process_set_current(0);
    kernel_task_exit();
}

int process_spawn_task(const CHAR16 *path)
{
    Process *p = process_load(path);
    int id;
    if (!p) return -1;
    id = kernel_spawn_process_task(p, p->cr3, p->kstack_top);
    if (id < 0) process_destroy(p);
    return id;
}

void process_ring3_smoke(void)
{
    UINT64 kernel_cr3 = cpu_cr3_phys();
    Process *p = process_create();
    void *code, *stack;
    UINTN len = (UINTN)(ring3_test_end - ring3_test_start);
    UINT64 ustack_top = USER_BASE + 0x11000ULL - 8;

    if (!p) { serial_write("ring3 smoke: create failed\n"); return; }
    code = kapi_alloc_pages(1, 0);
    if (!code) { serial_write("ring3 smoke: allocation failed\n"); process_destroy(p); return; }
    stack = kapi_alloc_pages(1, 0);
    if (!stack) {
        serial_write("ring3 smoke: allocation failed\n");
        kapi_free_pages(code, 1);
        process_destroy(p);
        return;
    }

    memcpy(code, ring3_test_start, len);
    if (process_map_region(p, USER_BASE, (UINT64)(UINTN)code, 1,
                           PAGE_WRITE | PAGE_USER) != 0) {
        serial_write("ring3 smoke: map failed\n");
        kapi_free_pages(code, 1);
        kapi_free_pages(stack, 1);
        process_destroy(p);
        return;
    }
    if (process_map_region(p, USER_BASE + 0x10000ULL, (UINT64)(UINTN)stack, 1,
                           PAGE_WRITE | PAGE_USER) != 0) {
        serial_write("ring3 smoke: map failed\n");
        kapi_free_pages(stack, 1);
        process_destroy(p);
        return;
    }

    process_set_current(p);
    intr_set_user_fault_handler(process_user_fault);
    tss_set_rsp0(p->kstack_top);

    serial_write("ring3 smoke: entering CPL3\n");
    paging_switch(p->cr3);
    ring3_enter((void*)(UINTN)USER_BASE, (void*)(UINTN)ustack_top, 0);
    paging_switch(kernel_cr3);

    process_set_current(0);
    process_destroy(p);
    serial_write("ring3 smoke: returned to kernel\n");
}
