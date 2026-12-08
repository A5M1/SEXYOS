/**
 * @file src/apps/cat.c
 * @brief cat module for SexyOS.
 */
#include "lp/lp.h"

LP_API int main(CHAR16 *arg)
{
    void *fh = open_file(arg, LP_OPEN_READ);
    if (!fh) {
        print(L"cat: file not found\r\n");
        return -1;
    }

    UINTN size = get_file_size(fh);
    CHAR16 *buf = alloc(size);
    if (!buf) {
        close_file(fh);
        print(L"cat: out of memory\r\n");
        return -1;
    }

    read_file(fh, buf, size);
    close_file(fh);

    UINTN i;
    for (i = 0; i < size / 2; ++i) {
        if (buf[i] == L'\n')
            print(L"\r\n");
        else
            print_char(buf[i]);
    }

    free(buf);
    return 0;
}
