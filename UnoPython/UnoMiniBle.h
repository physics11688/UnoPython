#pragma once
#include "UnoMiniGatt.h"

// H4 over the same stock modem transport used by ArduinoBLE.
struct UnoHciPort {
  virtual bool begin()=0;
  virtual void end()=0;
  virtual bool send(const uint8_t*,size_t)=0;
  virtual int receive(void* context,void(*consume)(void*,const uint8_t*,size_t))=0;
  virtual uint32_t ticks()=0;
  virtual void pause()=0;
  virtual ~UnoHciPort(){}
};
class UnoMiniBle {
  UnoHciPort& io;
  UnoMiniGatt gatt;
  bool on=false,desired=false,restart=false,advertising=false,waiting=false,completed=false,commandOK=false,keyReject=false;
  uint16_t connection=0xffff,opcode=0,skip=0;
  uint8_t credits=0,maxCredits=0;
  uint8_t frame[64]={},used=0,need=0;
  uint8_t l2cap[23]={},l2used=0,l2len=0;uint16_t l2cid=0;
  uint8_t cmdResult[8]={},cmdResultLen=0;
  uint8_t pending[23]={},pendingLen=0;uint16_t pendingCID=0;
  bool command(uint16_t,const uint8_t*,uint8_t);
  static void consume(void*,const uint8_t*,size_t);
  void feed(const uint8_t*,size_t);
  void event(const uint8_t*,uint8_t);
  void acl(const uint8_t*,uint8_t);
  void processL2();
  bool sendACL(uint16_t,const uint8_t*,uint8_t);
  void respond(uint16_t,const uint8_t*,uint8_t);
  void clearConnection();
  bool enable(bool);
  void receive();
public:
  explicit UnoMiniBle(UnoHciPort& p):io(p){}
  bool begin();
  void end();
  bool advertise(const char*);
  void stopAdvertising();
  bool connected()const{return connection!=0xffff;}
  void poll();
  int read(uint8_t* p,size_t n){poll();return gatt.read(p,n);}
  bool write(const uint8_t*,size_t);
};
