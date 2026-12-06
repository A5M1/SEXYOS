/**
 * @file src/apps/posixtest.c
 * @brief posixtest module for SexyOS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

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
    char file[64];
    int fd;
    int n;

    if (!p) {
        printf("posixtest: malloc failed\n");
        return 1;
    }
    strcpy(p, "posix");
    qsort(arr, 5, sizeof(int), cmp_int);

    printf("posixtest: pid=%d len=%d str=%s sorted=%d %d %d %d %d\n",
           (int)getpid(), (int)strlen(p), p,
           arr[0], arr[1], arr[2], arr[3], arr[4]);

    fd = open("/etc/motd", O_RDONLY);
    if (fd >= 0) {
        n = (int)read(fd, file, sizeof(file) - 1);
        if (n < 0) n = 0;
        file[n] = 0;
        close(fd);
        printf("posixtest: file=%d\n", n);
    } else {
        printf("posixtest: file open failed\n");
    }

    free(p);
    exit(0);
    return 0;
}
