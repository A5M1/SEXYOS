/**
 * @file src/kernel/syscall.c
 * @brief native syscall dispatcher
 */
#include "syscall.h"
#include "handle.h"
#include "paging.h"
#include "process.h"
#include "kernel_api.h"
#include "lp/hal.h"

extern void kernel_yield(void);
extern LP_API void ring3_leave(UINT64 code);
extern LP_API void process_set_exit(int code);

static int gSawRing3;

static int user_range_ok(const void *p, UINTN n, int write)
{
    Process *proc = process_current();
    UINT64 cr3;
    UINT64 a, first, last, va;

    if (!proc || !proc->cr3) return 1;
    if (!n) return 1;
    cr3 = proc->cr3;
    a = (UINT64)(UINTN)p;
    if (a < USER_BASE || a >= USER_TOP) return 0;
    if (n > USER_TOP - a) return 0;
    first = a & ~0xFFFULL;
    last = (a + n - 1) & ~0xFFFULL;
    for (va = first; va <= last; va += 0x1000) {
        UINT64 pte = paging_query(cr3, va);
        if (!(pte & 1) || !(pte & 4)) return 0;
        if (write && !(pte & 2)) return 0;
    }
    return 1;
}

int copyin(void *dst, const void *usrc, UINTN n)
{
    if (!user_range_ok(usrc, n, 0)) return -1;
    memcpy(dst, usrc, n);
    return 0;
}

int copyout(void *udst, const void *src, UINTN n)
{
    if (!user_range_ok(udst, n, 1)) return -1;
    memcpy(udst, src, n);
    return 0;
}

static int copy_user_path(const char *usrc, char *dst, UINTN cap)
{
    UINTN i;

    if (!usrc || !cap) return -1;
    for (i = 0; i + 1 < cap; ++i) {
        if (copyin(&dst[i], usrc + i, 1) != 0) return -1;
        if (!dst[i]) return 0;
    }
    dst[cap - 1] = 0;
    return -1;
}

static void close_file_object(void *obj)
{
    kapi_close_file(obj);
}

static UINT64 sys_write(int fd, const char *buf, UINTN n)
{
    char tmp8[128];
    CHAR16 tmp16[128];
    UINTN off = 0;

    if (fd != 1 && fd != 2) return (UINT64)(INT64)(-SYS_EBADF);
    while (off < n) {
        UINTN k = n - off;
        UINTN i;
        if (k > sizeof(tmp8) - 1) k = sizeof(tmp8) - 1;
        if (copyin(tmp8, buf + off, k) != 0)
            return (UINT64)(INT64)(-SYS_EFAULT);
        for (i = 0; i < k; ++i)
            tmp16[i] = (CHAR16)(UINT8)tmp8[i];
        tmp16[k] = 0;
        kapi_print(tmp16);
        off += k;
    }
    return n;
}

static UINT64 sys_open(UINT64 path_ptr, int flags)
{
    Process *p = process_current();
    char path8[260];
    CHAR16 path16[260];
    void *file;
    HANDLE h;
    int fd;
    UINTN i;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    if ((flags & 3) != 0) return (UINT64)(INT64)(-SYS_EINVAL);
    if (copy_user_path((const char*)(UINTN)path_ptr, path8, sizeof(path8)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    for (i = 0; path8[i] && i + 1 < sizeof(path16) / sizeof(path16[0]); ++i)
        path16[i] = (path8[i] == '/') ? L'\\' : (CHAR16)(UINT8)path8[i];
    path16[i] = 0;

    file = kapi_open_file(path16, 0);
    if (!file) return (UINT64)(INT64)(-SYS_ENOENT);
    h = handle_alloc(&p->handles, OBJ_FILE, file, close_file_object);
    if (h == HANDLE_INVALID) {
        kapi_close_file(file);
        return (UINT64)(INT64)(-SYS_ENOMEM);
    }
    for (fd = 3; fd < PROC_MAX_FDS; ++fd) {
        if (process_fd_get(p, fd) == HANDLE_INVALID) {
            process_fd_set(p, fd, h);
            return (UINT64)fd;
        }
    }
    handle_close(&p->handles, h);
    return (UINT64)(INT64)(-SYS_ENOMEM);
}

static UINT64 sys_read(int fd, void *buf, UINTN n)
{
    Process *p = process_current();
    HANDLE h;
    void *obj;
    UINT8 tmp[256];
    UINTN k, got;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    if (fd < 3 || fd >= PROC_MAX_FDS) return (UINT64)(INT64)(-SYS_EBADF);
    h = process_fd_get(p, fd);
    obj = handle_get(&p->handles, h, OBJ_FILE);
    if (!obj) return (UINT64)(INT64)(-SYS_EBADF);
    if (!n) return 0;
    if (!user_range_ok(buf, n, 1)) return (UINT64)(INT64)(-SYS_EFAULT);
    k = n;
    if (k > sizeof(tmp)) k = sizeof(tmp);
    got = kapi_read_file(obj, tmp, k);
    if (got && copyout(buf, tmp, got) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return (UINT64)got;
}

static UINT64 sys_close(int fd)
{
    Process *p = process_current();
    HANDLE h;
    int rc;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    if (fd < 3 || fd >= PROC_MAX_FDS) return (UINT64)(INT64)(-SYS_EBADF);
    h = process_fd_get(p, fd);
    if (h == HANDLE_INVALID) return (UINT64)(INT64)(-SYS_EBADF);
    process_fd_clear(p, fd);
    rc = handle_close(&p->handles, h);
    return rc < 0 ? (UINT64)(INT64)rc : 0;
}

static UINT64 sys_lseek(int fd, INT64 offset, int whence)
{
    Process *p = process_current();
    HANDLE h;
    void *obj;
    UINT64 size, pos;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    if (fd < 3 || fd >= PROC_MAX_FDS) return (UINT64)(INT64)(-SYS_EBADF);
    h = process_fd_get(p, fd);
    obj = handle_get(&p->handles, h, OBJ_FILE);
    if (!obj) return (UINT64)(INT64)(-SYS_EBADF);
    size = kapi_get_file_size(obj);
    if (whence == 0) {
        if (offset < 0) return (UINT64)(INT64)(-SYS_EINVAL);
        pos = (UINT64)offset;
    } else if (whence == 1) {
        UINT64 cur = kapi_get_file_position(obj);
        if (offset < 0 && (UINT64)(-offset) > cur)
            return (UINT64)(INT64)(-SYS_EINVAL);
        pos = (offset < 0) ? cur - (UINT64)(-offset) : cur + (UINT64)offset;
    } else if (whence == 2) {
        if (offset < 0 && (UINT64)(-offset) > size)
            return (UINT64)(INT64)(-SYS_EINVAL);
        pos = (offset < 0) ? size - (UINT64)(-offset) : size + (UINT64)offset;
    } else {
        return (UINT64)(INT64)(-SYS_EINVAL);
    }
    if (pos > size) return (UINT64)(INT64)(-SYS_EINVAL);
    kapi_set_file_position(obj, pos);
    return pos;
}

static int region_overlaps(Process *p, UINT64 addr, UINTN pages)
{
    UINT64 end = addr + (UINT64)pages * 0x1000;
    int i;
    for (i = 0; i < p->region_count; ++i) {
        UINT64 start = p->regions[i].va;
        UINT64 stop = start + (UINT64)p->regions[i].pages * 0x1000;
        if (addr < stop && start < end) return 1;
    }
    return 0;
}

static UINT64 sys_mmap(UINT64 addr, UINTN len, int prot, int flags)
{
    Process *p = process_current();
    UINTN pages;
    void *mem;
    int explicit_addr = addr != 0;

    (void)prot; (void)flags;
    if (!p || !p->cr3) return (UINT64)(INT64)(-SYS_ENOMEM);
    if (!len) return (UINT64)(INT64)(-SYS_EINVAL);
    if (len > USER_TOP - USER_BASE) return (UINT64)(INT64)(-SYS_EINVAL);
    len = (len + 0xFFF) & ~0xFFFULL;
    if (!addr) addr = p->mmap_next;
    if (addr < USER_BASE || addr >= USER_TOP) return (UINT64)(INT64)(-SYS_EINVAL);
    if (len > USER_TOP - addr) return (UINT64)(INT64)(-SYS_EINVAL);

    pages = len >> 12;
    if (region_overlaps(p, addr, pages)) return (UINT64)(INT64)(-SYS_EINVAL);
    mem = kapi_alloc_pages(pages, 0);
    if (!mem) return (UINT64)(INT64)(-SYS_ENOMEM);
    if (process_map_region(p, addr, (UINT64)(UINTN)mem, pages,
                           PAGE_WRITE | PAGE_USER) != 0) {
        kapi_free_pages(mem, pages);
        return (UINT64)(INT64)(-SYS_ENOMEM);
    }
    if (!explicit_addr) p->mmap_next = addr + len;
    return addr;
}

static UINT64 sys_munmap(UINT64 addr, UINTN len)
{
    Process *p = process_current();
    UINTN pages;

    if (!p || !p->cr3) return (UINT64)(INT64)(-SYS_EINVAL);
    if (!len) return 0;
    pages = (len + 0xFFF) >> 12;
    if (process_unmap_region(p, addr, pages) != 0)
        return (UINT64)(INT64)(-SYS_EINVAL);
    return 0;
}

static UINT64 sys_gettimeofday(UINT64 tvptr)
{
    UINT64 tv[2];
    tv[0] = kapi_epoch();
    tv[1] = 0;
    if (copyout((void*)(UINTN)tvptr, tv, sizeof(tv)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 0;
}

void syscall_init(void)
{
    handle_table_init(handle_kernel_table());
    serial_write("syscall: ready\n");
}

UINT64 sys_dispatch(SyscallFrame *f)
{
    Process *p = process_current();

    if (!f) return (UINT64)(INT64)(-SYS_EINVAL);

    if ((f->cs & 3) == 3 && !gSawRing3) {
        gSawRing3 = 1;
        serial_write("syscall: from CPL3\n");
    }

    switch (f->nr) {
    case SYS_WRITE:
        return sys_write((int)f->a0, (const char*)(UINTN)f->a1, (UINTN)f->a2);
    case SYS_READ:
        return sys_read((int)f->a0, (void*)(UINTN)f->a1, (UINTN)f->a2);
    case SYS_OPEN:
        return sys_open(f->a0, (int)f->a1);
    case SYS_CLOSE:
        return sys_close((int)f->a0);
    case SYS_LSEEK:
        return sys_lseek((int)f->a0, (INT64)f->a1, (int)f->a2);
    case SYS_MMAP:
        return sys_mmap(f->a0, (UINTN)f->a1, (int)f->a2, (int)f->a3);
    case SYS_MUNMAP:
        return sys_munmap(f->a0, (UINTN)f->a1);
    case SYS_BRK:
        return (UINT64)(INT64)(-SYS_ENOSYS);
    case SYS_GETPID:
        return p ? (UINT64)p->pid : 1;
    case SYS_YIELD:
        kernel_yield();
        return 0;
    case SYS_GETTIMEOFDAY:
        return sys_gettimeofday(f->a0);
    case SYS_EXIT:
    case SYS_EXIT_GROUP:
        if ((f->cs & 3) == 3) {
            process_set_exit((int)f->a0);
            ring3_leave(f->a0);
        }
        return f->a0;
    case SYS_NT_HANDLE_CLOSE:
        if (!p) return (UINT64)(INT64)(-SYS_EBADF);
        return (UINT64)(INT64)handle_close(&p->handles, f->a0);
    default:
        return (UINT64)(INT64)(-SYS_ENOSYS);
    }
}

void syscall_selftest(void)
{
    const char *msg = "syscall selftest: ok\n";
    UINT64 r = syscall_invoke(SYS_WRITE, 1,
                              (UINT64)(UINTN)msg,
                              (UINT64)strlen8(msg));
    if ((INT64)r < 0)
        serial_write("syscall selftest: FAILED\n");
}
