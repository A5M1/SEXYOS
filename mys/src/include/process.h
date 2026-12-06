/**
 * @file src/include/process.h
 * @brief process module for SexyOS.
 */
#ifndef SEXYOS_PROCESS_H
#define SEXYOS_PROCESS_H

#include "lp/types.h"

struct InterruptFrame;

#define PROC_MAX 8

typedef struct Process {
    int    pid;
    int    state;
    int    exit_code;
    int    is_task;
    UINT64 cr3;
    UINT64 entry;
    UINT64 ustack_top;
    UINT64 kstack_top;
    void  *image;
    UINTN  image_size;
} Process;

LP_API void     process_init(void);
LP_API Process *process_create(void);
LP_API void     process_destroy(Process *p);
LP_API Process *process_current(void);
LP_API int      process_wait(Process *p);
LP_API void     process_set_exit(int code);

LP_API int      process_run_elf(const CHAR16 *path);

LP_API int      process_spawn_task(const CHAR16 *path);

LP_API void     process_task_entry(void *arg);

LP_API void     process_ring3_smoke(void);

LP_API void     process_user_fault(struct InterruptFrame *f);

#endif
