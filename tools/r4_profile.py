"""Size profile for the private Renesas UNO 1.6.0 installation only."""
import hashlib

# Digests of unmodified Arduino package sources. Never rewrite an unknown layout.
SOURCES = {
    "libraries/SPI/SPI.cpp": "44f0cf97d25e83a39c6614e92022fb1088ee5fe7c68da723ccb8947570c6a8a4",
    "variants/UNOWIFIR4/pins_arduino.h": "15e21b38e3960f4c84a146dd9cab9267616d64f42786411eabee445fa6f3862a",
    "variants/UNOWIFIR4/variant.cpp": "4596cfafc288d025d7bd11845920334e563307104f673d336b57d36daf9003ba",
    "libraries/Storage/storage_retarget.cpp": "f203a7dc3aa7b047cf015fc2d387c697541daf29e22e101a721788f6eccdff3b",
    "libraries/Storage/storage_common.h": "64fab38a645c55555a4bd365a27a6dd006553f0defd1d262540f4a0f55616d9a",
    "libraries/Wire/Wire.cpp": "f8e6f7bce40ecd0e5943f535bd774b1aab0885d328ecb955ae0b6ac8ad44e5c4",
    "libraries/WiFiS3/src/WiFi.cpp": "14bac07e2cf61c81285e82090c86525e45ee00db24ae155fb11c7ab955268468",
    "cores/arduino/usb/USB.cpp": "903c7bbeaccb80e4b6abf8ef55f7fef1fb030588464284b28ec595b1ea772614",
    "cores/arduino/usb/SerialUSB.cpp": "ce16baaf3a895ac6a111632dc940da272223e8c97dfab9cdbff01e1056e116b0",
    "variants/UNOWIFIR4/pinmux.inc": "fb8679b5f37c1bde0428a41dd321434c544900470c15dbacd931f4ecbe0047c0",
}

START = b"#if defined(UNOPYTHON_R4_COMPACT) && defined(ARDUINO_UNOR4_WIFI) && defined(NO_USB)\n"
ORIGINAL = b"\n#else // UNOPYTHON_R4_ORIGINAL\n"
END = b"\n#endif // UNOPYTHON_R4_COMPACT\n"


def controller_only(source):
    """Wire on A4/A5 uses the first matching pair P101/P100, dedicated IIC1."""
    start = source.index("  /* getting configuration from table */")
    end = source.index("  /* actually configuring PIN function */", start)
    source = source[:start] + """  // UnoPython exposes only controller bus 0. Never remap another pin pair.
  if (!is_master || require_sci || scl_pin != 19 || sda_pin != 18) return false;
  channel = 1;
  const uint16_t cfg_sda = PIN_SDA | CHANNEL_1;
  const uint16_t cfg_scl = PIN_SCL | CHANNEL_1;

""" + source[end:]
    # Keep the core's own pin setup, interrupts, transfers and timeouts.
    source = source.replace("init_ok &= cfg_pins(max_index);",
                            "init_ok = cfg_pins(max_index); if (!init_ok) return;")
    source = source.replace("if(is_master)", "if(true)")
    source = source.replace("if(is_sci)", "if(false)").replace("if (is_sci)", "if (false)")
    return source.replace("TwoWire Wire1(WIRE1_SCL_PIN, WIRE1_SDA_PIN);", "")


def dedicated_spi(source):
    """UNO R4 WiFi forces MODE_SPI on P410/P411/P102 (D12/D11/D13)."""
    # Retain the core's SPI pin setup, clock, mode, transfer and close code.
    # The fixed pin map makes the vector-based pin search unnecessary.
    begin = source.index("  /* Getting configuration from table. */")
    end = source.index("    if(channel >= SPI_MAX_SPI_CHANNELS)", begin)
    source = source[:begin] + """  static_assert(PIN_SPI_MISO == 12 && PIN_SPI_MOSI == 11 &&
                PIN_SPI_SCK == 13 && FORCE_SPI_MODE == MODE_SPI,
                "unexpected UNO R4 WiFi SPI pin map");
  if (miso_pin != PIN_SPI_MISO || mosi_pin != PIN_SPI_MOSI ||
      sck_pin != PIN_SPI_SCK || periph_mode != MODE_SPI)
    return std::make_tuple(false, channel, is_sci);
  ioport_peripheral_t ioport_miso, ioport_mosi, ioport_sck;
  {
""" + source[end:]
    source = source.replace("  init_ok &= cfg_pins_ok;",
                            "  if (!cfg_pins_ok || cfg_is_sci) return;")
    source = source.replace("if (_is_sci)", "if (false)")
    # In 1.6.0 only SCI calls these hooks. Dedicated SPI uses configSpi
    # and direct register transfers, including after a settings change.
    return source.replace("    _open               = R_SPI_Open;", "").replace(
        "    _write_then_read    = R_SPI_WriteRead;", "")


def install(core):
    """Allow official and compact builds to share the same private toolchain."""
    if core.name != "1.6.0":
        raise RuntimeError("R4 compact profile requires Renesas UNO 1.6.0")
    pending = {}
    for filename, digest in SOURCES.items():
        path = core / filename
        current = path.read_bytes()
        original = current
        if current.startswith(START) and current.endswith(END):
            original = current.split(ORIGINAL, 1)[-1][:-len(END)]
        if hashlib.sha256(original).hexdigest() != digest:
            raise RuntimeError(f"Unexpected Arduino source: {path}. Use an unmodified 1.6.0 package.")
        if filename.startswith("variants/"):
            continue
        if filename.endswith("/storage_retarget.cpp"):
            # The 1.6.0 header declares these in mbed, while the actual weak
            # definitions and their callers are at global scope.
            variant = b"int minimal_console_putc(int);\nint minimal_console_getc();\n" + original
        elif filename.endswith("/storage_common.h"):
            # UnoOS uses DataFlashBlockDevice directly. Keep its operations,
            # suppress only the Storage library's diagnostic formatting buffer.
            variant = original.replace(b"#define STORAGE_DEBUG", b"/* no Storage debug tracing */")
        elif filename.endswith("/SPI.cpp"):
            variant = dedicated_spi(original.decode()).encode()
        elif filename.endswith("/Wire.cpp"):
            variant = controller_only(original.decode()).encode()
        elif filename.endswith("/WiFi.cpp"):
            # Direct Wi-Fi uses the modem, never the WiFiS3 singleton.
            variant = original.replace(b"CWifi WiFi;", b"")
        else:
            # NO_USB uses Serial through the ESP bridge. Keep all three UARTs.
            variant = b""
        updated = START + variant + ORIGINAL + original + END
        if current != updated:
            pending[path] = updated
    for path, data in pending.items():
        temp = path.with_suffix(".uno-tmp")
        temp.write_bytes(data)
        temp.replace(path)
