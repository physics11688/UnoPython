#pragma once
#include <stdint.h>
#define SPI_MODE0 0
#define SPI_MODE1 1
#define SPI_MODE2 2
#define SPI_MODE3 3
#define MSBFIRST 1
struct SPISettings{SPISettings(uint32_t,int,int){}};struct FakeSPI{void begin(){} void beginTransaction(SPISettings){} uint8_t transfer(uint8_t b){return b;} void endTransaction(){}};extern FakeSPI SPI;
