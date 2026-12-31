#include "UnoDirectWifi.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <limits.h>

bool UnoDirectWifi::format(char* out,size_t cap,const char* fmt,...){
  va_list ap;va_start(ap,fmt);int n=vsnprintf(out,cap,fmt,ap);va_end(ap);
  return n>=0&&(size_t)n<cap;
}
bool UnoDirectWifi::handleArg(char* out,size_t cap,int h){return format(out,cap,"%d",h);}
bool UnoDirectWifi::field(const char* p,size_t max,bool empty){
  if(!p)return false;
  size_t n=0;for(;*p;p++,n++){unsigned char c=*p;if(c<32||c==127||c==','||n==max)return false;}
  return empty||n!=0;
}
bool UnoDirectWifi::has(Kind k)const{for(const auto& s:slots)if(s.kind==k)return true;return false;}
bool UnoDirectWifi::ack(RadioCmd cmd,const char* args){
  size_t n=0;return io.request(cmd,args,nullptr,0,n);
}
// Parse decimal responses strictly; modem error replies must not become socket 0.
bool UnoDirectWifi::integer(RadioCmd cmd,const char* args,int& out){
  uint8_t b[16];size_t n=0;
  if(!io.request(cmd,args,b,sizeof b,n)||!n||n>sizeof b)return false;
  size_t i=0;bool neg=b[0]=='-';if(neg)i++;
  if(i==n)return false;
  unsigned v=0;for(;i<n;i++){unsigned d=(unsigned)(b[i]-'0');if(d>9||v>(unsigned)(INT_MAX-d)/10)return false;v=v*10+d;}
  out=neg?-(int)v:(int)v;return true;
}
bool UnoDirectWifi::ip(RadioCmd cmd,const char* args,uint8_t out[4]){
  uint8_t b[15];size_t n=0,i=0;
  if(!io.request(cmd,args,b,sizeof b,n)||!n||n>sizeof b)return false;
  uint8_t addr[4]={};
  for(int k=0;k<4;k++){
    unsigned v=0,digits=0;
    while(i<n&&b[i]>='0'&&b[i]<='9'){v=v*10+b[i++]-'0';if(++digits>3||v>255)return false;}
    if(!digits)return false;
    addr[k]=(uint8_t)v;
    if(k<3){if(i==n||b[i++]!='.')return false;}else if(i!=n)return false;
  }
  memcpy(out,addr,4);return true;
}
int UnoDirectWifi::status(){int s=-1;return integer(RadioCmd::Status,"",s)?s:-1;}
void UnoDirectWifi::invalidate(){for(auto& s:slots)s=Socket();}
bool UnoDirectWifi::wifiBegin(const char* ssid,const char* pass){
  if(!field(ssid,32)||!field(pass,63,true))return false;
  char a[98];if(!format(a,sizeof a,*pass?"%s,%s":"%s",ssid,pass))return false;
  return ack(RadioCmd::SetMode,"1")&&ack(RadioCmd::Station,a);
}
bool UnoDirectWifi::wifiConnect(const char* ssid,const char* pass){
  if(!wifiBegin(ssid,pass))return false;
  uint32_t start=io.ticks();
  do{if(status()==3)return true;io.pause();}while((uint32_t)(io.ticks()-start)<10000);
  return false;
}
bool UnoDirectWifi::wifiStartAP(const char* ssid,const char* pass){
  if(!field(ssid,32)||!field(pass,63,true))return false;
  char a[100];int r=0;
  if(!format(a,sizeof a,"%s,%s,1",ssid,pass))return false;
  return ack(RadioCmd::SetMode,"2")&&integer(RadioCmd::AccessPoint,a,r)&&r==1;
}
void UnoDirectWifi::wifiDisconnect(){for(int i=0;i<4;i++)netClose(i);ack(RadioCmd::Disconnect);invalidate();}
void UnoDirectWifi::wifiStopAP(){for(int i=0;i<4;i++)netClose(i);ack(RadioCmd::Reset);invalidate();}
void UnoDirectWifi::wifiConfig(uint8_t out[4][4]){
  memset(out,0,16);int mode=0;
  if(integer(RadioCmd::GetMode,"",mode)){
    if(mode==1)ip(RadioCmd::LocalIP,"",out[0]);
    else if(mode==2)ip(RadioCmd::APIP,"",out[0]);
  }
  ip(RadioCmd::Subnet,"",out[1]);ip(RadioCmd::Gateway,"",out[2]);ip(RadioCmd::DNS,"",out[3]);
}
bool UnoDirectWifi::allocate(int i,Kind k,RadioCmd cmd,const char* args){
  int h=-1;
  if(!free(i)||!integer(cmd,args,h)||h<0||h>INT16_MAX)return false;
  for(const auto& s:slots)if(s.kind==k&&s.handle==h)return false;
  slots[i].handle=(int16_t)h;slots[i].kind=k;return true;
}
bool UnoDirectWifi::netConnect(int i,const char* host,uint16_t port,bool tls){
  if(!port||!field(host,127)||!free(i)||(tls&&has(TLS)))return false;
  if(!allocate(i,tls?TLS:TCP,tls?RadioCmd::TLSNew:RadioCmd::TCPNew,""))return false;
  char a[112];int h=slots[i].handle;
  if(tls&&(!handleArg(a,sizeof a,h)||!ack(RadioCmd::TLSRoot,a))){netClose(i);return false;}
  if(!format(a,sizeof a,"%d,%s,%u,%d",h,host,(unsigned)port,5000)||
    !ack(tls?RadioCmd::TLSConnect:RadioCmd::TCPConnect,a)){netClose(i);return false;}
  return true;
}
bool UnoDirectWifi::netListen(int i,uint16_t port){
  char a[8];return port&&!has(Server)&&format(a,sizeof a,"%u",(unsigned)port)&&allocate(i,Server,RadioCmd::Listen,a);
}
bool UnoDirectWifi::endpoint(RadioCmd ipCmd,RadioCmd portCmd,int h,uint8_t out[4],uint16_t& port){
  char a[8];int p=0;if(!handleArg(a,sizeof a,h)||!ip(ipCmd,a,out)||!integer(portCmd,a,p)||p<0||p>65535)return false;
  port=(uint16_t)p;return true;
}
int UnoDirectWifi::netAccept(int listener,int client,uint8_t out[4],uint16_t& port){
  if(!valid(listener)||slots[listener].kind!=Server||!free(client))return -1;
  char a[8];int h=-1;
  if(!handleArg(a,sizeof a,slots[listener].handle))return -1;
  if(!integer(RadioCmd::Accept,a,h)||h<0)return -2;
  if(h>INT16_MAX)return -1;
  for(const auto& s:slots)if(s.kind==TCP&&s.handle==h)return -1;
  slots[client].handle=(int16_t)h;slots[client].kind=TCP;
  if(!endpoint(RadioCmd::RemoteIP,RadioCmd::RemotePort,h,out,port)){memset(out,0,4);port=0;}
  return 1;
}
bool UnoDirectWifi::netBindUDP(int i,uint16_t port){
  char a[8];return !has(UDP)&&format(a,sizeof a,"%u",(unsigned)port)&&allocate(i,UDP,RadioCmd::UDPNew,a);
}
int UnoDirectWifi::netSend(int i,const uint8_t* p,size_t n){
  if(!valid(i)||(slots[i].kind!=TCP&&slots[i].kind!=TLS)||(!p&&n))return -1;
  if(!n)return 0;
  if(n>512)n=512;
  char a[20];
  if(!format(a,sizeof a,"%d,%u",slots[i].handle,(unsigned)n))return -1;
  return io.send(slots[i].kind==TLS?RadioCmd::TLSSend:RadioCmd::TCPSend,a,p,n)?(int)n:-1;
}
int UnoDirectWifi::netRead(int i,uint8_t* p,size_t n){
  if(!valid(i)||(slots[i].kind!=TCP&&slots[i].kind!=TLS)||(!p&&n))return -1;
  if(!n)return 0;
  if(n>512)n=512;
  bool tls=slots[i].kind==TLS;int h=slots[i].handle;
  char a[20];
  // A TCP read returns what is there, so asking for the amount first is not
  // needed. For TLS the connectivity firmware must not be asked to read before
  // it reports data: its amount can be negative there.
  // Data may arrive just before a close, hence the second look.
  for(int look=0;;look++){
    size_t want=n,received=0;
    if(tls){
      int available=0;
      if(!handleArg(a,sizeof a,h)||!integer(RadioCmd::TLSAvailable,a,available)||available<0)available=0;
      if(want>(size_t)available)want=(size_t)available;
    }
    if(want){
      if(!format(a,sizeof a,"%d,%u",h,(unsigned)want)||
         !io.request(tls?RadioCmd::TLSRead:RadioCmd::TCPRead,a,p,want,received,true)||received>want)return -1;
      if(received)return (int)received;
      if(tls)return -2; // reported data that is not there yet: not the end
    }
    if(look)return 0;
    int connected=0;
    if(!handleArg(a,sizeof a,h)||!integer(tls?RadioCmd::TLSConnected:RadioCmd::TCPConnected,a,connected))return -1;
    if(connected>0)return -2;
  }
}
int UnoDirectWifi::netSendTo(int i,const char* host,uint16_t port,const uint8_t* p,size_t n){
  if(!valid(i)||slots[i].kind!=UDP||!port||!field(host,127)||n>512||(!p&&n))return -1;
  char a[112];int h=slots[i].handle;
  if(!format(a,sizeof a,"%d,%u,%s",h,(unsigned)port,host)||!ack(RadioCmd::UDPDestination,a)||
    !format(a,sizeof a,"%d,%u",h,(unsigned)n)||!io.send(RadioCmd::UDPWrite,a,p,n)||
    !handleArg(a,sizeof a,h)||!ack(RadioCmd::UDPEnd,a))return -1;
  return (int)n;
}
int UnoDirectWifi::netRecvFrom(int i,uint8_t* p,size_t n,uint8_t out[4],uint16_t& port){
  if(!valid(i)||slots[i].kind!=UDP||!p||!n)return -1;
  char a[20];int h=slots[i].handle,packet=0;
  if(!handleArg(a,sizeof a,h)||!integer(RadioCmd::UDPParse,a,packet))return -1;
  if(packet<=0)return -2;
  bool gotPeer=endpoint(RadioCmd::UDPIP,RadioCmd::UDPPort,h,out,port);
  if(n>512)n=512;
  if(n>(size_t)packet)n=(size_t)packet;
  size_t received=0;
  bool ok=gotPeer&&format(a,sizeof a,"%d,%u",h,(unsigned)n)&&io.request(RadioCmd::UDPRead,a,p,n,received,true)&&received<=n;
  // Discard the rest of an oversized datagram; never mix with the next one.
  bool flushed=handleArg(a,sizeof a,h)&&ack(RadioCmd::UDPFlush,a);
  return ok&&flushed?(int)received:-1;
}
void UnoDirectWifi::netClose(int i){
  if(!valid(i)||slots[i].kind==Free)return;
  Socket s=slots[i];slots[i]=Socket();char a[8];
  if(!handleArg(a,sizeof a,s.handle))return;
  RadioCmd cmd=s.kind==TLS?RadioCmd::TLSClose:s.kind==Server?RadioCmd::EndServer:s.kind==UDP?RadioCmd::UDPStop:RadioCmd::TCPClose;
  ack(cmd,a);
}
