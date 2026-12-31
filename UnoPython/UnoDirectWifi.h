#pragma once
#include <stdint.h>
#include <stddef.h>

// The Uno R4 connectivity firmware owns the actual TCP/IP and TLS stacks.
// This interface avoids linking WiFiClient/WiFiServer/WiFiUDP wrappers and
// their duplicate receive buffers. The official modem transport is retained.
enum class RadioCmd:uint8_t {
  SetMode, GetMode, Status, Station, AccessPoint, Disconnect, Reset,
  LocalIP, Subnet, Gateway, DNS, APIP,
  TCPNew, TCPConnect, TCPAvailable, TCPRead, TCPSend, TCPConnected, TCPClose,
  TLSNew, TLSRoot, TLSConnect, TLSAvailable, TLSRead, TLSSend, TLSConnected, TLSClose,
  Listen, Accept, EndServer, RemoteIP, RemotePort,
  UDPNew, UDPDestination, UDPWrite, UDPEnd, UDPParse, UDPRead, UDPIP, UDPPort, UDPFlush, UDPStop
};

struct UnoRadioPort {
  // Return false on transport/command error, without exposing a partial result.
  // The binary flag disables trimming in the underlying modem transport.
  virtual bool request(RadioCmd,const char* args,uint8_t* out,size_t cap,size_t& received,bool binary=false)=0;
  virtual bool send(RadioCmd,const char* args,const uint8_t* data,size_t n)=0;
  virtual uint32_t ticks()=0;
  virtual void pause()=0;
  virtual ~UnoRadioPort() {}
};

class UnoDirectWifi {
  enum Kind:uint8_t {Free,TCP,TLS,Server,UDP};
  struct Socket {int16_t handle=-1;Kind kind=Free;};
  Socket slots[4];
  UnoRadioPort& io;
  bool valid(int i)const{return i>=0&&i<4;}
  bool free(int i)const{return valid(i)&&slots[i].kind==Free;}
  bool has(Kind k)const;
  bool ack(RadioCmd,const char* args="");
  bool integer(RadioCmd,const char*,int&);
  bool ip(RadioCmd,const char*,uint8_t[4]);
  bool allocate(int,Kind,RadioCmd,const char*);
  int status();
  static bool field(const char*,size_t,bool empty=false);
  static bool format(char*,size_t,const char*,...);
  static bool handleArg(char*,size_t,int);
  bool endpoint(RadioCmd,RadioCmd,int,uint8_t[4],uint16_t&);
  void invalidate();
public:
  explicit UnoDirectWifi(UnoRadioPort& port):io(port){}
  bool wifiBegin(const char*,const char*); // does not wait for the network
  bool wifiConnect(const char*,const char*);
  bool wifiStartAP(const char*,const char*);
  void wifiDisconnect();
  void wifiStopAP();
  bool wifiConnected(){return status()==3;}
  bool wifiAPRunning(){int s=status();return s==7||s==8;}
  bool wifiAPHasClient(){return status()==8;}
  void wifiConfig(uint8_t out[4][4]);
  bool netConnect(int,const char*,uint16_t,bool tls=false);
  bool netListen(int,uint16_t);
  int netAccept(int,int,uint8_t[4],uint16_t&);
  bool netBindUDP(int,uint16_t);
  int netSend(int,const uint8_t*,size_t);
  int netRead(int,uint8_t*,size_t);
  int netSendTo(int,const char*,uint16_t,const uint8_t*,size_t);
  int netRecvFrom(int,uint8_t*,size_t,uint8_t[4],uint16_t&);
  void netClose(int);
};
