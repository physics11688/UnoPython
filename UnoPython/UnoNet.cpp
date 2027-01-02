#include "UnoVM.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>

int UnoVM::module(const char* n){
 static const uint8_t ids[]={MACHINE,TIME,NETWORK,SOCKET,SOCKET,REQUESTS,REQUESTS,WEBSERVER,MATH,BLUETOOTH,BLUETOOTH,MATRIX,MUSIC,NEOPIXEL,SENSOR};
 int at=position(n,"machine time network socket usocket requests urequests webserver math bluetooth ubluetooth matrix music neopixel sensor");
 return at?ids[at-1]:0;
}
// ByteBlock addresses are stable; only their data moves, and only before allocating
// a new buffer. Callers must reacquire raw data pointers after allocating.
void UnoVM::compactBytes(){
 ByteBlock* live[BYTE_SLOTS];int n=0;
 for(auto& b:bytePool)if(b.refs){
  int i=n++;while(i&&live[i-1]->offset>b.offset){live[i]=live[i-1];--i;}live[i]=&b;
 }
 uint16_t dest=0;
 for(int i=0;i<n;i++){ByteBlock& b=*live[i];uint16_t offset=blockOffset(dest,b.len);
  if(b.len&&b.offset!=offset)memmove(byteAddress(offset),byteData(b),b.len);
  b.offset=offset;dest+=b.len;
 }
 byteHigh=dest;
}
UnoVM::Val UnoVM::bytesBuffer(size_t need){
 if(need>MAX_PACKET)return failed("bytes limit 512");
 for(int attempt=0;attempt<2;attempt++){
  if(need<=byteRoom()){
   for(auto& b:bytePool)if(!b.refs){
    b.offset=blockOffset(byteHigh,(uint16_t)need);byteHigh+=(uint16_t)need;if(byteHigh>bytePeak)bytePeak=byteHigh;
    b.refs=1;b.len=0;b.port=0;b.literal=false;Val v;v.t=BYTES;v.setBytes(&b);return v;
   }
  }
  if(!attempt){collect();compactBytes();}
 }
 return failed("bytes pool full");
}
UnoVM::Val UnoVM::makeBytes(const uint8_t* p,size_t n,bool literal){
 if(n>MAX_PACKET)return failed("bytes limit 512");
 // A bytes literal is immutable. Reuse a live literal of identical contents,
 // never a mutable buffer such as NeoPixel or a transport receive buffer.
 if(literal)for(auto& b:bytePool)if(b.refs&&b.literal&&b.len==n&&!memcmp(byteData(b),p,n)){
  ++b.refs;Val v;v.t=BYTES;v.setBytes(&b);return v;
 }
 // Current callers pass a string or stack buffer, never a raw arena pointer.
 Val v=bytesBuffer(n);if(v.t==BYTES){if(n)memcpy(byteData(*v.bytes()),p,n);v.bytes()->len=n;v.bytes()->literal=literal;}return v;
}
UnoVM::Val UnoVM::address(const char* host,int port){Val v=val(ADDR);v.s[0]=str(host).s[0];v.s[1]=port;return v;}
UnoVM::Val UnoVM::peerAddress(const uint8_t* ip,uint16_t port){char b[16];snprintf(b,sizeof b,"%u.%u.%u.%u",(unsigned)ip[0],(unsigned)ip[1],(unsigned)ip[2],(unsigned)ip[3]);return address(b,port);}
int UnoVM::length(const Val& v){switch(v.t){case LIST:case DICT:return v.col()->len;case STR:return strlen(cstr(v));case BYTES:return v.bytes()->len;case STRIP:return v.bytes()->len/3;case IPTUP:return 4;case ADDR:case ACCEPTED:case DGRAM:return 2;default:return -1;}}
UnoVM::Val UnoVM::index(Val v,int i){int n=length(v);if(i<0)i+=n;if(i<0||i>=n)return failed("index out of range or not indexable");if(v.t==BYTES)return intVal(byteData(*v.bytes())[i]);if(v.t==STR){char b[2]={cstr(v)[i],0};return str(b);}if(v.t==ADDR&&i==1)return intVal(v.s[1]);if(v.t==ADDR||v.t==IPTUP){Val r=val(STR);r.s[0]=v.s[i];return r;}if(v.t==ACCEPTED){if(!i){Val r=val(SOCK);r.setTag(v.tag());return r;}Val r=val(ADDR);r.s[0]=v.s[0];r.s[1]=v.s[1];return r;}if(v.t==DGRAM){if(!i){v.t=BYTES;return v;}return peerAddress(v.bytes()->ip,v.bytes()->port);}return val();}
bool UnoVM::payload(const Val& v,const uint8_t*& p,size_t& n){if(v.t==BYTES){p=byteData(*v.bytes());n=v.bytes()->len;return true;}if(v.t==STR){p=(const uint8_t*)cstr(v);n=strlen(cstr(v));return true;}return fail("expected bytes or str");}
int UnoVM::allocNet(NetMode mode){
#if UNOPYTHON_DEMAND
 if(!ensureTable(nets,NET_SLOTS))return -1;
#endif
 for(int i=0;i<NET_SLOTS;i++)if(nets[i].mode==FREE){nets[i]=NetState();if(++nextHandle==0)++nextHandle;nets[i].generation=nextHandle;nets[i].mode=mode;return i;}fail("socket table full (4 sockets)");return -1;}
uint32_t UnoVM::handle(int i){return nets[i].generation;}
int UnoVM::netSlot(uint32_t h){
#if UNOPYTHON_DEMAND
 if(!nets){fail("socket is closed");return -1;}
#endif
 for(int i=0;i<NET_SLOTS;i++)if(nets[i].mode!=FREE&&nets[i].generation==h)return i;fail("socket is closed");return -1;}
void UnoVM::closeNet(int i){if(nets[i].mode!=FREE){io.netClose(i);nets[i].mode=FREE;}}
void UnoVM::closeAll(){
#if UNOPYTHON_DEMAND
 if(!nets)return;
#endif
 for(int i=0;i<NET_SLOTS;i++)closeNet(i);}
int UnoVM::readNetRaw(int k,uint8_t* p,size_t n){if(!n)return 0;uint32_t start=io.ticks();while(true){if(io.interrupted()){fail("KeyboardInterrupt");return -1;}int r=io.netRead(k,p,n);if(r>=0&&size_t(r)<=n)return r;if(r!=-2){fail("socket read failed");return -1;}if((uint32_t)(io.ticks()-start)>=nets[k].timeout){fail("socket timeout");return -1;}io.pause(1);}}
// A header refill may also read body bytes. Keep the remainder on this socket,
// not in a VM-global buffer, so multiple in-flight HTTP responses cannot mix.
int UnoVM::httpByte(int k){
 NetState& s=nets[k];
 if(s.rxPos==s.rxEnd){
  if(s.rxFault){fail("socket read failed");return -1;}
  int r=readNetRaw(k,s.rx,sizeof s.rx);
  if(r<=0)return r==0?-2:-1;
  s.rxPos=0;s.rxEnd=(uint8_t)r;
 }
 return s.rx[s.rxPos++];
}
int UnoVM::readNet(int k,uint8_t* p,size_t n){
 if(!n)return 0;
 NetState& s=nets[k];size_t buffered=(size_t)(s.rxEnd-s.rxPos);
 if(!buffered){if(s.rxFault){fail("socket read failed");return -1;}return readNetRaw(k,p,n);}
 if(io.interrupted()){fail("KeyboardInterrupt");return -1;}
 if(buffered>n)buffered=n;
 memcpy(p,s.rx+s.rxPos,buffered);s.rxPos+=(uint8_t)buffered;
 // As with recv(), never wait for more data after having received some.
 if(buffered==n)return (int)buffered;
 int r=io.netRead(k,p+buffered,n-buffered);
 if(r>0&&(size_t)r<=n-buffered)return (int)buffered+r;
 if(r!=-2&&r!=0)s.rxFault=true;
 return (int)buffered;
}
bool UnoVM::sendAll(int k,const uint8_t* p,size_t n){uint32_t start=io.ticks();while(n){if(io.interrupted())return fail("KeyboardInterrupt");int r=io.netSend(k,p,n);if(r>0&&size_t(r)<=n){p+=r;n-=r;start=io.ticks();}else if(r==0||r==-2){if((uint32_t)(io.ticks()-start)>=nets[k].timeout)return fail("socket timeout");io.pause(1);}else return fail("socket write failed");}return true;}
static bool safeHost(const char* s){size_t n=strlen(s);if(!n||n>127)return false;for(;*s;s++)if(!isalnum((unsigned char)*s)&&*s!='.'&&*s!='-')return false;return true;}
UnoVM::Val UnoVM::netCall(int id,const Val& f,Val* a,int n){
 if(id==H_GET||id==H_POST)return httpRequest(id==H_POST,a,n);
 if(id==S_C){if(n>2||(n>=1&&(!whole(a[0])||a[0].integer()!=2))||(n==2&&(!whole(a[1])||(a[1].integer()!=1&&a[1].integer()!=2))))return failed("socket supports AF_INET, SOCK_STREAM or SOCK_DGRAM");int k=allocNet(n==2&&a[1].integer()==2?UDP_NEW:TCP_NEW);if(k<0)return val();Val r=val(SOCK);r.setTag(handle(k));return r;}
 int k=netSlot(f.tag());if(k<0)return val();NetState& s=nets[k];
 if((id==S_CLOSE||id==H_CLOSE)&&n==0){closeNet(k);return val();}
 if(id==S_TIMEOUT&&n==1&&numeric(a[0])&&a[0].number()>=0&&a[0].number()<=60){s.timeout=(uint32_t)(a[0].number()*1000);return val();}
 if(id==S_CONNECT&&n==1&&a[0].t==ADDR&&s.mode==TCP_NEW){const char* host=strings+a[0].s[0];if(!safeHost(host)||!a[0].s[1])return failed("invalid remote address");if(!io.wifiReady()||!io.netConnect(k,host,a[0].s[1])){closeNet(k);return failed("TCP connect failed");}s.mode=TCP_STREAM;return val();}
 if(id==S_BIND&&n==1&&a[0].t==ADDR&&(s.mode==TCP_NEW||s.mode==UDP_NEW)){const char* host=strings+a[0].s[0];if((*host&&strcmp(host,"0.0.0.0"))||!a[0].s[1])return failed("bind requires wildcard address and nonzero port");s.port=a[0].s[1];if(s.mode==UDP_NEW){if(!io.wifiReady()||!io.netBindUDP(k,s.port)){closeNet(k);return failed("UDP bind failed");}s.mode=UDP_BOUND;}else s.mode=TCP_BOUND;return val();}
 if(id==S_LISTEN&&(n==0||(n==1&&whole(a[0])&&a[0].integer()>=0))&&s.mode==TCP_BOUND){if(!io.wifiReady()||!io.netListen(k,s.port)){closeNet(k);return failed("TCP listen failed");}s.mode=TCP_LISTEN;return val();}
 if(id==S_ACCEPT&&n==0&&s.mode==TCP_LISTEN){int c=allocNet(TCP_STREAM);if(c<0)return val();uint8_t ip[4]={};uint16_t port=0;uint32_t start=io.ticks();while(!err){if(io.interrupted()){fail("KeyboardInterrupt");break;}int r=io.netAccept(k,c,ip,port);if(r==1){Val addr=peerAddress(ip,port);if(err)break;Val out=val(ACCEPTED);out.setTag(handle(c));out.s[0]=addr.s[0];out.s[1]=addr.s[1];return out;}if(r!=-2){fail("accept failed");break;}if((uint32_t)(io.ticks()-start)>=s.timeout){fail("socket timeout");break;}io.pause(1);}closeNet(c);return val();}
 if((id==S_SEND||id==S_SENDALL)&&n==1&&s.mode==TCP_STREAM){const uint8_t* p;size_t len;if(!payload(a[0],p,len))return val();if(id==S_SENDALL){sendAll(k,p,len);return val();}if(!len)return intVal(0);int r=io.netSend(k,p,len);if(r<=0||(size_t)r>len)return failed("socket write failed");return intVal(r);}
 if((id==S_RECV||id==S_RECVFROM||id==H_READ)&&n==1&&whole(a[0])&&a[0].integer()>=0&&a[0].integer()<=MAX_PACKET){size_t len=(size_t)a[0].integer();if(id==H_READ&&s.mode==HTTP_STREAM)return httpRead(k,len);if(id==S_RECV&&s.mode==TCP_STREAM){Val v=bytesBuffer(len);if(v.t!=BYTES)return val();int r=readNet(k,byteData(*v.bytes()),len);if(r<0)return val();v.bytes()->len=r;return v;}if(id==S_RECVFROM&&s.mode==UDP_BOUND&&len){Val v=bytesBuffer(len);if(v.t!=BYTES)return val();uint32_t start=io.ticks();while(!err){if(io.interrupted()){fail("KeyboardInterrupt");break;}int r=io.netRecvFrom(k,byteData(*v.bytes()),len,v.bytes()->ip,v.bytes()->port);if(r>=0&&(size_t)r<=len){v.bytes()->len=r;v.t=DGRAM;return v;}if(r!=-2){fail("UDP receive failed");break;}if((uint32_t)(io.ticks()-start)>=s.timeout){fail("socket timeout");break;}io.pause(1);}return val();}}
 if(id==S_SENDTO&&n==2&&a[1].t==ADDR&&(s.mode==UDP_NEW||s.mode==UDP_BOUND)){const uint8_t* p;size_t len;if(!payload(a[0],p,len))return val();const char* host=strings+a[1].s[0];if(!safeHost(host)||!a[1].s[1]||len>MAX_PACKET)return failed("invalid UDP destination or payload");if(s.mode==UDP_NEW){if(!io.wifiReady()||!io.netBindUDP(k,0)){closeNet(k);return failed("UDP auto-bind failed; bind a local port explicitly");}s.mode=UDP_BOUND;}int r=io.netSendTo(k,host,a[1].s[1],p,len);if(r<0||(size_t)r!=len)return failed("UDP send failed");return intVal(r);}
 return failed("invalid socket state, arguments or read size (0..512)");
}
// HTTP header lines are bounded. CRLF is mandatory; header budget prevents oversized responses.
bool UnoVM::httpLine(int k,char* b,size_t cap,size_t& budget){size_t n=0;while(budget){int ch=httpByte(k);if(ch<0)return fail("unexpected HTTP EOF");--budget;if(ch=='\r'){if(!budget)return fail("HTTP header budget exceeded");if(httpByte(k)!='\n')return fail("invalid HTTP CRLF");--budget;b[n]=0;return true;}if(ch=='\n'||ch==0||n+1>=cap)return fail("invalid or oversized HTTP line");b[n++]=ch;}return fail("HTTP header budget exceeded");}
static bool equalCI(const char* a,const char* b){while(*a&&*b){if(tolower((unsigned char)*a++)!=tolower((unsigned char)*b++))return false;}return !*a&&!*b;}
static bool parseNum(const char* p,unsigned base,uint32_t& v){if(!*p)return false;v=0;while(*p){unsigned d;char c=*p++;if(c>='0'&&c<='9')d=c-'0';else if(c>='a'&&c<='f')d=c-'a'+10;else if(c>='A'&&c<='F')d=c-'A'+10;else return false;if(d>=base||v>(UINT32_MAX-d)/base)return false;v=v*base+d;}return true;}
UnoVM::Val UnoVM::httpRequest(bool post,Val* a,int n){
 if(n!=(post?2:1)||a[0].t!=STR)return failed("get(url) or post(url, data) expected");const char* url=cstr(a[0]);bool tls=!strncmp(url,"https://",8);if(!tls&&strncmp(url,"http://",7))return failed("expected http:// or https:// URL");
 const uint8_t* body=nullptr;size_t bodyLen=0;if(post&&!payload(a[1],body,bodyLen))return val();const char* h=url+(tls?8:7);const char* endh=h;while(*endh&&*endh!='/'&&*endh!='?')endh++;size_t hn=endh-h;if(!hn||hn>=128)return failed("invalid HTTP host");char authority[128];memcpy(authority,h,hn);authority[hn]=0;char host[128];strcpy(host,authority);uint32_t port=tls?443:80;char* c=strchr(host,':');if(c){*c++=0;if(!parseNum(c,10,port)||!port||port>65535)return failed("invalid HTTP port");}if(!safeHost(host))return failed("invalid HTTP host");const char* path=*endh?endh:"/";for(const char* x=path;*x;x++)if((unsigned char)*x<=32||(unsigned char)*x>=127||*x=='#')return failed("invalid HTTP path; use URL encoding");
 char header[512];int len;if(post)len=snprintf(header,sizeof header,"POST %s%s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\nAccept-Encoding: identity\r\nContent-Type: text/plain\r\nContent-Length: %lu\r\n\r\n",*path=='?'?"/":"",path,authority,(unsigned long)bodyLen);else len=snprintf(header,sizeof header,"GET %s%s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\nAccept-Encoding: identity\r\n\r\n",*path=='?'?"/":"",path,authority);if(len<0||size_t(len)>=sizeof header)return failed("HTTP request too long");
 int k=allocNet(HTTP_STREAM);if(k<0)return val();NetState& s=nets[k];auto abort=[&]()->Val{closeNet(k);return val();};if(!io.wifiReady()||!(tls?io.tlsConnect(k,host,port):io.netConnect(k,host,port))){fail(tls?"HTTPS connect or certificate validation failed":"HTTP connect failed");return abort();}if(!sendAll(k,(uint8_t*)header,len)||(post&&!sendAll(k,body,bodyLen)))return abort();size_t budget=8192;
 if(!httpLine(k,header,sizeof header,budget))return abort();if((strncmp(header,"HTTP/1.0 ",9)&&strncmp(header,"HTTP/1.1 ",9))||strlen(header)<12||!isdigit((unsigned char)header[9])||!isdigit((unsigned char)header[10])||!isdigit((unsigned char)header[11])||(header[12]&&header[12]!=' ')){fail("invalid HTTP status");return abort();}s.status=(header[9]-'0')*100+(header[10]-'0')*10+header[11]-'0';if(s.status<200||s.status>599){fail("unsupported HTTP status");return abort();}
 while(true){if(!httpLine(k,header,sizeof header,budget))return abort();if(!*header)break;char* colon=strchr(header,':');if(!colon){fail("invalid HTTP header");return abort();}*colon++=0;while(*colon==' '||*colon=='\t')colon++;char* tail=colon+strlen(colon);while(tail>colon&&(tail[-1]==' '||tail[-1]=='\t'))*--tail=0;
  if(equalCI(header,"Content-Length")){uint32_t x;if(!parseNum(colon,10,x)||(s.sized&&s.remaining!=x)){fail("invalid HTTP content length");return abort();}s.sized=true;s.remaining=x;}
  if(equalCI(header,"Transfer-Encoding")){if(s.chunked||!equalCI(colon,"chunked")){fail("unsupported HTTP transfer encoding");return abort();}s.chunked=true;}
  if(equalCI(header,"Content-Encoding")&&!equalCI(colon,"identity")){fail("compressed HTTP body unsupported");return abort();}
 }
 if(s.sized&&s.chunked){fail("ambiguous HTTP body framing");return abort();}if(s.status==204||s.status==304||(s.sized&&!s.remaining))s.done=true;Val r=val(RESPONSE);r.setTag(handle(k));return r;
}
UnoVM::Val UnoVM::httpRead(int k,size_t len){NetState& s=nets[k];Val v=bytesBuffer(len);if(v.t!=BYTES)return val();auto abort=[&]()->Val{closeNet(k);return val();};if(s.done||!len)return v;
 if(s.chunked){if(!s.chunk){size_t budget=8192;char b[128];if(s.chunkCRLF){if(!httpLine(k,b,sizeof b,budget)||*b){fail("invalid HTTP chunk terminator");return abort();}s.chunkCRLF=false;}if(!httpLine(k,b,sizeof b,budget))return abort();char* ext=strchr(b,';');if(ext)*ext=0;if(!parseNum(b,16,s.chunk)){fail("invalid HTTP chunk length");return abort();}if(!s.chunk){do{if(!httpLine(k,b,sizeof b,budget))return abort();}while(*b);s.done=true;return v;}}if(len>s.chunk)len=s.chunk;}
 else if(s.sized&&len>s.remaining)len=s.remaining;
 int r=readNet(k,byteData(*v.bytes()),len);if(r<0)return abort();if(!r){if(s.chunked||(s.sized&&s.remaining)){fail("truncated HTTP body");return abort();}s.done=true;return v;}v.bytes()->len=r;if(s.chunked){s.chunk-=r;if(!s.chunk)s.chunkCRLF=true;}else if(s.sized){s.remaining-=r;if(!s.remaining)s.done=true;}return v;
}
