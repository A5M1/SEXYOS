/**
 * @file src/apps/hexdump.c
 * @brief hexdump module for SexyOS.
 */
#include <lp/lp.h>

LP_API int main(CHAR16 *arg)
{
    void *fh = open_file(arg, LP_OPEN_READ);
    if (!fh) {
        print(L"hexdump: not found\r\n");
        return -1;
    }

    UINTN size = get_file_size(fh);
    UINT8 *data = alloc(size);
    if (!data) {
        close_file(fh);
        print(L"hexdump: out of memory\r\n");
        return -1;
    }

    read_file(fh, data, size);
    close_file(fh);

    UINTN i;
    for (i = 0; i < size; ++i) {
        if (i % 16 == 0) {
            if (i)
                print(L"\r\n");
            print_hex_64(i);
            print(L"  ");
        }
        print_hex_byte(data[i]);
        print(L" ");
        if (i % 16 == 7)
            print(L" ");
    }
    print(L"\r\n");

    free(data);
    return 0;
}
