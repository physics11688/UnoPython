#include "../UnoPython/UnoDirectWifi.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <utility>

using C=RadioCmd;
struct Event {
  C cmd;std::string args,data;bool send,binary,ok;
};
struct Port:UnoRadioPort {
  std::deque<Event> expected;uint32_t ms=0;int checks=0;
  void reply(C c,const char* a="",const std::string& s="",bool binary=false,bool ok=true){expected.push_back({c,a,s,false,binary,ok});}
  void sendBytes(C c,const char* a,const std::string& s,bool ok=true){expected.push_back({c,a,s,true,false,ok});}
  Event take(C c,const char* args,bool sending,bool binary){
    if(expected.empty()){fprintf(stderr,"Unexpected command %d '%s'\n",(int)c,args);abort();}
    Event e=expected.front();expected.pop_front();
    if(e.cmd!=c||e.args!=args||e.send!=sending||e.binary!=binary){
      fprintf(stderr,"Expected %d '%s', got %d '%s'\n",(int)e.cmd,e.args.c_str(),(int)c,args);abort();
    }
    ++checks;return e;
  }
  bool request(C c,const char* args,uint8_t* out,size_t cap,size_t& n,bool binary)override{
    Event e=take(c,args,false,binary);n=0;
    if(!e.ok)return false;
    if(!out)return true;
    if(e.data.size()>cap)return false;
    n=e.data.size();if(n)memcpy(out,e.data.data(),n);return true;
  }
  bool send(C c,const char* args,const uint8_t* data,size_t n) override{
    Event e=take(c,args,true,false);assert(n==e.data.size());
    assert(!n||!memcmp(data,e.data.data(),n));return e.ok;
  }
  uint32_t ticks()override{return ms;}
  void pause()override{ms+=100;}
  void done(){assert(expected.empty());}
};
int main(){
  Port p;UnoDirectWifi d(p);uint8_t b[512],ip[4];uint16_t port=0;
  p.reply(C::SetMode,"1");p.reply(C::Station,"school,secret");p.reply(C::Status,"","0");p.reply(C::Status,"","3");
  assert(d.wifiConnect("school","secret"));p.done();
  assert(!d.wifiConnect("bad,ssid","secret"));assert(!d.wifiConnect("school","\r\nRESET"));
  p.reply(C::Status,"","3");assert(d.wifiConnected());
  uint8_t config[4][4];p.reply(C::GetMode,"","1");p.reply(C::LocalIP,"","192.168.1.2");p.reply(C::Subnet,"","255.255.255.0");p.reply(C::Gateway,"","192.168.1.1");p.reply(C::DNS,"","8.8.8.8");
  d.wifiConfig(config);assert(config[0][0]==192&&config[0][3]==2&&config[1][2]==255&&config[3][0]==8);p.done();

  // Socket id zero is valid; TCP reads preserve whitespace, CRLF and NUL.
  p.reply(C::TCPNew,"","0");p.reply(C::TCPConnect,"0,example.org,80,5000");
  assert(d.netConnect(0,"example.org",80));p.done();
  p.reply(C::TCPRead,"0,5","",true);p.reply(C::TCPConnected,"0","1");assert(d.netRead(0,b,5)==-2);
  const std::string bin(" \0\r\nX",5);
  p.reply(C::TCPRead,"0,16",bin,true);assert(d.netRead(0,b,16)==5&&!memcmp(b,bin.data(),5));
  p.sendBytes(C::TCPSend,"0,5",bin);assert(d.netSend(0,b,5)==5);
  p.reply(C::TCPRead,"0,16","",true);p.reply(C::TCPConnected,"0","0");p.reply(C::TCPRead,"0,16","",true);assert(d.netRead(0,b,16)==0);
  // Data that arrived between the read and the close is still delivered.
  p.reply(C::TCPRead,"0,16","",true);p.reply(C::TCPConnected,"0","0");p.reply(C::TCPRead,"0,16",bin,true);assert(d.netRead(0,b,16)==5);
  p.reply(C::TCPClose,"0");d.netClose(0);assert(d.netRead(0,b,5)==-1);p.done();

  // Malformed IDs do not accidentally connect socket zero.
  p.reply(C::TCPNew,"","not a number");assert(!d.netConnect(0,"host",80));p.done();
  p.reply(C::TCPNew,"","12");p.reply(C::TCPConnect,"12,host,80,5000","",false,false);p.reply(C::TCPClose,"12");
  assert(!d.netConnect(0,"host",80));p.done();

  // HTTPS always selects the stock firmware's trusted root bundle; no insecure fallback.
  p.reply(C::TLSNew,"","2");p.reply(C::TLSRoot,"2");p.reply(C::TLSConnect,"2,secure.example,443,5000");
  assert(d.netConnect(1,"secure.example",443,true));assert(!d.netConnect(0,"secure.example",443,true));
  p.sendBytes(C::TLSSend,"2,5",bin);assert(d.netSend(1,b,5)==5);
  p.reply(C::TLSAvailable,"2","2");p.reply(C::TLSRead,"2,2","ok",true);assert(d.netRead(1,b,2)==2&&!memcmp(b,"ok",2));
  p.reply(C::TLSClose,"2");d.netClose(1);
  p.reply(C::TLSNew,"","3");p.reply(C::TLSRoot,"3","",false,false);p.reply(C::TLSClose,"3");assert(!d.netConnect(1,"secure.example",443,true));p.done();

  // AP without an associated station can serve HTTP. The modem may have
  // distinct namespaces for server and client handles.
  p.reply(C::SetMode,"2");p.reply(C::AccessPoint,"UnoClass,password,1","1");assert(d.wifiStartAP("UnoClass","password"));
  p.reply(C::Status,"","7");assert(d.wifiAPRunning());p.reply(C::Status,"","7");assert(!d.wifiAPHasClient());
  p.reply(C::Listen,"80","0");assert(d.netListen(0,80));assert(!d.netListen(1,80));
  p.reply(C::Accept,"0","-1");assert(d.netAccept(0,1,ip,port)==-2);
  p.reply(C::Accept,"0","0");p.reply(C::RemoteIP,"0","192.168.4.2");p.reply(C::RemotePort,"0","50432");
  assert(d.netAccept(0,1,ip,port)==1&&ip[3]==2&&port==50432);
  p.reply(C::TCPRead,"0,20","GET ",true);assert(d.netRead(1,b,20)==4);
  p.reply(C::TCPClose,"0");d.netClose(1);p.reply(C::EndServer,"0");d.netClose(0);p.done();

  // UDP truncated datagrams are flushed, with peer address captured first.
  p.reply(C::UDPNew,"0","5");assert(d.netBindUDP(2,0));assert(!d.netBindUDP(3,1234));
  p.reply(C::UDPDestination,"5,999,192.168.4.2");p.sendBytes(C::UDPWrite,"5,5",bin);p.reply(C::UDPEnd,"5");
  assert(d.netSendTo(2,"192.168.4.2",999,(const uint8_t*)bin.data(),bin.size())==5);
  p.reply(C::UDPParse,"5","0");assert(d.netRecvFrom(2,b,16,ip,port)==-2);
  p.reply(C::UDPParse,"5","900");p.reply(C::UDPIP,"5","10.1.2.3");p.reply(C::UDPPort,"5","60000");p.reply(C::UDPRead,"5,5",bin,true);p.reply(C::UDPFlush,"5");
  assert(d.netRecvFrom(2,b,5,ip,port)==5&&ip[0]==10&&ip[3]==3&&port==60000&&!memcmp(b,bin.data(),5));
  p.reply(C::UDPParse,"5","10");p.reply(C::UDPIP,"5","bad");p.reply(C::UDPFlush,"5");assert(d.netRecvFrom(2,b,5,ip,port)==-1);
  p.reply(C::UDPStop,"5");p.reply(C::Reset,"");d.wifiStopAP();p.done();
  assert(d.netRecvFrom(2,b,5,ip,port)==-1);
  printf("Direct radio: %d verified modem transactions, all cases passed\n",p.checks);
}
