/**
 * @file src/apps/write.c
 * @brief write module for SexyOS.
 */
#include <lp/lp.h>

LP_API int main(CHAR16 *arg)
{
    CHAR16 *path = arg;
    while (*path && *path != L' ')
        path++;
    if (*path == L' ')
        *path++ = 0;
    while (*path == L' ')
        path++;

    void *fh = create_file(arg);
    if (!fh) {
        print(L"write: cannot create\r\n");
        return -1;
    }

    UINTN len = strlen16(path);
    write_file(fh, path, len * sizeof(CHAR16));
    close_file(fh);
    return 0;
}
