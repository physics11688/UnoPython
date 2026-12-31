#pragma once
#include "UnoDirectWifi.h"
#include "UnoConfig.h"
#if defined(ARDUINO) && UNO_WIFI && UNOPYTHON_DIRECT_WIFI
#include <Arduino.h>
#include <Modem.h>
#include <WiFiTypes.h>
#include <string.h>
#include <stdio.h>

// The command definitions and byte framing are supplied by the pinned Arduino
// Renesas core. No ESP32 firmware replacement or new serial protocol is needed.
class UnoArduinoRadio : public UnoRadioPort {
  struct WireCmd {const char* prompt;const char* prefix;bool args;};
  static WireCmd spec(RadioCmd);
public:
  bool request(RadioCmd,const char*,uint8_t*,size_t,size_t&,bool=false) override;
  bool send(RadioCmd,const char*,const uint8_t*,size_t) override;
  uint32_t ticks() override {return millis();}
  void pause() override {delay(1);}
};
#endif
