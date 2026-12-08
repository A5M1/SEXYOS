/**
 * @file src/libc/sysinfo.c
 * @brief system information over syscalls
 */
#include "syscall.h"
#include "lp/sysinfo.h"
#include "lp/usyscall.h"

void lp_sysinfo(LPSysInfo *out)
{
    if (!out) return;
    __usys3(SYS_NT_SYSINFO, (long)(UINTN)out, 0, 0);
}
