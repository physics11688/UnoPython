#pragma once
#include <stdint.h>
#include <stddef.h>

// Fixed, unencrypted GATT UART peripheral. ATT MTU stays 23, payload <=20.
// No arbitrary GATT objects, central role, bonding or dynamic allocation.
class UnoMiniGatt {
  char name[13]="UnoPython";
  uint8_t rx[20]={},tx[20]={};uint8_t rxLen=0,txLen=0;
  bool rxPending=false,notify=false;
  static uint16_t type(uint16_t);
  static uint16_t endGroup(uint16_t);
  static const uint8_t* uuid(uint16_t);
  static uint8_t uuidSize(uint16_t);
  static bool sameType(uint16_t,const uint8_t*,size_t);
  uint8_t value(uint16_t,uint8_t*) const;
  static uint8_t error(uint8_t,uint16_t,uint8_t,uint8_t*);
public:
  static const uint8_t serviceUUID[16],rxUUID[16],txUUID[16];
  void reset();
  bool setName(const char*);
  bool subscribed()const{return notify;}
  uint8_t read(uint8_t*,size_t);
  bool setTx(const uint8_t*,size_t);
  uint8_t process(const uint8_t* p,size_t n,uint8_t out[23]);
};
