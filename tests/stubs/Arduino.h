#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <sstream>
#include <iomanip>
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define HIGH 1
#define LOW 0
// Called with the milliseconds to wait and whenever input is polled, so that a
// program can connect the fake board to something live.
inline void (*&fakeBoardHook())(unsigned long){static void (*hook)(unsigned long)=nullptr;return hook;}
// The part of Arduino's Print that prints numbers.
struct Print {
  virtual size_t write(uint8_t)=0;
  void print(long v){for(char c:std::to_string(v))write((uint8_t)c);}
  void print(double v,int digits){std::ostringstream o;o<<std::fixed<<std::setprecision(digits)<<v;for(char c:o.str())write((uint8_t)c);}
};
struct FakeSerial {
  std::string rx, tx;
  void end(){}
  size_t write(const uint8_t* p,size_t n){tx.append((const char*)p,n);return n;}
  void begin(int){}
  void flush(){}
  operator bool()const{return true;}
  int available(){if(fakeBoardHook())fakeBoardHook()(0);return (int)rx.size();}
  int read(){if(rx.empty())return -1;unsigned char c=rx[0];rx.erase(0,1);return c;}
  template<typename T> void print(T v){std::ostringstream o;o<<v;tx+=o.str();}
  void print(double v,int digits){std::ostringstream o;o<<std::fixed<<std::setprecision(digits)<<v;tx+=o.str();}
  template<typename T> void println(T v){print(v);tx+="\r\n";}
};extern FakeSerial Serial;
inline unsigned long& fakeMillis(){static unsigned long t=0;return t;} inline unsigned long millis(){return fakeMillis();} inline void delay(unsigned long n){fakeMillis()+=n;if(fakeBoardHook())fakeBoardHook()(n);} inline void pinMode(int,int){} inline int (*&fakeRead())(int){static int (*hook)(int)=nullptr;return hook;} inline void (*&fakeWrite())(int,int){static void (*hook)(int,int)=nullptr;return hook;}
inline int digitalRead(int p){return fakeRead()?fakeRead()(p):0;} inline void digitalWrite(int p,int v){if(fakeWrite())fakeWrite()(p,v);} inline int& fakeAnalog(){static int v=0;return v;} inline int analogRead(int){return fakeAnalog();} inline void analogWrite(int,int){} inline void analogReadResolution(int){} inline void analogWriteResolution(int){}

extern FakeSerial Serial1;
enum {A0=14,A1,A2,A3,A4,A5};
inline void NVIC_SystemReset(){}
inline unsigned long& fakeMicros(){static unsigned long t=0;return t;} inline unsigned long micros(){return fakeMicros()+=3;} inline void delayMicroseconds(unsigned n){fakeMicros()+=n;}
#define RISING 1
#define FALLING 2
#define CHANGE 3
inline int digitalPinToInterrupt(int p){return p;} inline void attachInterrupt(int,void(*)(),int){} inline void detachInterrupt(int){} inline void noInterrupts(){} inline void interrupts(){}
