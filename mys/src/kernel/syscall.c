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
#include "lp/sysinfo.h"
#include "lp/hid.h"
#include "surface_kernel.h"

extern void kernel_yield(void);
extern LP_API int kernel_spawn(const CHAR16 *path);
extern LP_API void ring3_leave(UINT64 code);
extern LP_API void process_set_exit(int code);

static int gSawRing3;
static HANDLE gKernelFds[PROC_MAX_FDS];

static HandleTable *active_handles(Process *p)
{
    return p ? &p->handles : handle_kernel_table();
}

static HANDLE active_fd_get(Process *p, int fd)
{
    if (fd < 0 || fd >= PROC_MAX_FDS) return HANDLE_INVALID;
    if (p) return process_fd_get(p, fd);
    return gKernelFds[fd];
}

static int active_fd_set(Process *p, int fd, HANDLE h)
{
    if (fd < 0 || fd >= PROC_MAX_FDS) return -1;
    if (p) return process_fd_set(p, fd, h);
    gKernelFds[fd] = h;
    return 0;
}

static void active_fd_clear(Process *p, int fd)
{
    if (fd < 0 || fd >= PROC_MAX_FDS) return;
    if (p) process_fd_clear(p, fd);
    else gKernelFds[fd] = HANDLE_INVALID;
}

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

static int copy_user_path16(const CHAR16 *usrc, CHAR16 *dst, UINTN cap)
{
    UINTN i;

    if (!usrc || !cap) return -1;
    for (i = 0; i + 1 < cap; ++i) {
        if (copyin(&dst[i], usrc + i, sizeof(CHAR16)) != 0) return -1;
        if (!dst[i]) return 0;
    }
    dst[cap - 1] = 0;
    return -1;
}

static void close_file_object(void *obj)
{
    kapi_close_file(obj);
}

static void close_dir_object(void *obj)
{
    kapi_close_dir(obj);
}

static void close_surface_object(void *obj)
{
    surface_destroy(obj);
}

static int gFocusPid;

static UINT64 sys_surface_create(UINT32 width, UINT32 height)
{
    Process *p = process_current();
    Surface *surface;
    HANDLE h;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = surface_create(width, height);
    if (!surface) return (UINT64)(INT64)(-SYS_ENOMEM);
    h = handle_alloc(&p->handles, OBJ_SURFACE, surface, close_surface_object);
    if (h == HANDLE_INVALID) {
        surface_destroy(surface);
        return (UINT64)(INT64)(-SYS_ENOMEM);
    }
    return h;
}

static UINT64 sys_surface_map(HANDLE h, SurfaceInfo *uinfo)
{
    Process *p = process_current();
    Surface *surface;
    SurfaceInfo info;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = (Surface*)handle_get(&p->handles, h, OBJ_SURFACE);
    if (!surface) return (UINT64)(INT64)(-SYS_EBADF);
    if (surface_map(p, surface, &info) != 0)
        return (UINT64)(INT64)(-SYS_ENOMEM);
    if (copyout(uinfo, &info, sizeof(info)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 0;
}

static UINT64 sys_surface_present(HANDLE h, int x, int y)
{
    Process *p = process_current();
    Surface *surface;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = (Surface*)handle_get(&p->handles, h, OBJ_SURFACE);
    if (!surface) return (UINT64)(INT64)(-SYS_EBADF);
    return surface_present(surface, x, y) == 0
           ? 0 : (UINT64)(INT64)(-SYS_EINVAL);
}

static UINT64 sys_surface_publish(HANDLE h)
{
    Process *p = process_current();
    Surface *surface;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = (Surface*)handle_get(&p->handles, h, OBJ_SURFACE);
    if (!surface) return (UINT64)(INT64)(-SYS_EBADF);
    return (UINT64)(INT64)surface_publish(surface);
}

static UINT64 sys_surface_attach(int id, SurfaceInfo *uinfo)
{
    Process *p = process_current();
    Surface *surface;
    SurfaceInfo info;
    HANDLE h;

    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = surface_lookup(id);
    if (!surface) return (UINT64)(INT64)(-SYS_EBADF);
    if (surface_map(p, surface, &info) != 0)
        return (UINT64)(INT64)(-SYS_ENOMEM);
    surface_ref(surface);
    h = handle_alloc(&p->handles, OBJ_SURFACE, surface, close_surface_object);
    if (h == HANDLE_INVALID) {
        surface_unref(surface);
        return (UINT64)(INT64)(-SYS_ENOMEM);
    }
    if (copyout(uinfo, &info, sizeof(info)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return (UINT64)(INT64)h;
}

static UINT64 sys_surface_release(HANDLE h)
{
    Process *p = process_current();
    if (!p) return (UINT64)(INT64)(-SYS_EINVAL);
    return (UINT64)(INT64)handle_close(&p->handles, h);
}

static UINT64 sys_tasks(ProcessInfo *uout, int max)
{
    ProcessInfo list[PROC_MAX];
    int n;
    if (max <= 0 || max > PROC_MAX) max = PROC_MAX;
    n = process_list(list, max);
    if (copyout(uout, list, (UINTN)n * sizeof(ProcessInfo)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return (UINT64)(INT64)n;
}

static UINT64 sys_kill(int pid)
{
    return process_kill(pid) == 0 ? 0 : (UINT64)(INT64)(-1);
}

static UINT64 sys_spawn_window(const CHAR16 *upath, int surface_id)
{
    CHAR16 path[260];
    if (copy_user_path16(upath, path, 260) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return (UINT64)(INT64)process_spawn_window(path, surface_id);
}

static UINT64 sys_set_focus(int pid)
{
    gFocusPid = pid > 0 ? pid : 0;
    return 0;
}

static UINT64 sys_window_open(UINT32 width, UINT32 height, SurfaceInfo *uinfo)
{
    Surface *surface;
    SurfaceInfo info;

    if (process_current()) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = surface_create(width, height);
    if (!surface) return (UINT64)(INT64)(-SYS_ENOMEM);
    surface_kernel_info(surface, &info);
    if (copyout(uinfo, &info, sizeof(info)) != 0) {
        surface_unref(surface);
        return (UINT64)(INT64)(-SYS_EFAULT);
    }
    return (UINT64)(INT64)surface_publish(surface);
}

static UINT64 sys_window_close(int id)
{
    Surface *surface;
    if (process_current()) return (UINT64)(INT64)(-SYS_EINVAL);
    surface = surface_lookup(id);
    if (!surface) return (UINT64)(INT64)(-SYS_EBADF);
    surface_unref(surface);
    return 0;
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
    HandleTable *t = active_handles(p);
    char path8[260];
    CHAR16 path16[260];
    void *file;
    HANDLE h;
    int fd;
    UINTN i;

    if ((flags & 3) != 0) return (UINT64)(INT64)(-SYS_EINVAL);
    if (copy_user_path((const char*)(UINTN)path_ptr, path8, sizeof(path8)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    for (i = 0; path8[i] && i + 1 < sizeof(path16) / sizeof(path16[0]); ++i)
        path16[i] = (path8[i] == '/') ? L'\\' : (CHAR16)(UINT8)path8[i];
    path16[i] = 0;

    file = kapi_open_file(path16, 0);
    if (!file) return (UINT64)(INT64)(-SYS_ENOENT);
    h = handle_alloc(t, OBJ_FILE, file, close_file_object);
    if (h == HANDLE_INVALID) {
        kapi_close_file(file);
        return (UINT64)(INT64)(-SYS_ENOMEM);
    }
    for (fd = 3; fd < PROC_MAX_FDS; ++fd) {
        if (active_fd_get(p, fd) == HANDLE_INVALID) {
            active_fd_set(p, fd, h);
            return (UINT64)fd;
        }
    }
    handle_close(t, h);
    return (UINT64)(INT64)(-SYS_ENOMEM);
}

static UINT64 sys_read(int fd, void *buf, UINTN n)
{
    Process *p = process_current();
    HandleTable *t = active_handles(p);
    HANDLE h;
    void *obj;
    UINT8 tmp[256];
    UINTN k, got;

    if (fd < 3 || fd >= PROC_MAX_FDS) return (UINT64)(INT64)(-SYS_EBADF);
    h = active_fd_get(p, fd);
    obj = handle_get(t, h, OBJ_FILE);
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
    HandleTable *t = active_handles(p);
    HANDLE h;
    int rc;

    if (fd < 3 || fd >= PROC_MAX_FDS) return (UINT64)(INT64)(-SYS_EBADF);
    h = active_fd_get(p, fd);
    if (h == HANDLE_INVALID) return (UINT64)(INT64)(-SYS_EBADF);
    active_fd_clear(p, fd);
    rc = handle_close(t, h);
    return rc < 0 ? (UINT64)(INT64)rc : 0;
}

static UINT64 sys_lseek(int fd, INT64 offset, int whence)
{
    Process *p = process_current();
    HandleTable *t = active_handles(p);
    HANDLE h;
    void *obj;
    UINT64 size, pos;

    if (fd < 3 || fd >= PROC_MAX_FDS) return (UINT64)(INT64)(-SYS_EBADF);
    h = active_fd_get(p, fd);
    obj = handle_get(t, h, OBJ_FILE);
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

static UINT64 sys_opendir(const CHAR16 *path)
{
    Process *p = process_current();
    HandleTable *t = active_handles(p);
    CHAR16 kpath[260];
    void *dir;
    HANDLE h;

    if (copy_user_path16(path, kpath, 260) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    dir = kapi_open_dir(kpath);
    if (!dir) return (UINT64)(INT64)(-SYS_ENOENT);
    h = handle_alloc(t, OBJ_DIR, dir, close_dir_object);
    if (h == HANDLE_INVALID) {
        kapi_close_dir(dir);
        return (UINT64)(INT64)(-SYS_ENOMEM);
    }
    return h;
}

static UINT64 sys_readdir(HANDLE h, CHAR16 *name, UINTN maxlen)
{
    Process *p = process_current();
    HandleTable *t = active_handles(p);
    void *dir;
    CHAR16 tmp[260];
    UINTN cap, len;

    if (!name || !maxlen) return (UINT64)(INT64)(-SYS_EINVAL);
    dir = handle_get(t, h, OBJ_DIR);
    if (!dir) return (UINT64)(INT64)(-SYS_EBADF);
    cap = maxlen;
    if (cap > sizeof(tmp) / sizeof(tmp[0])) cap = sizeof(tmp) / sizeof(tmp[0]);
    if (kapi_read_dir(dir, tmp, cap) == 0) return 0;
    for (len = 0; tmp[len] && len + 1 < cap; ++len) { }
    if (copyout(name, tmp, (len + 1) * sizeof(CHAR16)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 1;
}

static UINT64 sys_closedir(HANDLE h)
{
    Process *p = process_current();
    HandleTable *t = active_handles(p);
    int rc = handle_close(t, h);
    return rc < 0 ? (UINT64)(INT64)rc : 0;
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
    if (!len) return (UINT64)(INT64)(-SYS_EINVAL);
    if (!p || !p->cr3) {
        UINTN ring0_pages = (len + USER_PAGE_SIZE - 1) >> 12;
        void *ring0_mem = kapi_alloc_pages(ring0_pages, 0);
        return ring0_mem ? (UINT64)(UINTN)ring0_mem
                         : (UINT64)(INT64)(-SYS_ENOMEM);
    }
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

    if (!p || !p->cr3) return 0;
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

static UINT64 sys_spawn(const CHAR16 *upath, const CHAR16 *uarg)
{
    CHAR16 path[260];
    CHAR16 arg[260];
    (void)uarg;
    if (copy_user_path16(upath, path, 260) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    arg[0] = 0;
    return (UINT64)(INT64)process_spawn_task(path);
}

static UINT64 sys_spawn_sync(const CHAR16 *upath)
{
    CHAR16 path[260];
    if (copy_user_path16(upath, path, 260) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return (UINT64)(INT64)kernel_spawn(path);
}

static void copy8(char *dst, UINTN cap, const char *src)
{
    UINTN i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) { dst[i] = src[i]; ++i; }
    dst[i] = 0;
}

static void sysinfo_fill(LPSysInfo *out)
{
    LPFramebuffer fb;
    UINT32 a, b, c, d, maxext;
    char vendor[13];
    char brand[49];
    int i;
    UINT64 uptime;

    memset(out, 0, sizeof(*out));
    copy8(out->os_name, sizeof(out->os_name), "SexyOS");
    copy8(out->os_version, sizeof(out->os_version), "0.1");
    copy8(out->arch, sizeof(out->arch), "x86_64");

    cpu_cpuid(0, 0, &a, &b, &c, &d);
    *(UINT32*)&vendor[0] = b;
    *(UINT32*)&vendor[4] = d;
    *(UINT32*)&vendor[8] = c;
    vendor[12] = 0;
    copy8(out->cpu_vendor, sizeof(out->cpu_vendor), vendor);

    brand[0] = 0;
    cpu_cpuid(0x80000000u, 0, &maxext, &b, &c, &d);
    if (maxext >= 0x80000004u) {
        for (i = 0; i < 3; ++i) {
            cpu_cpuid(0x80000002u + (UINT32)i, 0, &a, &b, &c, &d);
            *(UINT32*)&brand[i * 16 + 0] = a;
            *(UINT32*)&brand[i * 16 + 4] = b;
            *(UINT32*)&brand[i * 16 + 8] = c;
            *(UINT32*)&brand[i * 16 + 12] = d;
        }
        brand[48] = 0;
    }
    copy8(out->cpu_brand, sizeof(out->cpu_brand), brand);

    cpu_cpuid(1, 0, &a, &b, &c, &d);
    out->cpu_cores = (b >> 16) & 0xFFu;
    if (!out->cpu_cores) out->cpu_cores = 1;
    out->memory_bytes = kapi_memory_bytes();
    uptime = kapi_uptime_seconds();
    out->uptime_seconds = uptime;
    out->boot_epoch = kapi_epoch() - uptime;
    if (kapi_framebuffer_info(&fb) == 0) {
        out->screen_width = fb.Width;
        out->screen_height = fb.Height;
    }
}

static UINT64 sys_sysinfo(UINT64 ptr)
{
    LPSysInfo info;
    sysinfo_fill(&info);
    if (copyout((void*)(UINTN)ptr, &info, sizeof(info)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 0;
}

static UINT64 sys_read_key(UINT64 uptr, UINT64 sptr)
{
    CHAR16 unicode = 0;
    UINT16 scancode = 0;
    if (kapi_read_key(&unicode, &scancode) != 0) return (UINT64)(INT64)(-1);
    if (uptr && copyout((void*)(UINTN)uptr, &unicode, sizeof(unicode)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    if (sptr && copyout((void*)(UINTN)sptr, &scancode, sizeof(scancode)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 0;
}

static UINT64 sys_random(UINT64 ptr, UINTN len)
{
    if (!len) return 0;
    if (!user_range_ok((const void*)(UINTN)ptr, len, 1))
        return (UINT64)(INT64)(-SYS_EFAULT);
    kapi_random((void*)(UINTN)ptr, len);
    return len;
}

static UINT64 sys_read_mouse(UINT64 ptr)
{
    HIDMouse mouse;
    if (hid_read_mouse(&mouse) != 0) return (UINT64)(INT64)(-1);
    if (copyout((void*)(UINTN)ptr, &mouse, sizeof(mouse)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 0;
}

static UINT64 sys_read_key_event(UINT64 ptr)
{
    HIDKey key;
    Process *p = process_current();
    if (gFocusPid && (!p || p->pid != gFocusPid))
        return (UINT64)(INT64)(-1);
    if (hid_read_key(&key) != 0) return (UINT64)(INT64)(-1);
    if (copyout((void*)(UINTN)ptr, &key, sizeof(key)) != 0)
        return (UINT64)(INT64)(-SYS_EFAULT);
    return 0;
}

void syscall_init(void)
{
    int i;
    handle_table_init(handle_kernel_table());
    for (i = 0; i < PROC_MAX_FDS; ++i)
        gKernelFds[i] = HANDLE_INVALID;
    serial_write("syscall: ready\n");
}

UINT64 sys_dispatch(SyscallFrame *f)
{
    Process *p = process_current();
    HandleTable *t = active_handles(p);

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
        return (UINT64)(INT64)handle_close(t, f->a0);
    case SYS_NT_SPAWN:
        return sys_spawn((const CHAR16*)(UINTN)f->a0, (const CHAR16*)(UINTN)f->a1);
    case SYS_NT_SPAWN_SYNC:
        return sys_spawn_sync((const CHAR16*)(UINTN)f->a0);
    case SYS_NT_OPENDIR:
        return sys_opendir((const CHAR16*)(UINTN)f->a0);
    case SYS_NT_READDIR:
        return sys_readdir(f->a0, (CHAR16*)(UINTN)f->a1, (UINTN)f->a2);
    case SYS_NT_CLOSEDIR:
        return sys_closedir(f->a0);
    case SYS_NT_SYSINFO:
        return sys_sysinfo(f->a0);
    case SYS_NT_READ_KEY:
        return sys_read_key(f->a0, f->a1);
    case SYS_NT_RANDOM:
        return sys_random(f->a0, (UINTN)f->a1);
    case SYS_NT_READ_MOUSE:
        return sys_read_mouse(f->a0);
    case SYS_NT_READ_KEY_EVENT:
        return sys_read_key_event(f->a0);
    case SYS_NT_SURFACE_CREATE:
        return sys_surface_create((UINT32)f->a0, (UINT32)f->a1);
    case SYS_NT_SURFACE_MAP:
        return sys_surface_map(f->a0, (SurfaceInfo*)(UINTN)f->a1);
    case SYS_NT_SURFACE_PRESENT:
        return sys_surface_present(f->a0, (int)f->a1, (int)f->a2);
    case SYS_NT_SURFACE_PUBLISH:
        return sys_surface_publish(f->a0);
    case SYS_NT_SURFACE_ATTACH:
        return sys_surface_attach((int)f->a0, (SurfaceInfo*)(UINTN)f->a1);
    case SYS_NT_SURFACE_RELEASE:
        return sys_surface_release(f->a0);
    case SYS_NT_TASKS:
        return sys_tasks((ProcessInfo*)(UINTN)f->a0, (int)f->a1);
    case SYS_NT_KILL:
        return sys_kill((int)f->a0);
    case SYS_NT_SPAWN_WINDOW:
        return sys_spawn_window((const CHAR16*)(UINTN)f->a0, (int)f->a1);
    case SYS_NT_WINDOW_ID: {
        Process *p = process_current();
        return p ? (UINT64)(INT64)p->window_id : 0;
    }
    case SYS_NT_SET_FOCUS:
        return sys_set_focus((int)f->a0);
    case SYS_NT_WINDOW_OPEN:
        return sys_window_open((UINT32)f->a0, (UINT32)f->a1,
                               (SurfaceInfo*)(UINTN)f->a2);
    case SYS_NT_WINDOW_CLOSE:
        return sys_window_close((int)f->a0);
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
