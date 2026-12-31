#pragma once
#include "UnoConfig.h"
#include "UnoMiniBle.h"
#if defined(ARDUINO) && UNO_BLE && UNOPYTHON_DIRECT_BLE
#include <Arduino.h>
#include <Modem.h>
class UnoArduinoHci : public UnoHciPort {
public:
  bool begin() override;
  void end() override {} // stock HCI AT transport likewise has no end command
  bool send(const uint8_t*,size_t) override;
  int receive(void*,void(*)(void*,const uint8_t*,size_t)) override;
  uint32_t ticks() override{return millis();}
  void pause() override{delay(1);}
};
#endif
