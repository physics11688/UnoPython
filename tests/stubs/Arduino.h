#pragma once
#include <stdint.h>
#include <stddef.h>
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define HIGH 1
#define LOW 0
struct FakeSerial { void end(){} size_t write(const uint8_t*,size_t n){return n;} void begin(int){} operator bool()const{return true;} int available(){return 0;} int read(){return -1;} template<typename T> void print(T){} void print(double,int){} template<typename T> void println(T){} };extern FakeSerial Serial;
inline unsigned long millis(){return 0;} inline void delay(unsigned long){} inline void pinMode(int,int){} inline int digitalRead(int){return 0;} inline void digitalWrite(int,int){} inline int analogRead(int){return 0;} inline void analogWrite(int,int){} inline void analogReadResolution(int){} inline void analogWriteResolution(int){}

extern FakeSerial Serial1;
#define RISING 1
#define FALLING 2
#define CHANGE 3
inline int digitalPinToInterrupt(int p){return p;} inline void attachInterrupt(int,void(*)(),int){} inline void detachInterrupt(int){} inline void noInterrupts(){} inline void interrupts(){}
