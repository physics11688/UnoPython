#pragma once
// UNO R4 WiFi hardware for the VM. Shared by this sketch and other firmware that
// embeds UnoVM; include it from exactly one source file. The sketch must call
// analogReadResolution(14) and analogWriteResolution(8) in setup().
#include <Arduino.h>
#include "UnoConfig.h"
#if UNO_WIFI && UNOPYTHON_DIRECT_WIFI
#include "UnoArduinoRadio.h"
#elif UNO_WIFI
#include <WiFiS3.h>
#include <WiFiSSLClient.h>
#endif
#if UNO_BLE && UNOPYTHON_DIRECT_BLE
#include "UnoArduinoHci.h"
#elif UNO_BLE
#include <ArduinoBLE.h>
#endif
#include <Wire.h>
#include <SPI.h>
#include <Servo.h>
#include <string.h>
#include "UnoVM.h"
#include "UnoBoardParts.h"

extern "C" void* _sbrk(int);

static volatile bool irqPending[2]={false,false};
static void irq2(){irqPending[0]=true;}
static void irq3(){irqPending[1]=true;}
class BoardIO : public UnoIO {
#if UNO_WIFI && UNOPYTHON_DIRECT_WIFI
protected:
  UnoArduinoRadio radioPort; // the embedding firmware may run sockets of its own on it
private:
  UnoDirectWifi radio{radioPort};
#elif UNO_WIFI
  WiFiClient clients[4];
  WiFiSSLClient tls;
  int tlsSlot=-1;
#endif
#if UNO_BLE && UNOPYTHON_DIRECT_BLE
  UnoArduinoHci hciPort;
  UnoMiniBle miniBle{hciPort};
  uint32_t bleLastPoll=0;
  bool bleOn=false;
  void pollRadio(){if(bleOn&&(uint32_t)(millis()-bleLastPoll)>=5){miniBle.poll();bleLastPoll=millis();}}
#elif UNO_BLE
  BLEService bleService{"6E400001-B5A3-F393-E0A9-E50E24DCCA9E"};
  BLECharacteristic bleRx{"6E400002-B5A3-F393-E0A9-E50E24DCCA9E", BLEWrite|BLEWriteWithoutResponse,20};
  BLECharacteristic bleTx{"6E400003-B5A3-F393-E0A9-E50E24DCCA9E", BLERead|BLENotify,20};
  uint32_t bleLastPoll=0;
  bool bleOn=false;
  void pollRadio(){if(bleOn&&(uint32_t)(millis()-bleLastPoll)>=5){BLE.poll();bleLastPoll=millis();}}
#endif
  Servo servoChannels[4];
  bool wireReady=false,spiReady=false,uartReady=false;
  uint32_t spiRate=1000000;uint8_t spiMode=SPI_MODE0;
 #if UNO_WIFI && !UNOPYTHON_DIRECT_WIFI
  WiFiClient& client(int slot){return slot==tlsSlot?static_cast<WiFiClient&>(tls):clients[slot];}
  WiFiServer server;
  WiFiUDP udp;
  int listener=-1,udpSlot=-1;
#endif
public:
  bool stopped=false;
  uint32_t lowestGap=UINT32_MAX;
  // The heap grows up towards the stack and nothing traps an overlap on this board.
#if UNOPYTHON_DEMAND
  bool canReserve(size_t bytes) override {
    // Leave space for allocator bookkeeping and the VM nesting guard.
    const uintptr_t sp=(uintptr_t)__builtin_frame_address(0), heap=(uintptr_t)_sbrk(0);
    return sp>heap && sp-heap>=UnoVM::STACK_RESERVE+bytes+256;
  }
#endif
  bool stackLow() override {
    const uintptr_t sp=(uintptr_t)__builtin_frame_address(0),heap=(uintptr_t)_sbrk(0);
    const uintptr_t gap=sp>heap?sp-heap:0;
    if(gap<lowestGap)lowestGap=(uint32_t)gap;
    return gap<UnoVM::STACK_RESERVE;
  }
  uint32_t minStackGap() const override{return lowestGap;}
  // A Ctrl+C stops the run it was typed in, never the following ones.
  void beginRun() override {stopped=false;lowestGap=UINT32_MAX;}
  void radioTick(){
#if UNO_BLE
    pollRadio();
#endif
  }
  void text(const char* s) override {Serial.print(s);}
  void number(double v,bool floating) override {if(floating)Serial.print(v,6);else Serial.print((long)v);}
  bool interrupted() override {
#if UNO_BLE
    pollRadio();
#endif
    while(Serial.available()){if(Serial.read()==3)stopped=true;}return stopped;}
  void pause(uint32_t ms) override {uint32_t start=millis();while((uint32_t)(millis()-start)<ms&&!interrupted())delay(1);}
  uint32_t ticks() override {return millis();}
  void mode(int p,int m) override {pinMode(p,m==1?OUTPUT:m==2?INPUT_PULLUP:INPUT);}
  int read(int p) override {return digitalRead(p);}
  void write(int p,int v) override {digitalWrite(p,v?HIGH:LOW);}
  int adc(int p) override {return (int)(((uint32_t)analogRead(p)*65535UL+8191)/16383);}
  void pwm(int p,int d) override {analogWrite(p,d);}
  void dac(int p,int d) override {analogWriteResolution(12);analogWrite(p,d);analogWriteResolution(8);}
  bool servoAttach(int slot,int pin,int lo,int hi) override {
    // Renesas Servo returns 1 on success, 0 on failure (unlike AVR).
    uint8_t result=servoChannels[slot].attach(pin,lo,hi);
    if(result==0||result==255||!servoChannels[slot].attached()){
      if(servoChannels[slot].attached()){servoChannels[slot].detach();pinMode(pin,OUTPUT);digitalWrite(pin,LOW);}return false;
    }
    servoChannels[slot].writeMicroseconds(1500);return true;
  }
  void servoPulse(int slot,int us) override {servoChannels[slot].writeMicroseconds(us);}
  void servoDetach(int slot,int pin) override {servoChannels[slot].detach();pinMode(pin,OUTPUT);digitalWrite(pin,LOW);}
  bool radioBusy() const {
#if UNO_BLE
    return bleOn;
#else
    return false;
#endif
  }
#if UNO_BLE && UNOPYTHON_DIRECT_BLE
  bool bleSupported() const override {return true;}
  bool bleBegin() override {if(!miniBle.begin())return false;bleOn=true;bleLastPoll=millis();return true;}
  void bleEnd() override {if(bleOn){miniBle.end();bleOn=false;}}
  bool bleAdvertise(const char* name) override {return miniBle.advertise(name);}
  void bleStopAdvertising() override {miniBle.stopAdvertising();}
  bool bleConnected() override {miniBle.poll();return miniBle.connected();}
  void blePoll() override {if(bleOn)miniBle.poll();}
  int bleRead(uint8_t* p,size_t n) override {return miniBle.read(p,n);}
  bool bleWrite(const uint8_t* p,size_t n) override {return miniBle.write(p,n);}
#elif UNO_BLE
  bool bleSupported() const override {return true;}
  bool bleBegin() override {
    if(!BLE.begin())return false;
    // BLE.end() empties the service, so fill it on every start.
    bleService.addCharacteristic(bleRx);bleService.addCharacteristic(bleTx);
    BLE.addService(bleService);BLE.setAdvertisedService(bleService);
    bleOn=true;bleLastPoll=millis();return true;
  }
  void bleEnd() override {if(bleOn){BLE.stopAdvertise();BLE.disconnect();BLE.end();bleOn=false;}}
  bool bleAdvertise(const char* name) override {BLE.setLocalName(name);return BLE.advertise()==1;}
  void bleStopAdvertising() override {BLE.stopAdvertise();}
  bool bleConnected() override {return BLE.connected();}
  void blePoll() override {if(bleOn)BLE.poll();}
  int bleRead(uint8_t* p,size_t n) override {BLE.poll();if(!bleRx.written())return 0;return bleRx.readValue(p,(int)n);}
  bool bleWrite(const uint8_t* p,size_t n) override {return bleTx.writeValue(p,(int)n)!=0;}
#endif
#if UNO_WIFI && UNOPYTHON_DIRECT_WIFI
  bool wifiStartAP(const char* s,const char* p) override {return !radioBusy()&&radio.wifiStartAP(s,p);}
  void wifiStopAP() override {if(!radioBusy())radio.wifiStopAP();}
  bool wifiAPRunning() override {return !radioBusy()&&radio.wifiAPRunning();}
  bool wifiAPHasClient() override {return !radioBusy()&&radio.wifiAPHasClient();}
  bool wifiConnect(const char* s,const char* p) override {return !radioBusy()&&radio.wifiConnect(s,p);}
  void wifiDisconnect() override {if(!radioBusy())radio.wifiDisconnect();}
  bool wifiConnected() override {return !radioBusy()&&radio.wifiConnected();}
  void wifiConfig(uint8_t out[4][4]) override {if(radioBusy())memset(out,0,16);else radio.wifiConfig(out);}
  bool tlsConnect(int slot,const char* host,uint16_t port) override {return !radioBusy()&&radio.netConnect(slot,host,port,true);}
#elif UNO_WIFI
  bool wifiStartAP(const char* s,const char* p) override {if(radioBusy())return false;WiFi.setTimeout(10000);int r=WiFi.beginAP(s,p);return r==WL_AP_LISTENING||r==WL_AP_CONNECTED;}
  void wifiStopAP() override {WiFi.end();}
  bool wifiAPRunning() override {if(radioBusy())return false;int s=WiFi.status();return s==WL_AP_LISTENING||s==WL_AP_CONNECTED;}
  bool wifiAPHasClient() override {if(radioBusy())return false;return WiFi.status()==WL_AP_CONNECTED;}
  bool wifiConnect(const char* s,const char* p) override {if(radioBusy())return false;WiFi.setTimeout(10000);int status=*p?WiFi.begin(s,p):WiFi.begin(s);return status==WL_CONNECTED;}
  void wifiDisconnect() override {WiFi.disconnect();}
  bool wifiConnected() override {if(radioBusy())return false;return WiFi.status()==WL_CONNECTED;}
  void wifiConfig(uint8_t out[4][4]) override {IPAddress ips[]={WiFi.localIP(),WiFi.subnetMask(),WiFi.gatewayIP(),WiFi.dnsIP()};for(int i=0;i<4;i++)for(int j=0;j<4;j++)out[i][j]=ips[i][j];}
  bool tlsConnect(int slot,const char* host,uint16_t port) override {if(tlsSlot!=-1)return false;tlsSlot=slot;tls.setCACert(nullptr);tls.setConnectionTimeout(5000);return tls.connect(host,port)==1;}
#else
  bool wifiConnect(const char*,const char*) override {return false;}
  void wifiDisconnect() override {}
  bool wifiConnected() override {return false;}
  void wifiConfig(uint8_t out[4][4]) override {memset(out,0,16);}
#endif
  bool matrix(const uint16_t rows[8]) override {return parts::matrix(rows);}
  bool tone(int pin,int hz) override {return parts::tone(pin,hz);}
  bool strip(int pin,const uint8_t* p,size_t n) override {return parts::strip(pin,p,n);}
  bool dht(int pin,uint8_t out[5]) override {return parts::dht(pin,out);}
  int32_t echo(int trigger,int pin) override {return parts::echo(trigger,pin);}
  bool busBegin(int bus,uint32_t rate,int polarity,int phase) override {
    if(bus==1){if(!wireReady)Wire.begin();wireReady=true;Wire.setClock(rate);return true;}
    if(bus==2){if(!spiReady)SPI.begin();spiReady=true;spiRate=rate;const uint8_t modes[]={SPI_MODE0,SPI_MODE1,SPI_MODE2,SPI_MODE3};spiMode=modes[2*polarity+phase];return true;}
    if(bus==3){if(uartReady)Serial1.end();Serial1.begin(rate);uartReady=true;return true;}return false;}
  int i2cProbe(int addr) override {if(!wireReady)return -1;Wire.beginTransmission((uint8_t)addr);int r=Wire.endTransmission(true);return r==0?1:r==2?0:-1;}
  int i2cWrite(int addr,const uint8_t* p,size_t n,bool stop) override {if(!wireReady)return -1;Wire.beginTransmission((uint8_t)addr);size_t w=Wire.write(p,n);int r=Wire.endTransmission(stop);return r==0&&w==n?(int)w:-1;}
  int i2cRead(int addr,uint8_t* p,size_t n) override {if(!wireReady)return -1;size_t r=Wire.requestFrom((uint8_t)addr,(uint8_t)n);size_t i=0;while(i<r&&i<n&&Wire.available()){int c=Wire.read();if(c<0)break;p[i++]=(uint8_t)c;}return (int)i;}
  int spiTransfer(const uint8_t* p,uint8_t* q,size_t n) override {if(!spiReady)return -1;SPI.beginTransaction(SPISettings(spiRate,MSBFIRST,spiMode));for(size_t i=0;i<n;i++){uint8_t b=SPI.transfer(p[i]);if(q)q[i]=b;}SPI.endTransaction();return (int)n;}
  int uartRead(uint8_t* p,size_t n) override {if(!uartReady)return -1;size_t i=0;while(i<n&&Serial1.available()){int c=Serial1.read();if(c<0)break;p[i++]=(uint8_t)c;}return (int)i;}
  int uartWrite(const uint8_t* p,size_t n) override {return uartReady?(int)Serial1.write(p,n):-1;}
  int uartAny() override {return uartReady?Serial1.available():-1;}
  bool irqAttach(int pin,int mode) override {if(pin!=2&&pin!=3)return false;detachInterrupt(digitalPinToInterrupt(pin));noInterrupts();irqPending[pin-2]=false;interrupts();attachInterrupt(digitalPinToInterrupt(pin),pin==2?irq2:irq3,mode==1?RISING:mode==2?FALLING:CHANGE);return true;}
  void irqDetach(int pin) override {if(pin!=2&&pin!=3)return;detachInterrupt(digitalPinToInterrupt(pin));noInterrupts();irqPending[pin-2]=false;interrupts();}
  bool irqTake(int pin) override {noInterrupts();bool b=irqPending[pin-2];irqPending[pin-2]=false;interrupts();return b;}
#if UNO_WIFI && UNOPYTHON_DIRECT_WIFI
  bool netConnect(int slot,const char* host,uint16_t port) override {return !radioBusy()&&radio.netConnect(slot,host,port);}
  bool netListen(int slot,uint16_t port) override {return !radioBusy()&&radio.netListen(slot,port);}
  int netAccept(int l,int c,uint8_t ip[4],uint16_t& port) override {return radioBusy()?-1:radio.netAccept(l,c,ip,port);}
  bool netBindUDP(int slot,uint16_t port) override {return !radioBusy()&&radio.netBindUDP(slot,port);}
  int netSend(int slot,const uint8_t* p,size_t n) override {return radioBusy()?-1:radio.netSend(slot,p,n);}
  int netRead(int slot,uint8_t* p,size_t n) override {return radioBusy()?-1:radio.netRead(slot,p,n);}
  int netSendTo(int slot,const char* host,uint16_t port,const uint8_t* p,size_t n) override {return radioBusy()?-1:radio.netSendTo(slot,host,port,p,n);}
  int netRecvFrom(int slot,uint8_t* p,size_t n,uint8_t ip[4],uint16_t& port) override {return radioBusy()?-1:radio.netRecvFrom(slot,p,n,ip,port);}
  void netClose(int slot) override {if(!radioBusy())radio.netClose(slot);}
#elif UNO_WIFI
  bool netConnect(int slot,const char* host,uint16_t port) override {clients[slot].setConnectionTimeout(5000);return clients[slot].connect(host,port)==1;}
  bool netListen(int slot,uint16_t port) override {if(listener!=-1)return false;server.begin(port);if(!server)return false;listener=slot;return true;}
  int netAccept(int l,int c,uint8_t ip[4],uint16_t& port) override {if(l!=listener)return -1;WiFiClient incoming=server.accept();if(!incoming)return -2;clients[c]=incoming;IPAddress a=clients[c].remoteIP();for(int i=0;i<4;i++)ip[i]=a[i];port=clients[c].remotePort();return 1;}
  bool netBindUDP(int slot,uint16_t port) override {if(udpSlot!=-1)return false;if(!udp.begin(port))return false;udpSlot=slot;return true;}
  int netSend(int slot,const uint8_t* p,size_t n) override {return client(slot).write(p,n);}
  int netRead(int slot,uint8_t* p,size_t n) override {WiFiClient& c=client(slot);int a=c.available();if(a>0){if(n>(size_t)a)n=a;int r=c.read(p,n);return r>0?r:r<0?-1:-2;}return c.connected()?-2:0;}
  int netSendTo(int slot,const char* host,uint16_t port,const uint8_t* p,size_t n) override {if(slot!=udpSlot||!udp.beginPacket(host,port))return -1;size_t w=udp.write(p,n);int ok=udp.endPacket();return ok&&w==n?(int)w:-1;}
  int netRecvFrom(int slot,uint8_t* p,size_t n,uint8_t ip[4],uint16_t& port) override {if(slot!=udpSlot)return -1;int size=udp.parsePacket();if(size<=0)return -2;IPAddress a=udp.remoteIP();for(int i=0;i<4;i++)ip[i]=a[i];port=udp.remotePort();size_t want=(size_t)size<n?(size_t)size:n;int r=udp.read(p,want);udp.flush();return r;}
  void netClose(int slot) override {if(slot==tlsSlot){tls.stop();tlsSlot=-1;}else if(slot==listener){server.end();listener=-1;}else if(slot==udpSlot){udp.stop();udpSlot=-1;}else if(clients[slot])clients[slot].stop();}
#endif

};
