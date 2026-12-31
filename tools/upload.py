"""Upload a UnoPython program over USB serial (requires pyserial)."""
import argparse
import codecs
import math
import re
import secrets
import sys
import time
from pathlib import Path

import platform_support as host


def validate_source(source):
    """Reject bad input before opening the device or replacing its current program."""
    source = (source[1:] if source.startswith("\ufeff") else source).replace("\r\n", "\n").replace("\r", "\n")
    lines = source.split("\n")
    if lines[-1] == "":
        lines.pop()
    if not lines or len(lines) > 255:
        raise ValueError("Source must contain 1..255 physical lines")
    encoded = []
    active = 0
    for number, line in enumerate(lines, 1):
        data = line.encode("utf-8")
        if len(data) > 191:
            raise ValueError(f"Line {number}: exceeds 191 UTF-8 bytes")
        if any(c < 32 and c != 9 or c == 127 for c in data):
            raise ValueError(f"Line {number}: contains a control character")
        if line.lstrip(" ").startswith("\t"):
            raise ValueError(f"Line {number}: indent with spaces, not tabs")
        if re.match(r"^:(end|store)(?: |$)", line):
            raise ValueError(f"Line {number}: reserved transfer command")
        content = line.strip(" \t")
        if content and not content.startswith("#"):
            active += 1
        encoded.append(data)
    if active == 0:
        raise ValueError("Source contains no executable lines")
    if active > 96:
        raise ValueError("Source exceeds 96 nonempty source lines")
    if sum(len(line) + 1 for line in encoded) >= 2048:
        raise ValueError("Source exceeds 2047 UTF-8 bytes (including newlines)")
    return encoded


def wait_for(port, markers, timeout, display=False):
    """Read in chunks, retaining a bounded tail even for large program output."""
    if isinstance(markers, bytes):
        markers = (markers,)
    deadline = time.monotonic() + timeout
    data = bytearray()
    # Whole characters only: the Windows console garbles a split one.
    decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
    while time.monotonic() < deadline:
        # Read available data in one call, rather than issuing one USB/OS read per byte.
        part = port.read(min(4096, max(1, port.in_waiting)))
        if part:
            data.extend(part)
            if display:
                sys.stdout.buffer.write(decoder.decode(part).encode("utf-8"))
                sys.stdout.buffer.flush()
            if any(data.endswith(marker) for marker in markers):
                return bytes(data)
            if len(data) > 16384:
                del data[:-8192]
    raise TimeoutError(f"No completion response; output tail: {data[-300:]!r}")


UNOOS = (99, 0)  # its transfer protocol, in place of a version number
SHELL = (b" > ", b"# ")


def synchronize(port):
    """Stop a running program and wait for the actual firmware, including a cold boot."""
    port.reset_input_buffer()
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        port.write(b"\x03")
        try:
            tail = wait_for(port, (b">>> ",) + SHELL, min(0.5, deadline - time.monotonic()))
            if tail.endswith(SHELL):
                # The UnoOS shell confirms Ctrl+C; its editors do not, and must
                # not receive a command as text.
                if b"^C" not in tail:
                    continue
                port.write(b"python\n")
                tail = wait_for(port, (b">>> ",) + SHELL, 5)
                if tail.endswith(SHELL):
                    raise RuntimeError(tail.decode(errors="replace").strip())
            break
        except TimeoutError:
            pass
    else:
        raise TimeoutError("No UnoPython prompt; close an open editor on the board, check port, firmware and USB cable")
    # A distinctive reply from :help disambiguates stray prompts after reset.
    port.write(b":help\n")
    response = wait_for(port, (b"startup window.\r\n>>> ", b"startup window.\n>>> ", b":quit\r\n>>> "), 5)
    if b"UnoOS Python 1 |" in response:
        return UNOOS
    version = re.search(rb"UnoPython (\d+)\.(\d+)\s*\|", response)
    if not version:
        raise RuntimeError("Cannot identify UnoPython firmware version")
    return tuple(map(int, version.groups()))


def transfer(port, lines, *, store=False, save=False, timeout=60):
    version = synchronize(port)
    if version != UNOOS:
        send(port, version, lines, b":store" if store else b":end", timeout)
        if save:
            port.write(b":save\n")
            response = wait_for(port, b">>> ", 180, True)
            if b"Saved main.py" not in response:
                raise RuntimeError("Save failed")
        return
    # UnoOS keeps no program between commands, so a tested one is sent again to save it.
    if store and not save:
        raise RuntimeError("--store needs --save with UnoOS")
    if not store:
        send(port, version, lines, b":end", timeout)
    if save:
        send(port, version, lines, b":save", 60)
    port.write(b":quit\n")
    wait_for(port, SHELL, 5)


def send(port, version, lines, command, timeout):
    port.write(b":paste\n")
    wait_for(port, b"... ", 5)
    for line in lines:
        port.write(line + b"\n")
        response = wait_for(port, b"... ", 5)
        if b"too long" in response or b"too large" in response:
            raise RuntimeError(response.decode(errors="replace").strip())
    success = {b":store": b"STORED", b":end": b"OK", b":save": b"SAVED"}[command]
    if version >= (0, 12):
        # Program output cannot accidentally match a fresh transaction ID.
        token = secrets.token_hex(4).encode("ascii")
        command += b" " + token
        expected = b"[RESULT " + token + b" " + success + b"]"
        failed = b"[RESULT " + token + b" ERROR]"
    else:
        # Backward compatibility for v0.11; do not stop on bare >>> in output.
        expected = b"[" + success + b"]"
        failed = b"[ERROR]"
    success_markers = tuple(expected + ending for ending in (b"\r\n>>> ", b"\n>>> "))
    fail_markers = tuple(failed + ending for ending in (b"\r\n>>> ", b"\n>>> "))
    if version < (0, 12):
        fail_markers += tuple(b"[ERROR] Paste rejected; upload again." + ending for ending in (b"\r\n>>> ", b"\n>>> "))
    # An older version's paste-size failure message also ends in a prompt.
    port.write(command + b"\n")
    result = wait_for(port, success_markers + fail_markers, timeout, True)
    if not result.endswith(success_markers):
        raise RuntimeError("The program reported an error; see the output above")


def find_port(list_ports):
    """Resolve `auto` with pyserial's port list."""
    return host.only_board([item.device for item in list_ports()
                            if item.vid == host.ARDUINO_VID and item.pid in host.R4_WIFI_PIDS])


def main():
    host.use_safe_output()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="COM5, /dev/cu.usbmodem..., /dev/ttyACM0, or auto")
    parser.add_argument("file", type=Path)
    parser.add_argument("--store", action="store_true", help="Transfer without running (useful for servers and infinite loops)")
    parser.add_argument("--save", action="store_true", help="Save to EEPROM after successful transfer or run (plaintext; autoruns at boot)")
    parser.add_argument("--timeout", type=float, default=60, help="Maximum wait for program completion, seconds")
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("--timeout must be positive and finite")
    try:
        lines = validate_source(args.file.read_text(encoding="utf-8-sig"))
    except (OSError, UnicodeError, ValueError) as exc:
        parser.error(str(exc))
    try:
        import serial
        from serial.tools.list_ports import comports
    except ImportError:
        parser.error(f"pyserialが必要です: {Path(sys.executable).stem} -m pip install pyserial")
    try:
        name = find_port(comports) if args.port == "auto" else args.port
        with serial.Serial(name, 115200, timeout=0.15, write_timeout=5) as port:
            try:
                transfer(port, lines, store=args.store, save=args.save, timeout=args.timeout)
            except (KeyboardInterrupt, TimeoutError, RuntimeError, serial.SerialException):
                try:
                    port.write(b"\x03")
                except (serial.SerialException, OSError):
                    pass
                raise
    except KeyboardInterrupt:
        print("\nStopped. Use :reset if you need to clear the VM.", file=sys.stderr)
        sys.exit(130)
    except (RuntimeError, TimeoutError, OSError, serial.SerialException) as exc:
        print(f"UnoPython: {exc}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
