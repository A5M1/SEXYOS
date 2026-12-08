/**
 * @file src/kernel/kplatform_uefi.c
 * @brief UEFI backend for the kernel platform interface
 */
#include "kplatform.h"
#include "efi_types.h"
#include "kernel_api.h"
#include "asm.h"
#include "lp/hid.h"

typedef struct {
    UINT32 Type;
    UINT32 Pad;
    EFI_PHYSICAL_ADDRESS PhysicalStart;
    EFI_VIRTUAL_ADDRESS VirtualStart;
    UINT64 NumberOfPages;
    UINT64 Attribute;
} MemoryDescriptor;

static EFI_SYSTEM_TABLE *gST;
static EFI_HANDLE gImage;

static EFI_GUID GraphicsOutputGuid = {
    0x9042a9de, 0x23dc, 0x4a38, { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a }
};

int kplatform_fb_info(LPFramebuffer *out)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = 0;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info;
    EFI_STATUS s;

    if (!gST || !out) return -1;
    s = gST->BootServices->LocateProtocol(&GraphicsOutputGuid, 0, (void**)&gop);
    if (EFI_ERROR(s) || !gop || !gop->Mode || !gop->Mode->Info) return -2;
    info = gop->Mode->Info;
    if (info->PixelFormat != 1) return -3;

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

#define PAGE_ARENA_PAGES 8192

static UINT8 *gPageArena;
static UINTN gPageArenaUsed;

void kplatform_init(void)
{
    gST = (EFI_SYSTEM_TABLE*)kapi_system_table();
    gImage = (EFI_HANDLE)kapi_image_handle();
}

void *kplatform_alloc(UINTN size)
{
    void *p = 0;
    if (!gST || !size) return 0;
    if (EFI_ERROR(gST->BootServices->AllocatePool(2, size, &p))) return 0;
    return p;
}

void kplatform_free(void *ptr)
{
    if (gST && ptr) gST->BootServices->FreePool(ptr);
}

void *kplatform_alloc_pages(UINTN pages)
{
    void *addr = 0;

    if (!gST || !pages) return 0;
    if (!gPageArena) {
        if (EFI_ERROR(gST->BootServices->AllocatePages(0, 2, PAGE_ARENA_PAGES,
                                                       (EFI_PHYSICAL_ADDRESS*)&addr)))
            return 0;
        gPageArena = (UINT8*)addr;
        gPageArenaUsed = 0;
    }
    if (gPageArenaUsed + pages * 4096 > (UINTN)PAGE_ARENA_PAGES * 4096)
        return 0;
    addr = gPageArena + gPageArenaUsed;
    gPageArenaUsed += pages * 4096;
    return addr;
}

void kplatform_free_pages(void *addr, UINTN pages)
{
    (void)addr;
    (void)pages;
}

void kplatform_console_write(const CHAR16 *s)
{
    if (gST && gST->ConOut && s)
        gST->ConOut->OutputString(gST->ConOut, (CHAR16*)s);
}

int kplatform_read_key(KPlatformKey *out)
{
    HIDKey key;
    if (!out || hid_read_key(&key) != 0) return -1;
    out->usage = key.Usage;
    out->modifiers = key.Modifiers;
    out->unicode = key.Unicode;
    out->scancode = key.ScanCode;
    return 0;
}

void kplatform_idle(void)
{
    cpu_idle();
}

void *kplatform_load_file(const CHAR16 *path, UINTN *out_size)
{
    EFI_LOADED_IMAGE_PROTOCOL *li;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
    EFI_FILE_PROTOCOL *root, *file;
    EFI_STATUS status;
    UINT8 info[256];
    UINTN info_size = sizeof(info);
    UINTN fsize, read;
    void *buf;

    if (!gST) return 0;
    status = gST->BootServices->HandleProtocol(gImage, &gEfiLoadedImageProtocolGuid, (void**)&li);
    if (EFI_ERROR(status) || !li) return 0;

    status = gST->BootServices->HandleProtocol(li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (void**)&fs);
    if (EFI_ERROR(status) || !fs)
        status = gST->BootServices->LocateProtocol(&gEfiSimpleFileSystemProtocolGuid, 0, (void**)&fs);
    if (EFI_ERROR(status) || !fs) return 0;

    status = fs->OpenVolume(fs, (void**)&root);
    if (EFI_ERROR(status)) return 0;

    serial_write("[kernel] open ");
    serial_write16(path);
    serial_write("\n");
    status = root->Open(root, &file, path, EFI_OPEN_MODE_READ, 0);
    root->Close(root);
    if (EFI_ERROR(status)) return 0;

    file->GetInfo(file, &gEfiFileInfoGuid, &info_size, info);
    fsize = ((EFI_FILE_INFO*)info)->FileSize;
    buf = kplatform_alloc(fsize);
    if (!buf) { file->Close(file); return 0; }

    read = fsize;
    status = file->Read(file, &read, buf);
    file->Close(file);
    if (EFI_ERROR(status)) { kplatform_free(buf); return 0; }

    *out_size = fsize;
    return buf;
}

void *kplatform_load_file8(const char *path, UINTN *size)
{
    CHAR16 wide[256];
    int i;
    if (!path) return 0;
    for (i = 0; path[i] && i < 255; ++i)
        wide[i] = (CHAR16)(UINT8)path[i];
    wide[i] = 0;
    return kplatform_load_file(wide, size);
}

void *kplatform_open_dir(const CHAR16 *path)
{
    EFI_LOADED_IMAGE_PROTOCOL *li = 0;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = 0;
    EFI_FILE_PROTOCOL *root = 0;
    EFI_FILE_PROTOCOL *dir = 0;
    CHAR16 fixed[260];
    UINTN i;

    if (!gST || !gImage) return 0;
    if (EFI_ERROR(gST->BootServices->HandleProtocol(
            gImage, &gEfiLoadedImageProtocolGuid, (void**)&li)) || !li)
        return 0;
    if (EFI_ERROR(gST->BootServices->HandleProtocol(
            li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (void**)&fs)))
        fs = 0;
    if (!fs && EFI_ERROR(gST->BootServices->LocateProtocol(
            &gEfiSimpleFileSystemProtocolGuid, 0, (void**)&fs)))
        return 0;
    if (!fs || EFI_ERROR(fs->OpenVolume(fs, (void**)&root)) || !root)
        return 0;
    if (!path || !path[0]) return root;
    for (i = 0; path[i] && i + 1 < sizeof(fixed) / sizeof(fixed[0]); ++i)
        fixed[i] = (path[i] == L'/') ? L'\\' : path[i];
    fixed[i] = 0;
    if (fixed[0] == L'\\' && !fixed[1]) return root;
    if (EFI_ERROR(root->Open(root, &dir, fixed, EFI_OPEN_MODE_READ, 0)))
        dir = 0;
    root->Close(root);
    return dir;
}

int kplatform_read_dir(void *handle, CHAR16 *name, UINTN maxlen)
{
    EFI_FILE_PROTOCOL *dir = (EFI_FILE_PROTOCOL*)handle;
    UINT8 info[512];
    UINTN size = sizeof(info);
    EFI_FILE_INFO *fi;
    UINTN i;

    if (!dir || !name || !maxlen) return 0;
    if (EFI_ERROR(dir->Read(dir, &size, info)) || size == 0) return 0;
    fi = (EFI_FILE_INFO*)info;
    for (i = 0; fi->FileName[i] && i + 1 < maxlen; ++i)
        name[i] = fi->FileName[i];
    name[i] = 0;
    return 1;
}

void kplatform_close_dir(void *handle)
{
    EFI_FILE_PROTOCOL *dir = (EFI_FILE_PROTOCOL*)handle;
    if (dir) dir->Close(dir);
}

UINT64 kplatform_epoch(void)
{
    EFI_RUNTIME_SERVICES *rs;
    EFI_TIME t;
    UINT64 days = 0;
    int y, m;
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };

    if (!gST || !gST->RuntimeServices) return 0;
    rs = (EFI_RUNTIME_SERVICES*)gST->RuntimeServices;
    if (!rs->GetTime || EFI_ERROR(rs->GetTime(&t, 0))) return 0;

    for (y = 1970; y < (int)t.Year; ++y)
        days += ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 366 : 365;
    for (m = 1; m < (int)t.Month && m <= 12; ++m) {
        days += mdays[m - 1];
        if (m == 2 && ((t.Year % 4 == 0 && t.Year % 100 != 0) || t.Year % 400 == 0))
            days++;
    }
    days += (t.Day > 0) ? t.Day - 1 : 0;
    return days * 86400ULL + (UINT64)t.Hour * 3600 + (UINT64)t.Minute * 60 + t.Second;
}

UINT64 kplatform_memory_bytes(void)
{
    UINTN size = 0, key = 0, desc_size = 0;
    UINT32 version = 0;
    UINT64 total = 0;
    void *map;
    UINTN off;

    if (!gST) return 0;
    gST->BootServices->GetMemoryMap(&size, 0, &key, &desc_size, &version);
    if (!size) return 0;
    size += 4096;
    map = kplatform_alloc(size);
    if (!map) return 0;
    if (EFI_ERROR(gST->BootServices->GetMemoryMap(&size, map, &key, &desc_size, &version))) {
        kplatform_free(map);
        return 0;
    }
    for (off = 0; off + desc_size <= size; off += desc_size) {
        MemoryDescriptor *d = (MemoryDescriptor*)((UINT8*)map + off);
        if (d->Type == 1 || d->Type == 2 || d->Type == 3 ||
            d->Type == 4 || d->Type == 7)
            total += d->NumberOfPages * 4096ULL;
    }
    kplatform_free(map);
    return total;
}
