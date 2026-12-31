#pragma once
// LED matrix, sound, NeoPixel and simple sensors of the UNO R4 WiFi.
// Timers: the servo and sound take the two free GPT channels, the matrix AGT1.
// The PWM pins keep theirs. Timer objects are made once, when a program first needs them.
#include <Arduino.h>
#if defined(ARDUINO_ARCH_RENESAS)
#include <FspTimer.h>
#include <Arduino_LED_Matrix.h> // turnLed(): the wiring of the 96 LEDs

namespace parts {
static volatile uint16_t rows[8];
static void lightNext(timer_callback_args_t*) {
  static uint8_t led=0;
  turnLed(led,rows[led/12]>>(led%12)&1);
  if(++led==96)led=0;
}
static bool startTimer(FspTimer& timer,uint8_t type,int8_t channel,float hz,GPTimerCbk_f run) {
  return channel>=0&&timer.begin(TIMER_MODE_PERIODIC,type,(uint8_t)channel,hz,50.0f,run)&&timer.setup_overflow_irq()&&timer.open()&&timer.start();
}
static bool matrix(const uint16_t picture[8]) {
  static FspTimer* timer;static bool ready;
  for(int i=0;i<8;i++)rows[i]=picture[i];
  if(!timer){timer=new FspTimer;ready=startTimer(*timer,AGT_TIMER,1,10000,lightNext);}
  return ready;
}

static volatile uint8_t tonePin,toneLevel;
static void toneEdge(timer_callback_args_t*) {toneLevel=!toneLevel;digitalWrite(tonePin,toneLevel?HIGH:LOW);}
static bool tone(int pin,int hz) {
  static FspTimer* timer;static bool ready;
  if(ready)timer->stop();
  if(!hz){digitalWrite(pin,LOW);return true;}
  pinMode(pin,OUTPUT);tonePin=(uint8_t)pin;toneLevel=0;
  if(ready)return timer->set_frequency(hz*2.0f); // also starts it
  if(!timer)timer=new FspTimer;
  uint8_t type=0;int8_t channel=FspTimer::get_available_timer(type);
  return ready=startTimer(*timer,type,channel,hz*2.0f,toneEdge);
}

// One bit is a 1.25 us cell at 48 MHz: high for 0.25 to 0.45 us (0) or 0.75 to 0.9 us (1).
static void __attribute__((noinline,optimize("O2"))) sendBits(volatile uint32_t* setReset,uint32_t mask,const uint8_t* p,size_t n) {
  uint32_t start=DWT->CYCCNT;
  for(;n;n--,p++)for(uint32_t bit=0x80;bit;bit>>=1){
    const uint32_t high=*p&bit?36:12;
    while(DWT->CYCCNT-start<60){}
    start=DWT->CYCCNT;*setReset=mask;
    while(DWT->CYCCNT-start<high){}
    *setReset=mask<<16;
  }
}
static bool strip(int pin,const uint8_t* p,size_t n) {
  pinMode(pin,OUTPUT);digitalWrite(pin,LOW);
  CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
  // The ports lie at equal distances; the upper half of PCNTR3 resets pins.
  auto port=(R_PORT0_Type*)(R_PORT0_BASE+digitalPinToPort(pin)*(R_PORT1_BASE-R_PORT0_BASE));
  delayMicroseconds(300); // ends an earlier transfer
  noInterrupts(); // at most 4.5 ms, for 150 LEDs
  sendBits(&port->PCNTR3,digitalPinToBitMask(pin),p,n);
  interrupts();
  return true;
}
}
#else
// Other boards and the tests on a PC have none of these parts.
namespace parts {
static inline bool matrix(const uint16_t*){return false;}
static inline bool tone(int,int){return false;}
static inline bool strip(int,const uint8_t*,size_t){return false;}
}
#endif

namespace parts {
// Wait until the pin has this level; microseconds waited, or -1.
static int32_t waitFor(int pin,int level,uint32_t limit) {
  const uint32_t start=micros();
  while(digitalRead(pin)!=level)if((uint32_t)(micros()-start)>limit)return -1;
  return (int32_t)(micros()-start);
}
// DHT11 and DHT22: forty bits; a long high phase is a one.
static bool dht(int pin,uint8_t out[5]) {
  pinMode(pin,OUTPUT);digitalWrite(pin,LOW);delay(20);
  pinMode(pin,INPUT_PULLUP);
  if(waitFor(pin,LOW,200)<0||waitFor(pin,HIGH,200)<0||waitFor(pin,LOW,200)<0)return false;
  for(int i=0;i<40;i++){
    if(waitFor(pin,HIGH,200)<0)return false;
    int32_t us=waitFor(pin,LOW,200);
    if(us<0)return false;
    out[i/8]=(uint8_t)(out[i/8]<<1|(us>48));
  }
  return true;
}
// HC-SR04: a pulse on trigger, then echo is high for as long as the sound travels.
static int32_t echo(int trigger,int pin) {
  pinMode(trigger,OUTPUT);digitalWrite(trigger,LOW);pinMode(pin,INPUT);
  if(waitFor(pin,LOW,60000)<0)return 0; // still busy with a missed echo
  delayMicroseconds(4);digitalWrite(trigger,HIGH);delayMicroseconds(10);digitalWrite(trigger,LOW);
  if(waitFor(pin,HIGH,10000)<0)return 0;
  int32_t us=waitFor(pin,LOW,25000);
  return us<0?0:us;
}
}
