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
    # These global objects have constructors, so LTO keeps them even when
    # no operation references them. Only omit them in our own compact builds.
    # Keep Wire (primary I2C), the modem transport and official radio intact.
    replace_checked(core / "libraries/Wire/Wire.cpp",
                    "TwoWire Wire1(WIRE1_SCL_PIN, WIRE1_SDA_PIN);",
                    "#ifndef UNOPYTHON_PRIMARY_WIRE_ONLY\n"
                    "TwoWire Wire1(WIRE1_SCL_PIN,WIRE1_SDA_PIN);\n#endif")
    replace_checked(core / "libraries/WiFiS3/src/WiFi.cpp",
                    "CWifi WiFi;",
                    "#ifndef UNOPYTHON_MODEM_ONLY\nCWifi  WiFi;\n#endif")
    # FifoBuffer reserves a slot to distinguish full vs empty. 513 retains 512 bytes.
    # UnoPython limits individual network operations to 512 bytes.
    replace_checked(core / "libraries/WiFiS3/src/WiFiUdp.h",
                    "static constexpr uint32_t RX_BUFFER_DIM = 1461;",
                    "static constexpr uint32_t RX_BUFFER_DIM = 513;")
    replace_checked(core / "libraries/WiFiS3/src/WiFiClient.h",
                    "static constexpr uint32_t RX_BUFFER_DIM = 1024;",
                    "static constexpr uint32_t RX_BUFFER_DIM = 513;")


def patch_bridge_serial(core):
    """The stock R4 WiFi NO_USB configuration routes Serial via UART1."""
    # The core links its entire archive. Constructing SerialUSB retains its
    # vtable and TinyUSB even though the stock ESP32 bridge owns the port.
    # Leave all three UARTs and their RX buffers alone. Keep the original
    # code available to other sketches sharing this private toolchain.
    path = core / "cores/arduino/usb/SerialUSB.cpp"
    tail = """_SerialUSB SerialUSB;

void arduino::serialEventRun(void) {
    if (serialEvent && SerialUSB.available()) {
        serialEvent();
    }
}"""
    replace_checked(path, tail,
                    "#if !defined(UNOPYTHON_BRIDGE_ONLY) || !defined(NO_USB) || !defined(ARDUINO_UNOR4_WIFI)\n"
                    + tail.replace("_SerialUSB SerialUSB;", "_SerialUSB  SerialUSB;") + "\n#endif")


def patch_primary_buses(core):
    """Only for UnoBoardIO's controller-only Wire and fixed SPI object."""
    # Check the actual pin tables before specializing. cfg_pins picks the
    # first matching IIC pair. SPI is forced to the dedicated peripheral.
    variant = core / "variants/UNOWIFIR4"
    mux = (variant / "pinmux.inc").read_text(encoding="utf-8")
    pins = (variant / "pins_arduino.h").read_text(encoding="utf-8")
    if not re.search(r"#define\s+FORCE_SPI_MODE\s+\(MODE_SPI\)", pins):
        raise RuntimeError("Unexpected SPI mode for UNO R4 WiFi")
    for pin, signal in (("P101", "SDA"), ("P100", "SCL")):
        entry = re.search(r"const uint16_t " + pin + r"\[\] = \{([^}]*)\}", mux)
        if not entry or "PIN_" + signal + "|CHANNEL_1," not in entry[1].split("SCI_CHANNEL")[0]:
            raise RuntimeError("Unexpected primary I2C pin mapping")

    # Keep the core's pin setup, timing and interrupt management. After
    # verifying its choice, the optimizer can discard alternate drivers.
    replace_checked(core / "libraries/Wire/Wire.cpp",
                    "  init_ok &= cfg_pins(max_index);",
                    """  init_ok &= this->cfg_pins(max_index);
#ifdef UNOPYTHON_PRIMARY_BUSES
  static_assert(WIRE_SDA_PIN == 18 && WIRE_SCL_PIN == 19, "Unexpected Wire pins");
  if (!init_ok || !this->is_master || this->is_sci || channel != 1) {
    init_ok = false;
    return;
  }
  constexpr bool is_master = true, is_sci = false;
#endif""")
    replace_checked(core / "libraries/SPI/SPI.cpp",
                    "  _is_sci = cfg_is_sci;",
                    """#ifdef UNOPYTHON_PRIMARY_BUSES
  static_assert(FORCE_SPI_MODE == MODE_SPI, "Unexpected SPI mode");
  static_assert(PIN_SPI_MISO == 12 && PIN_SPI_MOSI == 11 && PIN_SPI_SCK == 13, "Unexpected SPI pins");
  if (!cfg_pins_ok || cfg_is_sci) {
    _is_initialized = false;
    return;
  }
  _is_sci = false;
#else
  this->_is_sci = cfg_is_sci;
#endif""")

    # Keep unreachable target-only members out of the primary controller.
    # Inline static storage lets the linker discard each unused member.
    # Never share these members between buses or in a target-capable build.
    header = core / "libraries/Wire/Wire.h"
    for field in ("iic_slave_instance_ctrl_t s_i2c_ctrl;",
                  "i2c_slave_cfg_t  s_i2c_cfg;",
                  "uint8_t tmp_buff[I2C_BUFFER_LENGTH];"):
        replace_checked(header, "    " + field,
                        "#ifdef UNOPYTHON_PRIMARY_BUSES\n    inline static " + field +
                        "\n#else\n  " + field + "\n#endif")
    wire = core / "libraries/Wire/Wire.cpp"
    replace_checked(wire, "  irq_req.scfg = &s_i2c_cfg;",
                    "#ifdef UNOPYTHON_PRIMARY_BUSES\n  irq_req.scfg = nullptr;\n"
                    "#else\n  irq_req.scfg = &(s_i2c_cfg);\n#endif")

    # _begin rejects target mode before setting init_ok. Only the
    # controller path can therefore be live during writes and shutdown.
    for method in ("void TwoWire::end(void)", "size_t TwoWire::write(uint8_t data)",
                   "size_t TwoWire::write(const uint8_t *data, size_t quantity)"):
        replace_checked(wire, method + " {",
                        method + "\n{\n#ifdef UNOPYTHON_PRIMARY_BUSES\n"
                        "  constexpr bool is_master = true;\n#endif")
    init = """      s_i2c_cfg.rxi_irq = FSP_INVALID_VECTOR;
      s_i2c_cfg.txi_irq = FSP_INVALID_VECTOR;
      s_i2c_cfg.tei_irq = FSP_INVALID_VECTOR;
      s_i2c_cfg.tei_irq = FSP_INVALID_VECTOR;"""
    replace_checked(wire, init, "#ifndef UNOPYTHON_PRIMARY_BUSES\n" +
                    init.replace("      ", "    ") + "\n#endif")

    # Drop ISR references too. Reuse the failed registration cleanup
    # so any unexpected request still restores interrupts.
    irq = core / "cores/arduino/IRQManager.cpp"
    for kind in ("IRQ_SCI_I2C_MASTER", "IRQ_I2C_SLAVE", "IRQ_SCI_SPI_MASTER",
                 "IRQ_CAN", "IRQ_RTC"):
        replace_checked(irq, f"else if(p == {kind} && cfg != NULL) {{",
                        f"""else if (p == {kind} && cfg != NULL) {{
#ifdef UNOPYTHON_PRIMARY_BUSES
        rv = false;
        goto end_config;
#endif
""")


def patch_board_buffers(core, servo):
    """Match board resources to the four Servo handles in UnoBoardIO."""
    replace_checked(servo / "src/renesas/Servo.cpp",
                    "#define SERVO_MAX_SERVOS            (_Nbr_16timers  * SERVOS_PER_TIMER)",
                    "#ifdef UNOPYTHON_BOARD_BUFFERS\n#define SERVO_MAX_SERVOS 4\n"
                    "#else\n#define SERVO_MAX_SERVOS (_Nbr_16timers * SERVOS_PER_TIMER)\n#endif")
    # Keep storage assertions and Serial diagnostics. Only low-level debug
    # lines can truncate. Never use the original hardcoded 256-byte clear
    # with a smaller buffer, even on a previously patched toolchain.
    path = core / "libraries/Storage/storage_common.h"
    text = path.read_text(encoding="utf-8")
    old = "memset(rns_storage_dbg_buf,0x00,256);"
    new = "memset(rns_storage_dbg_buf,0,sizeof rns_storage_dbg_buf);"
    if text.count(old) == 2 and new not in text:
        path.write_text(text.replace(old, new), encoding="utf-8")
    elif old in text or text.count(new) != 2:
        raise RuntimeError("Unexpected Storage diagnostic buffer layout")
    replace_checked(path, "#define STORAGE_BUFF_DIM 512",
                    "#ifdef UNOPYTHON_BOARD_BUFFERS\n#define STORAGE_BUFF_DIM 128\n"
                    "#else\n#define STORAGE_BUFF_DIM (512)\n#endif")

    # Only storage diagnostics need this scratch space. The global
    # definition can be garbage-collected if there are no other callers.
    for signature in ("const char *fmt, ...", "int condition, const char *fmt, ..."):
        name = "rns_storage_dbg_if" if signature.startswith("int ") else "rns_storage_dbg"
        start = f"static inline void {name}({signature})\n{{"
        replace_checked(path, start,
                        f"static inline void {name}({signature}) {{\n"
                        "#ifdef UNOPYTHON_BOARD_BUFFERS\n"
                        "    char rns_storage_dbg_buf[STORAGE_BUFF_DIM];\n#endif")

    # FlashFS and EEPROM use block access, not POSIX descriptors.
    # Keep stdin/out/err plus a spare, and use the same bound in every loop.
    replace_checked(core / "libraries/Storage/storage_retarget.cpp",
                    "#   define RETARGET_OPEN_MAX OPEN_MAX",
                    """#ifdef UNOPYTHON_BOARD_BUFFERS
#   define RETARGET_OPEN_MAX 4
#else
#   define RETARGET_OPEN_MAX (OPEN_MAX)
#endif""")


def main():
    host.use_safe_output()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", choices=PROFILES, default="combined")
    parser.add_argument("--toolchain", type=Path, default=ROOT / "build/arduino-toolchain")
    parser.add_argument("--output", type=Path, default=ROOT / "build/firmware")
    parser.add_argument("--sketch", type=Path, default=ROOT / "UnoPython", help="sketch directory; for firmware that embeds the interpreter")
    parser.add_argument("--no-lto", action="store_true", help="use normal compiler linking")
    parser.add_argument("--official-radio", action="store_true", help="use the larger WiFiS3 and ArduinoBLE libraries for Wi-Fi and BLE")
    parser.add_argument("--direct-radio", action="store_true", help=argparse.SUPPRESS)  # now the default
    parser.add_argument("--omit-unused-globals", action="store_true", help="embedding sketch does not reference Wire1 or the global WiFi wrapper")
    parser.add_argument("--keep-bus-drivers", action="store_true",
                        help="retain alternate SPI, I2C, target-mode, CAN and RTC IRQ support")
    parser.add_argument("--keep-native-usb", action="store_true",
                        help="retain the unused SerialUSB object in addition to the stock UART bridge")
    pools = parser.add_mutually_exclusive_group()
    pools.add_argument("--on-demand", action="store_true", help="tiny RAM plus four bounded VM tables allocated on first use")
    pools.add_argument("--tiny-ram", action="store_true", help="share 1344 bytes and allocate function locals only during calls")
    pools.add_argument("--low-ram", action="store_true", help="share 2048 bytes between strings and byte buffers")
    parser.add_argument("--thumb-math", action="store_true", help="experimental Cortex-M4 checked integer assembly")
    parser.add_argument("--full-math", action="store_true", help="use standard double-precision decimal/math functions")
    parser.add_argument("--native-backtrace", action="store_true", help="retain Arduino native HardFault diagnostics")
    parser.add_argument("--port", help="upload to this port: COM5, /dev/cu.usbmodem..., /dev/ttyACM0, or auto")
    args = parser.parse_args()
    small_radio = not args.official_radio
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

    flags = ["-DUNOPYTHON_THUMB_MATH=1"] if args.thumb_math else []
    if args.on_demand:
        flags.append("-DUNOPYTHON_DEMAND=1")
    if args.tiny_ram or args.on_demand:
        flags.append("-DUNOPYTHON_TINY_RAM=1")
    if args.low_ram or args.tiny_ram or args.on_demand:
        flags.append("-DUNOPYTHON_SHARED_POOLS=1")
    if small_radio:
        flags += ["-DUNOPYTHON_DIRECT_WIFI=1", "-DUNOPYTHON_DIRECT_BLE=1"]
    if args.omit_unused_globals or sketch == (ROOT / "UnoPython").resolve():
        patch_board_buffers(core, tc / "user/libraries/Servo")
        if not args.keep_bus_drivers:
            patch_primary_buses(core)
            flags.append("-DUNOPYTHON_PRIMARY_BUSES=1")
            flags.append("-fbuiltin")
        if not args.keep_native_usb:
            patch_bridge_serial(core)
            flags.append("-DUNOPYTHON_BRIDGE_ONLY=1")
        flags.extend(["-DUNOPYTHON_PRIMARY_WIRE_ONLY=1", "-DUNOPYTHON_BOARD_BUFFERS=1"])
        if small_radio:
            flags.append("-DUNOPYTHON_MODEM_ONLY=1")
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
