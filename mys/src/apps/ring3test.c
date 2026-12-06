/**
 * @file src/apps/ring3test.c
 * @brief ring3test module for SexyOS.
 */
#include "lp/types.h"

extern long __usys3(long nr, long a0, long a1, long a2);

int main(void)
{
    static const char msg[] = "ring3test: real ELF running at CPL3\n";
    __usys3(1, 1, (long)(UINTN)msg, (long)(sizeof(msg) - 1));
    __usys3(60, 0, 0, 0);
    return 0;
}
