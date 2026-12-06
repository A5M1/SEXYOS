/**
 * @file src/include/lp/usyscall.h
 * @brief usyscall module for SexyOS.
 */
#ifndef LP_USYSCALL_H
#define LP_USYSCALL_H

long __usys0(long nr);
long __usys3(long nr, long a0, long a1, long a2);
long __usys6(long nr, long a0, long a1, long a2, long a3, long a4, long a5);

#endif
