/**
 * @file src/include/handle.h
 * @brief handle module for SexyOS.
 */
#ifndef SEXYOS_HANDLE_H
#define SEXYOS_HANDLE_H

#include "syscall.h"

#define OBJ_NONE     0
#define OBJ_FILE     1
#define OBJ_PROCESS  2
#define OBJ_SURFACE  3
#define OBJ_WINDOW   4
#define OBJ_EVENT    5
#define OBJ_DIR      6

#define HANDLE_MAX   64

typedef struct {
    int   used;
    int   type;
    UINT16 gen;
    void *obj;
    void (*close)(void *obj);
} HandleEntry;

typedef struct {
    HandleEntry entries[HANDLE_MAX];
} HandleTable;

LP_API void    handle_table_init(HandleTable *t);
LP_API HANDLE  handle_alloc(HandleTable *t, int type, void *obj,
                            void (*close)(void *obj));
LP_API void   *handle_get(HandleTable *t, HANDLE h, int type);
LP_API int     handle_close(HandleTable *t, HANDLE h);
LP_API void    handle_close_all(HandleTable *t);

LP_API HandleTable *handle_kernel_table(void);

#endif
