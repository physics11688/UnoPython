#include "UnoMiniBle.h"
#include <string.h>
static uint16_t get16(const uint8_t* p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static void set16(uint8_t* p,uint16_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
void UnoMiniBle::consume(void* self,const uint8_t* p,size_t n){static_cast<UnoMiniBle*>(self)->feed(p,n);}
void UnoMiniBle::receive(){io.receive(this,consume);}
bool UnoMiniBle::command(uint16_t op,const uint8_t* p,uint8_t n){
  if(waiting||n>32)return false;
  uint8_t packet[36]={1,(uint8_t)op,(uint8_t)(op>>8),n};
  if(n)memcpy(packet+4,p,n);
  opcode=op;waiting=true;completed=false;commandOK=false;cmdResultLen=0;
  if(!io.send(packet,n+4)){waiting=false;return false;}
  uint32_t start=io.ticks();
  while(!completed&&(uint32_t)(io.ticks()-start)<1500){receive();if(!completed)io.pause();}
  waiting=false;return completed&&commandOK;
}
void UnoMiniBle::feed(const uint8_t* p,size_t n){
  while(n--){
    uint8_t b=*p++;
    if(skip){--skip;continue;}
    if(!used&&b!=2&&b!=4)continue;
    frame[used++]=b;
    uint8_t header=frame[0]==4?3:5;
    if(used==header){
      uint16_t payload=frame[0]==4?frame[2]:get16(frame+3);
      if(payload>sizeof(frame)-header){skip=payload;used=need=0;continue;}
      need=(uint8_t)(header+payload);
    }
    if(need&&used==need){
      uint8_t len=used;used=need=0;
      if(frame[0]==4)event(frame+1,len-1);else acl(frame+1,len-1);
    }
  }
}
void UnoMiniBle::clearConnection(){connection=0xffff;gatt.reset();l2used=l2len=0;l2cid=0;pendingLen=0;keyReject=false;credits=maxCredits;advertising=false;}
void UnoMiniBle::event(const uint8_t* p,uint8_t n){
  if(n<2||p[1]!=n-2)return;
  uint8_t code=p[0];p+=2;n-=2;
  if(code==0x0e&&n>=4&&waiting&&get16(p+1)==opcode){
    completed=true;commandOK=p[3]==0;cmdResultLen=n-4;
    if(cmdResultLen>sizeof cmdResult)cmdResultLen=sizeof cmdResult;
    memcpy(cmdResult,p+4,cmdResultLen);return;
  }
  if(code==0x0f&&n==4&&waiting&&get16(p+2)==opcode){completed=true;commandOK=p[0]==0;return;}
  if(code==0x3e&&n>=5){
    if((p[0]==1||p[0]==0x0a)&&p[1]==0&&p[4]==1){clearConnection();connection=get16(p+2)&0x0fff;restart=false;return;}
    if(p[0]==5&&n>=3&&connected()&&(get16(p+1)&0x0fff)==connection){keyReject=true;return;}
  }
  if(code==5&&n>=4&&p[0]==0&&connected()&&(get16(p+1)&0x0fff)==connection){clearConnection();restart=desired;return;}
  if(code==0x13&&n>=1&&p[0]<=(n-1)/4){
    for(uint8_t i=0;i<p[0];i++)if(connected()&&(get16(p+1+i*4)&0x0fff)==connection){
      unsigned c=credits+get16(p+3+i*4);credits=c>maxCredits?maxCredits:(uint8_t)c;
    }
  }
}
void UnoMiniBle::acl(const uint8_t* p,uint8_t n){
  if(n<4||!connected())return;
  uint16_t h=get16(p),len=get16(p+2);
  if((h&0x0fff)!=connection||len!=n-4)return;
  uint8_t pb=(uint8_t)((h>>12)&3);p+=4;
  if(pb==0||pb==2){
    l2len=l2used=0;l2cid=0;if(len<4)return;
    uint16_t total=get16(p);l2cid=get16(p+2);p+=4;len-=4;
    if(!total||total>sizeof l2cap||len>total)return;
    l2len=(uint8_t)total;
  }else if(pb!=1||!l2len||len>(uint16_t)(l2len-l2used)){l2len=l2used=0;return;}
  if(len){memcpy(l2cap+l2used,p,len);l2used+=(uint8_t)len;}
  if(l2used==l2len){processL2();l2used=l2len=0;}
}
bool UnoMiniBle::sendACL(uint16_t cid,const uint8_t* p,uint8_t n){
  if(!connected()||!credits||n>23)return false;
  uint8_t packet[32]={2};set16(packet+1,connection);set16(packet+3,n+4);set16(packet+5,n);set16(packet+7,cid);
  if(n)memcpy(packet+9,p,n);
  if(!io.send(packet,n+9))return false;
  --credits;return true;
}
void UnoMiniBle::respond(uint16_t cid,const uint8_t* p,uint8_t n){
  if(!n)return;
  if(!pendingLen&&sendACL(cid,p,n))return;
  // ATT only permits one outstanding request per bearer.
  if(!pendingLen){memcpy(pending,p,n);pendingLen=n;pendingCID=cid;}
}
void UnoMiniBle::processL2(){
  if(l2cid==4){uint8_t out[23];uint8_t n=gatt.process(l2cap,l2len,out);respond(4,out,n);}
  else if(l2cid==6&&l2cap[0]!=5){const uint8_t reject[]={5,5};respond(6,reject,2);}
  else if(l2cid==5&&l2len>=4&&(l2cap[0]==0x12||l2cap[0]==0x14||l2cap[0]==0x16)){
    uint8_t reject[]={1,l2cap[1],2,0,0,0};respond(5,reject,6);
  }
}
bool UnoMiniBle::begin(){
  if(on)return true;
  used=need=0;skip=0;waiting=desired=restart=false;clearConnection();
  if(!io.begin())return false;
  const uint8_t mask[]={0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x3f};
  const uint8_t leMask[]={0x11,0,0,0,0,0,0,0}; // connection complete and LTK request
  if(!command(0x0c03,nullptr,0)||!command(0x0c01,mask,8)||!command(0x2001,leMask,8)||!command(0x2002,nullptr,0)){
    io.end();return false;
  }
  if(cmdResultLen<3||get16(cmdResult)<27||!cmdResult[2]){io.end();return false;}
  maxCredits=credits=cmdResult[2];on=true;return true;
}
bool UnoMiniBle::enable(bool enabled){uint8_t b=enabled?1:0;if(!command(0x200a,&b,1))return false;advertising=enabled;return true;}
bool UnoMiniBle::advertise(const char* name){
  if(!on||connected()||!gatt.setName(name))return false;
  desired=restart=false;if(advertising&&!enable(false))return false;
  uint8_t params[15]={0xa0,0x00,0xa0,0x00,0,0,0,0,0,0,0,0,0,7,0};
  uint8_t adv[32]={21,2,1,6,17,7};memcpy(adv+6,UnoMiniGatt::serviceUUID,16);
  uint8_t scan[32]={};size_t n=strlen(name);scan[0]=(uint8_t)(n+2);scan[1]=(uint8_t)(n+1);scan[2]=9;memcpy(scan+3,name,n);
  if(!command(0x2006,params,15)||!command(0x2008,adv,32)||!command(0x2009,scan,32)||!enable(true))return false;
  desired=true;return true;
}
void UnoMiniBle::stopAdvertising(){desired=restart=false;if(on&&advertising)enable(false);}
void UnoMiniBle::end(){
  if(!on)return;
  stopAdvertising();if(connected()){uint8_t p[3];set16(p,connection);p[2]=0x13;command(0x0406,p,3);}
  command(0x0c03,nullptr,0);io.end();on=false;clearConnection();used=need=0;skip=0;
}
void UnoMiniBle::poll(){
  if(!on||waiting)return;
  receive();
  if(keyReject&&connected()){keyReject=false;uint8_t h[2];set16(h,connection);command(0x201b,h,2);}
  if(pendingLen&&sendACL(pendingCID,pending,pendingLen))pendingLen=0;
  if(restart&&!connected()){restart=false;if(desired&&!enable(true))desired=false;}
}
bool UnoMiniBle::write(const uint8_t* p,size_t n){
  if(!on||!connected()||!n||n>20||!p)return false;
  poll();if(!connected())return false;
  if(gatt.subscribed()){uint8_t packet[23]={0x1b,11,0};memcpy(packet+3,p,n);if(pendingLen||!sendACL(4,packet,(uint8_t)(3+n)))return false;}
  return gatt.setTx(p,n);
}
