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
