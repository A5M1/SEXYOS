/**
 * @file src/apps/ring3fault.c
 * @brief ring3fault module for SexyOS.
 */
#include "lp/types.h"

extern long __usys3(long nr, long a0, long a1, long a2);

int main(void)
{

    volatile UINT64 *bad = (volatile UINT64*)0x0000000000100000ULL;
    *bad = 1;
    __usys3(60, 0, 0, 0);
    return 0;
}
