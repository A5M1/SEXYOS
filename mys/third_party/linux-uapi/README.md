# Linux UAPI reference files

These files are vendored only as **reference material** for the Linux ABI
compatibility layer in `src/compat/linux.c`.

| File | Origin | License |
|------|--------|---------|
| `syscall_64.tbl` | `arch/x86/entry/syscalls/syscall_64.tbl` | GPL-2.0 |
| `errno-base.h` | `include/uapi/asm-generic/errno-base.h` | GPL-2.0 WITH Linux-syscall-note |
| `errno.h` | `include/uapi/asm-generic/errno.h` | GPL-2.0 WITH Linux-syscall-note |

Source: <https://github.com/torvalds/linux> (`master`, retrieved 2026-11-22).

The Linux UAPI headers carry the `Linux-syscall-note` exception, which allows
their syscall/ABI constants to be used by non-GPL programs. No Linux kernel
implementation code is linked into SexyOS; the compatibility layer reimplements
the syscall surface against SexyOS services.

If you redistribute these files, keep this notice and the original license
terms. See `COPYING` in the Linux source tree for the full GPL-2.0 text:
<https://www.kernel.org/doc/html/latest/process/license-rules.html>
