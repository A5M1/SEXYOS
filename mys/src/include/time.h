/**
 * @file src/include/time.h
 * @brief time module for SexyOS.
 */
#ifndef SEXYOS_TIME_H
#define SEXYOS_TIME_H

#include "sys/types.h"

struct timespec {
    time_t tv_sec;
    long   tv_nsec;
};

struct timeval {
    time_t tv_sec;
    long   tv_usec;
};

#define CLOCK_REALTIME 0

time_t time(time_t *tloc);
int    gettimeofday(struct timeval *tv, void *tz);
int    clock_gettime(int clockid, struct timespec *tp);

#endif
