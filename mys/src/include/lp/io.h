/**
 * @file src/include/lp/io.h
 * @brief io module for SexyOS.
 */
#ifndef LP_IO_H
#define LP_IO_H

#include "lp/types.h"

#define LP_OPEN_READ   0x0000000000000001ULL
#define LP_OPEN_WRITE  0x0000000000000002ULL
#define LP_OPEN_CREATE 0x8000000000000000ULL

LP_API void  *alloc(UINTN size);
LP_API void   free(void *ptr);

LP_API void  *open_file(const CHAR16 *path, UINT64 mode);
LP_API UINTN  get_file_size(void *handle);
LP_API UINTN  read_file(void *handle, void *buffer, UINTN size);
LP_API UINTN  write_file(void *handle, const void *buffer, UINTN size);
LP_API void   close_file(void *handle);
LP_API void  *create_file(const CHAR16 *path);
LP_API void   delete_file(const CHAR16 *path);
LP_API void   lp_urandom(void *buf, UINTN len);

LP_API int    lp_spawn(const CHAR16 *path);
LP_API int    lp_spawn_arg(const CHAR16 *path, const CHAR16 *arg);
LP_API int    lp_spawn_sync(const CHAR16 *path);
LP_API int    lp_spawn_window(const CHAR16 *path, int surface_id);

typedef struct {
    int   pid;
    int   state;
    UINTN pages;
    char  name[32];
} LPTaskInfo;

LP_API int    lp_window_open(int w, int h, UINT32 **pixels, UINTN *sw,
                             UINTN *sh, UINTN *stride);
LP_API void   lp_window_close(int id);
LP_API int    lp_task_list(LPTaskInfo *out, int max);
LP_API int    lp_task_kill(int pid);
LP_API void   lp_set_focus(int pid);

LP_API void  *open_dir(const CHAR16 *path);
LP_API int    read_dir(void *handle, CHAR16 *name, UINTN maxlen);
LP_API void   close_dir(void *handle);

LP_API UINT64 get_file_position(void *handle);
LP_API void   set_file_position(void *handle, UINT64 pos);
LP_API void   flush_file(void *handle);

#endif
