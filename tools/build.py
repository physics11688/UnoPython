#!/usr/bin/env python3
"""Build the compact UNO R4 WiFi firmware with a private, pinned Arduino CLI toolchain."""
import argparse
import atexit
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import sys

import platform_support as host

CORE = "1.6.0"
LIBS = {"Servo": "1.3.0", "ArduinoBLE": "2.1.1"}
FQBN = "arduino:renesas_uno:unor4wifi"
PROFILES = {"wifi": 0, "ble": 1, "combined": 2}
ROOT = Path(__file__).resolve().parent.parent


def replace_checked(path, before, after):
    """Apply exactly one known change; refuse unknown core versions or layouts."""
    text = path.read_text(encoding="utf-8")
    if text.count(after) == 1 and before not in text:
        return
    if text.count(before) != 1:
        raise RuntimeError(f"Unexpected core source: {path}; reinstall the pinned toolchain")
    path.write_text(text.replace(before, after, 1), encoding="utf-8")


def patch_core(core):
    """Pinned 1.6.0 only: remove unused capacity without shrinking radio RX UART."""
    if core.name != CORE:
        raise RuntimeError(f"Expected Renesas core {CORE}, got {core}")
    serial = core / "cores/arduino"
    # RX is used by the modem; the private TX buffer is only ever cleared.
    serial_cpp = (serial / "Serial.cpp").read_text(encoding="utf-8")
    references = [line.strip() for line in serial_cpp.splitlines() if re.search(r"\btxBuffer\b", line)]
    if references != ["txBuffer.clear();", "txBuffer.clear();"]:
        raise RuntimeError("Unexpected UART TX buffer use; refusing to patch")
    replace_checked(serial / "Serial.h",
                    "arduino::SafeRingBufferN<SERIAL_BUFFER_SIZE> txBuffer;",
                    "arduino::SafeRingBufferN<2> txBuffer;")
    # UnoPython exposes master-mode I2C operations up to 32 bytes.
    replace_checked(core / "libraries/Wire/Wire.h",
                    "#define I2C_BUFFER_LENGTH      255",
                    "#define I2C_BUFFER_LENGTH      32")
    # FifoBuffer reserves a slot to distinguish full vs empty. 513 retains 512 bytes.
    # UnoPython limits individual network operations to 512 bytes.
    replace_checked(core / "libraries/WiFiS3/src/WiFiUdp.h",
                    "static constexpr uint32_t RX_BUFFER_DIM = 1461;",
                    "static constexpr uint32_t RX_BUFFER_DIM = 513;")
    replace_checked(core / "libraries/WiFiS3/src/WiFiClient.h",
                    "static constexpr uint32_t RX_BUFFER_DIM = 1024;",
                    "static constexpr uint32_t RX_BUFFER_DIM = 513;")


def main():
    host.use_safe_output()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", choices=PROFILES, default="combined")
    parser.add_argument("--toolchain", type=Path, default=ROOT / "build/arduino-toolchain")
    parser.add_argument("--output", type=Path, default=ROOT / "build/firmware")
    parser.add_argument("--sketch", type=Path, default=ROOT / "UnoPython", help="sketch directory; for firmware that embeds the interpreter")
    parser.add_argument("--compact-r4", action="store_true", help="UNO R4 WiFi bridge, IIC1 controller and direct radio only")
    parser.add_argument("--no-lto", action="store_true", help="use normal compiler linking")
    parser.add_argument("--official-radio", action="store_true", help="use the larger WiFiS3 and ArduinoBLE libraries for Wi-Fi and BLE")
    parser.add_argument("--direct-radio", action="store_true", help=argparse.SUPPRESS)  # now the default
    parser.add_argument("--full-math", action="store_true", help="use standard double-precision decimal/math functions")
    parser.add_argument("--native-backtrace", action="store_true", help="retain Arduino native HardFault diagnostics")
    parser.add_argument("--port", help="upload to this port: COM5, /dev/cu.usbmodem..., /dev/ttyACM0, or auto")
    args = parser.parse_args()
    small_radio = not args.official_radio
    if args.compact_r4 and not small_radio:
        parser.error("--compact-r4 requires the direct radio backend")
    sketch = args.sketch.resolve()
    if not (sketch / f"{sketch.name}.ino").is_file():
        parser.error(f"no sketch at {sketch}")
    cli = host.find_cli()
    if not cli:
        parser.error("Arduino CLIが見つかりません。Arduino IDE 2、またはArduino CLIをインストールしてください。")
    tc = args.toolchain.resolve()
    tc.mkdir(parents=True, exist_ok=True)
    marker = tc / ".unopython-toolchain"
    if not marker.exists():
        if any(tc.iterdir()):
            parser.error("toolchain directory must be empty on the first run (avoids modifying another Arduino installation)")
        marker.write_text("UnoPython private Arduino CLI toolchain\n", encoding="utf-8")
    out = (args.output / (args.profile + ("" if small_radio else "-official-radio"))).resolve()
    out.mkdir(parents=True, exist_ok=True)
    short = host.ShortPaths()
    atexit.register(short.close)
    # From here on use only these names; resolving them would undo the shortening.
    sketch, out, tc = short(sketch.parent) / sketch.name, short(out), short(tc)
    config = tc / "arduino-cli.yaml"
    # Explicit private directories override the user's Arduino configuration.
    config.write_text(json.dumps({"directories": {
        "data": str(tc / "data"), "downloads": str(tc / "downloads"), "user": str(tc / "user")
    }, "build_cache": {"path": str(tc / "cache")}}), encoding="utf-8")
    env = {k: v for k, v in os.environ.items() if not k.startswith("ARDUINO_DIRECTORIES_")}
    if sys.platform == "win32":
        # The compiler's temporary files must not land in a user folder with a non-ASCII name.
        temporary = tc / "tmp"
        temporary.mkdir(exist_ok=True)
        env["TMP"] = env["TEMP"] = str(temporary)
    def run(*parts):
        subprocess.run([cli, "--config-file", str(config), *map(str, parts)],
                       cwd=tc, env=env, check=True)

    core = tc / "data/packages/arduino/hardware/renesas_uno" / CORE
    if not core.is_dir():
        run("core", "update-index")
        run("core", "install", f"arduino:renesas_uno@{CORE}")
    lib_index_updated = False
    for lib, version in LIBS.items():
        if lib == "ArduinoBLE" and (small_radio or args.profile == "wifi"):
            continue
        props = tc / "user/libraries" / lib / "library.properties"
        if not props.is_file() or f"version={version}" not in props.read_text(encoding="utf-8").splitlines():
            if not lib_index_updated:
                run("lib", "update-index")
                lib_index_updated = True
            run("lib", "install", f"{lib}@{version}")
    patch_core(core)

    flags = []
    if args.compact_r4:
        import r4_profile
        r4_profile.install(core)
        # Python files are served by UnoOS, not by the core's POSIX file table.
        flags.extend(["-DUNOPYTHON_R4_COMPACT=1", "-fbuiltin",
                      "-DMBED_CONF_PLATFORM_STDIO_MINIMAL_CONSOLE_ONLY=1"])
    if small_radio:
        flags += ["-DUNOPYTHON_DIRECT_WIFI=1", "-DUNOPYTHON_DIRECT_BLE=1"]
    if not args.native_backtrace:
        flags.extend(["-g0", "-UBACKTRACE_SUPPORT"])
    if not args.full_math:
        flags.append("-DUNOPYTHON_SMALL_MATH=1")
    if not args.no_lto:
        flags.extend(["-flto", "-ffat-lto-objects"])
        # Merging single-use functions into the interpreter's recursive ones would
        # give every nested Python call the buffers of all of them.
        flags.append("-fno-inline-functions-called-once")
    c = " ".join(flags)
    link = "-flto -Os -fuse-linker-plugin -fno-inline-functions-called-once" if not args.no_lto else ""
    if args.native_backtrace and not args.no_lto:
        link += " -Wl,-u,cm_backtrace_fault"
    run("compile", "--fqbn", FQBN, "--build-path", out,
        "--build-property", f"compiler.cpp.extra_flags=-DUNOPYTHON_RADIO={PROFILES[args.profile]} {c}",
        "--build-property", f"compiler.c.extra_flags={c}",
        "--build-property", f"compiler.c.elf.extra_flags={link}", sketch)
    if args.compact_r4 and os.environ.get("GITHUB_ACTIONS") == "true":
        # Report the linked ARM image, including buffers from the board core.
        nm = next((tc / "data/packages/arduino/tools").glob("*/*/bin/arm-none-eabi-nm*"), None)
        elf = next(out.glob("*.elf"), None)
        if nm and elf:
            result = subprocess.run([nm, "-S", "--size-sort", "-C", elf],
                                    capture_output=True, text=True, errors="replace")
            rows = [s for s in result.stdout.splitlines() if re.match(r"^\w+ \w+ [bBdD] ", s)]
            print("Largest static RAM symbols (hexadecimal sizes)", *rows[-25:], sep="\n")
    if args.port:
        port = args.port
        if port == "auto":
            listing = subprocess.run([cli, "--config-file", str(config), "board", "list", "--json"],
                                     cwd=tc, env=env, check=True, stdout=subprocess.PIPE).stdout
            port = host.only_board(host.boards_from_cli(listing.decode("utf-8")))
            print(f"Port: {port}", flush=True)
        run("upload", "--fqbn", FQBN, "--port", port, "--input-dir", out, sketch)


if __name__ == "__main__":
    try:
        main()
    except RuntimeError as exc:
        sys.exit(f"UnoPython: {exc}")
    except subprocess.CalledProcessError as exc:
        print(f"\nコマンドが失敗しました（終了コード {exc.returncode}）。上のメッセージを確認してください。", file=sys.stderr)
        rosetta = Path("/Library/Apple/usr/share/rosetta").exists()
        for hint in host.failure_hints(machine=platform.machine(), rosetta=rosetta,
                                       uploading="upload" in exc.cmd):
            print(f"- {hint}", file=sys.stderr)
        sys.exit(1)
