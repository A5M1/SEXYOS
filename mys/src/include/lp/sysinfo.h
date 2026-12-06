/**
 * @file src/include/lp/sysinfo.h
 * @brief sysinfo module for SexyOS.
 */
#ifndef LP_SYSINFO_H
#define LP_SYSINFO_H

#include "lp/types.h"

typedef struct {
    char   os_name[32];
    char   os_version[16];
    char   arch[16];
    char   cpu_vendor[16];
    char   cpu_brand[64];
    UINT32 cpu_cores;
    UINT64 memory_bytes;
    UINT32 screen_width;
    UINT32 screen_height;
    UINT64 uptime_seconds;
    UINT64 boot_epoch;
} LPSysInfo;

LP_API void lp_sysinfo(LPSysInfo *out);

#endif
