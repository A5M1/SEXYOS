/**
 * @file src/include/linux_abi.h
 * @brief linux_abi module for SexyOS.
 */
#ifndef LP_LINUX_ABI_H
#define LP_LINUX_ABI_H

#include "efi_types.h"

#define LX_READ             0
#define LX_WRITE            1
#define LX_OPEN             2
#define LX_CLOSE            3
#define LX_FSTAT            5
#define LX_POLL             7
#define LX_LSEEK            8
#define LX_MMAP             9
#define LX_MPROTECT         10
#define LX_MUNMAP           11
#define LX_BRK              12
#define LX_MADVISE          28
#define LX_RT_SIGACTION     13
#define LX_RT_SIGPROCMASK   14
#define LX_IOCTL            16
#define LX_ACCESS           21
#define LX_DUP              32
#define LX_DUP2             33
#define LX_NANOSLEEP        35
#define LX_GETPID           39
#define LX_EXECVE           59
#define LX_EXIT             60
#define LX_UNAME            63
#define LX_FCNTL            72
#define LX_GETCWD           79
#define LX_CHDIR            80
#define LX_READLINK         89
#define LX_GETTIMEOFDAY     96
#define LX_GETUID           102
#define LX_GETGID           104
#define LX_GETEUID          107
#define LX_GETEGID          108
#define LX_ARCH_PRCTL       158
#define LX_GETTID           186
#define LX_FUTEX            202
#define LX_SET_TID_ADDRESS  218
#define LX_CLOCK_GETTIME    228
#define LX_EXIT_GROUP       231
#define LX_SET_ROBUST_LIST  273
#define LX_PRLIMIT64        302
#define LX_GETRANDOM        318

#define LX_AT_FDCWD         (-100)
#define LX_AT_NULL          0
#define LX_AT_PHDR          3
#define LX_AT_PHENT         4
#define LX_AT_PHNUM         5
#define LX_AT_PAGESZ        6
#define LX_AT_ENTRY         9
#define LX_AT_UID           11
#define LX_AT_EUID          12
#define LX_AT_GID           13
#define LX_AT_EGID          14
#define LX_AT_RANDOM        25
#define LX_AT_HWCAP         16

#define LX_ARCH_SET_FS      0x1002

#define LX_ENOSYS           38
#define LX_ENOENT           2
#define LX_EBADF            9
#define LX_EINVAL           22
#define LX_ENOTTY           25
#define LX_EIO              5

typedef struct {
    UINT64 rax, rdi, rsi, rdx, r10, r8, r9;
    UINT64 rbx, rbp, r12, r13, r14, r15;
    UINT64 rip, cs, rflags, rsp, ss;
} LinuxSyscallFrame;

typedef struct {
    UINT64 rsp;
    UINT64 retval;
} LinuxContext;

int linux_run(const CHAR16 *path);
int linux_is_elf(const void *data, UINTN size);
int linux_is_exec(const void *data, UINTN size);
int linux_load_library(const CHAR16 *path);
UINT64 linux_syscall_dispatch(LinuxSyscallFrame *f);
void linux_set_kernel_stack(void *top);
void linux_return_to_kernel(UINT64 code);
void linux_enable_syscall(void);
int  linux_enter(void *entry, void *stack);
extern void linux_syscall_entry(void);

#endif
