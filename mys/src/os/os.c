/**
 * @file src/os/os.c
 * @brief os module for SexyOS.
 */
#include "efi_types.h"
#include "lp/hal.h"
#include "lp/console.h"
#include "lp/io.h"
#include "lp/gfx.h"
#include "lp/sysinfo.h"

extern LP_API void kapi_print(const CHAR16 *s);
extern LP_API void *kapi_alloc(UINTN size);
extern LP_API void kapi_free(void *ptr);
extern LP_API int kapi_read_key(CHAR16 *unicode, UINT16 *scancode);
extern LP_API int kapi_framebuffer_info(LPFramebuffer *out);
extern LP_API void *kapi_open_file(const CHAR16 *path, UINT64 mode);
extern LP_API UINTN kapi_get_file_size(void *handle);
extern LP_API UINTN kapi_read_file(void *handle, void *buffer, UINTN size);
extern LP_API UINTN kapi_write_file(void *handle, const void *buffer, UINTN size);
extern LP_API void kapi_close_file(void *handle);
extern LP_API void *kapi_open_dir(const CHAR16 *path);
extern LP_API int kapi_read_dir(void *handle, CHAR16 *name, UINTN maxlen);
extern LP_API void kapi_close_dir(void *handle);
extern LP_API UINT64 kapi_get_file_position(void *handle);
extern LP_API void kapi_set_file_position(void *handle, UINT64 pos);
extern LP_API void kapi_flush_file(void *handle);
extern LP_API void *kapi_create_file(const CHAR16 *path);
extern LP_API void kapi_delete_file(const CHAR16 *path);

static EFI_SYSTEM_TABLE *gST;
static EFI_HANDLE gImageHandle;
static EFI_LOADED_IMAGE_PROTOCOL *gLoadedImage;
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *gFileSystem;
static void (LP_API *gPrintHook)(const CHAR16 *s);

void lp_set_print_hook(void (LP_API *hook)(const CHAR16 *s))
{
    gPrintHook = hook;
}

static EFI_GUID LoadedImageProtocolGuid = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID FileSystemProtocolGuid = {0x964e5b22, 0x6459, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID FileInfoGuid = {0x09576e92, 0x6d3f, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID GraphicsOutputGuid = {0x9042a9de, 0x23dc, 0x4a38, {0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};

LP_API void os_init(void *efi_system_table, void *image_handle)
{
    gST = (EFI_SYSTEM_TABLE*)efi_system_table;
    gImageHandle = (EFI_HANDLE)image_handle;
    gLoadedImage = 0;
    gFileSystem = 0;
    if (!gST) return;
    gST->BootServices->HandleProtocol(gImageHandle, &LoadedImageProtocolGuid, (void**)&gLoadedImage);
    if (gLoadedImage) {
        gST->BootServices->HandleProtocol(gLoadedImage->DeviceHandle, &FileSystemProtocolGuid, (void**)&gFileSystem);
    }
    if (!gFileSystem) {
        gST->BootServices->LocateProtocol(&FileSystemProtocolGuid, 0, (void**)&gFileSystem);
    }
}

void print(const CHAR16 *s)
{
    if (gPrintHook) { gPrintHook(s); return; }
    if (!gST) { kapi_print(s); return; }
    gST->ConOut->OutputString(gST->ConOut, s);
}

void print_char(CHAR16 c)
{
    CHAR16 buf[2];
    buf[0] = c;
    buf[1] = 0;
    print(buf);
}

void print_hex_byte(UINT8 byte)
{
    CHAR16 hex[] = L"0123456789ABCDEF";
    print_char(hex[(byte >> 4) & 0xF]);
    print_char(hex[byte & 0xF]);
}

void print_hex_64(UINT64 value)
{
    int i;
    for (i = 15; i >= 0; --i)
        print_hex_byte((UINT8)(value >> (i * 4)));
}

void lp_debug(const char *s)
{
    serial_write(s);
}

void lp_debug_hex(UINT64 value)
{
    char buf[19];
    int i;
    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = "0123456789abcdef"[(value >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    serial_write(buf);
}

void lp_debug_dec(UINT64 value)
{
    char buf[21];
    int i = 20;
    buf[i] = 0;
    if (!value) { serial_write("0"); return; }
    while (value && i > 0) {
        buf[--i] = (char)('0' + (value % 10));
        value /= 10;
    }
    serial_write(&buf[i]);
}

int lp_framebuffer_info(LPFramebuffer *out)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = 0;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info;
    EFI_STATUS s;

    if (!out) return -1;
    if (!gST) return kapi_framebuffer_info(out);
    s = gST->BootServices->LocateProtocol(&GraphicsOutputGuid, 0, (void**)&gop);
    if (EFI_ERROR(s) || !gop || !gop->Mode || !gop->Mode->Info) {
        lp_debug("[syslib] framebuffer: no GOP, status="); lp_debug_hex(s); lp_debug("\n");
        return -2;
    }

    info = gop->Mode->Info;
    if (info->PixelFormat != 1) {
        lp_debug("[syslib] framebuffer: unsupported pixel format=");
        lp_debug_dec(info->PixelFormat); lp_debug("\n");
        return -3;
    }

    out->Base = gop->Mode->FrameBufferBase;
    out->Size = gop->Mode->FrameBufferSize;
    out->Width = info->HorizontalResolution;
    out->Height = info->VerticalResolution;
    out->Stride = info->PixelsPerScanLine;
    out->PixelFormat = info->PixelFormat;
    out->RedMask = info->PixelInformation.RedMask;
    out->GreenMask = info->PixelInformation.GreenMask;
    out->BlueMask = info->PixelInformation.BlueMask;
    return 0;
}

void *alloc(UINTN size)
{
    void *p = 0;
    EFI_STATUS s;
    if (!gST) return kapi_alloc(size);
    s = gST->BootServices->AllocatePool(2, size, &p);
    return EFI_ERROR(s) ? 0 : p;
}

void free(void *ptr)
{
    if (!ptr) return;
    if (!gST) { kapi_free(ptr); return; }
    gST->BootServices->FreePool(ptr);
}

static EFI_FILE_PROTOCOL *get_root(void)
{
    if (!gFileSystem) return 0;
    EFI_FILE_PROTOCOL *root = 0;
    EFI_STATUS s = gFileSystem->OpenVolume(gFileSystem, (void**)&root);
    if (EFI_ERROR(s)) return 0;
    return root;
}

static CHAR16 *normalize_path(const CHAR16 *path, CHAR16 *buf, UINTN max)
{
    UINTN i;
    if (!path) return 0;
    for (i = 0; path[i] && i + 1 < max; ++i)
        buf[i] = (path[i] == L'/') ? L'\\' : path[i];
    buf[i] = 0;
    return buf;
}

void *open_file(const CHAR16 *path, UINT64 mode)
{
    EFI_FILE_PROTOCOL *root = get_root();
    EFI_FILE_PROTOCOL *file = 0;
    CHAR16 fixed[260];
    EFI_STATUS s;

    if (!path) return 0;
    if (!gST) return kapi_open_file(path, mode);
    normalize_path(path, fixed, 260);

    if (strcmp16(fixed, L"\\dev\\urandom") == 0 ||
        strcmp16(fixed, L"\\dev\\random") == 0)
        return (void*)1;

    if (!root) return 0;
    s = root->Open(root, &file, fixed, mode, 0);
    root->Close(root);
    if (EFI_ERROR(s)) return 0;
    return file;
}

UINTN get_file_size(void *handle)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    UINT8 info[256];
    UINTN sz = sizeof(info);
    EFI_STATUS s;
    if (!gST) return kapi_get_file_size(handle);
    if (handle == (void*)1) return 0;
    s = file->GetInfo(file, &FileInfoGuid, &sz, info);
    if (EFI_ERROR(s)) return 0;
    return ((EFI_FILE_INFO*)info)->FileSize;
}

extern LP_API void kapi_random(void *buf, UINTN len);

void lp_urandom(void *buf, UINTN len)
{
    kapi_random(buf, len);
}

UINTN read_file(void *handle, void *buffer, UINTN size)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    UINTN sz = size;
    EFI_STATUS s;
    if (!gST) return kapi_read_file(handle, buffer, size);
    if (handle == (void*)1) {
        kapi_random(buffer, size);
        return size;
    }
    s = file->Read(file, &sz, buffer);
    if (EFI_ERROR(s)) return 0;
    return sz;
}

UINTN write_file(void *handle, const void *buffer, UINTN size)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    UINTN sz = size;
    EFI_STATUS s;
    if (!gST) return kapi_write_file(handle, buffer, size);
    if (handle == (void*)1) return 0;
    s = file->Write(file, &sz, buffer);
    if (EFI_ERROR(s)) return 0;
    return sz;
}

void close_file(void *handle)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    if (!gST) { kapi_close_file(handle); return; }
    if (file && file != (void*)1) file->Close(file);
}

void *open_dir(const CHAR16 *path)
{
    if (!gST) return kapi_open_dir(path);
    return open_file(path, EFI_OPEN_MODE_READ);
}

int read_dir(void *handle, CHAR16 *name, UINTN maxlen)
{
    EFI_FILE_PROTOCOL *dir = (EFI_FILE_PROTOCOL*)handle;
    UINT8 info[512];
    UINTN sz = sizeof(info);
    EFI_STATUS s;
    if (!gST) return kapi_read_dir(handle, name, maxlen);
    s = dir->Read(dir, &sz, info);
    if (EFI_ERROR(s) || sz == 0) return 0;
    EFI_FILE_INFO *fi = (EFI_FILE_INFO*)info;
    UINTN i;
    for (i = 0; fi->FileName[i] && i < maxlen - 1; ++i)
        name[i] = fi->FileName[i];
    name[i] = 0;
    return 1;
}

void close_dir(void *handle)
{
    if (!gST) { kapi_close_dir(handle); return; }
    close_file(handle);
}

UINT64 get_file_position(void *handle)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    UINT64 pos = 0;
    if (!gST) return kapi_get_file_position(handle);
    file->GetPosition(file, &pos);
    return pos;
}

void set_file_position(void *handle, UINT64 pos)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    if (!gST) { kapi_set_file_position(handle, pos); return; }
    file->SetPosition(file, pos);
}

void flush_file(void *handle)
{
    EFI_FILE_PROTOCOL *file = (EFI_FILE_PROTOCOL*)handle;
    if (!gST) { kapi_flush_file(handle); return; }
    file->Flush(file);
}

void *create_file(const CHAR16 *path)
{
    if (!gST) return kapi_create_file(path);
    return open_file(path, EFI_OPEN_MODE_READ | EFI_OPEN_MODE_WRITE | EFI_OPEN_MODE_CREATE);
}

void delete_file(const CHAR16 *path)
{
    EFI_FILE_PROTOCOL *root;
    EFI_FILE_PROTOCOL *file = 0;
    CHAR16 fixed[260];
    EFI_STATUS s;

    if (!gST) { kapi_delete_file(path); return; }
    root = get_root();
    if (!root) return;
    s = root->Open(root, &file, normalize_path(path, fixed, 260),
                   EFI_OPEN_MODE_READ | EFI_OPEN_MODE_WRITE, 0);
    if (!EFI_ERROR(s)) {
        file->Delete(file);
    }
    root->Close(root);
}

extern LP_API int kernel_spawn_task(const CHAR16 *path);
extern LP_API int kernel_spawn_task_arg(const CHAR16 *path, const CHAR16 *arg);
extern LP_API void kernel_yield(void);

int lp_spawn(const CHAR16 *path)
{
    return kernel_spawn_task(path);
}

int lp_spawn_arg(const CHAR16 *path, const CHAR16 *arg)
{
    return kernel_spawn_task_arg(path, arg ? arg : L"");
}

void lp_yield(void)
{
    kernel_yield();
}

int read_key(CHAR16 *unicode, UINT16 *scancode)
{
    EFI_INPUT_KEY key;
    EFI_STATUS s;
    if (!gST) return kapi_read_key(unicode, scancode);
    s = gST->ConIn->ReadKeyStroke(gST->ConIn, &key);
    if (EFI_ERROR(s)) return -1;
    *unicode = key.UnicodeChar;
    *scancode = key.ScanCode;
    return 0;
}

extern LP_API UINT64 kapi_memory_bytes(void);
extern LP_API UINT64 kapi_uptime_seconds(void);

static void copy8(char *dst, UINTN cap, const char *src)
{
    UINTN i = 0;
    if (!cap) return;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = 0;
}

static void trim_spaces(char *s)
{
    char *p = s;
    char *end;
    while (*p == ' ') ++p;
    if (p != s) {
        UINTN n = 0;
        while (p[n]) { s[n] = p[n]; ++n; }
        s[n] = 0;
    }
    end = s + strlen8(s);
    while (end > s && end[-1] == ' ') {
        *--end = 0;
    }
}

void lp_sysinfo(LPSysInfo *out)
{
    LPFramebuffer fb;
    UINT32 a, b, c, d, maxext;
    char vendor[13];
    char brand[49];
    int i;

    if (!out) return;
    memset(out, 0, sizeof(*out));

    copy8(out->os_name, sizeof(out->os_name), "SexyOS");
    copy8(out->os_version, sizeof(out->os_version), "0.1");
    copy8(out->arch, sizeof(out->arch), "x86_64");

    cpu_cpuid(0, 0, &a, &b, &c, &d);
    *(UINT32*)&vendor[0] = b;
    *(UINT32*)&vendor[4] = d;
    *(UINT32*)&vendor[8] = c;
    vendor[12] = 0;
    copy8(out->cpu_vendor, sizeof(out->cpu_vendor), vendor);

    brand[0] = 0;
    cpu_cpuid(0x80000000u, 0, &maxext, &b, &c, &d);
    if (maxext >= 0x80000004u) {
        for (i = 0; i < 3; ++i) {
            cpu_cpuid(0x80000002u + (UINT32)i, 0, &a, &b, &c, &d);
            *(UINT32*)&brand[i * 16 + 0] = a;
            *(UINT32*)&brand[i * 16 + 4] = b;
            *(UINT32*)&brand[i * 16 + 8] = c;
            *(UINT32*)&brand[i * 16 + 12] = d;
        }
        brand[48] = 0;
    }
    trim_spaces(brand);
    copy8(out->cpu_brand, sizeof(out->cpu_brand), brand);

    cpu_cpuid(1, 0, &a, &b, &c, &d);
    out->cpu_cores = (b >> 16) & 0xFFu;
    if (!out->cpu_cores) out->cpu_cores = 1;

    out->memory_bytes = kapi_memory_bytes();
    out->uptime_seconds = kapi_uptime_seconds();
    if (lp_framebuffer_info(&fb) == 0) {
        out->screen_width = fb.Width;
        out->screen_height = fb.Height;
    }
}

