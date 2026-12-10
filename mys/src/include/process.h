/**
 * @file src/include/process.h
 * @brief process module for SexyOS.
 */
#ifndef SEXYOS_PROCESS_H
#define SEXYOS_PROCESS_H

#include "lp/types.h"
#include "handle.h"

struct InterruptFrame;

#define PROC_MAX 8
#define PROC_MAX_REGIONS 32
#define PROC_MAX_FDS 32

typedef struct {
    UINT64 va;
    UINT64 pa;
    UINTN  pages;
    int    flags;
    int    owned;
} ProcessRegion;

typedef struct Process {
    int    pid;
    int    state;
    int    exit_code;
    char   name[32];
    int    is_task;
    int    window_id;
    UINT64 cr3;
    UINT64 entry;
    UINT64 image_base;
    UINT64 ustack_base;
    UINT64 ustack_top;
    UINT64 kstack_top;
    UINT64 mmap_next;
    void  *kstack;
    void  *image;
    UINTN  image_size;
    ProcessRegion regions[PROC_MAX_REGIONS];
    int    region_count;
    HandleTable handles;
    HANDLE fds[PROC_MAX_FDS];
} Process;

LP_API void     process_init(void);
LP_API Process *process_create(void);
LP_API void     process_destroy(Process *p);
LP_API Process *process_current(void);
LP_API void     process_set_current(Process *p);
LP_API int      process_wait(Process *p);
LP_API void     process_set_exit(int code);

LP_API int      process_map_region(Process *p, UINT64 va, UINT64 pa,
                                   UINTN pages, int flags);
LP_API int      process_map_region_ex(Process *p, UINT64 va, UINT64 pa,
                                      UINTN pages, int flags, int owned);
LP_API int      process_unmap_region(Process *p, UINT64 va, UINTN pages);
LP_API HANDLE   process_fd_get(Process *p, int fd);
LP_API int      process_fd_set(Process *p, int fd, HANDLE h);
LP_API void     process_fd_clear(Process *p, int fd);

LP_API int      process_run_elf(const CHAR16 *path);
LP_API int      process_elf_supported(const void *data, UINTN size);

LP_API int      process_spawn_task(const CHAR16 *path);
LP_API int      process_spawn_window(const CHAR16 *path, int surface_id);

typedef struct {
    int   pid;
    int   state;
    UINTN pages;
    char  name[32];
} ProcessInfo;

LP_API int      process_list(ProcessInfo *out, int max);
LP_API int      process_kill(int pid);
LP_API void     process_reap(void);

LP_API void     process_task_entry(void *arg);

LP_API void     process_ring3_smoke(void);

LP_API void     process_user_fault(struct InterruptFrame *f);

#endif
