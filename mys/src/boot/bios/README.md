
todo: clanker porting, no way in hell am i gonna redo the hell that was figuring out uefi for legacy bios implementation. the only part i wrote here is the assembly and some of the kernel. if you hate im using an llm here, go fuck yourself. 

# Legacy BIOS / MBR boot chain (native, no UEFI)

Native BIOS boot path for SexyOS. There is **no UEFI service emulation** here.

- `mbr.asm` — 512-byte MBR boot sector (16-bit real mode). Prints to VGA + COM1,
  reads `stage2` from LBA 1 via INT 13h extensions, and jumps to it.
- `stage2.asm` — loads the 64-bit BIOS kernel from LBA 17 to `0x0000:0x10000`,
  enters protected mode, builds identity page tables (first 8 MiB, 2 MiB pages),
  enables long mode, and far-jumps to `0x10000`.
- `bios_kernel_entry.asm` — 64-bit entry: sets up the stack, calls the C kernel,
  and provides the platform primitives (`bios_serial_write`, `bios_serial_putc`,
  `bios_halt`).
- `bios_kernel.c` — minimal native BIOS kernel (freestanding, no UEFI). This is
  the platform-layer starting point.

## Build

```sh
python scripts/mys.py build --boot bios     # build/mbr.img
python scripts/mys.py build --boot all      # UEFI image + MBR image
```

`build/mbr.img` layout: MBR at 0, stage2 at LBA 1..16, BIOS kernel at LBA 17.

## Test (SeaBIOS)

```sh
qemu-system-x86_64 -nographic -drive format=raw,file=build/mbr.img -no-reboot
```

Expected output (MBR/stage2 lines are doubled because `-nographic` mirrors both
COM1 and VGA):

```
Booting from Hard Disk..
SexyOS MBR: loading stage2
SexyOS MBR: jumping to stage2
SexyOS stage2: loading BIOS kernel
SexyOS stage2: entering long mode
SexyOS BIOS kernel: entered 64-bit long mode
SexyOS BIOS kernel: native platform layer up (no UEFI)
SexyOS BIOS kernel: MBR boot path OK
```

## Next

Port the kernel onto a BIOS platform layer (memory map, disk/FAT, VBE graphics,
keyboard, RTC) and reuse the scheduler/syscall/process core. See Subplan G.
