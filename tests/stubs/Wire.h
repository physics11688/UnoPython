#pragma once
#include <stdint.h>
#include <stddef.h>
struct FakeWire{void begin(){} void setClock(uint32_t){} void beginTransmission(uint8_t){} size_t write(const uint8_t*,size_t n){return n;} int endTransmission(bool){return 0;} size_t requestFrom(uint8_t,uint8_t n){return n;} int available(){return 1;} int read(){return 0;}};extern FakeWire Wire;
