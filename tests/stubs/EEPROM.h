#pragma once
#include <stdint.h>
struct FakeEEPROM { int length(){return 8192;} uint8_t read(int){return 0;} void update(int,uint8_t){} };extern FakeEEPROM EEPROM;
