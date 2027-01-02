#pragma once
// 0: standard Wi-Fi firmware; 1: BLE firmware; 2: experimental combined build.
// Use -DUNOPYTHON_RADIO=1 (or change the default here in Arduino IDE).
#ifndef UNOPYTHON_RADIO
#define UNOPYTHON_RADIO 0
#endif
#if UNOPYTHON_RADIO < 0 || UNOPYTHON_RADIO > 2
#error "UNOPYTHON_RADIO must be 0, 1 or 2"
#endif
#define UNO_WIFI (UNOPYTHON_RADIO != 1)
#define UNO_BLE  (UNOPYTHON_RADIO != 0)

// Compact build uses an approximate decimal reader and hardware-friendly single
// precision for trig/fractional powers. Integer arithmetic stays exact.
#ifndef UNOPYTHON_SMALL_MATH
#define UNOPYTHON_SMALL_MATH 0
#endif

// Experimental direct connectivity-firmware command adapter. The conservative
// Arduino WiFiS3-object backend remains available for real-hardware comparison.
#ifndef UNOPYTHON_DIRECT_WIFI
#define UNOPYTHON_DIRECT_WIFI 0
#endif
#ifndef UNOPYTHON_DIRECT_BLE
#define UNOPYTHON_DIRECT_BLE 0
#endif

// Experimental loop condition and body bytecode. Keep the shipping interpreter unchanged
// until flash, stack headroom and timings have been checked on the UNO R4.
#ifndef UNOPYTHON_WHILE_BYTECODE
#define UNOPYTHON_WHILE_BYTECODE 0
#endif
