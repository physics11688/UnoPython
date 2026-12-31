#include "UnoMiniGatt.h"
#include <string.h>

static uint16_t u16(const uint8_t* p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static void put16(uint8_t* p,uint16_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
// Nordic UART UUIDs in the little-endian order used on the ATT wire.
const uint8_t UnoMiniGatt::serviceUUID[16]={0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,0x01,0x00,0x40,0x6e};
const uint8_t UnoMiniGatt::rxUUID[16]={0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,0x02,0x00,0x40,0x6e};
const uint8_t UnoMiniGatt::txUUID[16]={0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,0x03,0x00,0x40,0x6e};
void UnoMiniGatt::reset(){notify=false;rxPending=false;rxLen=txLen=0;}
bool UnoMiniGatt::setName(const char* s){size_t n=s?strlen(s):0;if(!n||n>12)return false;for(size_t i=0;i<n;i++)if((uint8_t)s[i]<32||(uint8_t)s[i]>=127)return false;memcpy(name,s,n+1);return true;}
uint8_t UnoMiniGatt::read(uint8_t* p,size_t n){if(!rxPending)return 0;if(n>rxLen)n=rxLen;memcpy(p,rx,n);rxPending=false;rxLen=0;return (uint8_t)n;}
bool UnoMiniGatt::setTx(const uint8_t* p,size_t n){if(!n||n>20||!p)return false;memcpy(tx,p,n);txLen=n;return true;}
uint16_t UnoMiniGatt::type(uint16_t h){
  switch(h){case 1:case 6:case 7:return 0x2800;case 2:case 4:case 8:case 10:return 0x2803;case 3:return 0x2a00;case 5:return 0x2a01;case 12:return 0x2902;default:return 0;}
}
uint16_t UnoMiniGatt::endGroup(uint16_t h){return h==1?5:h==6?6:h==7?12:h;}
const uint8_t* UnoMiniGatt::uuid(uint16_t h){return h==9?rxUUID:h==11?txUUID:nullptr;}
uint8_t UnoMiniGatt::uuidSize(uint16_t h){return uuid(h)?16:2;}
bool UnoMiniGatt::sameType(uint16_t h,const uint8_t* p,size_t n){return n==2?type(h)!=0&&type(h)==u16(p):n==16&&uuid(h)&&memcmp(uuid(h),p,16)==0;}
uint8_t UnoMiniGatt::value(uint16_t h,uint8_t* v)const{
  switch(h){
    case 1:put16(v,0x1800);return 2;
    case 6:put16(v,0x1801);return 2;
    case 7:memcpy(v,serviceUUID,16);return 16;
    case 2:case 4:v[0]=2;put16(v+1,h+1);put16(v+3,h==2?0x2a00:0x2a01);return 5;
    case 3:{uint8_t n=(uint8_t)strlen(name);memcpy(v,name,n);return n;}
    case 5:put16(v,0);return 2;
    case 8:case 10:v[0]=h==8?0x0c:0x12;put16(v+1,h+1);memcpy(v+3,h==8?rxUUID:txUUID,16);return 19;
    case 11:memcpy(v,tx,txLen);return txLen;
    case 12:put16(v,notify?1:0);return 2;
    default:return 0;
  }
}
uint8_t UnoMiniGatt::error(uint8_t op,uint16_t h,uint8_t code,uint8_t* out){
  if(op&0x40)return 0; // ATT commands never get responses
  out[0]=1;out[1]=op;put16(out+2,h);out[4]=code;return 5;
}
uint8_t UnoMiniGatt::process(const uint8_t* p,size_t n,uint8_t out[23]){
  if(!n)return 0;
  const uint8_t op=p[0];
  if(n>23)return error(op,0,4,out);
  if(op==2){if(n!=3||u16(p+1)<23)return error(op,0,4,out);out[0]=3;put16(out+1,23);return 3;}
  if(op==0x0a||op==0x0c){
    if(n!=(op==0x0a?3u:5u))return error(op,0,4,out);
    uint16_t h=u16(p+1),offset=op==0x0c?u16(p+3):0;
    if(!h||h>12)return error(op,h,1,out);
    if(h==9)return error(op,h,2,out);
    uint8_t v[20];uint8_t len=value(h,v);if(offset>len)return error(op,h,7,out);
    out[0]=op==0x0a?0x0b:0x0d;memcpy(out+1,v+offset,len-offset);return (uint8_t)(1+len-offset);
  }
  if(op==0x12||op==0x52){
    if(n<3)return error(op,0,4,out);
    uint16_t h=u16(p+1);
    if(!h||h>12)return error(op,h,1,out);
    if(h==9){rxLen=(uint8_t)(n-3);memcpy(rx,p+3,rxLen);rxPending=rxLen!=0;}
    else if(h==12){
      if(n!=5)return error(op,h,0x0d,out);
      uint16_t v=u16(p+3);if(v>1)return error(op,h,0x13,out);notify=v==1;
    }else return error(op,h,3,out);
    if(op==0x52)return 0;
    out[0]=0x13;return 1;
  }
  if(op!=4&&op!=6&&op!=8&&op!=0x10)return error(op,0,6,out);
  if(n<5)return error(op,0,4,out);
  uint16_t start=u16(p+1),last=u16(p+3);
  if(!start||start>last)return error(op,start,1,out);
  if(last>12)last=12;
  if(op==4){
    if(n!=5)return error(op,start,4,out);
    uint8_t pos=2,width=0;out[0]=5;
    for(uint16_t h=start;h<=last;h++){
      uint8_t w=uuidSize(h);if(!width){width=w;out[1]=w==2?1:2;}
      if(w!=width||pos+2+w>23)break;
      put16(out+pos,h);pos+=2;
      if(w==2)put16(out+pos,type(h));else memcpy(out+pos,uuid(h),16);
      pos+=w;
    }
    return pos==2?error(op,start,0x0a,out):pos;
  }
  if(op==6){
    if(n<7)return error(op,start,4,out);
    if(u16(p+5)!=0x2800)return error(op,start,0x0a,out);
    uint8_t pos=1;out[0]=7;
    for(uint16_t h=start;h<=last;h++)if(type(h)==0x2800){
      uint8_t v[20];uint8_t len=value(h,v);
      if(n-7==len&&!memcmp(p+7,v,len)&&pos+4<=23){put16(out+pos,h);put16(out+pos+2,endGroup(h));pos+=4;}
    }
    return pos==1?error(op,start,0x0a,out):pos;
  }
  if(n!=7&&n!=21)return error(op,start,4,out);
  if(op==0x10&&(n!=7||u16(p+5)!=0x2800))return error(op,start,0x10,out);
  uint8_t pos=2,width=0;out[0]=op==8?9:0x11;
  for(uint16_t h=start;h<=last;h++)if(sameType(h,p+5,n-5)){
    if(h==9){if(pos==2)return error(op,h,2,out);break;}
    uint8_t v[20];uint8_t len=value(h,v),w=(uint8_t)(len+(op==8?2:4));
    if(!width){width=w;out[1]=w;}
    if(w!=width||pos+w>23)break;
    put16(out+pos,h);pos+=2;if(op==0x10){put16(out+pos,endGroup(h));pos+=2;}
    memcpy(out+pos,v,len);pos+=len;
  }
  return pos==2?error(op,start,0x0a,out):pos;
}
