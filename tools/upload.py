"""Upload a UnoPython program over USB serial (requires pyserial)."""
import argparse
import sys
import time
from pathlib import Path


def wait_for(port, marker, timeout, display=False):
    deadline = time.monotonic() + timeout
    data = bytearray()
    while time.monotonic() < deadline:
        part = port.read(1)
        if part:
            data.extend(part)
            if display:
                sys.stdout.buffer.write(part)
                sys.stdout.buffer.flush()
            if data.endswith(marker):
                return bytes(data)
            if len(data) > 65536:
                raise RuntimeError("Output exceeds 64 KiB before prompt")
    raise TimeoutError(f"No {marker!r}; output tail: {data[-300:]!r}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="COM5, /dev/cu.usbmodem..., /dev/ttyACM0")
    parser.add_argument("file", type=Path)
    parser.add_argument("--store", action="store_true", help="Transfer without running (useful for servers and infinite loops)")
    parser.add_argument("--save", action="store_true", help="Save to EEPROM after successful transfer or run (plaintext; autoruns at boot)")
    parser.add_argument("--timeout", type=float, default=60, help="Maximum wait for program completion, seconds")
    args = parser.parse_args()
    source = args.file.read_text(encoding="utf-8-sig")
    lines = [line.encode("utf-8") for line in source.splitlines()]
    if not lines or len(lines) > 255 or sum(len(line)+1 for line in lines) >= 2048 or any(len(line)>191 or b'\x00' in line or line in (b':end', b':store') for line in lines):
        parser.error("source exceeds firmware limits or contains a reserved line")
    try:
        import serial
    except ImportError:
        parser.error("Install pyserial: python -m pip install pyserial")
    with serial.Serial(args.port, 115200, timeout=0.15, write_timeout=5) as port:
        try:
            # Cancel any active program; repeat once in case opening the port reset the board.
            time.sleep(2.8)
            port.reset_input_buffer()
            port.write(b"\x03")
            wait_for(port, b">>> ", 20)
            port.write(b":paste\n")
            wait_for(port, b"... ", 5)
            for line in lines:
                port.write(line+b"\n")
                response=wait_for(port,b"... ",5)
                if b"too long" in response or b"too large" in response:
                    raise RuntimeError(response.decode(errors="replace"))
            port.write(b":store\n" if args.store else b":end\n")
            result=wait_for(port,b">>> ",args.timeout,True)
            marker = b"[STORED]" if args.store else b"[OK]"
            if not result.endswith(marker+b"\r\n>>> ") and not result.endswith(marker+b"\n>>> "):
                raise RuntimeError("Program did not report expected completion marker")
            if args.save:
                port.write(b":save\n")
                response=wait_for(port,b">>> ",180,True)
                if b"Saved main.py" not in response:
                    raise RuntimeError("Save failed")
        except (KeyboardInterrupt, TimeoutError, RuntimeError):
            port.write(b"\x03")
            raise


if __name__ == "__main__":
    main()
