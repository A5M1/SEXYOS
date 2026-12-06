/**
 * @file src/include/ring3.h
 * @brief ring3 module for SexyOS.
 */
#ifndef SEXYOS_RING3_H
#define SEXYOS_RING3_H

#include "lp/types.h"

LP_API void ring3_enter(void *entry, void *stack_top, void *arg);
LP_API void ring3_leave(UINT64 code);

extern UINT8 ring3_test_start[];
extern UINT8 ring3_test_end[];

#endif
