/**
 * @file src/include/lp/types.h
 * @brief types module for SexyOS.
 */
#ifndef LP_TYPES_H
#define LP_TYPES_H

typedef unsigned char      UINT8;
typedef signed char        INT8;
typedef unsigned short     UINT16;
typedef signed short       INT16;
typedef unsigned int       UINT32;
typedef signed int         INT32;
typedef unsigned long long UINT64;
typedef signed long long   INT64;

typedef UINT64 UINTN;
typedef INT64  INTN;

typedef UINT8  BOOLEAN;
typedef UINT8  CHAR8;
typedef UINT16 CHAR16;

#if defined(__x86_64__) || defined(__amd64__)
#  define KAPI_API __attribute__((ms_abi))
#  define USER_API __attribute__((sysv_abi))
#  if defined(SEXYOS_USER)
#    define LP_API
#  else
#    define LP_API __attribute__((ms_abi))
#  endif
#else
#  define KAPI_API
#  define USER_API
#  define LP_API
#endif

#ifndef NULL
#define NULL ((void*)0)
#endif

#endif
