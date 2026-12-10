/**
 * @file src/libc/sysinfo.c
 * @brief system information over syscalls
 */
#include "lp/sysinfo.h"
#include "lp/usyscall.h"
#include "syscall.h"

void lp_sysinfo(LPSysInfo *out) {
	if (!out)
		return;
	__usys3(SYS_NT_SYSINFO, (long)(UINTN)out, 0, 0);
}
