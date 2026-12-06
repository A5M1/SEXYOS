/**
 * @file src/include/sys/types.h
 * @brief types module for SexyOS.
 */
#ifndef SEXYOS_SYS_TYPES_H
#define SEXYOS_SYS_TYPES_H

#if !defined(_SIZE_T) && !defined(_SIZE_T_DEFINED)
#  define _SIZE_T
#  define _SIZE_T_DEFINED
typedef __SIZE_TYPE__ size_t;
#endif
#if !defined(_PTRDIFF_T) && !defined(_PTRDIFF_T_DEFINED)
#  define _PTRDIFF_T
#  define _PTRDIFF_T_DEFINED
typedef __PTRDIFF_TYPE__ ptrdiff_t;
#endif

typedef long          ssize_t;
typedef long          off_t;
typedef long          time_t;
typedef int           pid_t;
typedef unsigned int  mode_t;
typedef unsigned int  uid_t;
typedef unsigned int  gid_t;
typedef unsigned long ino_t;
typedef unsigned long dev_t;

#endif
