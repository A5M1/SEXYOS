/**
 * @file src/boot/bootloader.c
 * @brief bootloader module for SexyOS.
 */
#include "efi_types.h"
#include "asm.h"
#include "splash.h"

EFI_GUID gEfiLoadedImageProtocolGuid = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
EFI_GUID gEfiSimpleFileSystemProtocolGuid = {0x964e5b22, 0x6459, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
EFI_GUID gEfiFileInfoGuid = {0x09576e92, 0x6d3f, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};

static void trace(const char *s)
{
    serial_write(s);
}

static void trace_status(const char *what, EFI_STATUS status)
{
    char hex[19];
    int i;
    hex[0] = '0';
    hex[1] = 'x';
    for (i = 0; i < 16; ++i)
        hex[2 + i] = "0123456789abcdef"[(status >> ((15 - i) * 4)) & 0xF];
    hex[18] = 0;
    trace(what);
    trace(hex);
    trace("\n");
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *ST)
{
    EFI_LOADED_IMAGE_PROTOCOL *LoadedImage;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FileSystem;
    EFI_FILE_PROTOCOL *Root;
    EFI_FILE_PROTOCOL *File;
    UINTN InfoSize;
    UINT8 InfoBuffer[256];
    EFI_FILE_INFO *FileInfo;
    UINTN FileSize;
    void *FileBuffer;
    EFI_HANDLE OSImageHandle;
    EFI_STATUS Status;

    serial_init();
    trace("bootloader: enter\n");
    splash_init(ST);
    splash_stage(0);

    Status = ST->BootServices->HandleProtocol(ImageHandle, &gEfiLoadedImageProtocolGuid, (void**)&LoadedImage);
    if (EFI_ERROR(Status)) { trace_status("bootloader: LoadedImage ", Status); return Status; }

    Status = ST->BootServices->HandleProtocol(LoadedImage->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (void**)&FileSystem);
    if (EFI_ERROR(Status)) { trace_status("bootloader: FileSystem ", Status); return Status; }

    Status = FileSystem->OpenVolume(FileSystem, (void**)&Root);
    if (EFI_ERROR(Status)) { trace_status("bootloader: OpenVolume ", Status); return Status; }

    trace("bootloader: opening os.efi\n");
    splash_stage(1);
    Status = Root->Open(Root, &File, L"\\EFI\\OS\\os.efi", EFI_OPEN_MODE_READ, 0);
    if (EFI_ERROR(Status)) { trace_status("bootloader: open os.efi ", Status); return Status; }

    InfoSize = sizeof(InfoBuffer);
    Status = File->GetInfo(File, &gEfiFileInfoGuid, &InfoSize, InfoBuffer);
    if (EFI_ERROR(Status)) { trace_status("bootloader: GetInfo ", Status); return Status; }
    FileInfo = (EFI_FILE_INFO*)InfoBuffer;
    FileSize = (UINTN)FileInfo->FileSize;
    trace("bootloader: os.efi size ok\n");

    Status = ST->BootServices->AllocatePool(2, FileSize, &FileBuffer);
    if (EFI_ERROR(Status)) { trace_status("bootloader: AllocatePool ", Status); return Status; }

    Status = File->Read(File, &FileSize, FileBuffer);
    File->Close(File);
    Root->Close(Root);
    if (EFI_ERROR(Status)) { trace_status("bootloader: Read ", Status); return Status; }

    Status = ST->BootServices->LoadImage(FALSE, ImageHandle, NULL, FileBuffer, FileSize, &OSImageHandle);
    ST->BootServices->FreePool(FileBuffer);
    if (EFI_ERROR(Status)) { trace_status("bootloader: LoadImage os.efi ", Status); return Status; }

    trace("bootloader: starting os.efi\n");
    splash_stage(2);
    splash_done();
    Status = ST->BootServices->StartImage(OSImageHandle, 0, NULL);
    trace_status("bootloader: StartImage returned ", Status);
    return Status;
}
