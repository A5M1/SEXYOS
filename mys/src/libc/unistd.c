/**
 * @file src/libc/unistd.c
 * @brief POSIX unistd syscall wrappers
 */
#include "unistd.h"
#include "fcntl.h"
#include "errno.h"
#include "time.h"
#include "syscall.h"
#include "lp/usyscall.h"

static ssize_t check(long r)
{
    if (r < 0) { errno = (int)-r; return (ssize_t)-1; }
    return (ssize_t)r;
}

ssize_t read(int fd, void *buf, size_t count)
{
    return check(__usys3(SYS_READ, fd, (long)(UINTN)buf, (long)count));
}

ssize_t write(int fd, const void *buf, size_t count)
{
    return check(__usys3(SYS_WRITE, fd, (long)(UINTN)buf, (long)count));
}

int close(int fd)
{
    long r = __usys3(SYS_CLOSE, fd, 0, 0);
    if (r < 0) { errno = (int)-r; return -1; }
    return 0;
}

off_t lseek(int fd, off_t offset, int whence)
{
    long r = __usys3(SYS_LSEEK, fd, (long)offset, whence);
    if (r < 0) { errno = (int)-r; return (off_t)-1; }
    return (off_t)r;
}

int open(const char *path, int flags, ...)
{
    long r = __usys3(SYS_OPEN, (long)(UINTN)path, flags, 0);
    if (r < 0) { errno = (int)-r; return -1; }
    return (int)r;
}

pid_t getpid(void)
{
    long r = __usys3(SYS_GETPID, 0, 0, 0);
    if (r < 0) { errno = (int)-r; return -1; }
    return (pid_t)r;
}

void _exit(int status)
{
    __usys3(SYS_EXIT, status, 0, 0);
    for (;;) { }
}

unsigned int sleep(unsigned int seconds)
{
    struct timeval tv;
    time_t end;

    if (gettimeofday(&tv, 0) != 0) {
        __usys3(SYS_YIELD, 0, 0, 0);
        return seconds;
    }
    end = tv.tv_sec + (time_t)seconds;
    for (;;) {
        __usys3(SYS_YIELD, 0, 0, 0);
        if (gettimeofday(&tv, 0) != 0) break;
        if (tv.tv_sec >= end) break;
    }
    return 0;
}
