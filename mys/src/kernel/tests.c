/**
 * @file src/kernel/tests.c
 * @brief kernel self-tests
 */
#include "efi_types.h"
#include "asm.h"
#include "kernel_api.h"
#include "paging.h"
#include "pmm.h"
#include "syscall.h"
#include "process.h"
#include "tests.h"

extern int  kernel_spawn(const CHAR16 *path);
extern int  kernel_task_create(void (*entry)(void *), void *arg);
extern void kernel_yield(void);

static void serial_hex(UINT64 value)
{
    char buf[19];
    int i;
    buf[0] = '0'; buf[1] = 'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = "0123456789abcdef"[(value >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    serial_write(buf);
}

static void log_hex(const char *label, UINT64 value)
{
    serial_write(label);
    serial_hex(value);
    serial_write("\n");
}

void kernel_selftest_early(void)
{
    void *a, *b;

    paging_selftest();
    a = pmm_alloc_pages(2);
    if (a) {
        memset(a, 0x5A, 2 * 0x1000);
        pmm_free_pages(a, 2);
    }
    b = pmm_alloc_pages(2);
    if (a && b)
        serial_write("pmm selftest: ok\n");
    else
        serial_write("pmm selftest: FAILED\n");
    if (b) pmm_free_pages(b, 2);
}

void kernel_selftest_ring3(void)
{
    int rc, tid;

    syscall_selftest();
    process_ring3_smoke();

    rc = process_run_elf(L"\\bin\\ring3test.sexe");
    log_hex("[ring3] elf rc=", (UINT64)(INT64)rc);

    rc = process_run_elf(L"\\bin\\fmttest.sexe");
    log_hex("[ring3] fmt rc=", (UINT64)(INT64)rc);

    rc = process_run_elf(L"\\bin\\posixtest.sexe");
    log_hex("[ring3] posix rc=", (UINT64)(INT64)rc);

    rc = process_run_elf(L"\\bin\\ls.sexe");
    log_hex("[ring3] ls rc=", (UINT64)(INT64)rc);

    rc = process_run_elf(L"\\bin\\surftest.sexe");
    log_hex("[ring3] surface rc=", (UINT64)(INT64)rc);

    rc = process_run_elf(L"\\bin\\gfxtest.sexe");
    log_hex("[ring3] gfx rc=", (UINT64)(INT64)rc);

    rc = process_run_elf(L"\\bin\\ring3fault.sexe");
    log_hex("[ring3] fault rc=", (UINT64)(INT64)rc);

    tid = process_spawn_task(L"\\bin\\ring3task.sexe");
    log_hex("[ring3] task id=", (UINT64)(INT64)tid);
}

void kernel_selftest_apps(void)
{
    UINTN size = 0, i, n = 0;
    char *data = (char*)kapi_load_file(L"\\etc\\app-test", &size);
    char line[128];

    if (!data) return;
    serial_write("[test] app matrix start\n");
    for (i = 0; i <= size; ++i) {
        char c = (i < size) ? data[i] : '\n';
        if (c == '\r') continue;
        if (c == '\n') {
            char *p = line;
            line[n] = 0;
            n = 0;
            while (*p == ' ' || *p == '\t') p++;
            if (*p && *p != '#') {
                CHAR16 path[128];
                int k = 0;
                while (*p && k < 127) path[k++] = (CHAR16)(UINT8)*p++;
                path[k] = 0;
                serial_write("[test] run ");
                serial_write16(path);
                serial_write("\n");
                log_hex("[test] result ", (UINT64)(INT64)kernel_spawn(path));
            }
        } else if (n < sizeof(line) - 1) {
            line[n++] = c;
        }
    }
    kapi_free(data);
    serial_write("[test] app matrix done\n");
}

static volatile int gTaskTestDone;

static void task_test_entry(void *arg)
{
    int ch = (int)(UINTN)arg;
    const char *label = ch ? "B\n" : "A\n";
    int i;

    for (i = 0; i < 4; ++i) {
        serial_write("task ");
        serial_write(label);
        kernel_yield();
    }
    serial_write("task child finished\n");
    ++gTaskTestDone;
}

void kernel_selftest_tasks(void)
{
    int a, b;

    gTaskTestDone = 0;
    a = kernel_task_create(task_test_entry, (void*)(UINTN)0);
    b = kernel_task_create(task_test_entry, (void*)(UINTN)1);
    if (a < 0 || b < 0) {
        serial_write("task selftest: create failed\n");
        return;
    }
    while (gTaskTestDone < 2)
        kernel_yield();
    serial_write("task selftest: ok\n");
}
