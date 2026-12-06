/**
 * @file src/libc/time.c
 * @brief POSIX time calls
 */
#include <time.h>
#include <errno.h>
#include <syscall.h>
#include "lp/usyscall.h"

int gettimeofday(struct timeval *tv, void *tz)
{
    UINT64 raw[2];
    long r;

    (void)tz;
    r = __usys3(SYS_GETTIMEOFDAY, (long)(UINTN)raw, 0, 0);
    if (r < 0) { errno = (int)-r; return -1; }
    if (tv) {
        tv->tv_sec = (time_t)raw[0];
        tv->tv_usec = (long)raw[1];
    }
    return 0;
}

time_t time(time_t *tloc)
{
    struct timeval tv;
    if (gettimeofday(&tv, 0) != 0) return (time_t)-1;
    if (tloc) *tloc = tv.tv_sec;
    return tv.tv_sec;
}

int clock_gettime(int clockid, struct timespec *tp)
{
    struct timeval tv;
    (void)clockid;
    if (gettimeofday(&tv, 0) != 0) return -1;
    if (tp) {
        tp->tv_sec = tv.tv_sec;
        tp->tv_nsec = tv.tv_usec * 1000;
    }
    return 0;
}
