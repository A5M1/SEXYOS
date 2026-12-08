/**
 * @file src/apps/ls.c
 * @brief ls module for SexyOS.
 */
#include "lp/lp.h"

LP_API int main(CHAR16 *arg)
{
    CHAR16 *path = arg;
    if (path[0] == 0)
        path = (CHAR16*)L"/";

    void *dir = open_dir(path);
    if (!dir) {
        print(L"ls: cannot open ");
        print(path);
        print(L"\r\n");
        return -1;
    }

    CHAR16 name[128];
    while (read_dir(dir, name, 128)) {
        print(name);
        print(L"  ");
    }
    print(L"\r\n");

    close_dir(dir);
    return 0;
}
