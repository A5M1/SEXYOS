/**
 * @file src/libc/spawn.c
 * @brief process spawning over syscalls
 */
#include "syscall.h"
#include "lp/io.h"
#include "lp/usyscall.h"

int lp_spawn(const CHAR16 *path)
{
    long r = __usys3(SYS_NT_SPAWN, (long)(UINTN)path, 0, 0);
    return (int)r;
}

int lp_spawn_arg(const CHAR16 *path, const CHAR16 *arg)
{
    long r = __usys3(SYS_NT_SPAWN, (long)(UINTN)path,
                     (long)(UINTN)(arg ? arg : L""), 0);
    return (int)r;
}

int lp_spawn_sync(const CHAR16 *path)
{
    long r = __usys3(SYS_NT_SPAWN_SYNC, (long)(UINTN)path, 0, 0);
    return (int)r;
}

int lp_spawn_window(const CHAR16 *path, int surface_id)
{
    long r = __usys3(SYS_NT_SPAWN_WINDOW, (long)(UINTN)path,
                     (long)surface_id, 0);
    return (int)r;
}
