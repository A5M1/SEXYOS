/**
 * @file src/apps/rand.c
 * @brief rand module for SexyOS.
 */
#include <lp/lp.h>

int main(CHAR16 *arg)
{
    UINT8 buf[32];
    UINTN i;
    void *f;
    (void)arg;

    f = open_file(L"/dev/urandom", LP_OPEN_READ);
    if (!f) {
        print(L"urandom: unavailable\r\n");
        return -1;
    }
    read_file(f, buf, sizeof(buf));
    close_file(f);

    for (i = 0; i < sizeof(buf); ++i) {
        print_hex_byte(buf[i]);
        print_char((i & 7) == 7 ? L'\n' : L' ');
    }
    return 0;
}
