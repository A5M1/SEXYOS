/**
 * @file src/kernel/handle.c
 * @brief handle/object table
 */
#include "handle.h"

static HandleTable gKernelHandles;

HandleTable *handle_kernel_table(void)
{
    return &gKernelHandles;
}

void handle_table_init(HandleTable *t)
{
    int i;
    if (!t) return;
    for (i = 0; i < HANDLE_MAX; ++i) {
        t->entries[i].used = 0;
        t->entries[i].type = OBJ_NONE;
        t->entries[i].gen = 0;
        t->entries[i].obj = 0;
        t->entries[i].close = 0;
    }
}

HANDLE handle_alloc(HandleTable *t, int type, void *obj, void (*close)(void *obj))
{
    int i;
    if (!t) return HANDLE_INVALID;
    for (i = 0; i < HANDLE_MAX; ++i) {
        HandleEntry *e = &t->entries[i];
        if (!e->used) {
            e->used = 1;
            e->type = type;
            e->obj = obj;
            e->close = close;
            e->gen = (UINT16)(e->gen + 1);
            if (e->gen == 0) e->gen = 1;
            return ((HANDLE)e->gen << 16) | (HANDLE)(i + 1);
        }
    }
    return HANDLE_INVALID;
}

void *handle_get(HandleTable *t, HANDLE h, int type)
{
    UINTN idx;
    UINT16 gen;
    HandleEntry *e;

    if (!t || h == HANDLE_INVALID) return 0;
    idx = (UINTN)(h & 0xFFFF);
    gen = (UINT16)(h >> 16);
    if (idx == 0 || idx > HANDLE_MAX) return 0;
    e = &t->entries[idx - 1];
    if (!e->used || e->gen != gen) return 0;
    if (type != OBJ_NONE && e->type != type) return 0;
    return e->obj;
}

int handle_close(HandleTable *t, HANDLE h)
{
    UINTN idx = (UINTN)(h & 0xFFFF);
    UINT16 gen = (UINT16)(h >> 16);
    HandleEntry *e;

    if (!t || idx == 0 || idx > HANDLE_MAX) return -SYS_EBADF;
    e = &t->entries[idx - 1];
    if (!e->used || e->gen != gen) return -SYS_EBADF;
    if (e->close && e->obj) e->close(e->obj);
    e->used = 0;
    e->type = OBJ_NONE;
    e->obj = 0;
    e->close = 0;
    return SYS_OK;
}

void handle_close_all(HandleTable *t)
{
    int i;
    if (!t) return;
    for (i = 0; i < HANDLE_MAX; ++i) {
        HandleEntry *e = &t->entries[i];
        if (!e->used) continue;
        if (e->close && e->obj) e->close(e->obj);
        e->used = 0;
        e->type = OBJ_NONE;
        e->obj = 0;
        e->close = 0;
    }
}
