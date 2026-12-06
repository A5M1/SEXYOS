/**
 * @file src/kernel/syscall.c
 * @brief native syscall dispatcher
 */
#include "syscall.h"
#include "handle.h"
#include "paging.h"
#include "kernel_api.h"
#include "lp/hal.h"

extern void kernel_yield(void);
extern LP_API void ring3_leave(UINT64 code);
extern LP_API void process_set_exit(int code);

static UINT64 gUserCr3;
static UINT64 gMmapNext = USER_BASE + 0x10000000ULL;
static int gSawRing3;

void syscall_set_user_cr3(UINT64 cr3) { gUserCr3 = cr3; }
UINT64 syscall_user_cr3(void) { return gUserCr3; }

static int range_ok(const void *p, UINTN n)
{
    UINT64 a = (UINT64)(UINTN)p;

    if (!gUserCr3) return 1;
    if (a < USER_BASE) return 0;
    if (!paging_query(gUserCr3, a & ~0xFFFULL)) return 0;
    if (n && !paging_query(gUserCr3, (a + n - 1) & ~0xFFFULL)) return 0;
    return 1;
}

int copyin(void *dst, const void *usrc, UINTN n)
{
    if (!range_ok(usrc, n)) return -1;
    memcpy(dst, usrc, n);
    return 0;
}

int copyout(void *udst, const void *src, UINTN n)
{
    if (!range_ok(udst, n)) return -1;
    memcpy(udst, src, n);
    return 0;
}

static UINT64 sys_write(int fd, const char *buf, UINTN n)
{
    char tmp[128];
    UINTN off = 0;

    if (fd != 1 && fd != 2) return (UINT64)(INT64)(-SYS_EBADF);
    while (off < n) {
        UINTN k = n - off;
        if (k > sizeof(tmp) - 1) k = sizeof(tmp) - 1;
        if (copyin(tmp, buf + off, k) != 0)
            return (UINT64)(INT64)(-SYS_EFAULT);
        tmp[k] = 0;
        serial_write(tmp);
        off += k;
    }
    return n;
}

static UINT64 sys_mmap(UINT64 addr, UINTN len, int prot, int flags)
{
    UINTN pages;
    void *mem;

    (void)prot; (void)flags;
    if (!gUserCr3) return (UINT64)(INT64)(-SYS_ENOMEM);
    if (!len) return (UINT64)(INT64)(-SYS_EINVAL);
    len = (len + 0xFFF) & ~0xFFFULL;
    if (!addr) { addr = gMmapNext; gMmapNext += len; }
    if (addr < USER_BASE) return (UINT64)(INT64)(-SYS_EINVAL);

    pages = len >> 12;
    mem = kapi_alloc_pages(pages, 0);
    if (!mem) return (UINT64)(INT64)(-SYS_ENOMEM);
    if (paging_map_user(gUserCr3, addr, (UINT64)(UINTN)mem, len,
                        PAGE_WRITE | PAGE_USER) != 0)
        return (UINT64)(INT64)(-SYS_EINVAL);
    return addr;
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
    if (!f) return (UINT64)(INT64)(-SYS_EINVAL);

    if ((f->cs & 3) == 3 && !gSawRing3) {
        gSawRing3 = 1;
        serial_write("syscall: from CPL3\n");
    }

    switch (f->nr) {
    case SYS_WRITE:
        return sys_write((int)f->a0, (const char*)(UINTN)f->a1, (UINTN)f->a2);
    case SYS_READ:
        return (UINT64)(INT64)(-SYS_ENOSYS);
    case SYS_OPEN:
    case SYS_CLOSE:
    case SYS_LSEEK:
        return (UINT64)(INT64)(-SYS_ENOSYS);
    case SYS_MMAP:
        return sys_mmap(f->a0, (UINTN)f->a1, (int)f->a2, (int)f->a3);
    case SYS_MUNMAP:
        if (!gUserCr3) return (UINT64)(INT64)(-SYS_EINVAL);
        return paging_unmap(gUserCr3, f->a0, (UINTN)f->a1) == 0
               ? 0 : (UINT64)(INT64)(-SYS_EINVAL);
    case SYS_BRK:
        return (UINT64)(INT64)(-SYS_ENOSYS);
    case SYS_GETPID:
        return 1;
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
        return (UINT64)(INT64)handle_close(handle_kernel_table(), f->a0);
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
