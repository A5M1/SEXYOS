/**
 * @file src/apps/fmttest.c
 * @brief fmttest module for SexyOS.
 */
#include "lp/types.h"
#include "lp/stdio.h"

extern long __usys3(long nr, long a0, long a1, long a2);

int main(void)
{
    char b[192];
    int n = snprintf(b, sizeof(b),
                     "fmttest: d=%d x=%#x s=%s w=%5u l=%-3s p=%p f=%.2f\n",
                     -42, 0xBEEF, "ok", 7u, "ab", (void*)0x1234, 3.14159);

    if (n < 0) n = 0;
    if ((UINTN)n > sizeof(b) - 1) n = (int)(sizeof(b) - 1);
    __usys3(1, 1, (long)(UINTN)b, (long)n);
    __usys3(60, 0, 0, 0);
    return 0;
}
