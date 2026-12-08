r"""Full serial console for VMware named-pipe serial ports.

SexyOS mirrors its kernel console to COM1 (0x3F8, 115200 8N1) via
``serial_write``.  Attach the VM's virtual serial port to a named pipe and run
this tool to watch the guest's COM1 live, with optional keystroke forwarding
and logging.

VMware (Workstation / Player) serial port settings:
    Connection:      Use named pipe
    Pipe name:       \\.\pipe\sexyos          (Windows)
                     /tmp/sexyos              (Linux/macOS: unix socket)
    This end is:     server or client        (auto-detected; see --mode)
    Connect at power on:  checked

The default ``--mode auto`` attaches to VMware if it is already serving the
pipe, otherwise it creates the server itself.  Force a role with
``--mode server`` (VMware must be the client) or ``--mode client`` (VMware is
the server).

Usage:
    python scripts/serial_console.py
    python scripts/serial_console.py --mode client
    python scripts/serial_console.py --log build/serial.log
    python scripts/serial_console.py --no-input          # output only
    python scripts/serial_console.py --raw               # no \\r\\n normalising

Quit with Ctrl+C (or type Ctrl+C in the console).  Output-only guests
(SexyOS does not read the UART) simply ignore forwarded keystrokes.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import threading
import time

IS_WINDOWS = os.name == "nt"

class Normalizer:
    """Turn the serial byte stream into something readable in a terminal."""

    def __init__(self, raw: bool = False) -> None:
        """__init__."""
        self.raw = raw
        self.pending = b""

    def feed(self, data: bytes) -> bytes:
        """feed."""
        if self.raw:
            return data
        data = self.pending + data

        if data.endswith(b"\r"):
            self.pending = b"\r"
            data = data[:-1]
        else:
            self.pending = b""
        return data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")

class WinPipe:
    """WinPipe."""
    PIPE_ACCESS_DUPLEX = 0x00000003
    PIPE_TYPE_BYTE = 0x00000000
    PIPE_READMODE_BYTE = 0x00000000
    PIPE_WAIT = 0x00000000
    PIPE_UNLIMITED_INSTANCES = 255
    FILE_FLAG_FIRST_PIPE_INSTANCE = 0x00080000
    ERROR_PIPE_CONNECTED = 535
    ERROR_ACCESS_DENIED = 5
    ERROR_PIPE_BUSY = 231
    GENERIC_READ = 0x80000000
    GENERIC_WRITE = 0x40000000
    OPEN_EXISTING = 3

    def __init__(self, name: str, mode: str) -> None:
        """__init__."""
        import ctypes
        import ctypes.wintypes as w

        self.ctypes = ctypes
        self.w = w
        self.name = name
        self.mode = mode
        self.role: str | None = None
        self.h = None
        self.wlock = threading.Lock()
        self.k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        self._set_signatures()

    def _set_signatures(self) -> None:
        """_set_signatures."""
        ctypes, w, k = self.ctypes, self.w, self.k32
        k.CreateNamedPipeW.restype = w.HANDLE
        k.CreateNamedPipeW.argtypes = [
            w.LPCWSTR, w.DWORD, w.DWORD, w.DWORD,
            w.DWORD, w.DWORD, w.DWORD, w.LPVOID,
        ]
        k.ConnectNamedPipe.restype = w.BOOL
        k.ConnectNamedPipe.argtypes = [w.HANDLE, w.LPVOID]
        k.DisconnectNamedPipe.argtypes = [w.HANDLE]
        k.CreateFileW.restype = w.HANDLE
        k.CreateFileW.argtypes = [
            w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID,
            w.DWORD, w.DWORD, w.HANDLE,
        ]
        k.ReadFile.argtypes = [
            w.HANDLE, w.LPVOID, w.DWORD, ctypes.POINTER(w.DWORD), w.LPVOID,
        ]
        k.ReadFile.restype = w.BOOL
        k.WriteFile.argtypes = [
            w.HANDLE, w.LPVOID, w.DWORD, ctypes.POINTER(w.DWORD), w.LPVOID,
        ]
        k.WriteFile.restype = w.BOOL
        k.CloseHandle.argtypes = [w.HANDLE]
        k.WaitNamedPipeW.restype = w.BOOL
        k.WaitNamedPipeW.argtypes = [w.LPCWSTR, w.DWORD]

    def _invalid(self):
        """_invalid."""
        return self.w.HANDLE(-1).value

    def _open_client(self) -> None:
        """_open_client."""
        for _ in range(2):
            h = self.k32.CreateFileW(
                self.name,
                self.GENERIC_READ | self.GENERIC_WRITE,
                0, None, self.OPEN_EXISTING, 0, None,
            )
            if h != self._invalid():
                self.h = h
                self.role = "client"
                return
            err = self.ctypes.get_last_error()
            if err == self.ERROR_PIPE_BUSY:

                self.k32.WaitNamedPipeW(self.name, 2000)
                continue
            raise FileNotFoundError(err, "named pipe not present", self.name)
        raise FileNotFoundError(self.ERROR_PIPE_BUSY, "named pipe busy", self.name)

    def _open_server(self) -> None:
        """_open_server."""
        h = self.k32.CreateNamedPipeW(
            self.name,
            self.PIPE_ACCESS_DUPLEX | self.FILE_FLAG_FIRST_PIPE_INSTANCE,
            self.PIPE_TYPE_BYTE | self.PIPE_READMODE_BYTE | self.PIPE_WAIT,
            self.PIPE_UNLIMITED_INSTANCES,
            1 << 16, 1 << 16, 0, None,
        )
        if h == self._invalid():
            err = self.ctypes.get_last_error()
            if err == self.ERROR_ACCESS_DENIED:
                raise OSError(
                    err,
                    "a pipe with this name already exists (VMware is probably "
                    "the server); rerun with --mode client",
                )
            raise OSError(err, "CreateNamedPipeW failed")
        self.h = h
        self.role = "server"

    def _wait_client(self) -> None:
        """_wait_client."""
        ok = self.k32.ConnectNamedPipe(self.h, None)
        if not ok:
            err = self.ctypes.get_last_error()
            if err != self.ERROR_PIPE_CONNECTED:
                raise OSError(err, "ConnectNamedPipe failed")

    def connect(self) -> None:
        """connect."""
        if self.mode == "client":
            self._open_client()
        elif self.mode == "server":
            self._open_server()
            self._wait_client()
        else:
            try:
                self._open_client()
            except FileNotFoundError:
                self._open_server()
                self._wait_client()

    def reconnect(self) -> None:
        """reconnect."""
        role = self.role
        self.close()
        if role == "client":
            self._open_client()
        else:
            self._open_server()
            self._wait_client()

    def read(self, n: int) -> bytes:
        """read."""
        buf = self.ctypes.create_string_buffer(n)
        got = self.w.DWORD(0)
        ok = self.k32.ReadFile(self.h, buf, n, self.ctypes.byref(got), None)
        if not ok:
            raise BrokenPipeError(self.ctypes.get_last_error())
        if got.value == 0:
            raise BrokenPipeError("end of pipe")
        return buf.raw[: got.value]

    def write(self, data: bytes) -> None:
        """write."""
        if not data:
            return
        with self.wlock:
            buf = self.ctypes.create_string_buffer(data, len(data))
            written = self.w.DWORD(0)
            ok = self.k32.WriteFile(
                self.h, buf, len(data), self.ctypes.byref(written), None
            )
            if not ok:
                raise BrokenPipeError(self.ctypes.get_last_error())

    def close(self) -> None:
        """close."""
        if self.h is not None:
            try:
                if self.role == "server":
                    self.k32.DisconnectNamedPipe(self.h)
            except Exception:
                pass
            try:
                self.k32.CloseHandle(self.h)
            except Exception:
                pass
            self.h = None

class PosixPipe:
    """PosixPipe."""
    def __init__(self, path: str, mode: str) -> None:
        """__init__."""
        import socket

        self.socket = socket
        self.path = path
        self.mode = mode
        self.role: str | None = None
        self.conn = None
        self.srv = None

    def _open_client(self) -> None:
        """_open_client."""
        s = self.socket.socket(self.socket.AF_UNIX, self.socket.SOCK_STREAM)
        s.connect(self.path)
        self.conn = s
        self.role = "client"

    def _open_server(self) -> None:
        """_open_server."""
        if os.path.exists(self.path):
            raise OSError(
                f"{self.path} already exists (VMware may be the server); "
                "rerun with --mode client"
            )
        s = self.socket.socket(self.socket.AF_UNIX, self.socket.SOCK_STREAM)
        s.bind(self.path)
        s.listen(1)
        self.srv = s
        self.conn, _ = s.accept()
        self.role = "server"

    def connect(self) -> None:
        """connect."""
        if self.mode == "client":
            self._open_client()
        elif self.mode == "server":
            self._open_server()
        else:
            try:
                self._open_client()
            except OSError:
                self._open_server()

    def reconnect(self) -> None:
        """reconnect."""
        role = self.role
        self.close()
        if role == "client":
            self._open_client()
        else:
            self._open_server()

    def read(self, n: int) -> bytes:
        """read."""
        data = self.conn.recv(n)
        if not data:
            raise BrokenPipeError("end of pipe")
        return data

    def write(self, data: bytes) -> None:
        """write."""
        if data:
            self.conn.sendall(data)

    def close(self) -> None:
        """close."""
        for s in (self.conn, self.srv):
            try:
                if s is not None:
                    s.close()
            except OSError:
                pass
        self.conn = self.srv = None
        if self.role == "server":
            try:
                os.unlink(self.path)
            except OSError:
                pass

class TcpPipe:
    """Talk to a serial port exposed as a TCP socket.

    With QEMU started as ``-serial tcp:127.0.0.1:PORT,server=on,wait=off``
    (or the equivalent ``-chardev socket`` wiring) this connects as a client.
    Use ``--mode server`` to listen instead, for a QEMU client socket.
    """

    def __init__(self, host: str, port: int, mode: str) -> None:
        """__init__."""
        import socket

        self.socket = socket
        self.host = host
        self.port = port

        self.mode = "server" if mode == "server" else "client"
        self.role: str | None = None
        self.conn = None
        self.srv = None

    def _open_client(self) -> None:
        """_open_client."""
        s = self.socket.create_connection((self.host, self.port), timeout=5.0)
        s.settimeout(None)
        self.conn = s
        self.role = "client"

    def _open_server(self) -> None:
        """_open_server."""
        s = self.socket.socket(self.socket.AF_INET, self.socket.SOCK_STREAM)
        s.setsockopt(self.socket.SOL_SOCKET, self.socket.SO_REUSEADDR, 1)
        s.bind((self.host, self.port))
        s.listen(1)
        self.srv = s
        self.conn, _ = s.accept()
        self.role = "server"

    def connect(self) -> None:
        """connect."""
        if self.mode == "server":
            self._open_server()
        else:
            self._open_client()

    def reconnect(self) -> None:
        """reconnect."""
        role = self.role
        self.close()
        if role == "server":
            self._open_server()
        else:
            self._open_client()

    def read(self, n: int) -> bytes:
        """read."""
        data = self.conn.recv(n)
        if not data:
            raise BrokenPipeError("end of socket")
        return data

    def write(self, data: bytes) -> None:
        """write."""
        if data:
            self.conn.sendall(data)

    def close(self) -> None:
        """close."""
        for s in (self.conn, self.srv):
            try:
                if s is not None:
                    s.close()
            except OSError:
                pass
        self.conn = self.srv = None

class ConsoleInput:

    """ConsoleInput."""
    _EXT = {
        "H": b"\x1b[A",
        "P": b"\x1b[B",
        "M": b"\x1b[C",
        "K": b"\x1b[D",
        "G": b"\x1b[H",
        "O": b"\x1b[F",
        "R": b"\x1b[2~",
        "S": b"\x1b[3~",
        "I": b"\x1b[5~",
        "Q": b"\x1b[6~",
    }

    def __init__(self, enabled: bool = True) -> None:
        """__init__."""
        self.enabled = enabled and sys.stdin.isatty()
        self.fd = None
        self.old = None
        if self.enabled and IS_WINDOWS:
            import msvcrt

            self.msvcrt = msvcrt
        elif self.enabled:
            import termios
            import tty

            self.termios = termios
            self.fd = sys.stdin.fileno()
            self.old = termios.tcgetattr(self.fd)
            tty.setcbreak(self.fd)

    def poll(self):
        """Return bytes to forward, or None when nothing was typed."""
        if not self.enabled:
            return None
        if IS_WINDOWS:
            if not self.msvcrt.kbhit():
                return None
            ch = self.msvcrt.getwch()
            if ch in ("\x00", "\xe0"):
                return self._EXT.get(self.msvcrt.getwch(), b"")
            if ch == "\r":
                return b"\r"
            if ch == "\x08":
                return b"\x7f"
            return ch.encode("utf-8", "replace")
        import select

        r, _, _ = select.select([sys.stdin], [], [], 0)
        if not r:
            return None
        return os.read(self.fd, 64)

    def restore(self) -> None:
        """restore."""
        if self.enabled and not IS_WINDOWS and self.fd is not None:
            try:
                self.termios.tcsetattr(
                    self.fd, self.termios.TCSADRAIN, self.old
                )
            except Exception:
                pass

def _configure_console(scrollback: int = 30000) -> None:
    """Enlarge the Windows console screen buffer so output can be scrolled back.

    The default cmd/conhost buffer is small (a few hundred to ~9000 lines), so
    long serial output scrolls off the top.  Growing the buffer height keeps the
    history available via the scrollbar / mouse wheel.  No-op when stdout is not
    a console (e.g. piped output).
    """
    if not IS_WINDOWS:
        return
    import ctypes

    class COORD(ctypes.Structure):
        """COORD."""
        _fields_ = [("X", ctypes.c_short), ("Y", ctypes.c_short)]

    class SMALL_RECT(ctypes.Structure):
        """SMALL_RECT."""
        _fields_ = [
            ("Left", ctypes.c_short), ("Top", ctypes.c_short),
            ("Right", ctypes.c_short), ("Bottom", ctypes.c_short),
        ]

    class CSBI(ctypes.Structure):
        """CSBI."""
        _fields_ = [
            ("dwSize", COORD),
            ("dwCursorPosition", COORD),
            ("wAttributes", ctypes.c_ushort),
            ("srWindow", SMALL_RECT),
            ("dwMaximumWindowSize", COORD),
        ]

    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.GetStdHandle.restype = ctypes.c_void_p
    k32.GetConsoleScreenBufferInfo.argtypes = [ctypes.c_void_p, ctypes.POINTER(CSBI)]
    k32.GetConsoleScreenBufferInfo.restype = ctypes.c_int
    k32.SetConsoleScreenBufferSize.argtypes = [ctypes.c_void_p, COORD]
    k32.SetConsoleScreenBufferSize.restype = ctypes.c_int
    k32.SetConsoleTitleW.argtypes = [ctypes.c_wchar_p]

    try:
        k32.SetConsoleTitleW("SexyOS Serial Console")
    except Exception:
        pass

    STD_OUTPUT_HANDLE = -11
    handle = k32.GetStdHandle(STD_OUTPUT_HANDLE)
    if not handle or handle == ctypes.c_void_p(-1).value:
        return
    info = CSBI()
    if not k32.GetConsoleScreenBufferInfo(handle, ctypes.byref(info)):
        return
    if scrollback > info.dwSize.Y:
        k32.SetConsoleScreenBufferSize(handle, COORD(info.dwSize.X, scrollback))

def status(msg: str) -> None:
    """status."""
    print(f"[console] {msg}", file=sys.stderr, flush=True)

def _reader(pipe, out, logfile, disconnected, normalizer) -> None:
    """_reader."""
    try:
        while True:
            data = pipe.read(4096)
            if not data:
                break
            data = normalizer.feed(data)
            if data:
                out.write(data)
                out.flush()
                if logfile:
                    logfile.write(data)
                    logfile.flush()
    except (OSError, BrokenPipeError):
        pass
    finally:
        disconnected.set()

def make_parser() -> argparse.ArgumentParser:
    """make_parser."""
    if IS_WINDOWS:
        default_pipe = r"\\.\pipe\sexyos"
    else:
        default_pipe = os.path.join(os.environ.get("TMPDIR", "/tmp"), "sexyos")

    p = argparse.ArgumentParser(
        prog="serial_console.py",
        description="Serial console for a VMware named-pipe serial port.",
    )
    p.add_argument("--pipe", default=default_pipe,
                   help=f"named-pipe path (default: {default_pipe})")
    p.add_argument("--mode", choices=("server", "client", "auto"),
                   default="auto",
                   help="who is the pipe server: 'auto' (default) attaches to "
                        "an existing VMware server, otherwise creates one; "
                        "'server' = this tool (VMware must be client); "
                        "'client' = VMware is the server")
    p.add_argument("--tcp", metavar="[HOST:]PORT",
                   help="use a TCP socket instead of a named pipe "
                        "(e.g. 127.0.0.1:7000, or just 7000)")
    p.add_argument("--log", help="also write the stream to this file")
    p.add_argument("--no-input", action="store_true",
                   help="output only; do not forward keystrokes")
    p.add_argument("--raw", action="store_true",
                   help="do not translate CR/CRLF to LF")
    p.add_argument("--exit-on-disconnect", action="store_true",
                   help="quit when the VM/socket disconnects instead of "
                        "reconnecting (useful for a QEMU-owned console)")
    p.add_argument("--spawn", action="store_true",
                   help="start a detached console window and return")
    p.add_argument("--scrollback", type=int, default=30000, metavar="LINES",
                   help="console scrollback buffer size in lines (0 = leave "
                        "the terminal default)")
    return p

def spawn_console(argv: list[str]) -> int:
    """Start the console in a separate terminal window."""
    script = os.path.abspath(__file__)
    args = [arg for arg in argv if arg != "--spawn"]
    if IS_WINDOWS:
        flags = getattr(subprocess, "CREATE_NEW_CONSOLE", 0x00000010)
        subprocess.Popen([sys.executable, script, *args], creationflags=flags)
        return 0
    for term in (
        ["x-terminal-emulator", "-e"],
        ["gnome-terminal", "--"],
        ["konsole", "-e"],
        ["xterm", "-e"],
    ):
        try:
            subprocess.Popen([*term, sys.executable, script, *args])
            return 0
        except OSError:
            continue
    return 1

def _parse_tcp(spec: str) -> tuple[str, int]:
    """_parse_tcp."""
    host, _, port = spec.rpartition(":")
    if not host:
        host, port = "127.0.0.1", spec
    return host, int(port)

def make_transport(args):
    """make_transport."""
    if args.tcp:
        host, port = _parse_tcp(args.tcp)
        return TcpPipe(host, port, args.mode)
    if IS_WINDOWS:
        return WinPipe(args.pipe, args.mode)
    return PosixPipe(args.pipe, args.mode)

def run(args) -> int:
    """run."""
    if args.scrollback > 0:
        _configure_console(args.scrollback)
    pipe = make_transport(args)
    console = ConsoleInput(enabled=not args.no_input)
    normalizer = Normalizer(raw=args.raw)
    out = sys.stdout.buffer
    logfile = open(args.log, "wb") if args.log else None

    target = f"tcp://{args.tcp}" if args.tcp else args.pipe
    status(f"target: {target}  (mode={args.mode})")
    first = True
    stop = False
    ever_connected = False
    try:
        while not stop:
            try:
                if first:
                    status("waiting for the VM to connect ...")
                    pipe.connect()
                    first = False
                else:
                    status("reconnecting ...")
                    pipe.reconnect()
                ever_connected = True
            except OSError as exc:
                status(f"not ready ({exc}); retrying in 1s")
                time.sleep(1.0)
                continue

            status(f"connected (role={pipe.role})")
            disconnected = threading.Event()
            threading.Thread(
                target=_reader,
                args=(pipe, out, logfile, disconnected, normalizer),
                daemon=True,
            ).start()

            while not disconnected.is_set():
                chunk = console.poll()
                if chunk is None:
                    time.sleep(0.01)
                    continue
                if chunk == b"\x03":
                    stop = True
                    break
                try:
                    pipe.write(chunk)
                except OSError:
                    break

            if not stop and disconnected.is_set():
                status("disconnected")
                if args.exit_on_disconnect and ever_connected:
                    status("VM/socket closed; exiting")
                    stop = True
                else:
                    time.sleep(0.3)
    except KeyboardInterrupt:
        pass
    finally:
        console.restore()
        pipe.close()
        if logfile:
            logfile.close()
        status("bye")
    return 0

def main(argv=None) -> int:
    """main."""
    args = list(sys.argv[1:] if argv is None else argv)
    if "--spawn" in args:
        return spawn_console(args)
    return run(make_parser().parse_args(args))

if __name__ == "__main__":
    sys.exit(main())
