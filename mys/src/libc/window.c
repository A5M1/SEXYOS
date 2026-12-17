/**
 * @file src/libc/window.c
 * @brief window surface and task helpers
 */
#include "lp/io.h"
#include "lp/usyscall.h"
#include "surface.h"
#include "syscall.h"

int lp_window_open(int w, int h, UINT32 **pixels, UINTN *sw, UINTN *sh, UINTN *stride) {
	SurfaceInfo info;
	long id = __usys3(SYS_NT_WINDOW_OPEN, w, h, (long)(UINTN)&info);
	if (id < 0)
		return -1;
	if (pixels)
		*pixels = (UINT32 *)(UINTN)info.pixels;
	if (sw)
		*sw = info.width;
	if (sh)
		*sh = info.height;
	if (stride)
		*stride = info.stride;
	return (int)id;
}

void lp_window_close(int id) { __usys3(SYS_NT_WINDOW_CLOSE, id, 0, 0); }

int lp_task_list(LPTaskInfo *out, int max) { return (int)__usys3(SYS_NT_TASKS, (long)(UINTN)out, max, 0); }

int lp_task_kill(int pid) { return (int)__usys3(SYS_NT_KILL, pid, 0, 0); }

void lp_set_focus(int pid) { __usys3(SYS_NT_SET_FOCUS, pid, 0, 0); }

int lp_window_should_close(void) {
	UINT64 info[2] = {0, 0};
	__usys3(SYS_NT_WINDOW_INFO, (long)(UINTN)info, 0, 0);
	return (int)info[0];
}

void lp_window_set_close(int pid) { __usys3(SYS_NT_WINDOW_SET_CLOSE, pid, 0, 0); }
