#include "UnoVM.h"
#if defined(UNOPYTHON_THUMB_MATH)
#include "UnoThumb.h"
#endif
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>

UnoVM::Val UnoVM::val(Type t,double n){Val v={};v.t=t;v.setNumber(n);return v;}
#if UNOPYTHON_DEMAND
size_t UnoVM::tableBytes() const {
 return (cells?sizeof(Val)*CELL_SLOTS:0)+(globals?sizeof(Val)*GLOBALS:0)
       +(nets?sizeof(NetState)*NET_SLOTS:0)+(funcs?sizeof(Func)*FUNCS:0);
}
void UnoVM::releaseTables(){
 delete[] globals;globals=nullptr;
 delete[] cells;cells=nullptr;
 delete[] nets;nets=nullptr;
 delete[] funcs;funcs=nullptr;
}
#endif
void UnoVM::reset(){if(bleActive){io.bleEnd();bleActive=false;}clearIRQ();stopOutputs();closeAll();
#if UNOPYTHON_DEMAND
 releaseTables();
#else
 for(auto& g:globals)g=val();
#endif
#if UNOPYTHON_TINY_RAM
 activeFrame=nullptr;
#else
 for(auto& f:frames){for(auto& g:f.vars)g=val();f.count=0;}
#endif
globalCount=frameCount=funcCount=classCount=0;clearCollections();byteHigh=bytePeak=0;used=stringPeak=1;strings[0]=0;clearStringCache();err=nullptr;errLine=0;stationActive=true;apActive=false;webId=0;routeCount=0;webRunning=false;}
// Occupied arena space includes reclaimable gaps, not the entire board RAM.
void UnoVM::reportMemory(){
 auto row=[&](const char* label,unsigned used,unsigned cap,unsigned peak){
  io.text(label);io.number(used,false);io.text("/");io.number(cap,false);io.text(" (peak ");io.number(peak,false);io.text(")\n");
 };
 io.text("VM pools (last run; not total RAM)\n");
 row("Strings B: ",used,sizeof(strings),stringPeak);
 row("Bytes arena B: ",byteHigh,BYTE_ARENA,bytePeak);
#if UNOPYTHON_SHARED_POOLS
 io.text("Shared space left B: ");io.number(sizeof(strings)-used-byteHigh,false);io.text("\n");
#endif
#if UNOPYTHON_DEMAND
 io.text("VM tables B: ");io.number(tableBytes(),false);io.text("\n");
#endif
 row("Collection cells: ",cellCount,CELL_SLOTS,cellPeak);
 uint32_t gap=io.minStackGap();
 if(gap!=UINT32_MAX){io.text("Minimum sampled stack/heap gap B: ");io.number(gap,false);io.text("\n");}
}
bool UnoVM::fail(const char* s){if(!err){err=s;errLine=physicalLine(currentLine);errKind=classifyError(s);}return false;}
__attribute__((noinline)) UnoVM::Val UnoVM::failed(const char* s){fail(s);return val();}
__attribute__((noinline)) UnoVM::Result UnoVM::failure(const char* s){if(s)fail(s);return {FAILED,val()};}
int UnoVM::position(const char* name,const char* words){
  for(int at=1;*words;at++){
    const char* n=name;while(*n&&*n==*words){n++;words++;}
    if(!*n&&(*words==' '||!*words))return at;
    while(*words&&*words++!=' '){}
  }
  return 0;
}
bool UnoVM::numeric(const Val& v){return oneOf(v.t,1UL<<INT|1UL<<FLOAT|1UL<<BOOL);}
bool UnoVM::whole(const Val& v){return (v.t==INT||v.t==BOOL)&&!v.aux;}
bool UnoVM::truth(const Val& v){if(v.t==NONE)return false;if(whole(v))return v.integer()!=0;if(numeric(v))return v.number()!=0;if(v.t==STR)return *cstr(v)!=0;if(v.t==BYTES)return v.bytes()->len!=0;if(v.t==LIST||v.t==DICT)return v.col()->len!=0;return true;}
const char* UnoVM::cstr(const Val& v){return strings+v.s[0];}
void UnoVM::clearStringCache(){for(auto& entry:stringCache)entry=0xffff;}
UnoVM::Val UnoVM::str(const char* s){
 Val v=val(STR);size_t n=0;uint32_t hash=2166136261UL;
 for(;s[n];n++)hash=(hash^(uint8_t)s[n])*16777619UL;
 uint16_t& cached=stringCache[hash&15];
 if(cached<used&&!strcmp(s,strings+cached)){v.s[0]=cached;return v;}
 for(uint16_t i=0;i<used;i+=strlen(strings+i)+1)if(*s==strings[i]&&!strcmp(s,strings+i)){cached=v.s[0]=i;return v;}
 ++n;
#if UNOPYTHON_SHARED_POOLS
 if(n>sizeof(strings)-used-byteHigh)return failed("shared string/bytes pool full; use :reset");
#else
 if(n>sizeof(strings)-used)return failed("string pool full; use :reset");
#endif
 cached=v.s[0]=used;memcpy(strings+used,s,n);used+=n;if(used>stringPeak)stringPeak=used;return v;
}
void UnoVM::show(Val v,bool repr,int depth){switch(v.t){case LIST:case DICT:showCollection(v,depth);break;case INSTANCE:io.text("<instance>");break;case CLASS:io.text("<class>");break;case BLEOBJ:io.text("<BLE>");break;case BOUND_METHOD:io.text("<bound method>");break;case NONE:io.text("None");break;case BOOL:io.text(v.number()?"True":"False");break;case INT:case FLOAT:io.number(v.number(),v.t==FLOAT);break;case STR:if(repr)io.text("'");io.text(cstr(v));if(repr)io.text("'");break;case PIN:io.text(v.aux==1?"ADC(":v.aux==2?"PWM(":v.aux==3?"DAC(":"Pin(");io.number(v.number(),false);io.text(")");break;case SERVO:io.text("<Servo>");break;case STRIP:io.text("<NeoPixel>");break;case WLAN:io.text("<WLAN>");break;case SOCK:io.text("<socket>");break;case RESPONSE:io.text("<HTTP response>");break;case BYTES:{io.text("b'");for(unsigned i=0;i<v.bytes()->len;i++){unsigned c=byteData(*v.bytes())[i];char b[5];if(c>=32&&c<127&&c!='\\'&&c!='\''){b[0]=(char)c;b[1]=0;}else snprintf(b,sizeof b,"\\x%02x",c);io.text(b);}io.text("'");break;}case ADDR:case ACCEPTED:case DGRAM:io.text("(");show(index(v,0),true);io.text(", ");show(index(v,1),true);io.text(")");break;case IPTUP:io.text("(");for(int i=0;i<4;i++){if(i)io.text(", ");io.text("'");io.text(strings+v.s[i]);io.text("'");}io.text(")");break;default:io.text("<builtin>");}}
bool UnoVM::identStart(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
bool UnoVM::identChar(char c){return identStart(c)||(c>='0'&&c<='9');}
void UnoVM::ws(const char*& p){while(*p==' '||*p=='\t'||*p=='\r')p++;}
bool UnoVM::word(const char*& p,const char* w){ws(p);if(*p!=*w)return false;const char* q=p;while(*w&&*q==*w){++q;++w;}if(*w||identChar(*q))return false;p=q;return true;}
bool UnoVM::symbol(const char*& p,const char* s){ws(p);if(*p!=*s)return false;const char* q=p+1;while(*++s){if(*q++!=*s)return false;}p=q;return true;}
bool UnoVM::identifier(const char*& p,char* out,size_t cap){ws(p);if(!identStart(*p))return false;const char* a=p++;while(identChar(*p))p++;size_t n=p-a;if(n>=cap)return false;memcpy(out,a,n);out[n]=0;return true;}
bool UnoVM::end(const char* p){ws(p);return !*p||*p=='\n'||*p=='#';}
bool UnoVM::colon(const char* p){return symbol(p,":")&&end(p);}
UnoVM::Val* UnoVM::findSlot(Val* vars,int count,const char* name){
  // Only global tables can grow to 40 names. Locals stay small and shadow
  // globals. A comprehension may discard and reuse its temporary slot.
  if(!count)return nullptr;
  // Recent loop variables usually occupy the last slot.
  const char* last=strings+vars[--count].slotName;
  if(*last==*name&&!strcmp(name,last))return vars+count;
  uint8_t* hint=nullptr;
  if(vars==globals&&count>=8){
    unsigned key=uint8_t(*name);
    if(name[1])key+=3u*uint8_t(name[strlen(name)-1]);
    hint=&globalHint[key&7];
    if(*hint<count&&!strcmp(name,strings+vars[*hint].slotName))return vars+*hint;
  }
  for(int i=count-1;i>=0;--i){
    const char* candidate=strings+vars[i].slotName;
    if(*name==*candidate&&!strcmp(name,candidate)){
      if(hint)*hint=i;
      return vars+i;
    }
  }
  return nullptr;
}
bool UnoVM::get(const char* n,Val& v){
  Val* slot=nullptr;
  if(frameCount){
    Frame& f=localFrame();
    slot=findSlot(f.vars,f.count,n);
  }
  if(!slot)slot=findSlot(globals,globalCount,n);
  if(slot){v=*slot;return true;}
  static const uint8_t ids[]={PRINT,INT_C,FLOAT_C,BOOL_C,ABS_C,LEN_C,LIST_C,DICT_C,SUM_C,STR_C,MIN_C,MAX_C};
  if(int at=position(n,"print int float bool abs len list dict sum str min max")){v=intVal(ids[at-1],NATIVE);return true;}
  for(int i=0;i<funcCount;i++)if(!funcs[i].owner&&!strcmp(n,strings+funcs[i].name)){v=intVal(FUNC_ID+i,NATIVE);v.setTag(runGeneration);return true;}for(int i=0;i<classCount;i++)if(!strcmp(n,strings+classes[i].name)){v=intVal(i,CLASS);v.setTag(runGeneration);return true;}return false;}
// Variable arrays never move during a script run. A loop can reuse its slot
// across iterations, including string compaction and nested function calls.
UnoVM::Val* UnoVM::variableSlot(const char* n){
#if UNOPYTHON_DEMAND
  if(!frameCount&&!ensureTable(globals,GLOBALS))return nullptr;
#endif
  Val* a=frameCount?localFrame().vars:globals;
  uint8_t& count=frameCount?localFrame().count:globalCount;
  if(Val* slot=findSlot(a,count,n))return slot;
  if(count>=(frameCount?8:GLOBALS)){fail("variable table full");return nullptr;}
  Val name=str(n);if(err)return nullptr;a[count].slotName=name.s[0];return a+count++;
}
bool UnoVM::set(const char* n,Val v){Val* slot=variableSlot(n);if(!slot)return false;*slot=v;return true;}
UnoVM::Val UnoVM::member(Val v,const char* n){
  // Attributes by owner type and, where a type has several kinds, by kind.
  // Six IDs plus the two selectors fill eight bytes before the pointer.
  // Split longer groups across adjacent rows without padding every row.
  struct Names{uint8_t type,kind,ids[6];const char* words;};
  static const Names names[]={
    {MOD,MACHINE,{PIN_C,ADC_C,DAC_C,PWM_C,SERVO_C,I2C_C},"Pin ADC DAC PWM Servo I2C"},
    {MOD,MACHINE,{SPI_C,UART_C},"SPI UART"},
    {MOD,TIME,{SLEEP,SLEEP_MS,TICKS_MS,TICKS_DIFF,TICKS_ADD,T_SYNC},"sleep sleep_ms ticks_ms ticks_diff ticks_add sync"},
    {MOD,TIME,{T_LOCAL,T_TIME},"localtime time"},
    {MOD,MATRIX,{MX_SHOW,MX_PIXEL,MX_FILL,MX_CLEAR,MX_IMAGE},"show pixel fill clear image"},
    {MOD,MUSIC,{MU_TONE,MU_PLAY,MU_STOP},"tone play stop"},
    {MOD,NEOPIXEL,{NP_C},"NeoPixel"},
    {MOD,SENSOR,{SN_DHT11,SN_DHT22,SN_DISTANCE},"dht11 dht22 distance"},
    {MOD,NETWORK,{WLAN_C},"WLAN"},
    {MOD,BLUETOOTH,{BLE_C},"BLE"},
    {MOD,MATH,{M_SQRT,M_SIN,M_COS,M_TAN,M_FLOOR,M_CEIL},"sqrt sin cos tan floor ceil"},
    {MOD,WEBSERVER,{WEB_C},"Server"},
    {MOD,SOCKET,{S_C},"socket"},
    {MOD,REQUESTS,{H_GET,H_POST},"get post"},
    {BLEOBJ,0,{BLE_ACTIVE,BLE_ADV,BLE_STOP_ADV,BLE_CONNECTED,BLE_READ,BLE_WRITE},"active advertise stop_advertising connected read write"},
    {BLEOBJ,0,{BLE_POLL},"poll"},
    {SERVO,0,{SERVO_WRITE,SERVO_US,SERVO_READ,SERVO_READ_US,SERVO_DETACH,SERVO_DETACH},"write write_us read read_us detach deinit"},
    {WEB,0,{WEB_ROUTE,WEB_RUN,WEB_ONCE},"route run serve_once"},
    {SOCK,0,{S_CONNECT,S_BIND,S_LISTEN,S_ACCEPT,S_SEND,S_SENDALL},"connect bind listen accept send sendall"},
    {SOCK,0,{S_RECV,S_SENDTO,S_RECVFROM,S_CLOSE,S_TIMEOUT},"recv sendto recvfrom close settimeout"},
    {RESPONSE,0,{H_READ,H_CLOSE},"read close"},
    {BUS,1,{I_WRITE,I_READ,I_WRITEMEM,I_READMEM,I_SCAN},"writeto readfrom writeto_mem readfrom_mem scan"},
    {BUS,2,{SP_WRITE,SP_READ,SP_TRANSFER},"write read transfer"},
    {BUS,3,{U_WRITE,U_READ,U_ANY},"write read any"},
    {PIN,0,{P_VALUE,P_ON,P_OFF,P_TOGGLE,P_IRQ},"value on off toggle irq"},
    {PIN,1,{P_READ},"read_u16"},
    {PIN,2,{P_DUTY},"duty_u16"},
    {PIN,3,{DAC_WRITE,DAC_U16},"write write_u16"},
    {WLAN,0,{W_ACTIVE,W_CONNECT,W_DISCONNECT,W_CONNECTED,W_CONFIG,W_START_AP},"active connect disconnect isconnected ifconfig start_ap"},
  };
  if(v.t==INSTANCE||v.t==CLASS)return objectMember(v,n);
  if(v.t==LIST||v.t==DICT)return collectionMember(v,n);
  if((v.t==BYTES&&!strcmp(n,"decode"))||(v.t==STR&&!strcmp(n,"encode"))){Val r=v;r.aux=1;return r;}
  // The method travels with the strip itself, which keeps its bytes alive.
  if(v.t==STRIP&&!v.tag())if(int at=position(n,"write fill")){Val r=v;r.setTag(at==1?NP_WRITE:NP_FILL);return r;}
  if(v.t==SOCK||v.t==RESPONSE){
    int k=netSlot(v.tag());if(k<0)return val();
    if(v.t==RESPONSE&&!strcmp(n,"status_code"))return intVal(nets[k].status);
  }
  if(v.t==MOD){
    if(v.number()==MATH){if(!strcmp(n,"pi"))return val(FLOAT,3.14159265358979323846);if(!strcmp(n,"e"))return val(FLOAT,2.71828182845904523536);}
    if(v.number()==NETWORK)if(int at=position(n,"STA_IF AP_IF"))return intVal(at-1);
    if(v.number()==SOCKET)if(int at=position(n,"SOCK_STREAM AF_INET SOCK_DGRAM"))return intVal(at==1?1:2);
  }
  if(v.t==NATIVE&&v.integer()==PIN_C)if(int at=position(n,"IN OUT PULL_UP IRQ_RISING IRQ_FALLING"))return intVal(at>3?at-3:at-1);
  const int kind=v.t==PIN?v.aux:v.t==MOD||v.t==BUS?(int)v.number():0;
  for(const Names& row:names)if(row.type==v.t&&row.kind==kind){
    int at=position(n,row.words);if(!at)continue;
    Val r=intVal(row.ids[at-1],NATIVE);
    if(oneOf(v.t,1UL<<SOCK|1UL<<RESPONSE|1UL<<SERVO|1UL<<WEB))r.setTag(v.tag());
    if(oneOf(v.t,1UL<<BUS|1UL<<PIN|1UL<<WLAN))r.aux=(uint8_t)v.number();
    return r;
  }
  return failed("unknown attribute");
}
// Functions with large local buffers stay out of line: call(), calc() and atom()
// are recursive, and every nested level would otherwise carry the buffers.
__attribute__((noinline)) UnoVM::Val UnoVM::decodeBytes(const Val& f){char b[MAX_PACKET+1];memcpy(b,byteData(*f.bytes()),f.bytes()->len);b[f.bytes()->len]=0;return str(b);}
__attribute__((noinline)) UnoVM::Val UnoVM::concat(const Val& a,const Val& b){char tmp[192];size_t x=strlen(cstr(a)),y=strlen(cstr(b));if(x+y>=sizeof(tmp))return failed("string too long");memcpy(tmp,cstr(a),x);memcpy(tmp+x,cstr(b),y+1);return str(tmp);}
// The parser owns the callable until the call returns. Borrow it through
// dispatch. Collection methods still take a copy to change its type.
// Keep user recursion outside the larger native frame.
UnoVM::Val UnoVM::call(const Val& f,Val* a,int n){
  if(f.t==NATIVE){
    int id=f.integer();
    if(id>=FUNC_ID&&id<FUNC_ID+FUNCS){
      if(f.tag()!=runGeneration)return failed("function is only valid in its source run");
      return functionCall(id-FUNC_ID,a,n);
    }
  }
  return callNative(f,a,n);
}
__attribute__((noinline)) UnoVM::Val UnoVM::callNative(const Val& f,Val* a,int n){
  switch(f.t){
    case CLASS:case BOUND_METHOD:return objectCall(f,a,n);
    case COLMETHOD:return collectionCall(f,a,n);
    case BYTES:case STR:
      if(f.aux!=1)break;
      if(n!=0)return failed("encode/decode accepts no arguments");
      if(f.t==STR)return makeBytes((const uint8_t*)cstr(f),strlen(cstr(f)));
      if(memchr(byteData(*f.bytes()),0,f.bytes()->len))return failed("NUL cannot be decoded into UnoPython str");
      return decodeBytes(f);
    case STRIP:if(f.tag())return partCall((int)f.tag(),f,a,n);break;
  }
  if(f.t!=NATIVE)return failed("object is not callable");
  int id=f.integer();
  if(id>=MX_SHOW)return partCall(id,f,a,n);
  if(id>=BLE_C&&id<=BLE_POLL)return bleCall(id,a,n);
  if(id==I_SCAN)return peripheralCall(id,f,a,n);
  if(id>=SERVO_C&&id<=SERVO_DETACH)return servoCall(id,f,a,n);
  if(id>=S_C&&id<W_START_AP){
    if(id>=WEB_C)return webCall(id,f,a,n);
    if(id>=I2C_C)return peripheralCall(id,f,a,n);
    return netCall(id,f,a,n);
  }
  if(id==STR_C){if(n!=1)return failed("str expects one argument");return scalarString(a[0]);}
  if(id==MIN_C||id==MAX_C){if(n<1||(n==1&&a[0].t!=LIST))return failed("min/max expects a numeric list or multiple numbers");int count=n==1?a[0].col()->len:n;if(!count)return failed("min/max of empty list");Val best;int cell=n==1?a[0].col()->head:CELL_END;for(int i=0;i<count;i++){const Val& item=n==1?cells[cell]:a[i];if(n==1)cell=cells[cell].nextCell;if(!numeric(item))return failed("min/max expects numeric items");if(!i||(id==MIN_C?item.number()<best.number():item.number()>best.number()))best=item;}return best;}
  if(id>=M_SQRT&&id<=M_CEIL){if(n!=1||!numeric(a[0]))return failed("math function expects one number");double x=a[0].number(),y=0;switch(id){case M_SQRT:y=sqrt(x);break;case M_SIN:
#if UNOPYTHON_SMALL_MATH
 y=sine(x,0);break;case M_COS:y=sine(x,1);break;case M_TAN:y=sine(x,0)/sine(x,1);break;
#else
 y=sin(x);break;case M_COS:y=cos(x);break;case M_TAN:y=tan(x);break;
#endif
case M_FLOOR:y=floor(x);break;case M_CEIL:y=0-floor(-x);break;}bool integer=id==M_FLOOR||id==M_CEIL;if(!isfinite(y)||(integer&&(y<-2147483648.0||y>2147483647.0)))return failed("math domain or range error");return val(integer?INT:FLOAT,y);}
  if(id==TICKS_DIFF||id==TICKS_ADD){
    if(n!=2||!whole(a[0])||!whole(a[1]))return failed("invalid ticks arguments");
    const uint32_t x=a[0].integer(),y=a[1].integer(),mask=0x3fffffffU;
    const bool diff=id==TICKS_DIFF;
    if(x>mask||(diff?y:y+0x20000000U)>mask)return failed("invalid ticks arguments");
    int32_t r=(diff?x-y:x+y)&mask;
    return intVal(diff&&r>=0x20000000?r-0x40000000:r);
  }
  if(id==LIST_C||id==DICT_C){if(n>1||(n&&id==DICT_C&&a[0].t!=DICT)||(n&&id==LIST_C&&a[0].t!=LIST&&a[0].t!=DICT&&a[0].t!=IPTUP&&a[0].t!=ADDR&&a[0].t!=BYTES&&a[0].t!=STR))return failed("unsupported collection constructor arguments");Val out=newCollection(id==LIST_C?LIST:DICT);if(err)return val();if(n){
    // A constructor does not run user code while copying. Traverse the
    // source's existing links once instead of indexing from its head.
    if(a[0].t==LIST||a[0].t==DICT){
      bool dict=a[0].t==DICT;
      for(int cell=a[0].col()->head;cell!=CELL_END&&!err;){
        int next=cells[cell].nextCell;
        if(id==DICT_C){addItem(out,cells[cell],cells[next]);next=cells[next].nextCell;}
        else{addItem(out,cells[cell],val());if(dict)next=cells[next].nextCell;}
        cell=next;
      }
    }else for(int i=0,count=length(a[0]);i<count&&!err;i++){Val item=index(a[0],i);if(!err)addItem(out,item,val());}
  }return err?val():out;}
  if(id==SUM_C){if(n!=1||a[0].t!=LIST)return failed("sum expects a list");Val total=intVal(0);Parser q(*this,"");for(int cell=a[0].col()->head;cell!=CELL_END&&!err;cell=cells[cell].nextCell){const Val& item=cells[cell];if(!numeric(item))return failed("sum expects numeric items");total=q.calc(total,item,'+');}return total;}
  if(id==PRINT){for(int i=0;i<n;i++){if(i)io.text(" ");show(a[i]);}io.text("\n");return val();}
  if(id==INT_C||id==FLOAT_C||id==BOOL_C||id==ABS_C||id==LEN_C){if(n!=1)return failed("expected one argument");if(id==BOOL_C)return boolVal(truth(a[0]));if(id==LEN_C){int len=length(a[0]);if(len>=0)return intVal(len);return failed("len expects a sequence or dictionary");}double x=0;if(a[0].t==STR&&(id==INT_C||id==FLOAT_C)){const char* p=cstr(a[0]);while(isspace((unsigned char)*p))p++;const char* start=p;if(*p=='+'||*p=='-')p++;bool digits=false;while(isdigit((unsigned char)*p)){digits=true;p++;}if(id==FLOAT_C&&*p=='.'){p++;while(isdigit((unsigned char)*p)){digits=true;p++;}}if(!digits)return failed("invalid numeric string");if(id==FLOAT_C&&(*p=='e'||*p=='E')){p++;if(*p=='+'||*p=='-')p++;if(!isdigit((unsigned char)*p))return failed("invalid numeric string");while(isdigit((unsigned char)*p))p++;}while(isspace((unsigned char)*p))p++;if(*p)return failed("invalid numeric string");x=decimal(start);if(!isfinite(x))return failed("numeric string out of range");}else if(!numeric(a[0]))return failed("expected number");else x=a[0].number();if(id==FLOAT_C)return val(FLOAT,x);if(id==ABS_C){x=fabs(x);if(a[0].t!=FLOAT&&x>2147483647.0)return failed("integer overflow");return val(a[0].t==FLOAT?FLOAT:INT,x);}x=trunc(x);if(x<-2147483648.0||x>2147483647.0)return failed("integer overflow");return val(INT,x);}
  if(id==DAC_C){if(n!=1||((a[0].t!=PIN||a[0].aux!=0)&&!whole(a[0]))||a[0].number()!=14)return failed("DAC requires A0 (14)");Val r=val(PIN,14);r.aux=3;return r;}
  if(id==DAC_WRITE||id==DAC_U16){int top=id==DAC_WRITE?4095:65535;if(n!=1||!whole(a[0])||a[0].integer()<0||a[0].integer()>top)return failed("invalid DAC value");uint32_t value=(uint32_t)a[0].integer();if(id==DAC_U16)value=(value*4095UL+32767UL)/65535UL;io.dac(f.aux,(int)value);return val();}
  if(id==PIN_C||id==ADC_C||id==PWM_C){if(n<1||n>(id==PIN_C?3:1))return failed("invalid constructor arguments");if(a[0].t!=PIN&&!whole(a[0]))return failed("expected pin number");double pin=a[0].number();if(pin<0||pin>19)return failed("pin must be 0..19 (A0..A5 = 14..19)");if(servoPinBusy((int)pin)&&(id!=PIN_C||n>1))return failed("pin is in use by Servo");if(id==ADC_C&&(pin<14||pin>19))return failed("ADC requires A0..A5 (14..19)");if(id==PWM_C&&!(pin==3||pin==5||pin==6||pin==9||pin==10||pin==11))return failed("not a PWM pin");Val r=val(PIN,pin);r.aux=id==ADC_C?1:id==PWM_C?2:0;if(id==PIN_C&&n>=2){if(!whole(a[1])||(a[1].number()!=0&&a[1].number()!=1))return failed("invalid Pin mode");int mode=(int)a[1].number();if(n==3){if(mode!=0||!whole(a[2])||a[2].number()!=2)return failed("only Pin.PULL_UP on input supported");mode=2;}io.mode(pin,mode);}if(id==PWM_C)io.mode(pin,1);return r;}
  if((id==P_VALUE||id==P_ON||id==P_OFF||id==P_TOGGLE||id==P_READ||id==P_DUTY||id==P_IRQ)&&servoPinBusy(f.aux))return failed("pin is in use by Servo");
  if(id==P_VALUE){if(n==0)return intVal(io.read(f.aux)!=0);if(n==1&&numeric(a[0])){io.write(f.aux,truth(a[0]));return val();}}
  if((id==P_ON||id==P_OFF||id==P_TOGGLE)&&n==0){io.write(f.aux,id==P_ON?1:id==P_OFF?0:!io.read(f.aux));return val();}
  if(id==P_READ&&n==0)return intVal(io.adc(f.aux));
  if(id==P_DUTY&&n==1&&whole(a[0])&&a[0].integer()>=0&&a[0].integer()<=65535){io.pwm(f.aux,(a[0].integer()+128)/257);return val();}
  if((id==SLEEP||id==SLEEP_MS)&&n==1&&numeric(a[0])){double ms=a[0].number()*(id==SLEEP?1000:1);if(!isfinite(ms)||ms<0||ms>2147483647.0)return failed("invalid sleep duration");io.pause((uint32_t)ms);if(io.interrupted())fail("KeyboardInterrupt");return val();}
  if(id==TICKS_MS&&n==0)return intVal(io.ticks()&0x3fffffffUL);
  if(bleActive&&id>=W_ACTIVE&&id<=W_CONFIG)return failed("disable BLE before using Wi-Fi");
  if(bleActive&&id==W_START_AP)return failed("disable BLE before using Wi-Fi");
  if(id==WLAN_C&&n==1&&whole(a[0])&&(a[0].integer()==0||a[0].integer()==1))return val(WLAN,a[0].integer());
  if(webRunning&&(id==W_CONNECT||id==W_DISCONNECT||id==W_START_AP||(id==W_ACTIVE&&n)))return failed("cannot reconfigure Wi-Fi inside web handler");
  if(id==W_ACTIVE){bool& enabled=f.aux?apActive:stationActive;if(n==0)return boolVal(enabled);if(n==1&&numeric(a[0])){enabled=truth(a[0]);if(!enabled){if(f.aux&&io.wifiAPRunning()){closeAll();io.wifiStopAP();}else if(!f.aux&&!io.wifiAPRunning()){closeAll();io.wifiDisconnect();}}return val();}}
  if(id==W_CONNECT&&(!n||((n==1||n==2)&&a[0].t==STR&&(n==1||a[1].t==STR)))){if(f.aux||!stationActive)return failed("connect requires active STA_IF");char ownName[33],ownPass[64];if(!n&&!io.wifiSaved(ownName,ownPass))return failed("no saved Wi-Fi settings");const char* ssid=n?cstr(a[0]):ownName;const char* pass=n==2?cstr(a[1]):n?"":ownPass;if(!*ssid||strlen(ssid)>32||strlen(pass)>63||strpbrk(ssid,"\r\n")||strpbrk(pass,"\r\n"))return failed("invalid Wi-Fi credentials");closeAll();if(io.wifiAPRunning())io.wifiStopAP();apActive=false;if(!io.wifiConnect(ssid,pass))fail("Wi-Fi connection failed");return val();}
  if(id==W_START_AP&&n==2&&a[0].t==STR&&a[1].t==STR){if(!f.aux||!apActive)return failed("start_ap requires active AP_IF");const char* ssid=cstr(a[0]);const char* pass=cstr(a[1]);bool valid=*ssid&&strlen(ssid)<=32&&strlen(pass)>=8&&strlen(pass)<=63;for(const char* p=ssid;*p;p++)if((unsigned char)*p<32||(unsigned char)*p>=127||*p=='"'||*p=='\\')valid=false;for(const char* p=pass;*p;p++)if((unsigned char)*p<32||(unsigned char)*p>=127||*p=='"'||*p=='\\')valid=false;if(!valid)return failed("AP needs ASCII SSID and password (8..63 characters; no quotes/backslash)");closeAll();if(io.wifiAPRunning())io.wifiStopAP();else io.wifiDisconnect();stationActive=false;if(!io.wifiStartAP(ssid,pass)){io.wifiStopAP();fail("Wi-Fi AP start failed");}return val();}
  if(id==W_DISCONNECT&&n==0){if(f.aux){if(io.wifiAPRunning()){closeAll();io.wifiStopAP();}}else if(!io.wifiAPRunning()){closeAll();io.wifiDisconnect();}return val();}
  if(id==W_CONNECTED&&n==0)return boolVal(f.aux?apActive&&io.wifiAPHasClient():stationActive&&io.wifiConnected());
  if(id==W_CONFIG&&n==0){uint8_t ips[4][4];io.wifiConfig(ips);Val r=val(IPTUP);for(int i=0;i<4;i++){char b[16];snprintf(b,sizeof(b),"%u.%u.%u.%u",(unsigned)ips[i][0],(unsigned)ips[i][1],(unsigned)ips[i][2],(unsigned)ips[i][3]);r.s[i]=str(b).s[0];}return r;}
  return failed("invalid arguments or unsupported call");}

// Recursive descent; skipped operands are parsed without evaluating hardware or names.
// Every way an expression can nest passes here, so neither the documented limit
// nor the memory that is really left can be exceeded unnoticed.
bool UnoVM::enterExpr(){
 if(exprDepth>=10)return fail("expression nesting limit");
 if(io.stackLow())return fail("not enough memory for this nesting");
 ++exprDepth;return true;
}
UnoVM::Val UnoVM::Parser::expr(bool e){if(!m.enterExpr())return val();Val r=logicOr(e);--m.exprDepth;return r;}
UnoVM::Val UnoVM::Parser::logicOr(bool e){Val v=logicAnd(e);while(!m.err&&word(p,"or")){bool take=e&&!m.truth(v);Val r=logicAnd(take);if(take)v=r;}return v;}
UnoVM::Val UnoVM::Parser::logicAnd(bool e){Val v=logicNot(e);while(!m.err&&word(p,"and")){bool take=e&&m.truth(v);Val r=logicNot(take);if(take)v=r;}return v;}
UnoVM::Val UnoVM::Parser::logicNot(bool e){if(word(p,"not")){if(!m.enterExpr())return val();Val v=logicNot(e);--m.exprDepth;return e?intVal(!m.truth(v),BOOL):val();}return comparison(e);}
UnoVM::Val UnoVM::Parser::comparison(bool e){
 Val left=sum(e);bool result=true,seen=false;
 while(!m.err){
  ws(p);Comparison op=NoOp;
  switch(*p){
   case '=':if(p[1]=='='){op=Eq;p+=2;}break;
   case '!':if(p[1]=='='){op=Ne;p+=2;}break;
   case '<':if(p[1]=='='){op=Le;p+=2;}else{op=Lt;p++;}break;
   case '>':if(p[1]=='='){op=Ge;p+=2;}else{op=Gt;p++;}break;
   case 'i':if(word(p,"in"))op=In;break;
   case 'n':{const char* save=p;if(word(p,"not")&&word(p,"in"))op=NotIn;else p=save;break;}
  }
  if(op==NoOp)break;
  bool active=e&&result;Val right=sum(active);
  if(active&&!m.err)result=compare(left,right,op);
  left=right;seen=true;
 }
 return seen?boolVal(e&&result):left;
}
UnoVM::Val UnoVM::Parser::sum(bool e){
 Val v=product(e);
 while(!m.err){
  ws(p);char op=*p;if(op!='+'&&op!='-')break;++p;
  Val r=product(e);if(e&&!m.err)v=calc(v,r,op);
 }
 return v;
}
UnoVM::Val UnoVM::Parser::product(bool e){
 Val v=unary(e);
 while(!m.err){
  ws(p);char op=*p;
  if(op=='/'&&p[1]=='/'){op=FloorDiv;p+=2;}
  else if(op=='%'||op=='/'||(op=='*'&&p[1]!='*'))++p;
  else break;
  Val r=unary(e);if(e&&!m.err)v=calc(v,r,op);
 }
 return v;
}
UnoVM::Val UnoVM::Parser::unary(bool e){ws(p);if(*p=='+'||*p=='-'){char op=*p++;if(!m.enterExpr())return val();Val v=unary(e);--m.exprDepth;if(e){if(!m.numeric(v))return m.failed("expected number");double x=op=='-'?-v.number():v.number();if(v.t!=FLOAT&&(x<-2147483648.0||x>2147483647.0))return m.failed("integer overflow");return val(v.t==FLOAT?FLOAT:INT,x);}return val();}return power(e);}
UnoVM::Val UnoVM::Parser::power(bool e){Val v=atom(e);ws(p);if(!m.err&&*p=='*'&&p[1]=='*'){p+=2;if(!m.enterExpr())return val();Val r=unary(e);--m.exprDepth;if(e&&!m.err)v=calc(v,r,Power);}return v;}
__attribute__((noinline)) UnoVM::Val UnoVM::Parser::literal(bool e){Val v=val();bool binary=*p=='b';if(binary)p++;char quote=*p++;uint8_t b[192];int i=0;while(*p&&*p!='\n'&&*p!=quote&&!m.err){unsigned char c=*p++;if(c=='\\'){c=*p++;if(!c||c=='\n'){m.fail("unterminated escape");break;}if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='x'){if(!p[0]||!p[1]||!isxdigit((unsigned char)p[0])||!isxdigit((unsigned char)p[1])){m.fail("invalid hex escape");break;}char h[3]={p[0],p[1],0};c=(unsigned char)strtoul(h,nullptr,16);p+=2;}else if(c!='\\'&&c!='\''&&c!='"'){m.fail("unsupported escape");break;}}if(i>=191){m.fail("literal too long");break;}if(!binary&&!c){m.fail("NUL not supported in str");break;}b[i++]=c;}if(*p!=quote)m.fail("unterminated literal");else p++;b[i]=0;if(e&&!m.err)v=binary?m.makeBytes(b,i,true):m.str((const char*)b);return v;}
UnoVM::Val UnoVM::Parser::atom(bool e){ws(p);Val v=val();if(*p=='['){++p;if(hasComprehension(']'))v=comprehension(false,e);else{if(e)v=m.newCollection(LIST);if(!symbol(p,"]")){while(!m.err){Val item=expr(e);if(e&&!m.err)m.addItem(v,item,val());if(symbol(p,"]"))break;if(!symbol(p,",")){m.fail("expected , or ]");break;}if(symbol(p,"]"))break;}}}}
  else if(*p=='{'){++p;if(hasComprehension('}'))v=comprehension(true,e);else{if(e)v=m.newCollection(DICT);if(!symbol(p,"}")){while(!m.err){Val key=expr(e);if(!symbol(p,":")){m.fail("expected : in dictionary");break;}Val item=expr(e);if(e&&!m.err)m.putItem(v,key,item);if(symbol(p,"}"))break;if(!symbol(p,",")){m.fail("expected , or }");break;}if(symbol(p,"}"))break;}}}}
  else if(*p=='('){++p;v=expr(e);if(symbol(p,","))tuple(v,e);if(!symbol(p,")"))m.fail("expected )");}
  else if(*p=='\''||*p=='"'||(*p=='b'&&(p[1]=='\''||p[1]=='"')))v=literal(e);
  else if(isdigit((unsigned char)*p)||(*p=='.'&&isdigit((unsigned char)p[1]))){const char* start=p;while(isdigit((unsigned char)*p))p++;bool f=false;if(*p=='.'){f=true;p++;while(isdigit((unsigned char)*p))p++;}if(*p=='e'||*p=='E'){f=true;p++;if(*p=='+'||*p=='-')p++;if(!isdigit((unsigned char)*p))m.fail("invalid exponent");while(isdigit((unsigned char)*p))p++;}if(!f&&p-start>1&&*start=='0'){for(const char* q=start;q<p;q++)if(*q!='0')m.fail("leading zero in decimal integer");}if(e&&!m.err){if(f){double x=decimal(start);if(!isfinite(x))m.fail("numeric literal out of range");v=val(FLOAT,x);}else{uint32_t x=0;for(const char* q=start;q<p;q++){uint32_t d=(uint32_t)(*q-'0');if(x>(2147483647UL-d)/10){m.fail("numeric literal out of range");break;}x=x*10+d;}if(!m.err)v=intVal((int32_t)x);}}}
  else {char n[24];if(!identifier(p,n,sizeof(n)))return m.failed("expected expression");if(e){if(*n=='T'&&!strcmp(n,"True"))v=intVal(1,BOOL);else if(*n=='F'&&!strcmp(n,"False"))v=intVal(0,BOOL);else if(*n=='N'&&!strcmp(n,"None"))v=val();else if(!m.get(n,v))m.fail("unknown name");}}
  while(!m.err){ws(p);if(*p=='.'){++p;char n[24];if(!identifier(p,n,sizeof(n))){m.fail("expected attribute");break;}if(e)v=m.member(v,n);}
    else if(*p=='('){++p;Val args[6];int n=0;if(!symbol(p,")")){do{if(n==6){m.fail("maximum 6 arguments");break;}args[n++]=expr(e);if(m.err)break;if(symbol(p,")"))goto called;}while(symbol(p,","));if(!m.err)m.fail("expected , or )");}called:if(e&&!m.err)v=m.call(v,args,n);}
    else if(*p=='['){++p;Val first;ws(p);if(*p!=':')first=expr(e);if(symbol(p,":")){Val stop,step;ws(p);if(*p!=']'&&*p!=':')stop=expr(e);if(symbol(p,":")){ws(p);if(*p!=']')step=expr(e);}if(!symbol(p,"]"))m.fail("expected ]");if(e&&!m.err)v=m.slice(v,first,stop,step);}else {if(!symbol(p,"]"))m.fail("expected ]");if(e&&!m.err)v=m.subscript(v,first);}}
    else break;}return v;}
// (host, port) is an address. Three or more items, such as a colour, make a list.
__attribute__((noinline)) void UnoVM::Parser::tuple(Val& v,bool e){
  Val item=expr(e);bool more=symbol(p,",")&&(ws(p),*p!=')');
  if(!more){if(e&&!m.err){if(v.t!=STR||!m.whole(item)||item.integer()<0||item.integer()>65535)m.fail("only (host, port) tuples supported");else v=m.address(m.cstr(v),(int)item.integer());}return;}
  Val list;if(e&&!m.err){list=m.newCollection(LIST);if(!m.err)m.addItem(list,v,val());if(!m.err)m.addItem(list,item,val());}
  do{item=expr(e);if(e&&!m.err)m.addItem(list,item,val());ws(p);if(!symbol(p,","))break;ws(p);}while(!m.err&&*p!=')');
  v=list;
}
UnoVM::Val UnoVM::Parser::calc(const Val& a,const Val& b,char op){
 if(a.t==STR&&b.t==STR&&op=='+')return m.concat(a,b);
 if(!m.numeric(a)||!m.numeric(b))return m.failed("expected numeric operands");
 if(m.whole(a)&&m.whole(b)&&op!='/'&&op!=Power){
  int32_t x=a.integer(),y=b.integer();
  if(op=='%'||op==FloorDiv){
   if(!y)return m.failed("division by zero");
   if(x==INT32_MIN&&y==-1)return op=='%'?intVal(0):m.failed("numeric result out of range");
   int32_t q=x/y,r=x%y;
   if(r&&((r<0)!=(y<0))){q--;r+=y;}
   return intVal(op=='%'?r:q);
  }
#if defined(UNOPYTHON_THUMB_MATH) && defined(__ARM_ARCH_7EM__) && defined(__thumb2__)
  int32_t z;
  if(!unoThumbChecked(x,y,op,&z))return m.failed("numeric result out of range");
#elif defined(__clang__) || (defined(__GNUC__) && __GNUC__ >= 5)
  int32_t z;
  if(op=='+'?__builtin_add_overflow(x,y,&z):
     op=='-'?__builtin_sub_overflow(x,y,&z):
             __builtin_mul_overflow(x,y,&z))return m.failed("numeric result out of range");
#else
  int64_t z=op=='+'?int64_t(x)+y:op=='-'?int64_t(x)-y:int64_t(x)*y;
  if(z<INT32_MIN||z>INT32_MAX)return m.failed("numeric result out of range");
#endif
  return intVal((int32_t)z);
 }
 double x=a.number(),y=b.number(),z=0;bool f=a.t==FLOAT||b.t==FLOAT;
 if(op=='+')z=x+y;
 else if(op=='-')z=x-y;
 else if(op=='*')z=x*y;
 else if(op==Power){z=powerNumber(x,y);f=f||y<0;}
 else{
  if(y==0)return m.failed("division by zero");
  if(op=='/'){z=x/y;f=true;}
  else if(op==FloorDiv)z=floor(x/y);
  else z=x-floor(x/y)*y;
 }
 if(!isfinite(z)||(!f&&(z<-2147483648.0||z>2147483647.0)))return m.failed("numeric result out of range");
 return val(f?FLOAT:INT,z);
}
bool UnoVM::Parser::compare(const Val& a,const Val& b,Comparison op){
 if(op==In||op==NotIn)return m.contains(b,a)==(op==In);
 if(op==Eq||op==Ne)return m.equal(a,b)==(op==Eq);
 int c;
 if(m.whole(a)&&m.whole(b))c=a.integer()<b.integer()?-1:a.integer()>b.integer()?1:0;
 else if(m.numeric(a)&&m.numeric(b))c=a.number()<b.number()?-1:a.number()>b.number()?1:0;
 else if(a.t==STR&&b.t==STR)c=strcmp(m.cstr(a),m.cstr(b));
 else if(a.t==BYTES&&b.t==BYTES){
  size_t n=a.bytes()->len<b.bytes()->len?a.bytes()->len:b.bytes()->len;
  c=memcmp(m.byteData(*a.bytes()),m.byteData(*b.bytes()),n);
  if(!c)c=(int)a.bytes()->len-(int)b.bytes()->len;
 }else return m.fail("incomparable operands");
 return op==Lt?c<0:op==Gt?c>0:op==Le?c<=0:c>=0;
}

// The code of a line without its indentation and comment; p moves to the next line.
static bool codeLine(const char*& p,const char*& first,const char*& stop,const char*& eol){
 const char* start=p;while(*p&&*p!='\n')p++;
 eol=p;if(*p)p++;
 first=start;while(first<eol&&*first==' ')first++;
 char quote=0;stop=eol;
 for(const char* c=first;c<eol;c++){
  if(quote){if(*c=='\\'&&c+1<eol){c++;continue;}if(*c==quote)quote=0;}
  else if(*c=='\''||*c=='"')quote=*c;else if(*c=='#'){stop=c;break;}
 }
 const char* content=first;while(content<stop&&(*content==' '||*content=='\t'||*content=='\r'))content++;
 return content<stop;
}
int UnoVM::codeLines(const char* p,int limit){
 int n=0;const char *first,*stop,*eol;
 while(*p&&n<=limit)n+=codeLine(p,first,stop,eol);
 return n;
}
int UnoVM::codeLines(const Text& text,int limit){
 int n=0;const char *first,*stop,*eol;
 for(int i=0;i<text.count;i++)for(const char *p=text.at(text.parts[i]),*last=p+Text::length(text.parts[i]);p<last&&n<=limit;)n+=codeLine(p,first,stop,eol);
 return n;
}
// Describe each line that holds code. Finding the ends of the blocks takes linear
// time: the blocks still open are linked through the field that later holds the end.
bool UnoVM::prepare(int entries){
 lineCount=0;int physical=0;
 auto refuse=[&](const char* why){fail(why);errLine=physical;return false;};
 constexpr int none=511;int open=none;
 auto close=[&](int indent){
  while(open!=none&&lines[open].indent()>=indent){int outer=lines[open].block();lines[open].setBlock(lineCount==open+1?0:lineCount);open=outer;}
 };
 for(int i=0;i<source.count;i++)for(const char *from=source.at(source.parts[i]),*p=from,*last=p+Text::length(source.parts[i]);p<last;){
  const char *start=p,*first,*stop,*eol;physical++;
  bool code=codeLine(p,first,stop,eol);
  if(eol-start>=MAXLINE)return refuse("line too long (191 bytes max)");
  if(first<eol&&*first=='\t')return refuse("use spaces for indentation");
  if(!code)continue;
  if(lineCount==entries)return refuse(entries==MAXLINES?"maximum 96 nonempty lines":"maximum 500 nonempty lines");
  int indent=int(first-start);close(indent);
  lines[lineCount].bits=((source.parts[i]&0x7fffu)+uint32_t(first-from))|uint32_t(indent)<<15;
  lines[lineCount].setBlock(open);open=lineCount++;
 }
 close(0);
 return true;
}
// The line number an editor shows, for a line of the table.
int UnoVM::physicalLine(int line) const{
 int n=0;if(line<0||line>=lineCount)return 1;
 const char *first,*stop,*eol;
 // Count, as a text may use the same place of the Flash more than once.
 for(int i=0;i<source.count;i++)for(const char *p=source.at(source.parts[i]),*last=p+Text::length(source.parts[i]);p<last;){
  n++;if(codeLine(p,first,stop,eol)&&!line--)return n;
 }
 return n;
}
int UnoVM::blockEnd(int first,int parent){if(first>=lineCount||lines[first].indent()<=parent)return first;
 if(first>0&&lines[first-1].indent()==parent)return lines[first-1].block();
 int j=first;while(j<lineCount&&lines[j].indent()>parent)j++;return j;}
bool UnoVM::executeLong(const char* text,uint32_t* table,int entries){
 const size_t length=strlen(text);const uint32_t whole=Text::part(0,length<size_t(LONG_SOURCE)?length:size_t(LONG_SOURCE));
 return executeText({text,nullptr,&whole,1},table,entries);
}
bool UnoVM::executeText(const Text& text,uint32_t* table,int entries){
 static_assert(sizeof(Line)==sizeof(uint32_t),"one word per line");
 return execute(text,reinterpret_cast<Line*>(table),entries<LONG_LINES?entries:LONG_LINES,LONG_SOURCE,false);
}
// Apart from the function below, whose callers must not pay for this table.
__attribute__((noinline)) bool UnoVM::execute(const char* text,bool interactive){
 Line table[MAXLINES];const size_t length=strlen(text);const uint32_t whole=Text::part(0,length<size_t(SOURCE)?length:size_t(SOURCE));
 return execute({text,nullptr,&whole,1},table,MAXLINES,SOURCE,interactive);
}
__attribute__((noinline)) bool UnoVM::execute(const Text& text,Line* table,int entries,size_t limit,bool interactive){lines=table;source=text;size_t total=0;for(int i=0;i<text.count;i++)total+=Text::length(text.parts[i]);lineCount=0;io.beginRun();clearIRQ();webId=0;routeCount=0;funcCount=classCount=0;compactStrings();stringPeak=used;bytePeak=byteHigh;cellPeak=cellCount;if(++runGeneration==0)++runGeneration;webRunning=false;err=nullptr;errLine=0;currentLine=0;exprDepth=blockDepth=0;frameCount=funcCount=0;if(total>=limit)return fail("source too large");if(!prepare(entries)||!lineCount){lines=nullptr;lineCount=0;return !err;}Result r=run(0,lineCount,0,interactive);if(!err&&r.flow!=NORMAL)fail("break/continue/return outside appropriate block");clearIRQ();if(err&&errKind==E_INTERRUPT)stopOutputs();webId=0;routeCount=0;collect();lines=nullptr;lineCount=0;return !err;}
UnoVM::Result UnoVM::run(int first,int last,int indent,bool interactive){if(++blockDepth>12){--blockDepth;return failure("block nesting limit");}if(io.stackLow()){--blockDepth;return failure("not enough memory for this nesting");}Result r={NORMAL,val()};for(int i=first;i<last&&!err;){currentLine=i;if(io.interrupted()){fail("KeyboardInterrupt");break;}dispatchIRQ();if(err)break;if(lines[i].indent()!=indent){fail("unexpected indentation");break;}r=statement(i,last,indent,interactive);if(r.flow!=NORMAL)break;maybeCompactStrings();}--blockDepth;if(err)r.flow=FAILED;return r;}
UnoVM::Val UnoVM::functionCall(int index,Val* a,int n){if(index>=funcCount)return failed("function is only valid in its source run");Func& f=funcs[index];if(f.owner&&(n<1||!instanceOf(a[0],f.owner-1)))return failed("method requires an instance of its class");if(n!=f.argc)return failed("wrong number of function arguments");if(frameCount>=3)return failed("function call depth limit");
 int saved=currentLine;
#if UNOPYTHON_TINY_RAM
 // Reserve space only while a user function is running. Keep the caller
 // reachable through this invocation, including for nested callbacks.
 if(io.stackLow())return failed("not enough memory for this nesting");
 Frame local{};
 Frame* caller=activeFrame;
 activeFrame=&local;
 ++frameCount;
#else
 Frame& frame=frames[frameCount++];frame.count=0;
#endif
 for(int i=0;i<n;i++)set(strings+f.args[i],a[i]);
 Result r=run(f.first,f.end,lines[f.first].indent(),false);
#if UNOPYTHON_TINY_RAM
 activeFrame=caller;
#else
 for(auto& g:frame.vars)g=val();
 frame.count=0;
#endif
 --frameCount;currentLine=saved;
 if(r.flow==BREAK||r.flow==CONTINUE)fail("loop control outside loop");return r.flow==RETURN?r.value:val();}
static char assignment(const char*& p){
 if(*p=='='&&p[1]!='='){++p;return '=';}
 if(*p&&p[1]=='='&&strchr("+-*/%",*p)){char op=*p;p+=2;return op;}
 return 0;
}
// A leaf has no block end to store. After a successful global assignment,
// reuse its 9 bits for a slot (5 bits) and RHS offset (4 bits). A zero
// offset means uncached. Never retain a pointer across runs or frame calls.
UnoVM::Result UnoVM::assignLine(int start,const char* name,const char* rhs,char op,Val* slot){
 Parser q(*this,rhs);Val v=q.expr();
 if(!err&&!end(q.p))fail("unexpected text after assignment");
 if(err)return failure();
 if(op!='='){
  Val old;
  if(!slot&&!get(name,old))return failure("unknown name");
  v=q.calc(slot?*slot:old,v,op);
  if(err)return failure();
 }
 if(v.t==NATIVE&&v.integer()>=FUNC_ID&&v.integer()<FUNC_ID+FUNCS)return failure("function aliases not supported");
 if(!slot){
  slot=variableSlot(name);if(!slot)return failure();
  if(!frameCount&&slot-globals<32&&!lines[start].block()){
   int offset=rhs-lineText(start);
   if(offset<16)lines[start].setBlock(int(slot-globals)*16+offset);
  }
 }
 *slot=v;return {NORMAL,val()};
}
UnoVM::Result UnoVM::statement(int& i,int last,int indent,bool interactive){const int start=i++;const char* p=lineText(start);
  if(!frameCount&&(i==lineCount||lines[i].indent()<=indent)){
   unsigned cached=lines[start].block();
   if(cached){
    const char* rhs=p+(cached&15);
    char op=strchr("+-*/%",rhs[-2])?rhs[-2]:'=';
    return assignLine(start,nullptr,rhs,op,globals+(cached>>4));
   }
  }
  ws(p);Result ok={NORMAL,val()};
  auto body=[&](int head,int& stop)->bool{stop=blockEnd(head+1,indent);if(stop==head+1||stop>last)return fail("expected indented block");return true;};
  if(*p=='c'&&word(p,"class"))return classStatement(i,last,indent,p);
  if(*p=='t'&&word(p,"try"))return tryStatement(i,last,indent,p);
  if(*p=='r'&&word(p,"raise"))return raiseStatement(p);
  if(*p=='i'&&word(p,"if")){bool taken=false;int h=start;bool isElse=false;while(true){currentLine=h;bool take=false;if(isElse){if(!colon(p))return failure("expected :");take=!taken;}else{Parser q(*this,p);Val v=q.expr(!taken);if(!err&&!colon(q.p))fail("expected :");if(err)return failure();take=!taken&&truth(v);}int stop;if(!body(h,stop))return failure();i=stop;if(take){taken=true;Result r=run(h+1,stop,lines[h+1].indent(),false);if(r.flow!=NORMAL)return r;}if(isElse||i>=last||lines[i].indent()!=indent)break;const char* next=lineText(i);if(word(next,"elif")){h=i;p=next;}else if(word(next,"else")){h=i;p=next;isElse=true;}else break;}return ok;}
  if(*p=='w'&&word(p,"while")){int stop;if(!body(start,stop))return failure();i=stop;while(!err){maybeCompactStrings();currentLine=start;if(io.interrupted()){fail("KeyboardInterrupt");break;}Parser q(*this,p);Val v=q.expr();if(!err&&!colon(q.p))fail("expected :");if(err||!truth(v))break;Result r=run(start+1,stop,lines[start+1].indent(),false);if(r.flow==BREAK)break;if(r.flow==RETURN||r.flow==FAILED)return r;}return err?failure():ok;}
  if(*p=='f'&&word(p,"for")){char name[24];if(!identifier(p,name,sizeof(name))||!word(p,"in") )return failure("expected for name in iterable:");const char* saved=p;if(!word(p,"range")||!symbol(p,"(")){p=saved;Parser q(*this,p);Val iterable=q.expr();if(!err&&!colon(q.p))fail("expected :");if(err)return failure();if(length(iterable)<0)return failure("for expects an iterable");int stop;if(!body(start,stop))return failure();i=stop;int initial=length(iterable);Val* loopVar=nullptr;for(int j=0;j<length(iterable);j++){maybeCompactStrings(&iterable);currentLine=start;if(io.interrupted())return failure("KeyboardInterrupt");if(iterable.t==DICT&&iterable.col()->len!=initial)return failure("dictionary changed size during iteration");Val item=(iterable.t==LIST||iterable.t==DICT)?iterationItem(iterable,j):index(iterable,j);if(err)return failure();if(!loopVar)loopVar=variableSlot(name);if(!loopVar)return failure();*loopVar=item;Result r=run(start+1,stop,lines[start+1].indent(),false);if(r.flow==BREAK)break;if(r.flow==RETURN||r.flow==FAILED)return r;if(iterable.t==DICT&&iterable.col()->len!=initial)return failure("dictionary changed size during iteration");}return ok;}Parser q(*this,p);Val a[3];int n=0;do{if(n==3)return failure("range expects 1..3 arguments");a[n++]=q.expr();}while(!err&&symbol(q.p,","));if(err)return failure();if(!symbol(q.p,")")||!colon(q.p))return failure("expected ): after range");for(int j=0;j<n;j++)if(!whole(a[j]))return failure("range expects integers");int64_t x=n==1?0:a[0].integer(),limit=a[n==1?0:1].integer(),step=n==3?a[2].integer():1;if(!step)return failure("range step cannot be zero");int stop;if(!body(start,stop))return failure();i=stop;Val* loopVar=nullptr;for(;step>0?x<limit:x>limit;x+=step){maybeCompactStrings();currentLine=start;if(io.interrupted())return failure("KeyboardInterrupt");if(!loopVar)loopVar=variableSlot(name);if(!loopVar)return failure();*loopVar=intVal((int32_t)x);Result r=run(start+1,stop,lines[start+1].indent(),false);if(r.flow==BREAK)break;if(r.flow==RETURN||r.flow==FAILED)return r;}return ok;}
  if(*p=='d'&&word(p,"def")){if(indent||frameCount)return failure("only top-level def supported");return defineFunction(start,last,indent,p,0,i)?ok:failure();}
  if(*p=='b'&&word(p,"break")){if(!end(p))return failure("unexpected text after break");return {BREAK,val()};}if(*p=='c'&&word(p,"continue")){if(!end(p))return failure("unexpected text after continue");return {CONTINUE,val()};}if(*p=='r'&&word(p,"return")){if(!frameCount)return failure("return outside function");if(end(p))return {RETURN,val()};Parser q(*this,p);Val v=q.expr();if(!err&&!end(q.p))fail("unexpected text after return");return {err?FAILED:RETURN,v};}if(*p=='p'&&word(p,"pass")){if(!end(p))return failure("unexpected text after pass");return ok;}
  if(*p=='i'&&word(p,"import")){char n[24];if(!identifier(p,n,sizeof(n)))return failure("expected module name");int mod=module(n);if(!mod)return failure("unknown module");char alias[24];strcpy(alias,n);if(word(p,"as")&&!identifier(p,alias,sizeof(alias)))return failure("expected import alias");if(!end(p))return failure("only single module import supported");return set(alias,val(MOD,mod))?ok:failure();}
  if(*p=='f'&&word(p,"from")){char n[24],name[24];if(!identifier(p,n,sizeof(n))||!word(p,"import"))return failure("expected from module import name");int mod=module(n);if(!mod)return failure("unknown module");do{if(!identifier(p,name,sizeof(name)))return failure("expected imported name");Val v=member(val(MOD,mod),name);char alias[24];strcpy(alias,name);if(word(p,"as")&&!identifier(p,alias,sizeof(alias)))return failure("expected import alias");if(err||!set(alias,v))return failure();}while(symbol(p,","));if(!end(p))return failure("unexpected import syntax");return ok;}
  const char* a=p;char name[24];if(identifier(a,name,sizeof(name))){ws(a);if(*a=='.'){
 const char* after=a+1;char attr[24];if(identifier(after,attr,sizeof attr)){ws(after);char op=assignment(after);if(op){
  Parser rhs(*this,after);Val v=rhs.expr();if(!err&&!end(rhs.p))fail("unexpected text after attribute assignment");if(err)return failure();Val target;if(!get(name,target))return failure("unknown name");
  if(op!='='){Val old=objectMember(target,attr);if(err)return failure();v=rhs.calc(old,v,op);}
  return !err&&putAttribute(target,attr,v)?ok:failure();
 }}}
 if(*a=='['){const char* scan=a;int depth=0;char quote=0;do{char c=*scan++;if(quote){if(c=='\\'&&*scan)scan++;else if(c==quote)quote=0;}else if(c=='\''||c=='"')quote=c;else if(c=='#')break;else if(c=='[')depth++;else if(c==']')depth--;if(!depth&&!quote){ws(scan);if(*scan!='[')break;}}while(*scan&&*scan!='\n');if(!depth&&!quote&&*scan=='='&&scan[1]!='='){Parser rhs(*this,scan+1);Val item=rhs.expr();if(!err&&!end(rhs.p))fail("unexpected text after assignment");if(err)return failure();Val target;if(!get(name,target))return failure("unknown name");Parser q(*this,a);Val key;while(symbol(q.p,"[")){key=q.expr();if(!symbol(q.p,"]"))return failure("expected ]");if(err)return failure();const char* next=q.p;ws(next);if(*next!='[')break;target=subscript(target,key);if(err)return failure();}if(!symbol(q.p,"="))return failure("expected =");return !err&&putItem(target,key,item)?ok:failure();}}
 char op=assignment(a);
 if(op){
  if(!strcmp(name,"True")||!strcmp(name,"False")||!strcmp(name,"None"))return failure("cannot assign to constant");
  return assignLine(start,name,a,op,nullptr);
 }}
  Parser q(*this,p);Val v=q.expr();if(!err&&!end(q.p))fail("unexpected text after expression");if(err)return failure();if(interactive&&v.t!=NONE){show(v,true);io.text("\n");}return ok;
}
