/**
 * @file src/include/syscall.h
 * @brief syscall module for SexyOS.
 */
#ifndef SEXYOS_SYSCALL_H
#define SEXYOS_SYSCALL_H

#include "lp/types.h"

typedef UINT64 HANDLE;
typedef INT64  NTSTATUS;

#define HANDLE_INVALID 0

#define SYS_OK        0
#define SYS_EPERM     1
#define SYS_ENOENT    2
#define SYS_EBADF     9
#define SYS_ENOMEM    12
#define SYS_EFAULT    14
#define SYS_EINVAL    22
#define SYS_ENOSYS    38

#define SYS_READ       0
#define SYS_WRITE      1
#define SYS_OPEN       2
#define SYS_CLOSE      3
#define SYS_LSEEK      8
#define SYS_MMAP       9
#define SYS_MPROTECT   10
#define SYS_MUNMAP     11
#define SYS_BRK        12
#define SYS_YIELD      24
#define SYS_GETPID     39
#define SYS_EXIT       60
#define SYS_GETTIMEOFDAY 96
#define SYS_EXIT_GROUP 231

#define SYS_NT_BASE          0x4000
#define SYS_NT_HANDLE_CLOSE  (SYS_NT_BASE + 1)
#define SYS_NT_OBJECT_WAIT   (SYS_NT_BASE + 2)
#define SYS_NT_SPAWN         (SYS_NT_BASE + 3)
#define SYS_NT_OPENDIR       (SYS_NT_BASE + 4)
#define SYS_NT_READDIR       (SYS_NT_BASE + 5)
#define SYS_NT_CLOSEDIR      (SYS_NT_BASE + 6)
#define SYS_NT_SYSINFO       (SYS_NT_BASE + 7)
#define SYS_NT_READ_KEY      (SYS_NT_BASE + 8)
#define SYS_NT_RANDOM        (SYS_NT_BASE + 9)
#define SYS_NT_SURFACE_CREATE  (SYS_NT_BASE + 10)
#define SYS_NT_SURFACE_MAP     (SYS_NT_BASE + 11)
#define SYS_NT_SURFACE_PRESENT (SYS_NT_BASE + 12)
#define SYS_NT_READ_MOUSE      (SYS_NT_BASE + 13)
#define SYS_NT_READ_KEY_EVENT  (SYS_NT_BASE + 14)
#define SYS_NT_SPAWN_SYNC      (SYS_NT_BASE + 15)
#define SYS_NT_SURFACE_PUBLISH (SYS_NT_BASE + 16)
#define SYS_NT_SURFACE_ATTACH  (SYS_NT_BASE + 17)
#define SYS_NT_SURFACE_RELEASE (SYS_NT_BASE + 18)
#define SYS_NT_TASKS           (SYS_NT_BASE + 19)
#define SYS_NT_KILL            (SYS_NT_BASE + 20)
#define SYS_NT_SPAWN_WINDOW    (SYS_NT_BASE + 21)
#define SYS_NT_WINDOW_ID       (SYS_NT_BASE + 22)
#define SYS_NT_SET_FOCUS       (SYS_NT_BASE + 23)
#define SYS_NT_WINDOW_OPEN     (SYS_NT_BASE + 24)
#define SYS_NT_WINDOW_CLOSE    (SYS_NT_BASE + 25)

typedef struct {
    UINT64 nr;
    UINT64 a0, a1, a2, a3, a4, a5;
    UINT64 cs;
} SyscallFrame;

LP_API void   syscall_init(void);
LP_API UINT64 sys_dispatch(SyscallFrame *f);

LP_API int    copyin(void *dst, const void *usrc, UINTN n);
LP_API int    copyout(void *udst, const void *src, UINTN n);

LP_API UINT64 syscall_invoke(UINT64 nr, UINT64 a0, UINT64 a1, UINT64 a2);
LP_API void   syscall_selftest(void);
extern void   int80_entry(void);

#endif
