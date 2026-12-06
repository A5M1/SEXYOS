/**
 * @file src/kernel/os.c
 * @brief kernel entry, boot services, scheduler and shell
 */
#include "efi_types.h"
#include "elf.h"
#include "asm.h"
#include "lp/hid.h"
#include "linux_abi.h"
#include "crypto.h"
#include "gdt.h"
#include "paging.h"
#include "syscall.h"
#include "process.h"
#include "tests.h"
#include "kplatform.h"
#include "shell.h"
#include "lp/gfx.h"

EFI_GUID gEfiLoadedImageProtocolGuid = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
EFI_GUID gEfiSimpleFileSystemProtocolGuid = {0x964e5b22, 0x6459, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
EFI_GUID gEfiFileInfoGuid = {0x09576e92, 0x6d3f, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};

#define PAGE_SIZE 0x1000
#define APP_STACK_PAGES 16

extern LP_API UINT64 app_call(void *entry, void *arg, void *stack_top);

static EFI_SYSTEM_TABLE *gST;
static EFI_HANDLE gImageHandle;
static UINT64 gBootEpoch;
static UINT64 gMemoryBytes;

static void klog_hex(const char *label, UINT64 value);
static void kdec(UINT64 v);
LP_API UINT64 kapi_epoch(void);
LP_API int kernel_spawn(const CHAR16 *path);
LP_API int kernel_spawn_arg(const CHAR16 *path, const CHAR16 *arg);
LP_API int kernel_spawn_task_arg(const CHAR16 *path, const CHAR16 *arg);
LP_API int kernel_spawn_task(const CHAR16 *path);
static int gConsoleToScreen = 1;
static CHAR16 gCwd[256] = L"\\";

static int gSpawnAsTask;
static int task_create(void (*entry)(void *), void *arg);
static void task_yield(void);
LP_API void kernel_yield(void);

static void klog_hex(const char *label, UINT64 value)
{
    char buf[19];
    int i;
    buf[0] = '0'; buf[1] = 'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = "0123456789abcdef"[(value >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    serial_write("[");
    kdec(kapi_epoch());
    serial_write("] [kernel] ");
    serial_write(label);
    serial_write(buf);
    serial_write("\n");
    if (gConsoleToScreen && gST && gST->ConOut) {
        CHAR16 line[2] = {0, 0};
        const char *p = "[kernel] ";
        while (*p) { line[0] = (CHAR16)*p++; gST->ConOut->OutputString(gST->ConOut, line); }
        p = label;
        while (*p) { line[0] = (CHAR16)*p++; gST->ConOut->OutputString(gST->ConOut, line); }
        p = buf;
        while (*p) { line[0] = (CHAR16)*p++; gST->ConOut->OutputString(gST->ConOut, line); }
        line[0] = L'\r'; gST->ConOut->OutputString(gST->ConOut, line);
        line[0] = L'\n'; gST->ConOut->OutputString(gST->ConOut, line);
    }
}

static void klog(const char *s)
{
    serial_write("[");
    kdec(kapi_epoch());
    serial_write("] [kernel] ");
    serial_write(s);
    serial_write("\n");
    if (gConsoleToScreen && gST && gST->ConOut) {
        CHAR16 line[2] = {0, 0};
        const char *p = "[kernel] ";
        while (*p) { line[0] = (CHAR16)*p++; gST->ConOut->OutputString(gST->ConOut, line); }
        p = s;
        while (*p) { line[0] = (CHAR16)*p++; gST->ConOut->OutputString(gST->ConOut, line); }
        line[0] = L'\r'; gST->ConOut->OutputString(gST->ConOut, line);
        line[0] = L'\n'; gST->ConOut->OutputString(gST->ConOut, line);
    }
}

typedef struct {
    const char *name;
    void *addr;
} SymbolEntry;

static SymbolEntry *gSymbols;
static UINTN gSymbolCount;
static UINTN gSymbolCapacity;

static void *alloc_pages(UINTN pages, int type)
{
    void *p;
    (void)type;
    p = kplatform_alloc_pages(pages);
    if (p) memset(p, 0, pages * PAGE_SIZE);
    return p;
}

static void free_pages(void *addr, UINTN pages)
{
    kplatform_free_pages(addr, pages);
}

static void *efi_alloc(UINTN size)
{
    return kplatform_alloc(size);
}

static void efi_free(void *p)
{
    kplatform_free(p);
}

static UINT64 count_memory(void)
{
    return kplatform_memory_bytes();
}

static void *load_file(const CHAR16 *path, UINTN *out_size);
LP_API void *kapi_load_file(const CHAR16 *path, UINTN *size) { return load_file(path, size); }
LP_API void *kapi_alloc_pages(UINTN pages, int type) { return alloc_pages(pages, type); }
LP_API void  kapi_free_pages(void *addr, UINTN pages) { free_pages(addr, pages); }
LP_API void *kapi_alloc(UINTN size) { return efi_alloc(size); }
LP_API void  kapi_free(void *p) { efi_free(p); }
LP_API void *kapi_system_table(void) { return gST; }
LP_API void *kapi_image_handle(void) { return gImageHandle; }

static EfiCsprng gRng;
static int gRngReady;

LP_API void kapi_random(void *buf, UINTN len)
{
    if (!gRngReady) {
        EfiCsprngInit(&gRng);
        gRngReady = 1;
    }
    EfiCsprngBytes(&gRng, (UINT8*)buf, len);
}

LP_API UINT64 kapi_memory_bytes(void) { return gMemoryBytes; }

LP_API UINT64 kapi_uptime_seconds(void)
{
    UINT64 now = kapi_epoch();
    return now > gBootEpoch ? now - gBootEpoch : 0;
}

LP_API UINT64 kapi_epoch(void)
{
    return kplatform_epoch();
}

static void kdec(UINT64 v)
{
    char buf[21];
    int i = 20;
    buf[i] = 0;
    if (!v) { serial_write("0"); return; }
    while (v && i > 0) { buf[--i] = (char)('0' + (v % 10)); v /= 10; }
    serial_write(&buf[i]);
}

static void print(const CHAR16 *s)
{
    if (gConsoleToScreen)
        kplatform_console_write(s);
    serial_write16(s);
}

static void print_char(CHAR16 c)
{
    CHAR16 buf[2];
    buf[0] = c; buf[1] = 0;
    print(buf);
}

LP_API void kapi_print(const CHAR16 *s)
{
    print(s);
}

typedef struct {
    void *data;
    UINTN size;
    UINTN pos;
    int owned;
    int urandom;
} KFileHandle;

static int path_is_urandom(const CHAR16 *path)
{
    return path && (strcmp16(path, L"\\dev\\urandom") == 0 ||
                    strcmp16(path, L"/dev/urandom") == 0 ||
                    strcmp16(path, L"dev/urandom") == 0 ||
                    strcmp16(path, L"\\dev\\random") == 0 ||
                    strcmp16(path, L"/dev/random") == 0 ||
                    strcmp16(path, L"dev/random") == 0);
}

LP_API void *kapi_open_file(const CHAR16 *path, UINT64 mode)
{
    KFileHandle *f;
    UINTN size = 0;
    void *data = 0;

    (void)mode;
    if (!path) return 0;
    if (!path_is_urandom(path)) {
        data = kplatform_load_file(path, &size);
        if (!data) return 0;
    }
    f = (KFileHandle*)kplatform_alloc(sizeof(KFileHandle));
    if (!f) {
        if (data) kplatform_free(data);
        return 0;
    }
    f->data = data;
    f->size = size;
    f->pos = 0;
    f->owned = data ? 1 : 0;
    f->urandom = data ? 0 : 1;
    return f;
}

LP_API UINTN kapi_get_file_size(void *handle)
{
    KFileHandle *f = (KFileHandle*)handle;
    return f ? f->size : 0;
}

LP_API UINTN kapi_read_file(void *handle, void *buffer, UINTN size)
{
    KFileHandle *f = (KFileHandle*)handle;
    UINTN n;

    if (!f || !buffer) return 0;
    if (f->urandom) {
        kapi_random(buffer, size);
        return size;
    }
    if (f->pos >= f->size) return 0;
    n = f->size - f->pos;
    if (n > size) n = size;
    memcpy(buffer, (UINT8*)f->data + f->pos, n);
    f->pos += n;
    return n;
}

LP_API UINTN kapi_write_file(void *handle, const void *buffer, UINTN size)
{
    (void)handle; (void)buffer; (void)size;
    return 0;
}

LP_API void kapi_close_file(void *handle)
{
    KFileHandle *f = (KFileHandle*)handle;
    if (!f) return;
    if (f->owned && f->data) kplatform_free(f->data);
    kplatform_free(f);
}

LP_API UINT64 kapi_get_file_position(void *handle)
{
    KFileHandle *f = (KFileHandle*)handle;
    return f ? f->pos : 0;
}

LP_API void kapi_set_file_position(void *handle, UINT64 pos)
{
    KFileHandle *f = (KFileHandle*)handle;
    if (f && pos <= f->size) f->pos = (UINTN)pos;
}

LP_API void kapi_flush_file(void *handle) { (void)handle; }
LP_API void *kapi_open_dir(const CHAR16 *path) { return kplatform_open_dir(path); }
LP_API int kapi_read_dir(void *handle, CHAR16 *name, UINTN maxlen)
{
    return kplatform_read_dir(handle, name, maxlen);
}
LP_API void kapi_close_dir(void *handle) { kplatform_close_dir(handle); }
LP_API void *kapi_create_file(const CHAR16 *path) { (void)path; return 0; }
LP_API void kapi_delete_file(const CHAR16 *path) { (void)path; }

LP_API int kapi_read_key(CHAR16 *unicode, UINT16 *scancode)
{
    KPlatformKey key;
    if (kplatform_read_key(&key) != 0) return -1;
    if (unicode) *unicode = key.unicode;
    if (scancode) *scancode = key.scancode;
    return 0;
}

LP_API int kapi_framebuffer_info(LPFramebuffer *out)
{
    return lp_framebuffer_info(out);
}

static void print_hex64(UINT64 value)
{
    CHAR16 hex[] = L"0123456789ABCDEF";
    CHAR16 buf[19];
    int i;
    buf[0] = L'0';
    buf[1] = L'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = hex[(value >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    print(buf);
}

static void print_dec(UINT64 value)
{
    CHAR16 buf[21];
    int i = 20;
    buf[i] = 0;
    if (!value) { print_char(L'0'); return; }
    while (value && i > 0) {
        buf[--i] = (CHAR16)(L'0' + (value % 10));
        value /= 10;
    }
    print(&buf[i]);
}

static void print_int(INTN value)
{
    if (value < 0) {
        print_char(L'-');
        value = -value;
    }
    print_dec((UINT64)value);
}

static void *load_file(const CHAR16 *path, UINTN *out_size)
{
    return kplatform_load_file(path, out_size);
}

static void add_symbol(const char *name, void *addr)
{
    if (!name || !addr) return;
    if (gSymbolCount >= gSymbolCapacity) {
        UINTN new_cap = gSymbolCapacity ? gSymbolCapacity * 2 : 64;
        SymbolEntry *new_syms = efi_alloc(new_cap * sizeof(SymbolEntry));
        if (gSymbols) {
            memcpy(new_syms, gSymbols, gSymbolCount * sizeof(SymbolEntry));
            efi_free(gSymbols);
        }
        gSymbols = new_syms;
        gSymbolCapacity = new_cap;
    }
    gSymbols[gSymbolCount].name = name;
    gSymbols[gSymbolCount].addr = addr;
    gSymbolCount++;
}

static void *resolve_symbol(const char *name)
{
    UINTN i;
    for (i = 0; i < gSymbolCount; ++i) {
        if (strcmp8(name, gSymbols[i].name) == 0)
            return gSymbols[i].addr;
    }
    return 0;
}

static int load_shared_object(const CHAR16 *path)
{
    UINTN size;
    serial_write("[kernel] load shared "); serial_write16(path); serial_write("\n");
    void *file_data = load_file(path, &size);
    if (!file_data) { klog("[ldr] shared object load_file failed"); return -1; }
    klog_hex("[ldr] shared bytes ", size);

    Elf64_Ehdr *eh = (Elf64_Ehdr*)file_data;
    if (eh->e_ident[0] != 0x7f || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F')
        return -1;
    if (eh->e_type != 3) return -1;
    if (eh->e_ident[7] != 0x53) { klog("[ldr] refusing non-SexyOS shared object"); return -1; }
    klog_hex("[ldr] ET_DYN phdrs ", eh->e_phnum);

    Elf64_Phdr *phdrs = (Elf64_Phdr*)((UINT8*)file_data + eh->e_phoff);
    UINTN min_addr = ~0ULL, max_addr = 0;
    UINTN i;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_LOAD) {
            UINTN seg_start = phdrs[i].p_vaddr;
            UINTN seg_end = seg_start + phdrs[i].p_memsz;
            if (seg_start < min_addr) min_addr = seg_start;
            if (seg_end > max_addr) max_addr = seg_end;
        }
    }
    if (min_addr == ~0ULL) return -1;
    klog_hex("[ldr] min vaddr ", min_addr);
    klog_hex("[ldr] max vaddr ", max_addr);

    UINTN total_size = ((max_addr - min_addr) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    UINTN pages = total_size / PAGE_SIZE;
    void *base = alloc_pages(pages, 1);
    if (!base) return -1;
    klog_hex("[ldr] image base ", (UINT64)(UINTN)base);

    INTN delta = (INTN)base - (INTN)min_addr;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_LOAD) {
            UINT8 *src = (UINT8*)file_data + phdrs[i].p_offset;
            UINT8 *dst = (UINT8*)(phdrs[i].p_vaddr + delta);
            klog_hex("[ldr] PT_LOAD dst ", (UINT64)(UINTN)dst);
            klog_hex("[ldr] PT_LOAD filesz ", phdrs[i].p_filesz);
            memcpy(dst, src, phdrs[i].p_filesz);
            memset(dst + phdrs[i].p_filesz, 0, phdrs[i].p_memsz - phdrs[i].p_filesz);
        }
    }

    Elf64_Dyn *dyn = 0;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_DYNAMIC) {
            dyn = (Elf64_Dyn*)((UINT8*)base + (phdrs[i].p_vaddr - min_addr));
            break;
        }
    }
    if (!dyn) { klog("[ldr] no PT_DYNAMIC"); return -1; }
    klog_hex("[ldr] PT_DYNAMIC ", (UINT64)(UINTN)dyn);

    Elf64_Rela *rela = 0;
    UINTN relasz = 0, relaent = 0;
    Elf64_Rela *jmprel = 0;
    UINTN pltrelsz = 0;
    int pltrel_type = 0;
    Elf64_Sym *symtab = 0;
    char *strtab = 0;
    int nrel = 0, nplt = 0;

    for (i = 0; dyn[i].d_tag != DT_NULL; ++i) {
        switch (dyn[i].d_tag) {
            case DT_SYMTAB: symtab = (Elf64_Sym*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
            case DT_STRTAB: strtab = (char*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
            case DT_RELA:   rela = (Elf64_Rela*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
            case DT_RELASZ: relasz = dyn[i].d_un.d_val; break;
            case DT_RELAENT: relaent = dyn[i].d_un.d_val; break;
            case DT_JMPREL: jmprel = (Elf64_Rela*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
            case DT_PLTRELSZ: pltrelsz = dyn[i].d_un.d_val; break;
            case DT_PLTREL: pltrel_type = dyn[i].d_un.d_val; break;
        }
    }
    klog_hex("[ldr] symtab ", (UINT64)(UINTN)symtab);
    klog_hex("[ldr] strtab ", (UINT64)(UINTN)strtab);
    klog_hex("[ldr] rela size ", relasz);
    klog_hex("[ldr] pltrel size ", pltrelsz);

    if (rela && relasz && relaent == sizeof(Elf64_Rela)) {
        UINTN count = relasz / sizeof(Elf64_Rela);
        for (i = 0; i < count; ++i) {
            UINT32 type = rela[i].r_info & 0xFFFFFFFF;
            if (type == R_X86_64_RELATIVE) {
                Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (rela[i].r_offset - min_addr));
                *ptr = rela[i].r_addend + delta;
                nrel++;
            } else if (type == R_X86_64_GLOB_DAT) {
                Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (rela[i].r_offset - min_addr));
                UINT32 symidx = rela[i].r_info >> 32;
                if (symtab && strtab && symidx > 0) {
                    const char *symname = strtab + symtab[symidx].st_name;
                    void *symaddr = resolve_symbol(symname);
                    if (symaddr) *ptr = (Elf64_Addr)symaddr;
                    else { serial_write("[ldr] unresolved GLOB_DAT "); serial_write(symname); serial_write("\n"); }
                }
                nrel++;
            } else if (type == R_X86_64_64) {
                Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (rela[i].r_offset - min_addr));
                UINT32 symidx = rela[i].r_info >> 32;
                if (symtab && strtab && symidx > 0) {
                    const char *symname = strtab + symtab[symidx].st_name;
                    void *symaddr = resolve_symbol(symname);
                    if (symaddr) *ptr = rela[i].r_addend + (Elf64_Addr)symaddr;
                    else { serial_write("[ldr] unresolved R64 "); serial_write(symname); serial_write("\n"); }
                }
                nrel++;
            }
        }
    }
    klog_hex("[ldr] rela applied ", (UINT64)nrel);

    if (jmprel && pltrelsz && pltrel_type == DT_RELA) {
        UINTN count = pltrelsz / sizeof(Elf64_Rela);
        for (i = 0; i < count; ++i) {
            UINT32 type = jmprel[i].r_info & 0xFFFFFFFF;
            UINT32 symidx = jmprel[i].r_info >> 32;
            if (type == R_X86_64_JUMP_SLOT && symtab && strtab && symidx > 0) {
                const char *symname = strtab + symtab[symidx].st_name;
                void *symaddr = resolve_symbol(symname);
                if (symaddr) {
                    Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (jmprel[i].r_offset - min_addr));
                    *ptr = (Elf64_Addr)symaddr;
                } else {
                    serial_write("[ldr] unresolved JUMP_SLOT "); serial_write(symname); serial_write("\n");
                }
                nplt++;
            }
        }
    }
    klog_hex("[ldr] PLT applied ", (UINT64)nplt);

    if (symtab && strtab) {
        UINTN symcount = 0;
        if (eh->e_shoff && eh->e_shnum) {
            Elf64_Shdr *shdrs = (Elf64_Shdr*)((UINT8*)file_data + eh->e_shoff);
            for (i = 0; i < eh->e_shnum; ++i) {
                if (shdrs[i].sh_type == 11  && shdrs[i].sh_entsize) {
                    symcount = shdrs[i].sh_size / shdrs[i].sh_entsize;
                    break;
                }
            }
        }
        klog_hex("[ldr] exported symbols ", symcount);
        for (i = 1; i < symcount; ++i) {
            if (symtab[i].st_name && symtab[i].st_value) {
                const char *name = strtab + symtab[i].st_name;
                void *addr = (void*)((UINT8*)base + (symtab[i].st_value - min_addr));
                add_symbol(name, addr);
            }
        }
        klog_hex("[ldr] global symbols now ", gSymbolCount);
    }

    efi_free(file_data);
    return 0;
}

typedef struct {
    void *entry;
    CHAR16 *arg;
    void *stack_top;
    void *image;
    UINTN pages;
    void *appstack;
    UINTN appstack_pages;
} AppTask;

static void app_task_entry(void *p)
{
    AppTask *t = (AppTask*)p;
    app_call(t->entry, t->arg, t->stack_top);
    free_pages(t->image, t->pages);
    free_pages(t->appstack, t->appstack_pages);
    efi_free(t);
}

static int spawn_app_task(void *entry, const CHAR16 *arg, void *stack_top,
                          void *image, UINTN pages, void *appstack)
{
    AppTask *t;
    CHAR16 *copy;
    UINTN len = 0, i;

    if (arg) while (arg[len]) ++len;
    t = efi_alloc(sizeof(AppTask) + (len + 1) * sizeof(CHAR16));
    if (!t) return -1;
    copy = (CHAR16*)(t + 1);
    for (i = 0; i < len; ++i) copy[i] = arg[i];
    copy[len] = 0;
    t->entry = entry;
    t->arg = copy;
    t->stack_top = stack_top;
    t->image = image;
    t->pages = pages;
    t->appstack = appstack;
    t->appstack_pages = APP_STACK_PAGES;
    if (task_create(app_task_entry, t) < 0) { efi_free(t); return -1; }
    return 0;
}

static int load_elf_exec(void *elf_data, UINTN size, CHAR16 *arg)
{
    Elf64_Ehdr *eh = elf_data;
    klog_hex("[app] elf bytes ", size);
    if (eh->e_ident[0] != 0x7f || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F')
        return -1;
    if (eh->e_machine != 62) return -1;
    if (eh->e_type != 2 && eh->e_type != 3) return -1;
    if (eh->e_ident[7] != 0x53) { klog("[app] refusing non-SexyOS executable"); return -1; }
    klog_hex("[app] type=", eh->e_type);
    klog_hex("[app] entry vaddr=", eh->e_entry);
    klog_hex("[app] phdrs=", eh->e_phnum);

    Elf64_Phdr *phdrs = (Elf64_Phdr*)((UINT8*)elf_data + eh->e_phoff);
    UINTN min_addr = ~0ULL, max_addr = 0;
    UINTN i;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_LOAD) {
            UINTN seg_start = phdrs[i].p_vaddr;
            UINTN seg_end = seg_start + phdrs[i].p_memsz;
            if (seg_start < min_addr) min_addr = seg_start;
            if (seg_end > max_addr) max_addr = seg_end;
        }
    }
    UINTN total_size = ((max_addr - min_addr) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    UINTN pages = total_size / PAGE_SIZE;
    void *base = alloc_pages(pages, 0);
    if (!base) return -1;

    INTN delta = (INTN)base - (INTN)min_addr;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_LOAD) {
            UINT8 *src = (UINT8*)elf_data + phdrs[i].p_offset;
            UINT8 *dst = (UINT8*)(phdrs[i].p_vaddr + delta);
            memcpy(dst, src, phdrs[i].p_filesz);
            memset(dst + phdrs[i].p_filesz, 0, phdrs[i].p_memsz - phdrs[i].p_filesz);
        }
    }

    Elf64_Phdr *dyn_phdr = 0;
    for (i = 0; i < eh->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_DYNAMIC) {
            dyn_phdr = &phdrs[i];
            break;
        }
    }
    if (dyn_phdr) {
        Elf64_Dyn *dyn = (Elf64_Dyn*)((UINT8*)base + (dyn_phdr->p_vaddr - min_addr));
        Elf64_Rela *rela = 0;
        UINTN relasz = 0;
        Elf64_Rela *jmprel = 0;
        UINTN pltrelsz = 0;
        int pltrel_type = 0;
        Elf64_Sym *symtab = 0;
        char *strtab = 0;

        for (i = 0; dyn[i].d_tag != DT_NULL; ++i) {
            switch (dyn[i].d_tag) {
                case DT_SYMTAB: symtab = (Elf64_Sym*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
                case DT_STRTAB: strtab = (char*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
                case DT_RELA:   rela = (Elf64_Rela*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
                case DT_RELASZ: relasz = dyn[i].d_un.d_val; break;
                case DT_JMPREL: jmprel = (Elf64_Rela*)((UINT8*)base + (dyn[i].d_un.d_ptr - min_addr)); break;
                case DT_PLTRELSZ: pltrelsz = dyn[i].d_un.d_val; break;
                case DT_PLTREL: pltrel_type = dyn[i].d_un.d_val; break;
            }
        }

        if (rela && relasz) {
            UINTN count = relasz / sizeof(Elf64_Rela);
            for (i = 0; i < count; ++i) {
                UINT32 type = rela[i].r_info & 0xFFFFFFFF;
                UINT32 symidx = rela[i].r_info >> 32;
                if (type == R_X86_64_RELATIVE) {
                    Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (rela[i].r_offset - min_addr));
                    *ptr = rela[i].r_addend + delta;
                } else if (type == R_X86_64_GLOB_DAT || type == R_X86_64_JUMP_SLOT || type == R_X86_64_64) {
                    const char *name = 0;
                    if (symtab && strtab) name = strtab + symtab[symidx].st_name;
                    void *target = resolve_symbol(name);
                    Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (rela[i].r_offset - min_addr));
                    if (type == R_X86_64_GLOB_DAT || type == R_X86_64_JUMP_SLOT)
                        *ptr = target ? (Elf64_Addr)target : 0;
                    else if (type == R_X86_64_64)
                        *ptr = rela[i].r_addend + (target ? (Elf64_Addr)target : 0);
                }
            }
        }
        if (jmprel && pltrelsz && pltrel_type == DT_RELA) {
            UINTN count = pltrelsz / sizeof(Elf64_Rela);
            for (i = 0; i < count; ++i) {
                UINT32 type = jmprel[i].r_info & 0xFFFFFFFF;
                UINT32 symidx = jmprel[i].r_info >> 32;
                if (type == R_X86_64_JUMP_SLOT && symtab && strtab) {
                    const char *name = strtab + symtab[symidx].st_name;
                    void *target = resolve_symbol(name);
                    if (target) {
                        Elf64_Addr *ptr = (Elf64_Addr*)((UINT8*)base + (jmprel[i].r_offset - min_addr));
                        *ptr = (Elf64_Addr)target;
                    }
                }
            }
        }
    }

    void *entry = (void*)((UINT8*)base + (eh->e_entry - min_addr));
    void *stack = alloc_pages(APP_STACK_PAGES, 0);
    UINT64 ret;
    if (!stack) { free_pages(base, pages); return -1; }
    memset(stack, 0, APP_STACK_PAGES * PAGE_SIZE);
    klog_hex("[app] load base=", (UINT64)(UINTN)base);
    klog_hex("[app] entry addr=", (UINT64)(UINTN)entry);
    klog_hex("[app] stack=", (UINT64)(UINTN)stack);
    klog_hex("[app] arg=", (UINT64)(UINTN)arg);
    if (gSpawnAsTask) {
        int r = spawn_app_task(entry, arg,
                               (UINT8*)stack + APP_STACK_PAGES * PAGE_SIZE,
                               base, pages, stack);
        klog_hex("[app] spawned task ", (UINT64)(UINTN)r);
        return r;
    }
    ret = app_call(entry, arg, (UINT8*)stack + APP_STACK_PAGES * PAGE_SIZE);
    klog_hex("[app] returned ", ret);
    return (int)ret;
}

static void run_native_efi(const CHAR16 *path)
{
    UINTN size;
    void *data = load_file(path, &size);
    if (!data) { print(L"Failed to load native EFI\n"); return; }

    EFI_HANDLE img;
    EFI_STATUS s = gST->BootServices->LoadImage(FALSE, gImageHandle, NULL, data, size, &img);
    efi_free(data);
    if (EFI_ERROR(s)) { print(L"LoadImage failed\n"); return; }

    s = gST->BootServices->StartImage(img, 0, NULL);
    if (EFI_ERROR(s)) { print(L"StartImage returned error\n"); }
}

static void read_line(CHAR16 *buf, UINTN max)
{
    UINTN i = 0;
    KPlatformKey key;

    while (i < max - 1) {
        if (kplatform_read_key(&key) != 0) {
            kplatform_idle();
            continue;
        }

        if (key.usage == HID_USAGE_ENTER || key.unicode == 0x0D) {
            buf[i] = 0;
            print(L"\r\n");
            return;
        }
        if (key.usage == HID_USAGE_BACKSPACE || key.unicode == 0x08) {
            if (i > 0) { i--; print(L"\b \b"); }
            continue;
        }
        if (key.usage == HID_USAGE_ESCAPE ||
            ((key.modifiers & LP_MOD_CTRL) && key.usage == HID_USAGE_U)) {
            while (i > 0) { i--; print(L"\b \b"); }
            continue;
        }
        if (key.unicode >= 0x20) {
            buf[i++] = key.unicode;
            CHAR16 ch[2] = { key.unicode, 0 };
            print(ch);
        }
    }
    buf[i] = 0;
}

static void print_ascii(const char *s)
{
    while (*s) print_char((CHAR16)(UINT8)*s++);
}

static void print_hex32(UINT32 v)
{
    CHAR16 hex[] = L"0123456789ABCDEF";
    CHAR16 buf[9];
    int i;
    for (i = 0; i < 8; ++i)
        buf[i] = hex[(v >> ((7 - i) * 4)) & 0xF];
    buf[8] = 0;
    print(buf);
}

static void cmd_cpu(void)
{
    UINT32 a, b, c, d, maxleaf, maxext;
    char vendor[13];
    int i;

    cpu_cpuid(0, 0, &maxleaf, &b, &c, &d);
    *(UINT32*)&vendor[0] = b;
    *(UINT32*)&vendor[4] = d;
    *(UINT32*)&vendor[8] = c;
    vendor[12] = 0;

    print(L"vendor: ");
    print_ascii(vendor);
    print(L"\r\nmax leaf: ");
    print_hex64(maxleaf);

    cpu_cpuid(1, 0, &a, &b, &c, &d);
    print(L"\r\nfamily/model/stepping: ");
    print_dec((a >> 8) & 0xF);
    print_char(L'.');
    print_dec((a >> 4) & 0xF);
    print_char(L'.');
    print_dec(a & 0xF);
    print(L"\r\nfeatures: ");
    if (d & (1u << 0))  print(L"fpu ");
    if (d & (1u << 4))  print(L"tsc ");
    if (d & (1u << 5))  print(L"msr ");
    if (d & (1u << 6))  print(L"pae ");
    if (d & (1u << 9))  print(L"apic ");
    if (d & (1u << 15)) print(L"cmov ");
    if (d & (1u << 23)) print(L"mmx ");
    if (d & (1u << 25)) print(L"sse ");
    if (d & (1u << 26)) print(L"sse2 ");
    if (c & (1u << 0))  print(L"sse3 ");
    if (c & (1u << 9))  print(L"ssse3 ");
    if (c & (1u << 19)) print(L"sse4.1 ");
    if (c & (1u << 20)) print(L"sse4.2 ");
    if (c & (1u << 28)) print(L"avx ");

    cpu_cpuid(0x80000000, 0, &maxext, &b, &c, &d);
    if (maxext >= 0x80000004) {
        CHAR16 brand[49];
        for (i = 0; i < 3; ++i) {
            cpu_cpuid(0x80000002 + i, 0, &a, &b, &c, &d);
            *(UINT32*)&brand[i * 16 + 0] = a;
            *(UINT32*)&brand[i * 16 + 4] = b;
            *(UINT32*)&brand[i * 16 + 8] = c;
            *(UINT32*)&brand[i * 16 + 12] = d;
        }
        brand[48] = 0;
        print(L"\r\nbrand: ");
        print(brand);
    }

    print(L"\r\ncr0="); print_hex64(cpu_read_cr0());
    print(L" cr2=");    print_hex64(cpu_read_cr2());
    print(L"\r\ncr3="); print_hex64(cpu_read_cr3());
    print(L" cr4=");    print_hex64(cpu_read_cr4());
    print(L"\r\ncs=");  print_hex64(cpu_read_cs());
    print(L" rflags="); print_hex64(cpu_read_rflags());
    print(L" tsc=");    print_hex64(cpu_rdtsc());
    print(L"\r\n");
}

static void cmd_memtest(void)
{
    UINT8 *buf = efi_alloc(64 * 1024);
    UINT8 *copy = efi_alloc(64 * 1024);
    UINTN i;
    int ok = 1;

    if (!buf || !copy) { print(L"memtest: allocation failed\n"); return; }

    memset(buf, 0xA5, 64 * 1024);
    for (i = 0; i < 64 * 1024; ++i)
        if (buf[i] != 0xA5) { ok = 0; break; }
    print(L"memset pattern: ");
    print(ok ? L"ok" : L"FAIL");

    memcpy(copy, buf, 64 * 1024);
    ok = memcmp(copy, buf, 64 * 1024) == 0;
    print(L"\r\nmemcpy/memcmp: ");
    print(ok ? L"ok" : L"FAIL");

    memmove(copy + 17, copy, 64 * 1024 - 17);
    ok = memcmp(copy + 17, buf, 64 * 1024 - 17) == 0;
    print(L"\r\noverlapping memmove: ");
    print(ok ? L"ok" : L"FAIL");

    for (i = 0; i < 64 * 1024; ++i) copy[i] = (UINT8)(i * 7);
    ok = memcmp(copy, buf, 64 * 1024) != 0;
    print(L"\r\nmemcmp detects change: ");
    print(ok ? L"ok" : L"FAIL");
    print(L"\r\n");

    efi_free(buf);
    efi_free(copy);
}

static void cmd_bench(void)
{
    UINT8 *src = efi_alloc(1024 * 1024);
    UINT8 *dst = efi_alloc(1024 * 1024);
    UINT64 t0, t1;
    UINTN i;

    if (!src || !dst) { print(L"bench: allocation failed\n"); return; }
    for (i = 0; i < 1024 * 1024; ++i) src[i] = (UINT8)i;

    t0 = cpu_rdtsc();
    for (i = 0; i < 16; ++i) memcpy(dst, src, 1024 * 1024);
    t1 = cpu_rdtsc();

    print(L"16 MiB memcpy in ");
    print_dec(t1 - t0);
    print(L" cycles (");
    print_dec((t1 - t0) / 16);
    print(L" per MiB)\r\n");

    efi_free(src);
    efi_free(dst);
}

static void cmd_pci(void)
{
    UINT32 bus, dev, id, addr;
    UINTN found = 0;
    print(L"PCI bus 0 devices:\r\n");
    for (bus = 0; bus < 1; ++bus) {
        for (dev = 0; dev < 32; ++dev) {
            addr = 0x80000000u | (bus << 16) | (dev << 11);
            cpu_outl(0xCF8, addr);
            id = cpu_inl(0xCFC);
            if (id == 0xFFFFFFFFu) continue;
            ++found;
            print(L"  ");
            print_dec(bus); print_char(L':'); print_dec(dev);
            print(L"  vendor=");
            print_hex32(id & 0xFFFF);
            print(L" device=");
            print_hex32(id >> 16);
            print(L"\r\n");
        }
    }
    print(L"found ");
    print_dec(found);
    print(L" device(s)\r\n");
}

static void cmd_hidtest(void)
{
    HIDKey key;
    HIDMouse mouse;

    print(L"HID test: press keys or move the mouse; q/Esc quits\r\n");
    for (;;) {
        while (hid_read_key(&key) == 0) {
            print(L"key usage=");
            print_hex32(key.Usage);
            print(L" scan=");
            print_hex32(key.ScanCode);
            print(L" mods=");
            print_hex32(key.Modifiers);
            print(L" unicode=");
            print_hex32(key.Unicode);
            print(L"\r\n");
            if (key.Usage == HID_USAGE_ESCAPE || key.Usage == HID_USAGE_Q)
                return;
        }

        if (hid_read_mouse(&mouse) == 0) {
            if (mouse.DeltaX || mouse.DeltaY || mouse.Buttons) {
                print(L"mouse dx=");
                print_int(mouse.DeltaX);
                print(L" dy=");
                print_int(mouse.DeltaY);
                print(L" buttons=");
                print_hex32(mouse.Buttons);
                print(L"\r\n");
            }
        }

        cpu_idle();
    }
}

static void cmd_help(void)
{
    print(L"commands:\r\n"
          L"  help              this list\r\n"
          L"  cpu               CPUID, control registers, TSC (asm)\r\n"
          L"  memtest           exercise asm memcpy/memset/memmove/memcmp\r\n"
          L"  bench             time 16 MiB of asm memcpy with rdtsc\r\n"
          L"  pci               scan PCI bus 0 via port I/O (asm)\r\n"
          L"  int3              raise a breakpoint handled by our IDT stub\r\n"
          L"  hidtest           print HID usage IDs from keyboard/mouse\r\n"
          L"  tasktest          run the cooperative task scheduler self-test\r\n"
          L"  cd [path]         change the shell working directory\r\n"
          L"  pwd               print the shell working directory\r\n"
          L"  ls [path]         list a directory (ELF app)\r\n"
          L"  cat FILE          print a file (ELF app)\r\n"
          L"  write FILE TEXT   create a file (ELF app)\r\n"
          L"  hexdump FILE      hex dump a file (ELF app)\r\n"
          L"  pong              framebuffer demo, q to quit (ELF app)\r\n"
          L"  mouse             HID mouse cursor demo, q to quit (ELF app)\r\n"
          L"  sexyfetch         system information (fastfetch-style ELF app)\r\n"
          L"  desktop           window manager desktop (ELF app)\r\n"
          L"  run FILE.EFI      start a native UEFI image\r\n"
          L"  linux FILE        run a static x86-64 Linux ELF\r\n"
          L"  exit              leave the shell\r\n");
}

static int gAppDllsLoaded;

static void ensure_app_dlls(void)
{
    void (LP_API *os_init)(void*, void*);
    void (LP_API *hid_start)(void*);
    void (LP_API *hid_mouse_start)(void);
    void (LP_API *set_print_hook)(void (LP_API *)(const CHAR16 *));

    if (gAppDllsLoaded) return;
    gAppDllsLoaded = 1;

    if (load_shared_object(L"\\EFI\\OS\\libc.so") != 0) print(L"libc.so not found\n");
    if (load_shared_object(L"\\EFI\\OS\\os.so") != 0)   print(L"os.so not found\n");
    if (load_shared_object(L"\\EFI\\OS\\hid.so") != 0)  print(L"hid.so not found\n");
    if (load_shared_object(L"\\EFI\\OS\\3dfx.so") != 0) print(L"3dfx.so not found\n");
    if (load_shared_object(L"\\EFI\\OS\\ui.so") != 0)   print(L"ui.so not found\n");

    set_print_hook = (void (LP_API *)(void (LP_API *)(const CHAR16 *)))resolve_symbol("lp_set_print_hook");
    if (set_print_hook) set_print_hook(kapi_print);
    os_init = resolve_symbol("os_init");
    klog_hex("[dll] os_init ", (UINT64)(UINTN)os_init);
    if (os_init) os_init(gST, gImageHandle);
    hid_start = resolve_symbol("hid_init");
    klog_hex("[dll] hid_init ", (UINT64)(UINTN)hid_start);
    if (hid_start) hid_start(gST);
    hid_mouse_start = resolve_symbol("hid_mouse_init");
    klog_hex("[dll] hid_mouse_init ", (UINT64)(UINTN)hid_mouse_start);
    if (gST && hid_mouse_start) hid_mouse_start();
}

static void normalize_fs_path(CHAR16 *path)
{
    UINTN i;
    for (i = 0; path[i]; ++i)
        if (path[i] == L'/') path[i] = L'\\';
}

static void shell_resolve_path(const CHAR16 *target, CHAR16 *out, UINTN cap)
{
    CHAR16 tmp[256];
    UINTN i, len, o;

    tmp[0] = 0;
    if (target && target[0] && target[0] != L'\\' && target[0] != L'/') {
        strcpy16(tmp, gCwd);
        len = strlen16(tmp);
        if (len > 0 && tmp[len - 1] != L'\\' && len + 1 < 256) {
            tmp[len] = L'\\';
            tmp[len + 1] = 0;
        }
    }
    if (target && target[0]) strcat16(tmp, target);
    normalize_fs_path(tmp);

    out[0] = 0;
    o = 0;
    i = 0;
    while (tmp[i]) {
        UINTN start, seglen;
        while (tmp[i] == L'\\') ++i;
        start = i;
        while (tmp[i] && tmp[i] != L'\\') ++i;
        seglen = i - start;
        if (seglen == 0) break;
        if (seglen == 1 && tmp[start] == L'.') continue;
        if (seglen == 2 && tmp[start] == L'.' && tmp[start + 1] == L'.') {
            while (o > 0 && out[o - 1] != L'\\') --o;
            if (o > 0) --o;
            out[o] = 0;
            continue;
        }
        if (o + 1 + seglen < cap) {
            out[o++] = L'\\';
            memcpy(out + o, tmp + start, seglen * sizeof(CHAR16));
            o += seglen;
            out[o] = 0;
        }
    }
    if (o == 0) {
        out[0] = L'\\';
        out[1] = 0;
    }
}

static int kernel_spawn_impl(const CHAR16 *path, const CHAR16 *arg, int as_task)
{
    UINTN size;
    void *data;
    CHAR16 full[256];
    CHAR16 alt[256];
    int absolute = (path[0] == L'\\' || path[0] == L'/');

    if (absolute) {
        strcpy16(full, path);
    } else {
        strcpy16(full, L"\\bin\\");
        strcat16(full, path);
    }

    normalize_fs_path(full);
    if (strlen16(full) < 5 || strcmp16(full + strlen16(full) - 5, L".sexe") != 0)
        strcat16(full, L".sexe");

    klog("[spawn] request");
    serial_write("[spawn] "); serial_write16(full); serial_write("\n");
    data = load_file(full, &size);
    if (!data && !absolute) {
        strcpy16(alt, path);
        normalize_fs_path(alt);
        data = load_file(alt, &size);
    }
    if (!data) { klog("[spawn] file not found"); return -1; }

    ensure_app_dlls();
    gSpawnAsTask = as_task ? 1 : 0;
    int ret = load_elf_exec(data, size, (CHAR16*)arg);
    gSpawnAsTask = 0;
    efi_free(data);
    klog_hex("[spawn] app returned ", (UINT64)(UINTN)ret);
    return ret;
}

LP_API int kernel_spawn_arg(const CHAR16 *path, const CHAR16 *arg)
{
    return kernel_spawn_impl(path, arg, 0);
}

LP_API int kernel_spawn(const CHAR16 *path)
{
    return kernel_spawn_impl(path, L"", 0);
}

LP_API int kernel_spawn_task_arg(const CHAR16 *path, const CHAR16 *arg)
{
    return kernel_spawn_impl(path, arg, 1);
}

LP_API int kernel_spawn_task(const CHAR16 *path)
{
    return kernel_spawn_impl(path, L"", 1);
}

#define MAX_TASKS        8
#define TASK_STACK_PAGES 8

typedef struct {
    UINT64 sp;
    int state;
    UINT64 cr3;
    UINT64 rsp0;
    UINT32 *gfx_base;
    UINTN gfx_stride, gfx_w, gfx_h;
    int gfx_set;
} Task;

static Task gTasks[MAX_TASKS];
static int gTaskCount;
static int gCurrent = -1;

static void (*gGfxSetTarget)(UINT32*, UINTN, UINTN, UINTN);
static void (*gGfxGetTarget)(UINT32**, UINTN*, UINTN*, UINTN*);

static void gfx_hooks(void)
{
    if (!gGfxSetTarget)
        gGfxSetTarget = (void (*)(UINT32*, UINTN, UINTN, UINTN))
                        resolve_symbol("gfx_set_target");
    if (!gGfxGetTarget)
        gGfxGetTarget = (void (*)(UINT32**, UINTN*, UINTN*, UINTN*))
                        resolve_symbol("gfx_get_target");
}

static void task_capture_gfx(Task *t)
{
    gfx_hooks();
    if (gGfxGetTarget) {
        gGfxGetTarget(&t->gfx_base, &t->gfx_stride, &t->gfx_w, &t->gfx_h);
        t->gfx_set = 1;
    }
}

static void task_apply_gfx(Task *t)
{
    gfx_hooks();
    if (t->gfx_set && gGfxSetTarget)
        gGfxSetTarget(t->gfx_base, t->gfx_stride, t->gfx_w, t->gfx_h);
}

static void task_apply_cpu(Task *t)
{
    if (t->cr3) cpu_write_cr3(t->cr3);
    else cpu_write_cr3(paging_kernel_cr3());
    if (t->rsp0) tss_set_rsp0(t->rsp0);
}

extern LP_API void task_switch(UINT64 *save_sp, UINT64 new_sp);
extern void task_entry_trampoline(void);
extern void process_task_entry(void *arg);
void task_exit(void);

static UINT64 *task_push(UINT64 *sp, UINT64 value)
{
    *--sp = value;
    return sp;
}

static int task_create(void (*entry)(void *), void *arg)
{
    UINT64 *top, *sp;
    void *stack;
    int id;

    if (gTaskCount >= MAX_TASKS) return -1;
    if (gTaskCount == 0) {

        gTaskCount = 1;
        gCurrent = 0;
        gTasks[0].state = 2;
        gTasks[0].sp = 0;
    }
    stack = alloc_pages(TASK_STACK_PAGES, 0);
    if (!stack) return -1;
    memset(stack, 0, TASK_STACK_PAGES * PAGE_SIZE);

    top = (UINT64*)((UINT8*)stack + TASK_STACK_PAGES * PAGE_SIZE);
    sp = top;
    sp = task_push(sp, (UINT64)(UINTN)task_entry_trampoline);
    sp = task_push(sp, 0);
    sp = task_push(sp, 0);
    sp = task_push(sp, 0);
    sp = task_push(sp, 0);
    sp = task_push(sp, (UINT64)(UINTN)entry);
    sp = task_push(sp, (UINT64)(UINTN)arg);
    sp = task_push(sp, 0);
    sp = task_push(sp, 0);

    id = gTaskCount++;
    gTasks[id].sp = (UINT64)(UINTN)sp;
    gTasks[id].state = 1;
    gTasks[id].cr3 = 0;
    gTasks[id].rsp0 = 0;
    task_capture_gfx(&gTasks[id]);
    return id;
}

int kernel_spawn_process_task(void *p, UINT64 cr3, UINT64 rsp0)
{
    int id = task_create((void (*)(void *))process_task_entry, p);
    if (id >= 0) {
        gTasks[id].cr3 = cr3;
        gTasks[id].rsp0 = rsp0;
    }
    return id;
}

void kernel_task_exit(void)
{
    task_exit();
}

static int task_pick_next(int from)
{
    int i;
    for (i = 1; i <= gTaskCount; ++i) {
        int idx = (from + i) % gTaskCount;
        if (gTasks[idx].state == 1 || gTasks[idx].state == 2) return idx;
    }
    return -1;
}

void task_exit(void)
{
    int prev = gCurrent;
    int next;

    if (prev >= 0) gTasks[prev].state = 3;
    next = task_pick_next(prev < 0 ? 0 : prev);
    if (next < 0) { for (;;) cpu_idle(); }
    gTasks[next].state = 2;
    gCurrent = next;
    task_apply_gfx(&gTasks[next]);
    task_apply_cpu(&gTasks[next]);
    task_switch(&gTasks[prev < 0 ? 0 : prev].sp, gTasks[next].sp);
    for (;;) cpu_idle();
}

static void task_yield(void)
{
    int prev, next;

    if (gCurrent < 0 || gTaskCount <= 1) return;
    next = task_pick_next(gCurrent);
    if (next < 0 || next == gCurrent) return;
    prev = gCurrent;
    if (!gTasks[prev].gfx_set) task_capture_gfx(&gTasks[prev]);
    if (gTasks[prev].state == 2) gTasks[prev].state = 1;
    gTasks[next].state = 2;
    gCurrent = next;
    task_apply_gfx(&gTasks[next]);
    task_apply_cpu(&gTasks[next]);
    task_switch(&gTasks[prev].sp, gTasks[next].sp);
}

LP_API void kernel_yield(void)
{
    task_yield();
}

int kernel_task_create(void (*entry)(void *), void *arg)
{
    return task_create(entry, arg);
}

void kernel_symbols_init(void)
{
    gBootEpoch = kapi_epoch();
    gMemoryBytes = kplatform_memory_bytes();
    gSymbols = 0;
    gSymbolCount = 0;
    gSymbolCapacity = 0;

    add_symbol("kernel_spawn", (void*)kernel_spawn);
    add_symbol("kernel_spawn_arg", (void*)kernel_spawn_arg);
    add_symbol("kernel_spawn_task", (void*)kernel_spawn_task);
    add_symbol("kernel_spawn_task_arg", (void*)kernel_spawn_task_arg);
    add_symbol("kernel_yield", (void*)kernel_yield);
    add_symbol("kernel_task_create", (void*)kernel_task_create);
    add_symbol("kapi_random", (void*)kapi_random);
    add_symbol("kapi_memory_bytes", (void*)kapi_memory_bytes);
    add_symbol("kapi_uptime_seconds", (void*)kapi_uptime_seconds);
    add_symbol("kapi_print", (void*)kapi_print);
    add_symbol("kapi_read_key", (void*)kapi_read_key);
    add_symbol("kapi_alloc", (void*)kapi_alloc);
    add_symbol("kapi_free", (void*)kapi_free);
    add_symbol("kapi_alloc_pages", (void*)kapi_alloc_pages);
    add_symbol("kapi_free_pages", (void*)kapi_free_pages);
    add_symbol("kapi_open_file", (void*)kapi_open_file);
    add_symbol("kapi_get_file_size", (void*)kapi_get_file_size);
    add_symbol("kapi_read_file", (void*)kapi_read_file);
    add_symbol("kapi_write_file", (void*)kapi_write_file);
    add_symbol("kapi_close_file", (void*)kapi_close_file);
    add_symbol("kapi_get_file_position", (void*)kapi_get_file_position);
    add_symbol("kapi_set_file_position", (void*)kapi_set_file_position);
    add_symbol("kapi_flush_file", (void*)kapi_flush_file);
    add_symbol("kapi_open_dir", (void*)kapi_open_dir);
    add_symbol("kapi_read_dir", (void*)kapi_read_dir);
    add_symbol("kapi_close_dir", (void*)kapi_close_dir);
    add_symbol("kapi_create_file", (void*)kapi_create_file);
    add_symbol("kapi_delete_file", (void*)kapi_delete_file);
    add_symbol("kapi_framebuffer_info", (void*)kapi_framebuffer_info);
    add_symbol("cpu_cpuid", (void*)cpu_cpuid);
    add_symbol("cpu_idle", (void*)cpu_idle);
    add_symbol("memcpy", (void*)memcpy);
    add_symbol("memset", (void*)memset);
    add_symbol("memmove", (void*)memmove);
    add_symbol("memcmp", (void*)memcmp);
    add_symbol("strlen16", (void*)strlen16);
    add_symbol("strcmp16", (void*)strcmp16);
    add_symbol("strcpy16", (void*)strcpy16);
    add_symbol("strcat16", (void*)strcat16);
    add_symbol("strlen8", (void*)strlen8);
    add_symbol("strcmp8", (void*)strcmp8);
    add_symbol("lp_framebuffer_info", (void*)lp_framebuffer_info);
    klog_hex("[ldr] kernel_spawn exported at ", (UINT64)(UINTN)kernel_spawn);
}

void kernel_app_dlls_init(void)
{
    ensure_app_dlls();
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    serial_init();
    serial_write("kernel: enter\r\n");
    klog_hex("[boot] system table=", (UINT64)(UINTN)SystemTable);
    klog_hex("[boot] image handle=", (UINT64)(UINTN)ImageHandle);

    gST = SystemTable;
    gImageHandle = ImageHandle;
    kplatform_init();
    gBootEpoch = kapi_epoch();

    kernel_symbols_init();

    serial_write("kernel: hid init\r\n");
    hid_init(gST);

    klog_hex("[boot] fw cs=", (UINT64)cpu_read_cs());
    klog_hex("[boot] fw ss=", (UINT64)cpu_read_ss());
    cpu_cli();
    gdt_init();
    paging_init();
    kernel_selftest_early();
    klog_hex("[boot] new cs=", (UINT64)cpu_read_cs());

    serial_write("kernel: idt init\r\n");
    intr_init();
    syscall_init();
    process_init();
    kernel_selftest_ring3();
    cpu_sti();
    gMemoryBytes = count_memory();
    klog_hex("[mm] usable bytes ", gMemoryBytes);

    serial_write("kernel: entering shell\r\n");

    if (gST->ConOut && gST->ConOut->ClearScreen)
        gST->ConOut->ClearScreen(gST->ConOut);

    print(L"SexyOS - ring 0 shell (ELF + native EFI)\r\n");
    print(L"type 'help' for commands\r\n");

    {
        UINTN tsize;
        void *tdata = load_file(L"\\etc\\linux-test", &tsize);
        if (tdata) {
            efi_free(tdata);
            serial_write("[lx] boot test\n");
            linux_run(L"\\bin\\hello.sexe");
        }
    }

    kernel_selftest_apps();

    serial_write("kernel: launching desktop\r\n");
    if (gST->BootServices) gST->BootServices->Stall(1500000);
    gConsoleToScreen = 0;
    kernel_spawn(L"desktop.sexe");
    gConsoleToScreen = 1;
    klog("[shell] desktop returned; entering shell");

    kernel_shell(0);
    return EFI_SUCCESS;
}

void kernel_shell(int bios)
{
    CHAR16 line[256];

    while (1) {
        print(L"sexyos");
        print(gCwd);
        print(L"> ");
        read_line(line, 256);
        if (line[0] == 0) continue;

        if (strcmp16(line, L"exit") == 0) break;

        CHAR16 cmd[64], arg[256];
        cmd[0] = arg[0] = 0;
        UINTN p = 0, q = 0;
        while (line[p] == L' ') p++;
        while (line[p] && line[p] != L' ' && line[p] != 0x0D) cmd[q++] = line[p++];
        cmd[q] = 0;
        while (line[p] == L' ') p++;
        q = 0;
        while (line[p] && line[p] != 0x0D) arg[q++] = line[p++];
        arg[q] = 0;

        serial_write("[shell] cmd=");
        serial_write16(cmd);
        serial_write(" arg=");
        serial_write16(arg);
        serial_write("\n");

        if (strcmp16(cmd, L"run") == 0) {
            if (!arg[0]) {
                print(L"usage: run FILE\r\n");
            } else if (bios) {
                kernel_spawn(arg);
            } else {
                run_native_efi(arg);
            }
            continue;
        }
        if (strcmp16(cmd, L"linux") == 0) {
            if (bios) print(L"linux ABI not available on BIOS\r\n");
            else linux_run(arg);
            continue;
        }
        if (strcmp16(cmd, L"linuxtest") == 0) {
            if (bios) print(L"linux ABI not available on BIOS\r\n");
            else linux_run(L"\\bin\\hello.sexe");
            continue;
        }
        if (strcmp16(cmd, L"linuxlib") == 0) {
            if (bios) print(L"linux ABI not available on BIOS\r\n");
            else linux_load_library(arg);
            continue;
        }
        if (strcmp16(cmd, L"help") == 0) { cmd_help(); continue; }
        if (strcmp16(cmd, L"cat") == 0) {
            UINTN fsize;
            void *fdata;
            UINTN i;
            if (!arg[0]) { print(L"usage: cat FILE\r\n"); continue; }
            fdata = load_file(arg, &fsize);
            if (!fdata) {
                print(L"File not found: ");
                print(arg);
                print(L"\r\n");
                continue;
            }
            for (i = 0; i < fsize; ++i)
                print_char((CHAR16)((UINT8*)fdata)[i]);
            print(L"\r\n");
            efi_free(fdata);
            continue;
        }
        if (strcmp16(cmd, L"cd") == 0) {
            CHAR16 target[256];
            CHAR16 resolved[256];
            UINTN ti = 0;
            while (arg[ti] && ti < 255) { target[ti] = arg[ti]; ++ti; }
            target[ti] = 0;
            while (ti > 0 && (target[ti - 1] == L' ' || target[ti - 1] == L'\t'))
                target[--ti] = 0;
            shell_resolve_path(target, resolved, 256);
            strcpy16(gCwd, resolved);
            continue;
        }
        if (strcmp16(cmd, L"pwd") == 0) { print(gCwd); print(L"\n"); continue; }
        if (strcmp16(cmd, L"cpu") == 0) { cmd_cpu(); continue; }
        if (strcmp16(cmd, L"memtest") == 0) { cmd_memtest(); continue; }
        if (strcmp16(cmd, L"bench") == 0) { cmd_bench(); continue; }
        if (strcmp16(cmd, L"pci") == 0) { cmd_pci(); continue; }
        if (strcmp16(cmd, L"hidtest") == 0) {
            if (bios) print(L"hidtest not available on BIOS\r\n");
            else cmd_hidtest();
            continue;
        }
        if (strcmp16(cmd, L"tasktest") == 0) {
            serial_write("task: selftest start\n");
            kernel_selftest_tasks();
            continue;
        }
        if (strcmp16(cmd, L"int3") == 0 || strcmp16(cmd, L"break") == 0) {
            print(L"raising int3...\r\n");
            intr_test_break();
            print(L"back in the shell\r\n");
            continue;
        }

        CHAR16 fpath[256];
        int absolute = (cmd[0] == L'\\' || cmd[0] == L'/');
        UINTN fsize;
        void *fdata;

        if (absolute) {
            strcpy16(fpath, cmd);
            normalize_fs_path(fpath);
        } else {
            shell_resolve_path(cmd, fpath, 256);
        }
        if (strlen16(fpath) < 5 || strcmp16(fpath + strlen16(fpath) - 5, L".sexe") != 0)
            strcat16(fpath, L".sexe");

        fdata = load_file(fpath, &fsize);
        if (!fdata && !absolute) {
            strcpy16(fpath, L"\\bin\\");
            strcat16(fpath, cmd);
            normalize_fs_path(fpath);
            if (strlen16(fpath) < 5 || strcmp16(fpath + strlen16(fpath) - 5, L".sexe") != 0)
                strcat16(fpath, L".sexe");
            fdata = load_file(fpath, &fsize);
        }
        if (!fdata && !absolute) {
            strcpy16(fpath, L"\\");
            strcat16(fpath, cmd);
            normalize_fs_path(fpath);
            if (strlen16(fpath) < 5 || strcmp16(fpath + strlen16(fpath) - 5, L".sexe") != 0)
                strcat16(fpath, L".sexe");
            fdata = load_file(fpath, &fsize);
        }
        if (!fdata) {
            print(L"File not found: ");
            print(fpath);
            print(L"\n");
            continue;
        }

        if (((UINT8*)fdata)[0] == 0x7f && ((UINT8*)fdata)[1] == 'E' &&
            ((UINT8*)fdata)[2] == 'L' && ((UINT8*)fdata)[3] == 'F') {
            if (bios) {
                ensure_app_dlls();
                load_elf_exec(fdata, fsize, arg);
                efi_free(fdata);
                continue;
            }
            if (linux_is_elf(fdata, fsize)) {
                if (linux_is_exec(fdata, fsize)) linux_run(fpath);
                else linux_load_library(fpath);
                efi_free(fdata);
                continue;
            }
            ensure_app_dlls();
            load_elf_exec(fdata, fsize, arg);
        } else if (bios) {
            print(L"Not a valid image\r\n");
        } else {
            EFI_HANDLE img;
            EFI_STATUS s = gST->BootServices->LoadImage(FALSE, gImageHandle, NULL, fdata, fsize, &img);
            if (!EFI_ERROR(s)) gST->BootServices->StartImage(img, 0, NULL);
            else print(L"Not a valid image\n");
        }
        efi_free(fdata);
    }
}
