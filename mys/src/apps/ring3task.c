/**
 * @file src/apps/ring3task.c
 * @brief ring3task module for SexyOS.
 */
#include "lp/types.h"

extern long __usys3(long nr, long a0, long a1, long a2);

#define SYS_WRITE 1
#define SYS_YIELD 24
#define SYS_EXIT  60

int main(void)
{
    static const char m1[] = "ring3task: tick 1 (CPL3)\n";
    static const char m2[] = "ring3task: tick 2 (CPL3)\n";
    static const char m3[] = "ring3task: tick 3 (CPL3)\n";

    __usys3(SYS_WRITE, 1, (long)(UINTN)m1, (long)(sizeof(m1) - 1));
    __usys3(SYS_YIELD, 0, 0, 0);
    __usys3(SYS_WRITE, 1, (long)(UINTN)m2, (long)(sizeof(m2) - 1));
    __usys3(SYS_YIELD, 0, 0, 0);
    __usys3(SYS_WRITE, 1, (long)(UINTN)m3, (long)(sizeof(m3) - 1));
    __usys3(SYS_YIELD, 0, 0, 0);
    __usys3(SYS_EXIT, 0, 0, 0);
    return 0;
}
