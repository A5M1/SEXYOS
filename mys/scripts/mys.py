"""Consolidated SexyOS build/run/test tool.

Replaces build.ps1, run.ps1, start.ps1, stop.ps1, test.ps1 and the
corresponding .sh wrappers with one cross-platform Python entry point.

Usage:
    python scripts/mys.py build [--clean]
    python scripts/mys.py run   [--gui] [--iso] [--vvfat]
                                [--timeout-seconds N] [--monitor-port N] [--no-build]
    python scripts/mys.py start [--iso] [--wait] [--memory-mb N] [--no-build]
    python scripts/mys.py stop  [--quiet]
    python scripts/mys.py test  [--boot-timeout-seconds N] [--build]

Environment overrides:
    MSYS2_ROOT, CLANG, LLD_LINK, LD_LLD, MFORMAT, MCOPY, MMD, SFDISK,
    XORRISO, QEMU, OVMF_CODE, OVMF_VARS, FW_DIR, QEMU_ACCEL
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
OBJ = BUILD / "obj"
ESP = BUILD / "esp"
INCLUDE = ROOT / "src" / "include"
ASM = ROOT / "src" / "hal"

IS_WINDOWS = os.name == "nt"

if IS_WINDOWS:
    MSYS = Path(os.environ.get("MSYS2_ROOT") or r"C:\msys64")
else:
    MSYS = Path(os.environ.get("MSYS2_ROOT") or "/usr")

PROG_FILES = Path(os.environ.get("ProgramFiles") or r"C:\Program Files")

IMAGE_DIRS = [
    "/EFI",
    "/EFI/BOOT",
    "/EFI/OS",
    "/bin",
    "/icons",
    "/etc",
    "/home",
    "/home/user",
    "/var",
    "/var/log",
    "/var/tmp",
    "/tmp",
    "/dev",
    "/usr",
    "/usr/lib",
    "/root",
]

COFF_FLAGS = [
    "--target=x86_64-pc-win32-coff",
    "-ffreestanding",
    "-fno-builtin",
    "-fshort-wchar",
    "-mno-red-zone",
    "-fno-stack-protector",
    "-mno-stack-arg-probe",
    "-fno-asynchronous-unwind-tables",
    "-fno-unwind-tables",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    f"-I{INCLUDE}",
    "-c",
]

ELF_PIC_FLAGS = [
    "--target=x86_64-unknown-none",
    "-ffreestanding",
    "-fno-builtin",
    "-fshort-wchar",
    "-mno-red-zone",
    "-fno-stack-protector",
    "-fno-asynchronous-unwind-tables",
    "-fno-unwind-tables",
    "-DSEXYOS_USER",
    "-fPIC",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    f"-I{INCLUDE}",
    "-c",
]

ASM_COFF_FLAGS = ["--target=x86_64-pc-win32-coff", "-c"]
ASM_ELF_FLAGS = ["--target=x86_64-unknown-none", "-c"]

AARCH64_FLAGS = [
    "--target=aarch64-none-elf",
    "-ffreestanding",
    "-fno-builtin",
    "-fshort-wchar",
    "-mno-stack-arg-probe",
    "-fno-stack-protector",
    "-fno-asynchronous-unwind-tables",
    "-fno-unwind-tables",
    "-fPIC",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    f"-I{INCLUDE}",
    "-c",
]

AARCH64_ASM_FLAGS = ["--target=aarch64-none-elf", "-c"]

LINUX_FLAGS = [
    "--target=x86_64-unknown-linux-gnu",
    "-ffreestanding",
    "-fno-builtin",
    "-fno-pic",
    "-fno-pie",
    "-fno-stack-protector",
    "-fno-asynchronous-unwind-tables",
    "-O2",
    "-c",
]

def discover(dirs, suffixes):
    """discover."""
    found = []
    for d in dirs:
        base = ROOT / d
        if not base.is_dir():
            continue
        for path in sorted(base.iterdir()):
            if path.is_file() and path.suffix in suffixes:
                found.append(path)
    return found


LIBC_SOURCES = discover(["src/libc"], {".c"})
KERNEL_SOURCES = discover(["src/kernel", "src/kernel/uefi", "src/hid", "src/compat", "src/crypto"], {".c"})
BIOS_KERNEL_SOURCES = (discover(["src/kernel", "src/hid", "src/compat", "src/crypto"], {".c"})
                       + discover(["src/boot/bios"], {".c"})
                       + discover(["src/drivers/gfx"], {".c"}))
BOOT_SOURCES = discover(["src/boot"], {".c"})
BIOS_DATA = discover(["src/boot/bios"], {".txt"})
LINUX_SOURCES = discover(["src/linux"], {".c"})
OS_SOURCES = discover(["src/os"], {".c"})
HID_SOURCES = discover(["src/hid"], {".c"})
GFX_SOURCES = discover(["src/drivers/gfx"], {".c"})
UI_SOURCES = discover(["src/ui"], {".c"})
USER_GFX_SOURCES = [ROOT / "src" / "user" / "gfx.c"]
GFX_APP_SOURCES = discover(["src/gfxapps"], {".c"})
KERNEL_ASM = discover(["src/hal"], {".asm"})
UEFI_ENTRY_ASM = discover(["src/boot/uefi"], {".asm"})
ELF_ASM = discover(["src/hal", "src/hal/elf", "src/drivers/gfx"], {".asm"})
AARCH64_ASM = discover(["src/hal/arm64"], {".S"})

TEST_CHECKS = [
    ("banner", "SexyOS - ring 0 shell"),
    ("cpu", "vendor:"),
    ("memtest", "memset pattern: ok"),
    ("pci", "PCI bus 0"),
    ("int3", "breakpoint acknowledged"),
    ("write+cat", "hello"),
    ("desktop", "desktop: ready"),
]

class Fatal(Exception):
    """Fatal."""
    pass

def note(message: str) -> None:
    """note."""
    print(message)

def warn(message: str) -> None:
    """warn."""
    print(f"warning: {message}", file=sys.stderr)

def sleep(seconds: float) -> None:
    """sleep."""
    time.sleep(seconds)

def color(text: str, code: str) -> str:
    """color."""
    if sys.stdout.isatty():
        return f"\x1b[{code}m{text}\x1b[0m"
    return text

def find_tool(name: str, candidates: list[Path], required: bool = True) -> str | None:
    """Resolve a tool using an env override, explicit candidates, then PATH."""
    override = os.environ.get(name)
    if override:
        return override
    for candidate in candidates:
        if Path(candidate).is_file():
            return str(candidate)
    found = shutil.which(name)
    if found:
        return found
    if required:
        raise Fatal(
            f"required tool '{name}' not found. Install it or set environment variable {name}."
        )
    return None

def run_tool(
    exe: str,
    args: list[object],
    *,
    stdin_text: str | None = None,
    cwd: Path | None = None,
    quiet: bool = False,
) -> None:
    """run_tool."""
    cmd = [str(exe), *(str(a) for a in args)]
    kwargs: dict = {"text": True, "cwd": str(cwd) if cwd else None}
    if stdin_text is not None:
        kwargs["input"] = stdin_text
    if quiet:
        kwargs["stdout"] = subprocess.DEVNULL
        kwargs["stderr"] = subprocess.DEVNULL
    result = subprocess.run(cmd, **kwargs)
    if result.returncode != 0:
        raise Fatal(
            f"{Path(str(exe)).name} failed with exit code {result.returncode}"
        )

def write_text(path: Path, lines: str | list[str]) -> None:
    """write_text."""
    if isinstance(lines, list):
        data = "\n".join(lines) + "\n"
    else:
        data = lines if lines.endswith("\n") else lines + "\n"
    path.write_text(data, encoding="ascii", newline="\n")

def prepend_path(directory: Path) -> None:
    """prepend_path."""
    if directory.is_dir():
        os.environ["PATH"] = str(directory) + os.pathsep + os.environ.get("PATH", "")

def compile_coff(clang: str, source: Path, output: Path) -> None:
    """compile_coff."""
    run_tool(clang, [*COFF_FLAGS, str(source), "-o", str(output)])

def compile_elf_pic(clang: str, source: Path, output: Path) -> None:
    """compile_elf_pic."""
    run_tool(clang, [*ELF_PIC_FLAGS, str(source), "-o", str(output)])

def assemble(clang: str, source: Path, output: Path, flags: list[str]) -> None:
    """assemble."""
    run_tool(clang, [*flags, str(source), "-o", str(output)])

def link_efi(lld_link: str, entry: str, output: Path, objects: list[Path]) -> None:
    """link_efi."""
    args: list[object] = [
        "/nologo",
        "/subsystem:efi_application",
        f"/entry:{entry}",
        "/nodefaultlib",
        "/machine:x64",
        "/fixed:no",
        "/dynamicbase",
        f"/out:{output}",
        *objects,
    ]
    run_tool(lld_link, args)

def mark_sexyos_elf(path: Path) -> None:
    """Set EI_OSABI/EI_ABIVERSION and stamp the SEXYOS signature."""
    with open(path, "r+b") as fh:
        header = fh.read(16)
        if header[:4] != b"\x7fELF":
            return
        header = bytearray(header)
        header[7] = 0x53
        header[8] = 1
        header[9:15] = b"SEXYOS"
        fh.seek(0)
        fh.write(header)

def link_so(ld_lld: str, output: Path, objects: list[Path]) -> None:
    """link_so."""
    run_tool(ld_lld, ["-shared", "-Bsymbolic", "-o", str(output), *objects])
    mark_sexyos_elf(output)

def link_elf_app(ld_lld: str, entry: str, output: Path, objects: list[Path]) -> None:
    """link_elf_app."""
    run_tool(
        ld_lld,
        ["-shared", "-Bsymbolic", "-e", entry, "-o", str(output), *objects],
    )
    mark_sexyos_elf(output)

def _truncate(path: Path, size: int) -> None:
    """_truncate."""
    if path.exists():
        path.unlink()
    with open(path, "wb") as fh:
        fh.truncate(size)

def _mcopy_files(mcopy: str, partition: str, source: Path, destination: str) -> None:
    """_mcopy_files."""
    for entry in sorted(source.iterdir()):
        if entry.is_file():
            run_tool(
                mcopy,
                ["-i", partition, str(entry), f"::{destination}/{entry.name}"],
            )

def _populate_filesystem(
    mformat: str,
    mcopy: str,
    mmd: str,
    path: Path,
    *,
    fat32: bool,
) -> None:
    """_populate_filesystem."""
    if path.exists():
        path.unlink()
    _truncate(path, 128 * 1024 * 1024 if fat32 else 16 * 1024 * 1024)

    mformat_args: list[object] = ["-i", str(path)]
    if fat32:
        mformat_args.append("-F")
    mformat_args += ["-v", "SEXYOS", "::"]
    run_tool(mformat, mformat_args)

    run_tool(mmd, ["-i", str(path), *(f"::{d}" for d in IMAGE_DIRS)])

    run_tool(
        mcopy,
        ["-i", str(path), str(ESP / "EFI" / "BOOT" / "BOOTX64.EFI"), "::/EFI/BOOT/BOOTX64.EFI"],
    )
    _mcopy_files(mcopy, str(path), ESP / "EFI" / "OS", "/EFI/OS")
    _mcopy_files(mcopy, str(path), ESP / "bin", "/bin")
    _mcopy_files(mcopy, str(path), ESP / "icons", "/icons")
    _mcopy_files(mcopy, str(path), ESP / "etc", "/etc")
    _mcopy_files(mcopy, str(path), ESP / "home" / "user", "/home/user")
    _mcopy_files(mcopy, str(path), ESP / "var" / "log", "/var/log")

def build(clean: bool = False) -> None:
    """build."""
    if clean and BUILD.exists():
        shutil.rmtree(BUILD)

    clang = find_tool("CLANG", [MSYS / "mingw64" / "bin" / "clang.exe"])
    lld_link = find_tool(
        "LLD_LINK",
        [
            PROG_FILES / "LLVM" / "bin" / "lld-link.exe",
            MSYS / "clang64" / "bin" / "lld-link.exe",
            MSYS / "mingw64" / "bin" / "lld-link.exe",
        ],
    )
    ld_lld = find_tool(
        "LD_LLD",
        [
            PROG_FILES / "LLVM" / "bin" / "ld.lld.exe",
            MSYS / "clang64" / "bin" / "ld.lld.exe",
            MSYS / "mingw64" / "bin" / "ld.lld.exe",
        ],
    )

    directories = [
        OBJ / "coff",
        OBJ / "elf",
        OBJ / "apps",
        ESP / "EFI" / "BOOT",
        ESP / "EFI" / "OS",
        ESP / "bin",
        ESP / "icons",
        ESP / "etc",
        ESP / "home" / "user",
        ESP / "var" / "log",
        ESP / "var" / "tmp",
        ESP / "tmp",
        ESP / "dev",
        ESP / "usr" / "lib",
        ESP / "root",
    ]
    for directory in directories:
        directory.mkdir(parents=True, exist_ok=True)

    for stale in (ESP / "bin").glob("*.elf"):
        stale.unlink()

    for icon in sorted((ROOT / "src" / "icons").glob("*.bmp")):
        shutil.copyfile(icon, ESP / "icons" / icon.name)

    write_text(
        ESP / "etc" / "os-release",
        [
            "NAME=SexyOS",
            "ID=sexyos",
            "VERSION=0.1",
            'PRETTY_NAME="SexyOS 0.1"',
        ],
    )
    write_text(ESP / "etc" / "hostname", "sexyos")
    write_text(ESP / "etc" / "motd", "Welcome to SexyOS.")
    write_text(
        ESP / "etc" / "desktop.conf",
        [
            "Terminal|term.sexe|shell",
            "Pong|pong.sexe|pong",
            "Mouse|mouse.sexe|mouse",
            "Sysinfo|sysinfo.sexe|system",
            "Settings|settings.sexe|settings",
        ],
    )
    write_text(ESP / "home" / "user" / "README", "Your home directory.")
    write_text(ESP / "var" / "log" / "README", "System logs.")

    asm_coff: dict[str, Path] = {}
    for source in [*KERNEL_ASM, *UEFI_ENTRY_ASM]:
        out = OBJ / "coff" / f"{source.stem}.o"
        assemble(clang, source, out, ASM_COFF_FLAGS)
        asm_coff[source.stem] = out

    asm_elf: dict[str, Path] = {}
    for source in ELF_ASM:
        out = OBJ / "elf" / f"{source.stem}.o"
        assemble(clang, source, out, ASM_ELF_FLAGS)
        asm_elf[source.stem] = out

    boot_objs: list[Path] = []
    for source in BOOT_SOURCES:
        out = OBJ / "coff" / f"{source.stem}.o"
        compile_coff(clang, source, out)
        boot_objs.append(out)
    link_efi(
        lld_link,
        "efi_entry",
        ESP / "EFI" / "BOOT" / "BOOTX64.EFI",
        [*boot_objs, asm_coff["efi_entry"], asm_coff["serial"]],
    )

    kernel_objs: list[Path] = []
    for source in KERNEL_SOURCES:
        out = OBJ / "coff" / f"k_{source.stem}.o"
        compile_coff(clang, source, out)
        kernel_objs.append(out)
    kernel_objs += [*asm_coff.values()]
    link_efi(lld_link, "efi_entry", ESP / "EFI" / "OS" / "os.efi", kernel_objs)

    libc_objs: list[Path] = []
    for source in LIBC_SOURCES:
        out = OBJ / "elf" / f"libc_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        libc_objs.append(out)
    link_so(ld_lld, ESP / "EFI" / "OS" / "libc.so",
            [asm_elf["mem_sysv"], asm_elf["usyscall"], *libc_objs])

    os_objs: list[Path] = []
    for source in OS_SOURCES:
        out = OBJ / "elf" / f"os_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        os_objs.append(out)
    link_so(ld_lld, ESP / "EFI" / "OS" / "os.so", os_objs)

    hid_objs: list[Path] = []
    for source in HID_SOURCES:
        out = OBJ / "elf" / f"hid_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        hid_objs.append(out)
    link_so(ld_lld, ESP / "EFI" / "OS" / "hid.so",
            [asm_elf["port_sysv"], *hid_objs])

    gfx_objs: list[Path] = []
    for source in GFX_SOURCES:
        out = OBJ / "elf" / f"gfx_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        gfx_objs.append(out)
    link_so(ld_lld, ESP / "EFI" / "OS" / "3dfx.so",
            [*gfx_objs, asm_elf["gfx_sysv"]])

    user_gfx_objs: list[Path] = []
    for source in USER_GFX_SOURCES:
        out = OBJ / "elf" / f"user_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        user_gfx_objs.append(out)
    link_so(ld_lld, ESP / "EFI" / "OS" / "libgfx.so",
            [asm_elf["gfx_sysv"], asm_elf["usyscall"], *user_gfx_objs])

    ui_objs: list[Path] = []
    for source in UI_SOURCES:
        out = OBJ / "elf" / f"ui_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        ui_objs.append(out)
    link_so(ld_lld, ESP / "EFI" / "OS" / "ui.so", ui_objs)

    app_start = asm_elf["app_start"]
    usyscall_obj = asm_elf["usyscall"]

    linux_objs: list[Path] = []
    for source in LINUX_SOURCES:
        out = OBJ / f"linux_{source.stem}.o"
        run_tool(clang, [*LINUX_FLAGS, str(source), "-o", str(out)])
        linux_objs.append(out)
    if linux_objs:
        run_tool(
            ld_lld,
            ["-static", "-e", "_start", "-o", str(ESP / "bin" / "hello.sexe"),
             *linux_objs],
        )

    for app in sorted((ROOT / "src" / "apps").glob("*.c"), key=lambda p: p.name):
        out_obj = OBJ / "apps" / f"{app.stem}.o"
        out_exe = ESP / "bin" / f"{app.stem}.sexe"
        compile_elf_pic(clang, app, out_obj)
        link_elf_app(ld_lld, "_start", out_exe,
                     [app_start, asm_elf["mem_sysv"], usyscall_obj, *libc_objs, out_obj])

    for app in sorted(GFX_APP_SOURCES, key=lambda p: p.name):
        out_obj = OBJ / "apps" / f"{app.stem}.o"
        out_exe = ESP / "bin" / f"{app.stem}.sexe"
        compile_elf_pic(clang, app, out_obj)
        link_elf_app(ld_lld, "_start", out_exe,
                     [app_start, asm_elf["mem_sysv"], usyscall_obj,
                      asm_elf["gfx_sysv"], *user_gfx_objs, *libc_objs, out_obj])

    gfxtest_obj = OBJ / "apps" / "gfxtest.o"
    compile_elf_pic(clang, ROOT / "src" / "user" / "gfxtest.c", gfxtest_obj)
    link_elf_app(ld_lld, "_start", ESP / "bin" / "gfxtest.sexe",
                 [app_start, asm_elf["mem_sysv"], usyscall_obj,
                  asm_elf["gfx_sysv"], *user_gfx_objs, gfxtest_obj])

    mformat = find_tool(
        "MFORMAT",
        [MSYS / "mingw64" / "bin" / "mformat.exe", MSYS / "usr" / "bin" / "mformat.exe"],
        required=False,
    )
    mcopy = find_tool(
        "MCOPY",
        [MSYS / "mingw64" / "bin" / "mcopy.exe", MSYS / "usr" / "bin" / "mcopy.exe"],
        required=False,
    )
    mmd = find_tool(
        "MMD",
        [MSYS / "mingw64" / "bin" / "mmd.exe", MSYS / "usr" / "bin" / "mmd.exe"],
        required=False,
    )
    sfdisk = find_tool(
        "SFDISK",
        [
            MSYS / "usr" / "bin" / "sfdisk.exe",
            MSYS / "mingw64" / "bin" / "sfdisk.exe",
        ],
        required=False,
    )

    efi_img: Path | None = None
    if mformat and mcopy and mmd and sfdisk:
        img = BUILD / "sexyos.img"
        stop(quiet=True)
        sleep(0.5)

        if img.exists():
            img.unlink()
        _truncate(img, 128 * 1024 * 1024)

        gpt = (
            "label: gpt\n"
            "start=2048, type=C12A7328-F81F-11D2-BA4B-00A0C93EC93B, "
            'name="EFI System"\n'
        )
        result = subprocess.run(
            [sfdisk, str(img)],
            input=gpt,
            text=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode != 0:
            raise Fatal("sfdisk failed to create the GPT partition table")

        partition = f"{img}@@1048576"
        run_tool(mformat, ["-i", partition, "-F", "-v", "SEXYOS", "::"])
        run_tool(mmd, ["-i", partition, *(f"::{d}" for d in IMAGE_DIRS)])
        run_tool(
            mcopy,
            [
                "-i",
                partition,
                str(ESP / "EFI" / "BOOT" / "BOOTX64.EFI"),
                "::/EFI/BOOT/BOOTX64.EFI",
            ],
        )
        _mcopy_files(mcopy, partition, ESP / "EFI" / "OS", "/EFI/OS")
        _mcopy_files(mcopy, partition, ESP / "bin", "/bin")
        _mcopy_files(mcopy, partition, ESP / "icons", "/icons")
        _mcopy_files(mcopy, partition, ESP / "etc", "/etc")
        _mcopy_files(mcopy, partition, ESP / "home" / "user", "/home/user")
        _mcopy_files(mcopy, partition, ESP / "var" / "log", "/var/log")

        efi_img = BUILD / "efiboot.img"
        _populate_filesystem(mformat, mcopy, mmd, efi_img, fat32=False)
    else:
        warn("mtools/sfdisk not found; skipping sexyos.img")

    # ------------------------------------------------------------------
    # Build boot.img – a minimal boot-critical image (UEFI: EFI system
    # partition with BOOTX64.EFI + os.efi).  This is separate from
    # sexyos.img which contains the user-filesystem.
    # ------------------------------------------------------------------
    boot_img = BUILD / "boot.img"
    _make_boot_img(boot_img, ESP, is_uefi=True)

    xorriso = find_tool(
        "XORRISO",
        [MSYS / "usr" / "bin" / "xorriso.exe", MSYS / "mingw64" / "bin" / "xorriso.exe"],
        required=False,
    )
    if xorriso and efi_img:

        iso_tree = BUILD / "iso_tree"
        shutil.rmtree(iso_tree, ignore_errors=True)
        shutil.copytree(ESP, iso_tree, dirs_exist_ok=True)
        shutil.copyfile(efi_img, iso_tree / "efi.img")

        iso_args = [
            "-as",
            "mkisofs",
            "-iso-level",
            "3",
            "-V",
            "SEXYOS",
            "-eltorito-platform",
            "efi",
            "-e",
            "efi.img",
            "-no-emul-boot",
            "-o",
            "sexyos.iso",
            iso_tree.name,
        ]
        run_tool(xorriso, iso_args, cwd=BUILD)
    else:
        warn("xorriso or El Torito image missing; skipping sexyos.iso")

    print()
    print(color("Build complete:", "32"))
    for path in sorted(ESP.rglob("*")):
        if path.is_file():
            rel = path.relative_to(ESP)
            print(f"{str(rel):<28} {path.stat().st_size:>8,} bytes")
    for name in ("sexyos.iso", "sexyos.img"):
        path = BUILD / name
        if path.exists():
            print(f"{name:<28} {path.stat().st_size:>8,} bytes")
    print()
    print("Run hidden:  python scripts/mys.py start")
    print("GUI window:  python scripts/mys.py run --gui")
    print("Or boot the ISO: build/sexyos.iso")

def build_arm64(clang: str, ld_lld: str) -> None:
    """Build the arm64 (AArch64) artifacts.  Build-only: no arm64 firmware yet."""
    out = BUILD / "arm64"
    obj = out / "obj"
    lib = out / "lib"
    obj.mkdir(parents=True, exist_ok=True)
    lib.mkdir(parents=True, exist_ok=True)

    arm_asm: dict[str, Path] = {}
    for source in AARCH64_ASM:
        out = obj / f"{source.stem}_arm64.o"
        assemble(clang, source, out, AARCH64_ASM_FLAGS)
        arm_asm[source.stem] = out

    libc_objs: list[Path] = []
    for source in LIBC_SOURCES:
        out = obj / f"libc_{source.stem}_arm64.o"
        run_tool(clang, [*AARCH64_FLAGS, str(source), "-o", str(out)])
        libc_objs.append(out)
    link_so(ld_lld, lib / "libc.so",
            [arm_asm["mem"], arm_asm["usyscall"], *libc_objs])

    portable = [*OS_SOURCES, *UI_SOURCES, *GFX_SOURCES, *HID_SOURCES]
    built: list[Path] = []
    for source in portable:
        output = obj / f"{source.stem}_arm64.o"
        run_tool(clang, [*AARCH64_FLAGS, str(source), "-o", str(output)])
        built.append(output)

    print()
    print(color("arm64 build complete (build-only):", "32"))
    print(f"  {lib / 'libc.so'}")
    for path in built:
        print(f"  {path}")
    print("  note: arm64 bootable firmware/loader is not implemented yet")

def build_user_apps(clang: str, ld_lld: str, dest: Path) -> list[Path]:
    """build_user_apps."""
    dest.mkdir(parents=True, exist_ok=True)
    asm_elf: dict[str, Path] = {}
    for source in ELF_ASM:
        out = OBJ / "elf" / f"{source.stem}.o"
        assemble(clang, source, out, ASM_ELF_FLAGS)
        asm_elf[source.stem] = out

    libc_objs: list[Path] = []
    for source in LIBC_SOURCES:
        out = OBJ / "elf" / f"libc_{source.stem}.o"
        compile_elf_pic(clang, source, out)
        libc_objs.append(out)

    built: list[Path] = []
    for app in discover(["src/apps"], {".c"}):
        obj = OBJ / "apps" / f"{app.stem}.o"
        exe = dest / f"{app.stem}.sexe"
        compile_elf_pic(clang, app, obj)
        link_elf_app(ld_lld, "_start", exe,
                     [asm_elf["app_start"], asm_elf["mem_sysv"], asm_elf["usyscall"],
                      *libc_objs, obj])
        built.append(exe)

    for app in sorted(GFX_APP_SOURCES, key=lambda p: p.name):
        obj = OBJ / "apps" / f"{app.stem}.o"
        exe = dest / f"{app.stem}.sexe"
        compile_elf_pic(clang, app, obj)
        link_elf_app(ld_lld, "_start", exe,
                     [asm_elf["app_start"], asm_elf["mem_sysv"], asm_elf["usyscall"],
                      *libc_objs, obj])
        built.append(exe)

    def link_shared(name: str, sources: list[Path], asm_names: list[str]) -> None:
        """link_shared."""
        objs: list[Path] = []
        for source in sources:
            out = OBJ / "elf" / f"{name}_{source.stem}.o"
            compile_elf_pic(clang, source, out)
            objs.append(out)
        output = dest / f"{name}.so"
        link_so(ld_lld, output, [*(asm_elf[a] for a in asm_names), *objs])
        built.append(output)

    link_shared("libc", LIBC_SOURCES, ["mem_sysv", "usyscall"])
    link_shared("os", OS_SOURCES, [])
    link_shared("hid", HID_SOURCES, ["port_sysv"])
    link_shared("3dfx", GFX_SOURCES, ["gfx_sysv"])
    link_shared("ui", UI_SOURCES, [])
    return built


def build_bios(clang: str, ld_lld: str, objcopy: str) -> None:
    """Build the legacy-BIOS MBR + stage2 chain into build/mbr.img."""
    out = BUILD / "bios"
    out.mkdir(parents=True, exist_ok=True)

    def make(name: str, base: int) -> Path:
        """make."""
        src = ROOT / "src" / "boot" / "bios" / f"{name}.asm"
        obj = out / f"{name}.o"
        elf = out / f"{name}.elf"
        raw = out / f"{name}.bin"
        run_tool(clang, ["--target=i386-none-elf", "-c", str(src), "-o", str(obj)])
        run_tool(ld_lld, ["--image-base=0", "-Ttext", hex(base), "-e", "_start",
                          "-o", str(elf), str(obj)])
        run_tool(objcopy, ["-O", "binary", str(elf), str(raw)])
        return raw

    mbr = make("mbr", 0x7C00)
    stage2 = make("stage2", 0x8000)
    mb = mbr.read_bytes()
    if len(mb) != 512:
        raise Fatal(f"MBR is {len(mb)} bytes, expected exactly 512")
    s2 = stage2.read_bytes()

    kentry = out / "bios_kernel_entry64.o"
    run_tool(clang, ["--target=x86_64-none-elf", "-c",
                     str(ROOT / "src" / "boot" / "bios" / "bios_kernel_entry.asm"),
                     "-o", str(kentry)])
    bios_objs: list[Path] = []
    for source in BIOS_KERNEL_SOURCES:
        obj_out = out / f"{source.stem}.o"
        run_tool(clang, ["--target=x86_64-none-elf", "-ffreestanding", "-fno-builtin",
                         "-fshort-wchar", "-mno-red-zone", "-fno-stack-protector",
                         "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
                         "-fno-vectorize", "-fno-slp-vectorize", "-O2",
                         f"-I{INCLUDE}", "-c", str(source), "-o", str(obj_out)])
        bios_objs.append(obj_out)
    bios_asm: list[Path] = []
    asm_dir = out / "asm"
    asm_dir.mkdir(parents=True, exist_ok=True)
    for source in [*KERNEL_ASM, *discover(["src/drivers/gfx"], {".asm"})]:
        obj_out = asm_dir / f"{source.stem}.o"
        assemble(clang, source, obj_out, ASM_ELF_FLAGS)
        bios_asm.append(obj_out)
    kelf = out / "bios_kernel.elf"
    kbin = out / "bios_kernel.bin"
    run_tool(ld_lld, ["--image-base=0", "-Ttext", "0x10000", "-e", "_start64",
                      "-o", str(kelf), str(kentry), *bios_objs, *bios_asm])
    run_tool(objcopy, ["-O", "binary", str(kelf), str(kbin)])
    kb = kbin.read_bytes()
    if len(kb) > 512 * 512:
        raise Fatal(f"BIOS kernel is {len(kb)} bytes; stage2 loads at most 256 KiB")

    mformat = find_tool(
        "MFORMAT",
        [MSYS / "mingw64" / "bin" / "mformat.exe", MSYS / "usr" / "bin" / "mformat.exe"],
        required=False,
    )
    mcopy = find_tool(
        "MCOPY",
        [MSYS / "mingw64" / "bin" / "mcopy.exe", MSYS / "usr" / "bin" / "mcopy.exe"],
        required=False,
    )
    fat_data = b""
    if mformat and mcopy:
        fat_img = out / "fat.img"
        if fat_img.exists():
            fat_img.unlink()
        with open(fat_img, "wb") as fh:
            fh.truncate(16 * 1024 * 1024)
        run_tool(mformat, ["-i", str(fat_img), "-v", "SEXYOS", "::"])
        for data in BIOS_DATA:
            name = data.stem.upper() + data.suffix.upper()
            run_tool(mcopy, ["-i", str(fat_img), str(data), f"::/{name}"])
        bios_etc = {
            "desktop.conf": "Terminal|term.sexe|shell\nPong|pong.sexe|pong\n"
                            "Mouse|mouse.sexe|mouse\n"
                            "Sysinfo|sysinfo.sexe|system\n"
                            "Settings|settings.sexe|settings\n",
            "hostname": "sexyos\n",
            "os-release": "NAME=SexyOS\nID=sexyos\nVERSION=0.1\n",
            "motd": "Welcome to SexyOS.\n",
        }
        for name, text in bios_etc.items():
            path = out / name
            path.write_text(text)
            run_tool(mcopy, ["-i", str(fat_img), str(path), f"::/{name}"])
        for app in build_user_apps(clang, ld_lld, out / "apps"):
            run_tool(mcopy, ["-i", str(fat_img), str(app), f"::/{app.name}"])
        for icon in sorted((ROOT / "src" / "icons").glob("*.bmp")):
            run_tool(mcopy, ["-i", str(fat_img), str(icon), f"::/{icon.name}"])
        fat_data = fat_img.read_bytes()
    else:
        warn("mtools not found; BIOS FAT test volume skipped")

    img = BUILD / "mbr.img"
    total = max(1024 * 1024, 2048 * 512 + len(fat_data))
    data = bytearray(total)
    data[0:512] = mb
    data[512:512 + len(s2)] = s2
    data[17 * 512:17 * 512 + len(kb)] = kb
    if fat_data:
        data[2048 * 512:2048 * 512 + len(fat_data)] = fat_data
    img.write_bytes(data)

    print()
    print(color("BIOS/MBR build complete:", "32"))
    print(f"  {img}")
    print(f"  {out / 'mbr.bin'} ({len(mb)} bytes)")
    print(f"  {out / 'stage2.bin'} ({len(s2)} bytes)")
    print(f"  {out / 'bios_kernel.bin'} ({len(kb)} bytes, entered at 0x10000)")
    if fat_data:
        print(f"  {out / 'fat.img'} ({len(fat_data)} bytes at LBA 2048)")
    print("  chain: MBR -> stage2 -> long mode -> native BIOS kernel")


def _make_boot_img(path: Path, esp: Path, *, is_uefi: bool) -> None:
    """Create a minimal boot image.

    * *is_uefi=True* – produces a 2 MiB FAT image with one EFI System
      partition containing ``EFI/BOOT/BOOTX64.EFI`` and ``EFI/OS/os.efi``.
    * *is_uefi=False* – warns that a separate BIOS boot image is not
      yet implemented (the existing ``mbr.img`` already bundles boot+FAT).
    """
    import subprocess

    sfdisk = find_tool(
        "SFDISK",
        [
            MSYS / "mingw64" / "bin" / "sfdisk.exe",
            MSYS / "usr" / "bin" / "sfdisk.exe",
        ],
        required=False,
    )
    mformat = find_tool(
        "MFORMAT",
        [
            MSYS / "mingw64" / "bin" / "mformat.exe",
            MSYS / "usr" / "bin" / "mformat.exe",
        ],
        required=False,
    )
    mcopy = find_tool(
        "MCOPY",
        [
            MSYS / "mingw64" / "bin" / "mcopy.exe",
            MSYS / "usr" / "bin" / "mcopy.exe",
        ],
        required=False,
    )
    mmd = find_tool(
        "MMD",
        [
            MSYS / "mingw64" / "bin" / "mmd.exe",
            MSYS / "usr" / "usr" / "bin" / "mmd.exe",
        ],
        required=False,
    )

    if not (sfdisk and mformat and mcopy and mmd):
        warn("mtools not found; skipping boot.img")
        return

    if is_uefi:
        _truncate(path, 2 * 1024 * 1024)  # 2 MiB
        gpt = (
            "label: gpt\n"
            "start=2048, type=C12A7328-F81F-11D2-BA4B-00A0C93EC93B, "
            'name="EFI System"\n'
        )
        result = subprocess.run(
            [sfdisk, str(path)],
            input=gpt,
            text=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode != 0:
            raise Fatal("sfdisk failed to create the GPT partition table")

        partition = f"{path}@@1048576"
        run_tool(mformat, ["-i", partition, "-F", "-v", "SEXYOS", "::"])
        run_tool(mmd, ["-i", partition, *(f"::{d}" for d in IMAGE_DIRS)])

        # Copy only the boot-critical files from ESP
        run_tool(
            mcopy,
            ["-i", partition, str(esp / "EFI" / "BOOT" / "BOOTX64.EFI"), "::/EFI/BOOT/BOOTX64.EFI"],
        )
        run_tool(
            mcopy,
            ["-i", partition, str(esp / "EFI" / "OS" / "os.efi"), "::/EFI/OS/os.efi"],
        )
    else:
        warn("BIOS boot.img not separately implemented; mbr.img contains boot + FAT")


def cmd_build(args: argparse.Namespace) -> int:
    """cmd_build."""
    if args.clean and BUILD.exists():
        shutil.rmtree(BUILD)

    want_x64 = args.arch in ("x86_64", "all")
    want_arm = args.arch in ("arm64", "all")
    want_uefi = args.boot in ("uefi", "all")
    want_bios = args.boot in ("bios", "all")

    if want_x64 and want_uefi:
        build()

    if want_arm and want_uefi:
        clang = find_tool("CLANG", [MSYS / "mingw64" / "bin" / "clang.exe"])
        ld_lld = find_tool(
            "LD_LLD",
            [
                PROG_FILES / "LLVM" / "bin" / "ld.lld.exe",
                MSYS / "clang64" / "bin" / "ld.lld.exe",
                MSYS / "mingw64" / "bin" / "ld.lld.exe",
            ],
        )
        build_arm64(clang, ld_lld)

    if want_x64 and want_bios:
        clang = find_tool("CLANG", [MSYS / "mingw64" / "bin" / "clang.exe"])
        ld_lld = find_tool(
            "LD_LLD",
            [
                PROG_FILES / "LLVM" / "bin" / "ld.lld.exe",
                MSYS / "clang64" / "bin" / "ld.lld.exe",
                MSYS / "mingw64" / "bin" / "ld.lld.exe",
            ],
        )
        objcopy = find_tool(
            "OBJCOPY",
            [MSYS / "mingw64" / "bin" / "objcopy.exe", MSYS / "usr" / "bin" / "objcopy.exe"],
            required=False,
        )
        if objcopy:
            build_bios(clang, ld_lld, objcopy)
        else:
            warn("objcopy not found; skipping legacy BIOS/MBR image")
    return 0

def find_qemu() -> str:
    """find_qemu."""
    if os.environ.get("QEMU"):
        return os.environ["QEMU"]

    candidates = [
        MSYS / "mingw64" / "bin" / "qemu-system-x86_64.exe",
        MSYS / "mingw64" / "bin" / "qemu-system-x86_64w.exe",
        MSYS / "clang64" / "bin" / "qemu-system-x86_64.exe",
    ]
    if not IS_WINDOWS:
        candidates = [
            Path("/usr/bin/qemu-system-x86_64"),
            Path("/usr/local/bin/qemu-system-x86_64"),
        ]
    for candidate in candidates:
        if candidate.is_file():
            return str(candidate)
    for name in ("qemu-system-x86_64", "qemu-system-x86_64w"):
        found = shutil.which(name)
        if found:
            return found
    raise Fatal(
        "qemu-system-x86_64 not found. Install QEMU or set the QEMU environment variable."
    )

def find_firmware() -> tuple[Path, Path]:
    """find_firmware."""
    fw_dir = os.environ.get("FW_DIR")
    code_names = ["edk2-x86_64-code.fd", "OVMF_CODE.fd", "OVMF_CODE_4M.fd"]
    vars_names = ["edk2-i386-vars.fd", "OVMF_VARS.fd", "OVMF_VARS_4M.fd"]

    directories = [
        MSYS / "mingw64" / "share" / "qemu",
        MSYS / "share" / "qemu",
        Path("/usr/share/qemu"),
        Path("/usr/share/OVMF"),
        Path("/usr/share/edk2/x64"),
        Path("/usr/share/edk2-ovmf"),
    ]
    if fw_dir:
        directories.insert(0, Path(fw_dir))

    code = os.environ.get("OVMF_CODE")
    vars_store = os.environ.get("OVMF_VARS")

    if not code:
        for directory in directories:
            for name in code_names:
                candidate = directory / name
                if candidate.is_file():
                    code = str(candidate)
                    break
            if code:
                break
    if not vars_store:
        for directory in directories:
            for name in vars_names:
                candidate = directory / name
                if candidate.is_file():
                    vars_store = str(candidate)
                    break
            if vars_store:
                break

    if not code:
        raise Fatal(
            "UEFI firmware not found (edk2-x86_64-code.fd / OVMF_CODE.fd). "
            "Set OVMF_CODE or FW_DIR."
        )
    if not vars_store:
        raise Fatal(
            "UEFI variable store not found (edk2-i386-vars.fd / OVMF_VARS.fd). "
            "Set OVMF_VARS or FW_DIR."
        )
    return Path(code), Path(vars_store)

def _accel_args() -> list[str]:
    """Prefer a hardware accelerator and fall back to TCG.

    QEMU tries multiple ``-accel`` options in order and only fails over when
    an accelerator cannot be initialised, so listing TCG last keeps the VM
    bootable on hosts without WHPX/KVM while still using hardware
    virtualisation when it is available.
    """
    override = os.environ.get("QEMU_ACCEL")
    if override:
        return ["-accel", override]

    if IS_WINDOWS:
        if Path(r"C:\Windows\System32\WinHvPlatform.dll").is_file():
            return ["-accel", "whpx,kernel-irqchip=off", "-accel", "tcg"]
    else:
        kvm = Path("/dev/kvm")
        if kvm.exists() and os.access(kvm, os.R_OK | os.W_OK):
            return ["-accel", "kvm", "-accel", "tcg"]

    return ["-accel", "tcg"]

def base_qemu_args(memory_mb: int, code_fd: Path, vars_fd: Path) -> list[str]:
    """base_qemu_args."""
    return [
        "-name",
        "SexyOS",
        "-m",
        str(memory_mb),
        "-machine",
        "pc",
        *_accel_args(),
        "-drive",
        f"if=pflash,format=raw,unit=0,readonly=on,file={code_fd}",
        "-drive",
        f"if=pflash,format=raw,unit=1,file={vars_fd}",
        "-usb",
        "-vga",
        "std",
        "-net",
        "none",
    ]

DEFAULT_SERIAL_TCP_PORT = 7000

def serial_args(log: Path, tcp_port: int) -> list[str]:
    """Serial backend: a live TCP socket (chardev) or a plain log file.

    With a TCP port the guest's COM1 is served on 127.0.0.1:PORT and the
    traffic is still written to *log*, so a serial console can attach with
    ``mys.py console`` while the build/test log stays available.
    """
    if tcp_port > 0:
        chardev = (
            f"socket,id=sexyos-serial,host=127.0.0.1,port={tcp_port},"
            f"server=on,wait=off,logfile={log}"
        )
        return ["-chardev", chardev, "-serial", "chardev:sexyos-serial"]
    return ["-serial", f"file:{log}"]

def add_boot_source(args: list[str], iso: bool, vvfat: bool) -> None:
    """add_boot_source."""
    if iso:
        args += ["-cdrom", str(BUILD / "sexyos.iso"), "-boot", "order=d"]
    elif vvfat:
        args += ["-drive", f"file=fat:rw:{ESP},format=raw,if=ide,index=0"]
    else:
        args += ["-drive", f"file={BUILD / 'sexyos.img'},format=raw,if=ide,index=0"]

def spawn_hidden(exe: str, args: list[str], stdout: Path, stderr: Path) -> subprocess.Popen:
    """Start QEMU without a console window and with stdio sent to files.

    This is used for both headless boots and --gui: the GTK window is owned
    by QEMU itself, so suppressing the console does not hide the VM.  It also
    prevents the GUI-subsystem QEMU build from allocating its own blank
    console window for stderr.
    """
    out = open(stdout, "wb")
    err = open(stderr, "wb")
    try:
        kwargs: dict = {
            "stdout": out,
            "stderr": err,
            "stdin": subprocess.DEVNULL,
        }
        if IS_WINDOWS:
            kwargs["creationflags"] = getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000)
        else:
            kwargs["start_new_session"] = True
        return subprocess.Popen([exe, *args], **kwargs)
    finally:
        out.close()
        err.close()

def maximize_window(pid: int, tries: int = 20) -> None:
    """Maximize the real guest window, ignoring helper/hidden windows."""
    if not IS_WINDOWS:
        return
    import ctypes
    from ctypes import wintypes

    user32 = ctypes.WinDLL("user32", use_last_error=True)
    callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    candidates: list[tuple[int, str, int]] = []
    GWL_EXSTYLE = -20
    WS_EX_TOOLWINDOW = 0x00000080

    def client_area(hwnd: int) -> int:
        """client_area."""
        rect = wintypes.RECT()
        user32.GetClientRect(hwnd, ctypes.byref(rect))
        return max(0, rect.right - rect.left) * max(0, rect.bottom - rect.top)

    def title_of(hwnd: int) -> str:
        """title_of."""
        length = user32.GetWindowTextLengthW(hwnd)
        if length <= 0:
            return ""
        buf = ctypes.create_unicode_buffer(length + 1)
        user32.GetWindowTextW(hwnd, buf, length + 1)
        return buf.value

    def callback(hwnd, _lparam):
        """callback."""
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value != pid:
            return True

        if not user32.IsWindowVisible(hwnd):
            return True
        if user32.GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW:
            return True
        area = client_area(hwnd)
        if area < 200 * 150:
            return True
        title = title_of(hwnd)
        if not title:
            return True
        candidates.append((area, title, hwnd))
        return True

    proc = callback_type(callback)
    for _ in range(tries):
        sleep(0.25)
        candidates.clear()
        user32.EnumWindows(proc, 0)
        if candidates:
            qemu_windows = [
                item
                for item in candidates
                if "qemu" in item[1].lower() or "sexyos" in item[1].lower()
            ]
            target = max(qemu_windows or candidates, key=lambda item: item[0])
            user32.ShowWindow(target[2], 3)
            user32.SetForegroundWindow(target[2])
            return

def write_pid(pid: int) -> None:
    """write_pid."""
    BUILD.mkdir(parents=True, exist_ok=True)
    write_text(BUILD / "qemu.pid", str(pid))

def _kill_pid(pid: int) -> bool:
    """_kill_pid."""
    if IS_WINDOWS:
        try:
            result = subprocess.run(
                ["taskkill", "/PID", str(pid), "/T", "/F"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            return result.returncode == 0
        except FileNotFoundError:
            return False
    try:
        os.kill(pid, signal.SIGKILL)
        return True
    except (ProcessLookupError, PermissionError, OSError):
        return False

def _process_cmdlines() -> list[tuple[int, str]]:
    """Best-effort list of (pid, command line) for running processes."""
    found: list[tuple[int, str]] = []
    try:
        import psutil

        for process in psutil.process_iter(["pid", "name", "cmdline"]):
            try:
                name = (process.info.get("name") or "").lower()
                if not name.startswith("qemu-system-x86_64"):
                    continue
                cmdline = " ".join(process.info.get("cmdline") or [])
                found.append((process.info["pid"], cmdline))
            except (psutil.NoSuchProcess, psutil.AccessDenied):
                continue
        return found
    except ImportError:
        pass

    if IS_WINDOWS:

        script = (
            "Get-CimInstance Win32_Process "
            "-Filter \"Name like 'qemu-system-x86_64%'\" | "
            "ForEach-Object { \"$($_.ProcessId)`t$($_.CommandLine)\" }"
        )
        try:
            result = subprocess.run(
                ["powershell", "-NoProfile", "-NonInteractive", "-Command", script],
                capture_output=True,
                text=True,
            )
            for line in result.stdout.splitlines():
                pid_text, _, cmdline = line.partition("\t")
                if pid_text.strip().isdigit():
                    found.append((int(pid_text), cmdline.strip()))
        except (FileNotFoundError, OSError):
            pass
        return found

    proc_root = Path("/proc")
    if proc_root.is_dir():
        for entry in proc_root.iterdir():
            if not entry.name.isdigit():
                continue
            try:
                cmdline = (entry / "cmdline").read_bytes().replace(b"\0", b" ").decode(
                    "utf-8", "ignore"
                )
            except OSError:
                continue
            if "qemu-system-x86_64" in cmdline:
                found.append((int(entry.name), cmdline))
    return found

def _is_qemu_pid(pid: int) -> bool:
    """Guard against killing an unrelated process after PID reuse."""
    if pid <= 0:
        return False
    try:
        import psutil

        return (psutil.Process(pid).name() or "").lower().startswith(
            "qemu-system-x86_64"
        )
    except ImportError:
        pass
    except Exception:
        return False

    if IS_WINDOWS:
        try:
            result = subprocess.run(
                ["tasklist", "/FI", f"PID eq {pid}", "/FO", "CSV", "/NH"],
                capture_output=True,
                text=True,
            )
            return "qemu-system-x86_64" in result.stdout.lower()
        except (FileNotFoundError, OSError):
            return False

    try:
        name = Path(f"/proc/{pid}/comm").read_text(encoding="ascii").strip()
        return name.startswith("qemu-system-x86_64")
    except OSError:
        return False

def stop(quiet: bool = False) -> None:
    """stop."""
    stopped = False
    pid_file = BUILD / "qemu.pid"

    if pid_file.exists():
        try:
            pid = int(pid_file.read_text(encoding="ascii").strip())
        except (ValueError, OSError):
            pid = 0
        if pid and _is_qemu_pid(pid) and _kill_pid(pid):
            stopped = True
        pid_file.unlink(missing_ok=True)

    build_text = str(BUILD).lower()
    for pid, cmdline in _process_cmdlines():
        cmdline_lower = cmdline.lower()
        owned = (build_text and build_text in cmdline_lower) or "-name sexyos" in cmdline_lower
        if owned and _kill_pid(pid):
            stopped = True

    if stopped:
        sleep(0.5)

    if not quiet:
        if stopped:
            print("SexyOS stopped.")
        else:
            print("SexyOS is not running.")

def _prepare_launch(no_build: bool, pause: float) -> tuple[str, Path, Path]:
    """_prepare_launch."""
    stop(quiet=True)
    sleep(pause)
    if not no_build:
        build()
    qemu = find_qemu()
    code_fd, vars_src = find_firmware()
    prepend_path(MSYS / "mingw64" / "bin")
    return qemu, code_fd, vars_src

def cmd_run(args: argparse.Namespace) -> int:
    """cmd_run."""
    if args.open_console and args.serial_tcp == 0:
        args.serial_tcp = DEFAULT_SERIAL_TCP_PORT
    qemu, code_fd, vars_src = _prepare_launch(args.no_build, 0.5)

    vars_fd = BUILD / "OVMF_VARS.fd"
    shutil.copyfile(vars_src, vars_fd)

    qemu_args = base_qemu_args(512, code_fd, vars_fd)
    if args.monitor_port > 0:
        qemu_args += ["-monitor", f"tcp:127.0.0.1:{args.monitor_port},server,nowait"]
    else:
        qemu_args += ["-monitor", "none"]

    add_boot_source(qemu_args, args.iso, args.vvfat)

    log = BUILD / "serial.log"
    log.unlink(missing_ok=True)
    if args.gui:
        qemu_args += ["-display", "gtk,zoom-to-fit=on,grab-on-hover=on"]
    else:
        qemu_args += ["-display", "none"]
    qemu_args += serial_args(log, args.serial_tcp)

    print(color(f"Booting {ESP}", "36"))
    print(f"Serial log: {log}")
    if args.monitor_port > 0:
        print(f"QEMU monitor: tcp://127.0.0.1:{args.monitor_port}")

    process = spawn_hidden(
        qemu,
        qemu_args,
        BUILD / "qemu.out",
        BUILD / "qemu.err",
    )
    write_pid(process.pid)
    if args.gui:
        maximize_window(process.pid)
    if args.open_console:
        open_console_window(args.serial_tcp)

    if args.timeout_seconds > 0:
        deadline = time.monotonic() + args.timeout_seconds
        while time.monotonic() < deadline and process.poll() is None:
            sleep(0.2)
        if process.poll() is None:
            process.kill()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                pass
        (BUILD / "qemu.pid").unlink(missing_ok=True)
        print(f"Stopped after {args.timeout_seconds} seconds.")
        if not args.gui and log.exists():
            print(log.read_text(encoding="utf-8", errors="ignore"))
    return 0

def cmd_start(args: argparse.Namespace) -> int:
    """cmd_start."""
    if args.open_console and args.serial_tcp == 0:
        args.serial_tcp = DEFAULT_SERIAL_TCP_PORT
    qemu, code_fd, vars_src = _prepare_launch(args.no_build, 0.3)

    vars_fd = BUILD / "OVMF_HIDDEN_VARS.fd"
    shutil.copyfile(vars_src, vars_fd)

    log = BUILD / "serial.log"
    log.unlink(missing_ok=True)

    qemu_args = base_qemu_args(args.memory_mb, code_fd, vars_fd)
    qemu_args += ["-display", "none", *serial_args(log, args.serial_tcp), "-monitor", "none"]
    add_boot_source(qemu_args, args.iso, False)

    process = spawn_hidden(
        qemu,
        qemu_args,
        BUILD / "qemu.out",
        BUILD / "qemu.err",
    )
    write_pid(process.pid)
    print(f"SexyOS started hidden (PID {process.pid}).")
    print(f"Serial log: {log}")
    if args.open_console:
        open_console_window(args.serial_tcp)
        print(f"Serial console: new window on 127.0.0.1:{args.serial_tcp}")

    if args.wait:
        process.wait()
        (BUILD / "qemu.pid").unlink(missing_ok=True)
    return 0

def open_console_window(port: int) -> None:
    """Launch the serial console in its own console/terminal window."""
    script = ROOT / "scripts" / "serial_console.py"
    argv = [
        sys.executable,
        str(script),
        "--tcp",
        f"127.0.0.1:{port}",
        "--mode",
        "client",
        "--exit-on-disconnect",
    ]
    if IS_WINDOWS:

        subprocess.Popen(
            ["cmd.exe", "/c", *argv],
            creationflags=getattr(subprocess, "CREATE_NEW_CONSOLE", 0x00000010),
        )
        return
    for term in (
        ["x-terminal-emulator", "-e"],
        ["gnome-terminal", "--"],
        ["konsole", "-e"],
        ["xterm", "-e"],
    ):
        try:
            subprocess.Popen([*term, *argv])
            return
        except FileNotFoundError:
            continue
    subprocess.Popen(argv)

def cmd_console(args: argparse.Namespace) -> int:
    """Attach the serial console to a VM whose COM1 is on a TCP port."""
    script = ROOT / "scripts" / "serial_console.py"
    cmd = [
        sys.executable,
        str(script),
        "--tcp",
        f"127.0.0.1:{args.port}",
        "--mode",
        args.mode,
    ]
    if args.log:
        cmd += ["--log", str(args.log)]
    if args.no_input:
        cmd += ["--no-input"]
    cmd += ["--scrollback", str(args.scrollback)]
    print(f"Attaching serial console to 127.0.0.1:{args.port}")
    return subprocess.run(cmd).returncode

def _wait_for_boot(log: Path, timeout: float) -> None:
    """_wait_for_boot."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if log.exists():
            try:
                text = log.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                text = ""
            if "type 'help'" in text:
                return
        sleep(0.25)

def _connect_monitor(port: int, timeout: float = 5.0) -> socket.socket:
    """_connect_monitor."""
    deadline = time.monotonic() + timeout
    last_error: Exception | None = None
    while time.monotonic() < deadline:
        try:
            return socket.create_connection(("127.0.0.1", port), timeout=2.0)
        except OSError as exc:
            last_error = exc
            sleep(0.2)
    raise Fatal(f"could not connect to the QEMU monitor on port {port}: {last_error}")

def _send_key(sock: socket.socket, command: str) -> None:
    """_send_key."""
    sock.sendall((command + "\n").encode("ascii"))
    sleep(0.09)

def _send_text(sock: socket.socket, text: str) -> None:
    """_send_text."""
    mapping = {" ": "spc", ".": "dot", "/": "slash", "-": "minus", "=": "equal"}
    for char in text:
        _send_key(sock, f"sendkey {mapping.get(char, char.lower())}")
    _send_key(sock, "sendkey ret")
    sleep(0.5)

def cmd_test(args: argparse.Namespace) -> int:
    """cmd_test."""
    if args.build or not (BUILD / "sexyos.img").exists():
        build()

    stop(quiet=True)
    sleep(0.3)

    qemu = find_qemu()
    code_fd, vars_src = find_firmware()
    vars_fd = BUILD / "OVMF_TEST_VARS.fd"
    shutil.copyfile(vars_src, vars_fd)

    log = BUILD / "serial.log"
    log.unlink(missing_ok=True)
    prepend_path(MSYS / "mingw64" / "bin")

    qemu_args = [
        "-m",
        "512",
        "-machine",
        "pc",
        *_accel_args(),
        "-drive",
        f"if=pflash,format=raw,unit=0,readonly=on,file={code_fd}",
        "-drive",
        f"if=pflash,format=raw,unit=1,file={vars_fd}",
        "-drive",
        f"file={BUILD / 'sexyos.img'},format=raw,if=ide,index=0",
        "-vga",
        "std",
        "-net",
        "none",
        "-display",
        "none",
        "-serial",
        f"file:{log}",
        "-monitor",
        f"tcp:127.0.0.1:{args.monitor_port},server,nowait",
    ]

    process = spawn_hidden(qemu, qemu_args, BUILD / "qemu.out", BUILD / "qemu.err")
    sock: socket.socket | None = None
    try:
        _wait_for_boot(log, args.boot_timeout_seconds)
        sock = _connect_monitor(args.monitor_port)
        sleep(0.3)

        _send_key(sock, "sendkey esc")
        sleep(0.7)
        for command in (
            "help",
            "cpu",
            "memtest",
            "bench",
            "pci",
            "int3",
            "ls /",
            "write /test.txt hello",
            "cat /test.txt",
        ):
            _send_text(sock, command)
        _send_text(sock, "hidtest")
        _send_key(sock, "sendkey q")
        sleep(0.5)
        _send_text(sock, "help")
        sleep(0.5)
        _send_key(sock, "quit")
        sleep(1.0)
    finally:
        if sock is not None:
            try:
                sock.close()
            except OSError:
                pass
        if process.poll() is None:
            process.kill()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                pass

    log_text = log.read_text(encoding="utf-8", errors="ignore") if log.exists() else ""
    failed = 0
    for name, pattern in TEST_CHECKS:
        if re.search(pattern, log_text):
            print(color(f"PASS  {name}", "32"))
        else:
            print(color(f"FAIL  {name} (missing '{pattern}')", "31"))
            failed += 1

    print()
    print(f"Serial log: {log}")
    return 1 if failed else 0

def build_parser() -> argparse.ArgumentParser:
    """build_parser."""
    parser = argparse.ArgumentParser(
        prog="mys.py",
        description="Build, run and test SexyOS.",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    build_cmd = subparsers.add_parser("build", help="compile the OS and disk images")
    build_cmd.add_argument("--clean", action="store_true", help="remove build/ first")
    build_cmd.add_argument(
        "--arch",
        choices=("x86_64", "arm64", "all"),
        default="x86_64",
        help="target architecture (arm64 is build-only for now)",
    )
    build_cmd.add_argument(
        "--boot",
        choices=("uefi", "bios", "all"),
        default="uefi",
        help="boot path to build (bios = legacy MBR chain)",
    )
    build_cmd.set_defaults(func=cmd_build)

    run_cmd = subparsers.add_parser("run", help="build and boot QEMU (foreground/hidden)")
    run_cmd.add_argument("--gui", action="store_true", help="show the QEMU GTK window")
    run_cmd.add_argument("--iso", action="store_true", help="boot sexyos.iso instead of the disk image")
    run_cmd.add_argument("--vvfat", action="store_true", help="boot the ESP directory via vvfat")
    run_cmd.add_argument("--timeout-seconds", type=int, default=0, help="stop QEMU after N seconds")
    run_cmd.add_argument("--monitor-port", type=int, default=0, help="expose the QEMU monitor on a TCP port")
    run_cmd.add_argument("--no-build", action="store_true", help="skip the build step")
    run_cmd.add_argument(
        "--serial-tcp",
        type=int,
        default=0,
        metavar="PORT",
        help="expose COM1 on 127.0.0.1:PORT for `mys.py console` (0 = log file only)",
    )
    run_cmd.add_argument(
        "--open-console",
        action="store_true",
        help="open the serial console in a new window (implies --serial-tcp)",
    )
    run_cmd.set_defaults(func=cmd_run)

    start_cmd = subparsers.add_parser("start", help="build and start QEMU in the background")
    start_cmd.add_argument("--iso", action="store_true", help="boot sexyos.iso instead of the disk image")
    start_cmd.add_argument("--wait", action="store_true", help="wait for QEMU to exit")
    start_cmd.add_argument("--memory-mb", type=int, default=512, help="guest memory in MiB")
    start_cmd.add_argument("--no-build", action="store_true", help="skip the build step")
    start_cmd.add_argument(
        "--serial-tcp",
        type=int,
        default=0,
        metavar="PORT",
        help="expose COM1 on 127.0.0.1:PORT for `mys.py console` (0 = log file only)",
    )
    start_cmd.add_argument(
        "--open-console",
        action="store_true",
        help="open the serial console in a new window (implies --serial-tcp)",
    )
    start_cmd.set_defaults(func=cmd_start)

    stop_cmd = subparsers.add_parser("stop", help="stop any running SexyOS QEMU instance")
    stop_cmd.add_argument("--quiet", action="store_true", help="suppress status output")
    stop_cmd.set_defaults(func=lambda args: (stop(args.quiet), 0)[1])

    test_cmd = subparsers.add_parser("test", help="boot the OS and run serial-console checks")
    test_cmd.add_argument("--boot-timeout-seconds", type=int, default=60, help="wait this long for the shell")
    test_cmd.add_argument("--monitor-port", type=int, default=45457, help="TCP port for the QEMU monitor")
    test_cmd.add_argument("--build", action="store_true", help="build first, even if sexyos.img exists")
    test_cmd.set_defaults(func=cmd_test)

    console_cmd = subparsers.add_parser(
        "console", help="attach a live serial console to a VM exposing COM1 on TCP"
    )
    console_cmd.add_argument(
        "--port", type=int, default=DEFAULT_SERIAL_TCP_PORT,
        help=f"TCP port COM1 is served on (default {DEFAULT_SERIAL_TCP_PORT})",
    )
    console_cmd.add_argument(
        "--mode", choices=("auto", "client", "server"), default="client",
        help="client (default) connects to QEMU; server listens for it",
    )
    console_cmd.add_argument("--log", help="also write the stream to this file")
    console_cmd.add_argument("--no-input", action="store_true", help="output only")
    console_cmd.add_argument(
        "--scrollback", type=int, default=30000, metavar="LINES",
        help="console scrollback buffer size (default 30000; 0 = terminal default)",
    )
    console_cmd.set_defaults(func=cmd_console)

    return parser

def main(argv: list[str] | None = None) -> int:
    """main."""
    args = build_parser().parse_args(argv)
    try:
        return args.func(args)
    except Fatal as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130

if __name__ == "__main__":
    sys.exit(main())
