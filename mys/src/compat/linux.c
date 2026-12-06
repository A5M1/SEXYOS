/**
 * @file src/compat/linux.c
 * @brief linux module for SexyOS.
 */
#include "efi_types.h"
#include "kernel_api.h"
#include "linux_abi.h"
#include "lp/hal.h"

#define MAX_FD 32
#define USER_STACK_PAGES 16
#define HEAP_SIZE (16 * 1024 * 1024)

typedef struct { UINT8 e_ident[16]; UINT16 e_type, e_machine; UINT32 e_version; UINT64 e_entry, e_phoff, e_shoff; UINT32 e_flags; UINT16 e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx; } Elf64_Ehdr;
typedef struct { UINT32 p_type, p_flags; UINT64 p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align; } Elf64_Phdr;
typedef struct { UINT64 d_tag, d_val; } Elf64_Dyn;
typedef struct { UINT64 r_offset, r_info, r_addend; } Elf64_Rela;
typedef struct { UINT32 st_name; UINT8 st_info, st_other; UINT16 st_shndx; UINT64 st_value, st_size; } Elf64_Sym;
typedef struct { UINT32 sh_name, sh_type; UINT64 sh_flags, sh_addr, sh_offset, sh_size; UINT32 sh_link, sh_info; UINT64 sh_addralign, sh_entsize; } Elf64_Shdr;

#define PT_LOAD       1
#define PT_DYNAMIC    2
#define PT_INTERP     3
#define DT_NULL       0
#define DT_NEEDED     1
#define DT_STRTAB     5
#define DT_SYMTAB     6
#define DT_RELA       7
#define DT_RELASZ     8
#define DT_JMPREL     23
#define DT_PLTRELSZ   2
#define R_X86_64_RELATIVE 8

static EFI_SYSTEM_TABLE *gST;
static void *gImage;
static EFI_FILE_PROTOCOL *gFds[MAX_FD];
static UINT8 *gHeap;
static UINT64 gHeapBrk;
static UINT64 gHeapMax;
static UINT64 gTicks;
static int gLibCount;
extern UINT64 gLinuxUserCs;
extern UINT64 gLinuxUserSs;
extern UINT64 gLxRet;
extern UINT64 gLxRsp;

typedef struct { char name[48]; UINT64 addr; } LxSym;
static LxSym gLxSyms[256];
static int gLxSymCount;

static UINT64 lx_resolve(const char *name)
{
    int i;
    for (i = gLxSymCount - 1; i >= 0; --i) {
        const char *a = gLxSyms[i].name, *b = name;
        while (*a && *a == *b) { a++; b++; }
        if (*a == 0 && *b == 0) return gLxSyms[i].addr;
    }
    return 0;
}

static void lx_add_sym(const char *name, UINT64 addr)
{
    int i = 0;
    if (!name || !name[0] || gLxSymCount >= 256) return;
    while (name[i] && i < 47) { gLxSyms[gLxSymCount].name[i] = name[i]; i++; }
    gLxSyms[gLxSymCount].name[i] = 0;
    gLxSyms[gLxSymCount].addr = addr;
    gLxSymCount++;
}

static UINT64 sys_fail(UINT64 err) { return (UINT64)(-(INT64)err); }

static void lx_hex(const char *label, UINT64 v)
{
    char buf[19];
    int i;
    char num[21];
    int j = 20;
    UINT64 t = kapi_epoch();

    buf[0] = '0'; buf[1] = 'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = "0123456789abcdef"[(v >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;

    num[j] = 0;
    if (!t) num[--j] = '0';
    while (t && j > 0) { num[--j] = (char)('0' + (t % 10)); t /= 10; }

    serial_write("[");
    serial_write(&num[j]);
    serial_write("] [lx] ");
    serial_write(label);
    serial_write(buf);
    serial_write("\n");
}

static void copy_bytes(void *dst, const void *src, UINTN n)
{
    UINT8 *d = dst; const UINT8 *s = src;
    while (n--) *d++ = *s++;
}

static UINTN ascii_len(const char *s)
{
    UINTN n = 0; while (s[n]) n++; return n;
}

static int path_from_user(UINT64 uptr, CHAR16 *out, UINTN max)
{
    const char *s = (const char*)uptr;
    UINTN i = 0;
    if (!s || !s[0]) return 0;
    if (s[0] != '/') { out[i++] = L'\\'; }
    for (; s[0] && i + 1 < max; ++s) out[i++] = (s[0] == '/') ? L'\\' : (CHAR16)(UINT8)s[0];
    out[i] = 0;
    return 1;
}

static EFI_FILE_PROTOCOL *efi_open(const CHAR16 *path, UINT64 mode)
{
    EFI_LOADED_IMAGE_PROTOCOL *li = 0;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = 0;
    EFI_FILE_PROTOCOL *root = 0, *file = 0;
    EFI_GUID liGuid = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
    EFI_GUID fsGuid = {0x964e5b22, 0x6459, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
    if (!gST || !gImage) return 0;
    gST->BootServices->HandleProtocol(gImage, &liGuid, (void**)&li);
    if (li) gST->BootServices->HandleProtocol(li->DeviceHandle, &fsGuid, (void**)&fs);
    if (!fs) gST->BootServices->LocateProtocol(&fsGuid, 0, (void**)&fs);
    if (!fs || EFI_ERROR(fs->OpenVolume(fs, (void**)&root))) return 0;
    if (EFI_ERROR(root->Open(root, &file, path, mode, 0))) file = 0;
    root->Close(root);
    return file;
}

static void console_write(const char *buf, UINTN len)
{
    CHAR16 out[2];
    UINTN i;
    if (!gST || !gST->ConOut) return;
    for (i = 0; i < len; ++i) {
        out[0] = (buf[i] == '\n') ? L'\n' : (CHAR16)(UINT8)buf[i];
        out[1] = 0;
        gST->ConOut->OutputString(gST->ConOut, out);
    }
}

void linux_enable_syscall(void)
{
    UINT64 efer = cpu_read_msr(0xC0000080);
    UINT16 cs = cpu_read_cs();
    UINT64 star = ((UINT64)cs << 48) | ((UINT64)cs << 32);
    void *stack;

    cpu_write_msr(0xC0000080, efer | 1);
    cpu_write_msr(0xC0000081, star);
    cpu_write_msr(0xC0000082, (UINT64)(UINTN)linux_syscall_entry);
    cpu_write_msr(0xC0000084, 0);

    stack = kapi_alloc(65536);
    if (stack) linux_set_kernel_stack((UINT8*)stack + 65536 - 16);
}

static UINT64 sys_open(UINT64 ptr, UINT64 flags)
{
    CHAR16 path[260];
    UINT64 mode = 0;
    int fd;
    EFI_FILE_PROTOCOL *file;

    if (!path_from_user(ptr, path, 260)) return sys_fail(LX_ENOENT);
    serial_write("[lx] open "); serial_write16(path); serial_write("\n");
    lx_hex("  flags=", flags);
    if ((flags & 3) != 1) mode |= 1;
    if ((flags & 3) == 1 || (flags & 3) == 2) mode |= 2;
    if (flags & 0x40) mode |= 0x8000000000000000ULL;
    file = efi_open(path, mode);
    if (!file) return sys_fail(LX_ENOENT);
    for (fd = 3; fd < MAX_FD; ++fd) {
        if (!gFds[fd]) { gFds[fd] = file; return (UINT64)fd; }
    }
    file->Close(file);
    return sys_fail(24);
}

static UINT64 sys_write(UINT64 fd, UINT64 ptr, UINT64 len)
{
    lx_hex("write fd=", fd);
    lx_hex("  len=", len);
    if (fd == 1 || fd == 2) {
        console_write((const char*)ptr, (UINTN)len);
        return len;
    }
    if (fd < 3 || fd >= MAX_FD || !gFds[fd]) return sys_fail(LX_EBADF);
    {
        UINTN n = (UINTN)len;
        EFI_STATUS s = gFds[fd]->Write(gFds[fd], &n, (void*)ptr);
        return EFI_ERROR(s) ? sys_fail(LX_EIO) : (UINT64)n;
    }
}

static UINT64 sys_read(UINT64 fd, UINT64 ptr, UINT64 len)
{
    if (fd < 3 || fd >= MAX_FD || !gFds[fd]) return 0;
    {
        UINTN n = (UINTN)len;
        EFI_STATUS s = gFds[fd]->Read(gFds[fd], &n, (void*)ptr);
        return EFI_ERROR(s) ? sys_fail(LX_EIO) : (UINT64)n;
    }
}

static UINT64 sys_mmap(UINT64 len)
{
    UINTN pages = (UINTN)((len + 4095) / 4096);
    void *p;
    if (!pages) pages = 1;
    p = kapi_alloc_pages(pages, 2);
    if (p) lx_hex("mmap len=", len), lx_hex("mmap at=", (UINT64)(UINTN)p);
    return p ? (UINT64)(UINTN)p : sys_fail(12);
}

UINT64 do_syscall(LinuxSyscallFrame *f)
{
    switch (f->rax) {
    case LX_WRITE: return sys_write(f->rdi, f->rsi, f->rdx);
    case LX_READ:  return sys_read(f->rdi, f->rsi, f->rdx);
    case LX_OPEN:  return sys_open(f->rdi, f->rsi);
    case LX_CLOSE:
        if (f->rdi < 3 || f->rdi >= MAX_FD || !gFds[f->rdi]) return sys_fail(LX_EBADF);
        gFds[f->rdi]->Close(gFds[f->rdi]);
        gFds[f->rdi] = 0;
        return 0;
    case LX_LSEEK:
        if (f->rdi < 3 || f->rdi >= MAX_FD || !gFds[f->rdi]) return sys_fail(LX_EBADF);
        gFds[f->rdi]->SetPosition(gFds[f->rdi], f->rsi);
        return f->rsi;
    case LX_BRK:
        lx_hex("brk request=", f->rdi);
        if (f->rdi) {
            if (f->rdi >= (UINT64)(UINTN)gHeap && f->rdi < gHeapMax) gHeapBrk = f->rdi;
            else return sys_fail(12);
        }
        lx_hex("brk now=", gHeapBrk);
        return gHeapBrk;
    case LX_MMAP: return sys_mmap(f->rsi);
    case LX_MUNMAP:
    case LX_MPROTECT:
    case LX_MADVISE:
        return 0;
    case LX_ARCH_PRCTL:
        if (f->rdi == LX_ARCH_SET_FS) { cpu_write_msr(0xC0000100, f->rsi); return 0; }
        return sys_fail(LX_EINVAL);
    case LX_GETPID:
    case LX_GETTID: return 1;
    case LX_GETUID:
    case LX_GETEUID:
    case LX_GETGID:
    case LX_GETEGID: return 0;
    case LX_GETCWD:
        if (f->rsi) { ((char*)f->rsi)[0] = '/'; ((char*)f->rsi)[1] = 0; }
        return 1;
    case LX_CHDIR: return 0;
    case LX_UNAME: {
        char *u = (char*)f->rdi;
        const char *vals[6] = { "Linux", "sexyos", "0.1", "SexyOS", "x86_64", "(none)" };
        int i, j;
        for (i = 0; i < 6; ++i)
            for (j = 0; j < 65; ++j) u[i * 65 + j] = (j < (int)ascii_len(vals[i])) ? vals[i][j] : 0;
        return 0;
    }
    case LX_CLOCK_GETTIME: {
        UINT64 *ts = (UINT64*)f->rsi;
        if (ts) { ts[0] = ++gTicks; ts[1] = 0; }
        return 0;
    }
    case LX_GETTIMEOFDAY:
        if (f->rdi) { ((UINT64*)f->rdi)[0] = ++gTicks; ((UINT64*)f->rdi)[1] = 0; }
        return 0;
    case LX_NANOSLEEP:
        cpu_idle();
        return 0;
    case LX_GETRANDOM: {
        UINTN n = (UINTN)f->rsi;
        kapi_random((void*)f->rdi, n);
        return n;
    }
    case LX_FSTAT: {
        UINT8 *st = (UINT8*)f->rsi;
        UINTN i;
        for (i = 0; i < 144; ++i) st[i] = 0;
        return 0;
    }
    case LX_ACCESS: {
        CHAR16 path[260];
        EFI_FILE_PROTOCOL *file;
        if (!path_from_user(f->rdi, path, 260)) return sys_fail(LX_ENOENT);
        file = efi_open(path, 1);
        if (!file) return sys_fail(LX_ENOENT);
        file->Close(file);
        return 0;
    }
    case LX_FCNTL: return 0;
    case LX_POLL: return 0;
    case LX_RT_SIGACTION:
    case LX_RT_SIGPROCMASK:
    case LX_SET_TID_ADDRESS:
    case LX_SET_ROBUST_LIST:
    case LX_PRLIMIT64:
    case LX_FUTEX:
        return 0;
    case LX_READLINK: return sys_fail(LX_ENOENT);
    case LX_IOCTL: return sys_fail(LX_ENOTTY);
    case LX_EXIT:
    case LX_EXIT_GROUP:
        serial_write("[lx] exit\n");
        lx_hex("exit ret=", gLxRet);
        lx_hex("exit rsp=", gLxRsp);
        linux_return_to_kernel(f->rdi);
        return 0;
    default:
        return sys_fail(LX_ENOSYS);
    }
}

UINT64 linux_syscall_dispatch(LinuxSyscallFrame *f)
{
    UINT64 ret;
    lx_hex("syscall nr=", f->rax);
    lx_hex("  user cs=", gLinuxUserCs);
    lx_hex("  user ss=", gLinuxUserSs);
    lx_hex("  rip=", f->rip);
    lx_hex("  rsp=", f->rsp);
    ret = do_syscall(f);
    lx_hex("  ret=", ret);
    return ret;
}

static void push_bytes(UINT64 *sp, const void *p, UINTN n)
{
    *sp -= n;
    copy_bytes((void*)*sp, p, n);
}

static int load_linux_elf(void *data, UINTN size, UINT64 *entry, UINT64 *phdr, UINT64 *phnum)
{
    Elf64_Ehdr *eh = data;
    Elf64_Phdr *ph;
    UINT64 min = ~0ULL, max = 0, base, delta;
    UINTN pages;
    int i;
    void *image;

    if (size < sizeof(*eh) || eh->e_ident[0] != 0x7f || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') return -1;
    if (eh->e_machine != 62 || (eh->e_type != 2 && eh->e_type != 3)) return -1;
    serial_write("[lx] ELF header ok\n");
    lx_hex("  type=", eh->e_type);
    lx_hex("  entry=", eh->e_entry);
    lx_hex("  phnum=", eh->e_phnum);

    ph = (Elf64_Phdr*)((UINT8*)data + eh->e_phoff);
    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_INTERP) return -2;
        if (ph[i].p_type == PT_LOAD) {
            if (ph[i].p_vaddr < min) min = ph[i].p_vaddr;
            if (ph[i].p_vaddr + ph[i].p_memsz > max) max = ph[i].p_vaddr + ph[i].p_memsz;
        }
    }
    if (min == ~0ULL) return -1;
    lx_hex("  min vaddr=", min);
    lx_hex("  max vaddr=", max);

    base = (eh->e_type == 3) ? 0x40000000ULL : min;
    delta = base - min;
    pages = (UINTN)((max - min + 4095) / 4096);
    lx_hex("  image base=", base);
    lx_hex("  image pages=", pages);
    image = kapi_alloc_pages(pages, 2);
    if (!image) return -1;

    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_LOAD) {
            UINT8 *dst;
            lx_hex("  PT_LOAD vaddr=", ph[i].p_vaddr);
            lx_hex("    filesz=", ph[i].p_filesz);
            lx_hex("    memsz=", ph[i].p_memsz);
            lx_hex("    flags=", ph[i].p_flags);
            dst = (UINT8*)(UINTN)(ph[i].p_vaddr + delta);
            copy_bytes(dst, (UINT8*)data + ph[i].p_offset, (UINTN)ph[i].p_filesz);
            {
                UINTN j;
                for (j = (UINTN)ph[i].p_filesz; j < (UINTN)ph[i].p_memsz; ++j) dst[j] = 0;
            }
        }
    }

    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_DYNAMIC) {
            Elf64_Dyn *dyn = (Elf64_Dyn*)(UINT8*)(UINTN)(ph[i].p_vaddr + delta);
            UINT64 rela = 0, relasz = 0, symtab = 0, strtab = 0;
            UINT64 jmprel = 0, pltrelsz = 0;
            int d;
            for (d = 0; dyn[d].d_tag != DT_NULL; ++d) {
                if (dyn[d].d_tag == DT_RELA) rela = dyn[d].d_val;
                else if (dyn[d].d_tag == DT_RELASZ) relasz = dyn[d].d_val;
                else if (dyn[d].d_tag == DT_SYMTAB) symtab = dyn[d].d_val;
                else if (dyn[d].d_tag == DT_STRTAB) strtab = dyn[d].d_val;
                else if (dyn[d].d_tag == 23 ) jmprel = dyn[d].d_val;
                else if (dyn[d].d_tag == 2  ) pltrelsz = dyn[d].d_val;
                else if (dyn[d].d_tag == 1  ) {
                    if (strtab) serial_write("[lx] NEEDED present\n");
                }
            }
            if (rela && relasz) {
                Elf64_Rela *r = (Elf64_Rela*)(UINT8*)(UINTN)(rela + delta);
                UINT64 n = relasz / sizeof(Elf64_Rela), k;
                for (k = 0; k < n; ++k) {
                    UINT32 type = (UINT32)(r[k].r_info & 0xffffffff);
                    UINT32 sym = (UINT32)(r[k].r_info >> 32);
                    UINT64 *slot = (UINT64*)(UINT8*)(UINTN)(r[k].r_offset + delta);
                    if (type == R_X86_64_RELATIVE) {
                        *slot = r[k].r_addend + delta;
                    } else if (type == 6 || type == 7 || type == 1) {
                        const char *name = (strtab && sym) ?
                            (const char*)(UINTN)(strtab + delta + ((Elf64_Sym*)(UINTN)(symtab + delta))[sym].st_name) : 0;
                        UINT64 addr = name ? lx_resolve(name) : 0;
                        if (addr) *slot = addr + (type == 1 ? r[k].r_addend : 0);
                        else if (name) { serial_write("[lx] unresolved "); serial_write(name); serial_write("\n"); }
                    }
                }
            }
            if (jmprel && pltrelsz && strtab && symtab) {
                Elf64_Rela *r = (Elf64_Rela*)(UINT8*)(UINTN)(jmprel + delta);
                UINT64 n = pltrelsz / sizeof(Elf64_Rela), k;
                for (k = 0; k < n; ++k) {
                    UINT32 sym = (UINT32)(r[k].r_info >> 32);
                    const char *name = (const char*)(UINTN)(strtab + delta + ((Elf64_Sym*)(UINTN)(symtab + delta))[sym].st_name);
                    UINT64 addr = lx_resolve(name);
                    if (addr) *((UINT64*)(UINT8*)(UINTN)(r[k].r_offset + delta)) = addr;
                    else { serial_write("[lx] unresolved plt "); serial_write(name); serial_write("\n"); }
                }
            }
        }
    }

    *entry = eh->e_entry + delta;
    *phdr = base + eh->e_phoff;
    *phnum = eh->e_phnum;
    return 0;
}

int linux_is_elf(const void *data, UINTN size)
{
    const Elf64_Ehdr *eh = data;
    const UINT8 *p = data;
    UINTN i;
    if (size < sizeof(*eh) || eh->e_ident[0] != 0x7f || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') return 0;
    if (eh->e_machine != 62) return 0;

    if (eh->e_ident[7] == 0x53) return 0;
    if (eh->e_ident[9] == 'S' && eh->e_ident[10] == 'E' && eh->e_ident[11] == 'X' &&
        eh->e_ident[12] == 'Y' && eh->e_ident[13] == 'O' && eh->e_ident[14] == 'S')
        return 0;

    for (i = 0; i + 13 < size; ++i)
        if (p[i] == '_' && p[i+1] == '_' && p[i+2] == 's' && p[i+3] == 'e' &&
            p[i+4] == 'x' && p[i+5] == 'y' && p[i+6] == 'o' && p[i+7] == 's')
            return 0;
    return 1;
}

int linux_is_exec(const void *data, UINTN size)
{
    const Elf64_Ehdr *eh = data;
    return size >= sizeof(*eh) && eh->e_ident[0] == 0x7f && eh->e_type == 2;
}

int linux_load_library(const CHAR16 *path)
{
    UINTN size, i, pages;
    void *data;
    Elf64_Ehdr *eh;
    Elf64_Phdr *ph;
    UINT64 min = ~0ULL, max = 0, base, delta;
    void *image;

    data = kapi_load_file(path, &size);
    if (!data) { serial_write("[lx] .so not found\n"); return -1; }
    eh = data;
    if (size < sizeof(*eh) || eh->e_ident[0] != 0x7f || eh->e_machine != 62 || eh->e_type != 3) {
        kapi_free(data);
        return -2;
    }
    if (eh->e_ident[7] == 0x53) { kapi_free(data); return -4; }
    ph = (Elf64_Phdr*)((UINT8*)data + eh->e_phoff);
    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_INTERP) { kapi_free(data); return -3; }
        if (ph[i].p_type == PT_LOAD) {
            if (ph[i].p_vaddr < min) min = ph[i].p_vaddr;
            if (ph[i].p_vaddr + ph[i].p_memsz > max) max = ph[i].p_vaddr + ph[i].p_memsz;
        }
    }
    if (min == ~0ULL) { kapi_free(data); return -1; }

    base = 0x50000000ULL + (UINT64)gLibCount * 0x1000000ULL;
    delta = base - min;
    pages = (max - min + 4095) / 4096;
    image = kapi_alloc_pages(pages, 2);
    if (!image) { kapi_free(data); return -1; }
    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_LOAD) {
            UINT8 *dst = (UINT8*)(UINTN)(ph[i].p_vaddr + delta);
            UINTN j;
            copy_bytes(dst, (UINT8*)data + ph[i].p_offset, (UINTN)ph[i].p_filesz);
            for (j = (UINTN)ph[i].p_filesz; j < (UINTN)ph[i].p_memsz; ++j) dst[j] = 0;
        }
    }
    for (i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type == PT_DYNAMIC) {
            Elf64_Dyn *dyn = (Elf64_Dyn*)(UINT8*)(UINTN)(ph[i].p_vaddr + delta);
            int d;
            for (d = 0; dyn[d].d_tag != DT_NULL; ++d) {
                if (dyn[d].d_tag == DT_RELA) {
                    Elf64_Rela *r = (Elf64_Rela*)(UINT8*)(UINTN)(dyn[d].d_val + delta);
                    UINT64 n = 0, k;
                    int e;
                    for (e = d; dyn[e].d_tag != DT_NULL; ++e)
                        if (dyn[e].d_tag == DT_RELASZ) n = dyn[e].d_val;
                    n /= sizeof(Elf64_Rela);
                    for (k = 0; k < n; ++k) {
                        if ((r[k].r_info & 0xffffffff) == R_X86_64_RELATIVE) {
                            *((UINT64*)(UINT8*)(UINTN)(r[k].r_offset + delta)) =
                                r[k].r_addend + delta;
                        }
                    }
                }
            }
        }
    }
    if (eh->e_shoff && eh->e_shnum) {
        Elf64_Shdr *sh = (Elf64_Shdr*)((UINT8*)data + eh->e_shoff);
        for (i = 0; i < eh->e_shnum; ++i) {
            if (sh[i].sh_type == 11 && sh[i].sh_link < eh->e_shnum) {
                Elf64_Sym *syms = (Elf64_Sym*)((UINT8*)data + sh[i].sh_offset);
                const char *str = (const char*)((UINT8*)data + sh[sh[i].sh_link].sh_offset);
                UINT64 n = sh[i].sh_size / sizeof(Elf64_Sym), k;
                for (k = 1; k < n; ++k)
                    if (syms[k].st_name && syms[k].st_value)
                        lx_add_sym(str + syms[k].st_name, base + syms[k].st_value);
                break;
            }
        }
    }
    gLibCount++;
    serial_write("[lx] loaded library ");
    serial_write16(path);
    lx_hex(" base=", base);
    kapi_free(data);
    return 0;
}

int linux_run(const CHAR16 *path)
{
    UINTN size;
    void *data;
    UINT64 entry, phdr, phnum;
    UINT8 *stack;
    UINT64 sp;
    char argv0[128];
    UINTN i;

    if (!path[0]) return -1;
    serial_write("[lx] run "); serial_write16(path); serial_write("\n");

    {
        static CHAR16 full[260];
        if (path[0] == L'\\' || path[0] == L'/') {
            strcpy16(full, path);
        } else {
            strcpy16(full, L"\\bin\\");
            strcat16(full, path);
        }
        path = full;
    }

    gST = kapi_system_table();
    gImage = kapi_image_handle();
    if (!gST) return -1;
    if (!gHeap) {
        gHeap = kapi_alloc_pages(HEAP_SIZE / 4096, 2);
        if (!gHeap) return -1;
        gHeapBrk = (UINT64)(UINTN)gHeap;
        gHeapMax = gHeapBrk + HEAP_SIZE;
        linux_enable_syscall();
    }

    data = kapi_load_file(path, &size);
    if (!data) return -1;
    lx_hex("file bytes=", size);
    if (load_linux_elf(data, size, &entry, &phdr, &phnum) != 0) {
        kapi_free(data);
        serial_write("[linux] unsupported ELF (static x86-64 only)\n");
        return -2;
    }

    for (i = 0; i < 127 && path[i]; ++i) argv0[i] = (char)(path[i] & 0x7F);
    argv0[i] = 0;

    stack = kapi_alloc_pages(USER_STACK_PAGES, 2);
    if (!stack) { kapi_free(data); return -1; }
    sp = (UINT64)(UINTN)(stack + USER_STACK_PAGES * 4096);
    lx_hex("heap base=", (UINT64)(UINTN)gHeap);
    lx_hex("heap brk=", gHeapBrk);
    lx_hex("heap max=", gHeapMax);
    lx_hex("stack base=", (UINT64)(UINTN)stack);
    lx_hex("stack top=", sp);

    {
        UINT64 random[2];
        UINT64 rand_ptr;
        UINT64 argv_ptr;
        kapi_random(random, sizeof(random));
        UINT64 aux[][2] = {
            { LX_AT_ENTRY, entry },
            { LX_AT_PHDR, phdr },
            { LX_AT_PHNUM, phnum },
            { LX_AT_PAGESZ, 4096 },
            { LX_AT_UID, 0 }, { LX_AT_EUID, 0 }, { LX_AT_GID, 0 }, { LX_AT_EGID, 0 },
            { LX_AT_HWCAP, 0 },
            { LX_AT_RANDOM, 0 },
            { LX_AT_NULL, 0 }
        };
        push_bytes(&sp, random, 16);
        rand_ptr = sp;
        push_bytes(&sp, argv0, ascii_len(argv0) + 1);
        argv_ptr = sp;

        for (i = 0; i < sizeof(aux) / sizeof(aux[0]); ++i) {
            if (aux[i][0] == LX_AT_RANDOM) aux[i][1] = rand_ptr;
            sp -= 16;
            ((UINT64*)sp)[0] = aux[i][0];
            ((UINT64*)sp)[1] = aux[i][1];
        }
        sp -= 8; ((UINT64*)sp)[0] = 0;
        sp -= 8; ((UINT64*)sp)[0] = argv_ptr;
        sp -= 8; ((UINT64*)sp)[0] = 1;
        sp &= ~0xFULL;
    }

    serial_write("[linux] entering ELF\n");
    lx_hex("entry=", entry);
    lx_hex("phdr=", phdr);
    lx_hex("stack=", sp);
    lx_hex("user cs=", gLinuxUserCs);
    lx_hex("user ss=", gLinuxUserSs);
    int ret = linux_enter((void*)(UINTN)entry, (void*)(UINTN)sp);
    serial_write("[linux] returned from ELF\n");
    return ret;
}
