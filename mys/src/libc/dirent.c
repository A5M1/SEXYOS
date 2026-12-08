/**
 * @file src/libc/dirent.c
 * @brief POSIX directory surface
 */
#include "dirent.h"
#include "stdlib.h"
#include "errno.h"
#include "syscall.h"
#include "lp/usyscall.h"

struct __dirstream {
    UINT64 handle;
    struct dirent entry;
};

DIR *opendir(const char *name)
{
    DIR *dir;
    long h;

    if (!name) { errno = EINVAL; return 0; }
    h = __usys3(SYS_NT_OPENDIR, (long)(UINTN)name, 0, 0);
    if (h < 0) { errno = (int)-h; return 0; }
    dir = (DIR*)malloc(sizeof(*dir));
    if (!dir) {
        __usys3(SYS_NT_CLOSEDIR, h, 0, 0);
        errno = ENOMEM;
        return 0;
    }
    dir->handle = (UINT64)h;
    dir->entry.d_ino = 0;
    dir->entry.d_off = 0;
    dir->entry.d_reclen = sizeof(dir->entry);
    dir->entry.d_type = 0;
    dir->entry.d_name[0] = 0;
    return dir;
}

struct dirent *readdir(DIR *dirp)
{
    long r;
    if (!dirp) { errno = EBADF; return 0; }
    r = __usys3(SYS_NT_READDIR, (long)dirp->handle,
                (long)(UINTN)dirp->entry.d_name,
                (long)sizeof(dirp->entry.d_name));
    if (r < 0) { errno = (int)-r; return 0; }
    if (!r) return 0;
    dirp->entry.d_reclen = sizeof(dirp->entry);
    return &dirp->entry;
}

int closedir(DIR *dirp)
{
    if (!dirp) { errno = EBADF; return -1; }
    __usys3(SYS_NT_CLOSEDIR, (long)dirp->handle, 0, 0);
    free(dirp);
    return 0;
}
