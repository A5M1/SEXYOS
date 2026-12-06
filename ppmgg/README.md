# ppmgg

A universal QEMU monitor driver with a live preview window, written in Rust with
[egui](https://github.com/emilk/egui).

It is a GUI replacement for a Node script that connected to a QEMU monitor and
fired timed `mouse_move`, `mouse_button`, `sendkey`, and `screendump` commands.
The original macro is included as the default script, so the old workflow still
works:

```powershell
# instead of: node driver.js 4444
ppmgg 4444 --run
```

## Features

- **HMP and QMP** — auto-detects the QEMU monitor protocol on connect. QMP
  commands are sent through `human-monitor-command`, so the same HMP-style
  commands work over either transport.
- **Live preview** — reads QEMU `screendump` output (PPM, PNG, or JPEG), shows it
  with fit/zoom/pan, and can refresh automatically.
- **Script editor** — every step has a command and a delay. Run, stop, loop,
  reorder, enable/disable, and add `screendump` steps from the UI.
- **Direct control** — relative mouse movement, mouse button states, clicks with
  a configurable hold time, text typing, named keys (`Enter`, `Esc`, arrows,
  function keys, …), and a raw monitor command box.
- **Keyboard capture** — hover the preview and type; printable keys and
  Ctrl/Alt shortcuts are forwarded as QEMU `sendkey` commands.
- **Log** — commands, monitor output, QMP events, connection errors, and preview
  updates.
- **Sane defaults** — the preview uses `screendump "…/ppmgg_preview.ppm"` in the
  host temp directory, and the default macro writes `ppmgg_shot_a.ppm` /
  `ppmgg_shot_b.ppm` there too.

## QEMU setup

Expose a monitor socket. Use HMP:

```powershell
qemu-system-x86_64 `
  -m 2G -drive file=disk.qcow2 `
  -monitor tcp:127.0.0.1:4444,server,nowait
```

or QMP:

```powershell
qemu-system-x86_64 `
  -m 2G -drive file=disk.qcow2 `
  -qmp tcp:127.0.0.1:4444,server,nowait
```

Only one client can use a QEMU monitor socket at a time. Disconnect any other
monitor client before connecting ppmgg. The monitor gives full control of the
VM, so keep it bound to localhost unless you have a good reason not to.

## Build and run

```powershell
cargo run --release -- 4444
```

or build a binary:

```powershell
cargo build --release
.\target\release\ppmgg.exe 4444
```

`serial.ico` is embedded by `build.rs` as the Windows executable icon (with
product metadata) and is also decoded as the window icon at runtime. Release
builds use full LTO and strip symbols, configured in `Cargo.toml`.

A bare port positional argument connects immediately, like the old Node script.
You can also pass a host:

```powershell
ppmgg 10.0.0.5:4444
ppmgg 10.0.0.5 4444
```

Other options:

```text
--host <HOST>              monitor host (default 127.0.0.1)
--port <PORT>              monitor TCP port (default 4444)
--proto <auto|hmp|qmp>     protocol (default: auto-detect)
--dump <PATH>              host-side path for preview screenshots
--connect                  connect on startup with default settings
--run                      connect and run the default macro immediately
--no-connect               do not auto-connect from positional arguments
```

`ppmgg --help` prints the same summary.

## The preview path

QEMU writes `screendump` files **on the machine running QEMU**, and ppmgg reads
the same path **on the machine running ppmgg**. They must be the same filesystem
(the normal local-VM case). If QEMU is in WSL, a container, or on another host,
put the dump path on a location both sides can see (a bind mount, shared folder,
SSHFS, etc.) and enter that path in the “Dump path” field.

Paths with spaces are quoted automatically. Backslashes are converted to forward
slashes because that is what QEMU's monitor parser accepts on Windows.

## Default macro

The default script reproduces the Node driver:

1. 30 × `mouse_move -100 -100` with 60 ms delays
2. `mouse_move 30 40`
3. `mouse_button 1`, then `mouse_button 0` after 8 seconds
4. `sendkey r`, `a`, `n`, `d` with 600 ms delays
5. `screendump` to `ppmgg_shot_a.ppm`
6. `sendkey ret`, wait 4 seconds
7. `screendump` to `ppmgg_shot_b.ppm`

Any `screendump` command issued by the script or by “Screendump now” updates the
preview automatically.

## Notes

- `sendkey` uses QEMU's qcode names (`ret`, `esc`, `spc`, `shift-a`, …), not raw
  ASCII. The text box maps ordinary text to those names.
- QMP events are surfaced in the log. HMP notices and command output are logged
  as well.
- A connection is closed automatically if the monitor times out waiting for a
  prompt, because the HMP stream would otherwise become desynchronised.
- Release builds keep the console attached, which is useful for `--help` and
  error messages.

## Tests

```powershell
cargo test
```

The tests cover the command/key mappings, screenshot path parsing, and both HMP
and QMP clients against in-process mock monitor servers.
