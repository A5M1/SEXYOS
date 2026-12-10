/**
 * @file src/libc/file.c
 * @brief file and directory helpers over syscalls
 */
#include "fcntl.h"
#include "unistd.h"
#include "stdlib.h"
#include "string.h"
#include "syscall.h"
#include "lp/io.h"
#include "lp/usyscall.h"

static void to_path8(char *dst, UINTN cap, const CHAR16 *src)
{
    UINTN i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) {
        CHAR16 c = src[i++];
        dst[i - 1] = (c < 0x80) ? (char)c : '?';
    }
    dst[i] = 0;
}

static int flags_for_mode(UINT64 mode)
{
    int flags = O_RDONLY;
    if (mode & LP_OPEN_WRITE) flags = O_WRONLY;
    if (mode & LP_OPEN_CREATE) flags |= O_CREAT | O_TRUNC;
    return flags;
}

void *alloc(UINTN size)
{
    return malloc(size);
}

void *open_file(const CHAR16 *path, UINT64 mode)
{
    char path8[260];
    int fd;
    to_path8(path8, sizeof(path8), path);
    fd = open(path8, flags_for_mode(mode), 0644);
    return fd < 0 ? 0 : (void*)(INTN)fd;
}

UINTN get_file_size(void *handle)
{
    int fd = (int)(INTN)handle;
    off_t cur;
    off_t end;
    if (!handle) return 0;
    cur = lseek(fd, 0, SEEK_CUR);
    end = lseek(fd, 0, SEEK_END);
    if (cur >= 0) lseek(fd, cur, SEEK_SET);
    return end < 0 ? 0 : (UINTN)end;
}

UINTN read_file(void *handle, void *buffer, UINTN size)
{
    UINTN total = 0;
    if (!handle) return 0;
    while (total < size) {
        ssize_t n = read((int)(INTN)handle, (UINT8*)buffer + total, size - total);
        if (n <= 0) break;
        total += (UINTN)n;
    }
    return total;
}

UINTN write_file(void *handle, const void *buffer, UINTN size)
{
    UINTN total = 0;
    if (!handle) return 0;
    while (total < size) {
        ssize_t n = write((int)(INTN)handle, (const UINT8*)buffer + total, size - total);
        if (n <= 0) break;
        total += (UINTN)n;
    }
    return total;
}

void close_file(void *handle)
{
    if (handle) close((int)(INTN)handle);
}

void *create_file(const CHAR16 *path)
{
    return open_file(path, LP_OPEN_WRITE | LP_OPEN_CREATE);
}

void delete_file(const CHAR16 *path)
{
    (void)path;
}

void lp_urandom(void *buf, UINTN len)
{
    __usys3(SYS_NT_RANDOM, (long)(UINTN)buf, (long)len, 0);
}

void *open_dir(const CHAR16 *path)
{
    long h;
    if (!path) return 0;
    h = __usys3(SYS_NT_OPENDIR, (long)(UINTN)path, 0, 0);
    return h < 0 ? 0 : (void*)(UINTN)h;
}

int read_dir(void *handle, CHAR16 *name, UINTN maxlen)
{
    long r;
    if (!handle || !name || !maxlen) return 0;
    r = __usys3(SYS_NT_READDIR, (long)(UINTN)handle,
                (long)(UINTN)name, (long)maxlen);
    return r > 0 ? 1 : 0;
}

void close_dir(void *handle)
{
    if (handle)
        __usys3(SYS_NT_CLOSEDIR, (long)(UINTN)handle, 0, 0);
}

UINT64 get_file_position(void *handle)
{
    off_t pos;
    if (!handle) return 0;
    pos = lseek((int)(INTN)handle, 0, SEEK_CUR);
    return pos < 0 ? 0 : (UINT64)pos;
}

void set_file_position(void *handle, UINT64 pos)
{
    if (handle) lseek((int)(INTN)handle, (off_t)pos, SEEK_SET);
}

void flush_file(void *handle)
{
    (void)handle;
}
