/**
 * @file src/apps/posixtest.c
 * @brief posixtest module for SexyOS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int cmp_int(const void *a, const void *b)
{
    int x = *(const int*)a;
    int y = *(const int*)b;
    return (x > y) - (x < y);
}

int main(void)
{
    int arr[5] = { 5, 1, 4, 2, 3 };
    char *p = (char*)malloc(32);

    if (!p) {
        printf("posixtest: malloc failed\n");
        return 1;
    }
    strcpy(p, "posix");
    qsort(arr, 5, sizeof(int), cmp_int);

    printf("posixtest: pid=%d len=%d str=%s sorted=%d %d %d %d %d\n",
           (int)getpid(), (int)strlen(p), p,
           arr[0], arr[1], arr[2], arr[3], arr[4]);

    free(p);
    exit(0);
    return 0;
}
