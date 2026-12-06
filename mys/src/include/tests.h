/**
 * @file src/include/tests.h
 * @brief tests module for SexyOS.
 */
#ifndef SEXYOS_TESTS_H
#define SEXYOS_TESTS_H

#include "lp/types.h"

LP_API void kernel_selftest_early(void);
LP_API void kernel_selftest_ring3(void);
LP_API void kernel_selftest_apps(void);
LP_API void kernel_selftest_tasks(void);

#endif
