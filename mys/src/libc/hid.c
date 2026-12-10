/**
 * @file src/libc/hid.c
 * @brief input helpers over syscalls
 */
#include "syscall.h"
#include "lp/hid.h"
#include "lp/usyscall.h"

int hid_read_key(HIDKey *key)
{
    long r;
    if (!key) return -1;
    r = __usys3(SYS_NT_READ_KEY_EVENT, (long)(UINTN)key, 0, 0);
    return (int)r;
}

int hid_wait_key(HIDKey *key, UINT64 timeout_ms)
{
    UINT64 waited = 0;
    for (;;) {
        if (hid_read_key(key) == 0) return 0;
        if (timeout_ms && waited >= timeout_ms) return -1;
        __usys0(SYS_YIELD);
        if (timeout_ms) ++waited;
    }
}

int hid_read_mouse(HIDMouse *mouse)
{
    long r;
    if (!mouse) return -1;
    r = __usys3(SYS_NT_READ_MOUSE, (long)(UINTN)mouse, 0, 0);
    return (int)r;
}
