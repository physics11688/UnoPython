#include "UnoVM.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>

UnoVM::Val UnoVM::val(Type t,double n){Val v={};v.t=t;v.n=n;return v;}
void UnoVM::reset(){if(bleActive){io.bleEnd();bleActive=false;}clearIRQ();clearServos();closeAll();for(auto& g:globals)g=val();for(auto& f:frames){for(auto& g:f.vars)g=val();f.count=0;}globalCount=frameCount=funcCount=classCount=0;clearCollections();byteHigh=0;used=1;strings[0]=0;clearStringCache();err=nullptr;errLine=0;stationActive=true;apActive=false;webId=0;routeCount=0;webRunning=false;}
bool UnoVM::fail(const char* s){if(!err){err=s;errLine=currentLine;errKind=classifyError(s);}return false;}
bool UnoVM::numeric(const Val& v){return oneOf(v.t,1UL<<INT|1UL<<FLOAT|1UL<<BOOL);}
bool UnoVM::whole(const Val& v){return (v.t==INT||v.t==BOOL)&&v.n>=-2147483648.0&&v.n<=2147483647.0;}
bool UnoVM::truth(const Val& v){if(v.t==NONE)return false;if(numeric(v))return v.n!=0;if(v.t==STR)return *cstr(v)!=0;if(v.t==BYTES)return v.bytes->len!=0;if(v.t==LIST||v.t==DICT)return v.col->len!=0;return true;}
const char* UnoVM::cstr(const Val& v){return strings+v.s[0];}
void UnoVM::clearStringCache(){for(auto& entry:stringCache)entry=0xffff;}
UnoVM::Val UnoVM::str(const char* s){
 Val v=val(STR);size_t n=0;uint32_t hash=2166136261UL;
 for(;s[n];n++)hash=(hash^(uint8_t)s[n])*16777619UL;
 uint16_t& cached=stringCache[hash&15];
 if(cached<used&&!strcmp(s,strings+cached)){v.s[0]=cached;return v;}
 for(uint16_t i=0;i<used;i+=strlen(strings+i)+1)if(!strcmp(s,strings+i)){cached=v.s[0]=i;return v;}
 ++n;if(n>sizeof(strings)-used){fail("string pool full; use :reset");return val();}
 cached=v.s[0]=used;memcpy(strings+used,s,n);used+=n;return v;
}
void UnoVM::show(Val v,bool repr,int depth){switch(v.t){case LIST:case DICT:showCollection(v,depth);break;case INSTANCE:io.text("<instance>");break;case CLASS:io.text("<class>");break;case BLEOBJ:io.text("<BLE>");break;case BOUND_METHOD:io.text("<bound method>");break;case NONE:io.text("None");break;case BOOL:io.text(v.n?"True":"False");break;case INT:case FLOAT:io.number(v.n,v.t==FLOAT);break;case STR:if(repr)io.text("'");io.text(cstr(v));if(repr)io.text("'");break;case PIN:io.text(v.aux==1?"ADC(":v.aux==2?"PWM(":v.aux==3?"DAC(":"Pin(");io.number(v.n,false);io.text(")");break;case SERVO:io.text("<Servo>");break;case WLAN:io.text("<WLAN>");break;case SOCK:io.text("<socket>");break;case RESPONSE:io.text("<HTTP response>");break;case BYTES:{io.text("b'");for(unsigned i=0;i<v.bytes->len;i++){unsigned c=v.bytes->data[i];char b[5];if(c>=32&&c<127&&c!='\\'&&c!='\''){b[0]=(char)c;b[1]=0;}else snprintf(b,sizeof b,"\\x%02x",c);io.text(b);}io.text("'");break;}case ADDR:case ACCEPTED:case DGRAM:io.text("(");show(index(v,0),true);io.text(", ");show(index(v,1),true);io.text(")");break;case IPTUP:io.text("(");for(int i=0;i<4;i++){if(i)io.text(", ");io.text("'");io.text(strings+v.s[i]);io.text("'");}io.text(")");break;default:io.text("<builtin>");}}
bool UnoVM::identStart(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
bool UnoVM::identChar(char c){return identStart(c)||(c>='0'&&c<='9');}
void UnoVM::ws(const char*& p){while(*p==' '||*p=='\t'||*p=='\r')p++;}
bool UnoVM::word(const char*& p,const char* w){ws(p);if(*p!=*w)return false;const char* q=p;while(*w&&*q==*w){++q;++w;}if(*w||identChar(*q))return false;p=q;return true;}
bool UnoVM::symbol(const char*& p,const char* s){ws(p);if(*p!=*s)return false;const char* q=p+1;while(*++s){if(*q++!=*s)return false;}p=q;return true;}
bool UnoVM::identifier(const char*& p,char* out,size_t cap){ws(p);if(!identStart(*p))return false;const char* a=p++;while(identChar(*p))p++;size_t n=p-a;if(n>=cap)return false;memcpy(out,a,n);out[n]=0;return true;}
bool UnoVM::end(const char* p){ws(p);return !*p;}
bool UnoVM::colon(const char* p){return symbol(p,":")&&end(p);}
static inline bool sameName(const char* a,const char* b){return *a==*b&&!strcmp(a,b);}
bool UnoVM::get(const char* n,Val& v){if(frameCount){Frame& f=frames[frameCount-1];for(int i=f.count-1;i>=0;--i)if(sameName(n,strings+f.names[i])){v=f.vars[i];return true;}}for(int i=globalCount-1;i>=0;--i)if(sameName(n,strings+globalNames[i])){v=globals[i];return true;}
  const char* names[]={"print","int","float","bool","abs","len","list","dict","sum","str","min","max"};int ids[]={PRINT,INT_C,FLOAT_C,BOOL_C,ABS_C,LEN_C,LIST_C,DICT_C,SUM_C,STR_C,MIN_C,MAX_C};for(unsigned i=0;i<sizeof(ids)/sizeof(ids[0]);i++)if(!strcmp(n,names[i])){v=val(NATIVE,ids[i]);return true;}for(int i=0;i<funcCount;i++)if(!funcs[i].owner&&!strcmp(n,strings+funcs[i].name)){v=val(NATIVE,100+i);v.tag=runGeneration;return true;}for(int i=0;i<classCount;i++)if(!strcmp(n,strings+classes[i].name)){v=val(CLASS,i);v.tag=runGeneration;return true;}return false;}
// Variable arrays never move during a script run. A loop can reuse its slot
// across iterations, including string compaction and nested function calls.
UnoVM::Val* UnoVM::variableSlot(const char* n){
  Val* a=frameCount?frames[frameCount-1].vars:globals;
  uint16_t* names=frameCount?frames[frameCount-1].names:globalNames;
  uint8_t& count=frameCount?frames[frameCount-1].count:globalCount;
  for(int i=count-1;i>=0;--i)if(sameName(strings+names[i],n))return a+i;
  if(count>=(frameCount?8:24)){fail("variable table full");return nullptr;}
  Val name=str(n);if(err)return nullptr;names[count]=name.s[0];return a+count++;
}
bool UnoVM::set(const char* n,Val v){Val* slot=variableSlot(n);if(!slot)return false;*slot=v;return true;}
UnoVM::Val UnoVM::member(Val v,const char* n){if(v.t==INSTANCE||v.t==CLASS)return objectMember(v,n);if(v.t==LIST||v.t==DICT)return collectionMember(v,n);if(v.t==MOD){if(v.n==MACHINE){if(!strcmp(n,"Pin"))return val(NATIVE,PIN_C);if(!strcmp(n,"ADC"))return val(NATIVE,ADC_C);if(!strcmp(n,"DAC"))return val(NATIVE,DAC_C);if(!strcmp(n,"PWM"))return val(NATIVE,PWM_C);if(!strcmp(n,"Servo"))return val(NATIVE,SERVO_C);if(!strcmp(n,"I2C"))return val(NATIVE,I2C_C);if(!strcmp(n,"SPI"))return val(NATIVE,SPI_C);if(!strcmp(n,"UART"))return val(NATIVE,UART_C);}if(v.n==TIME){if(!strcmp(n,"sleep"))return val(NATIVE,SLEEP);if(!strcmp(n,"sleep_ms"))return val(NATIVE,SLEEP_MS);if(!strcmp(n,"ticks_ms"))return val(NATIVE,TICKS_MS);if(!strcmp(n,"ticks_diff"))return val(NATIVE,TICKS_DIFF);if(!strcmp(n,"ticks_add"))return val(NATIVE,TICKS_ADD);}if(v.n==NETWORK){if(!strcmp(n,"WLAN"))return val(NATIVE,WLAN_C);if(!strcmp(n,"STA_IF"))return val(INT,0);if(!strcmp(n,"AP_IF"))return val(INT,1);}}
  if(v.t==MOD&&v.n==BLUETOOTH&&!strcmp(n,"BLE"))return val(NATIVE,BLE_C);
  if(v.t==BLEOBJ){const char* names[]={"active","advertise","stop_advertising","connected","read","write","poll"};for(int i=0;i<7;i++)if(!strcmp(n,names[i]))return val(NATIVE,BLE_ACTIVE+i);}
  if(v.t==MOD&&v.n==MATH){if(!strcmp(n,"pi"))return val(FLOAT,3.14159265358979323846);if(!strcmp(n,"e"))return val(FLOAT,2.71828182845904523536);const char* names[]={"sqrt","sin","cos","tan","floor","ceil"};for(int i=0;i<6;i++)if(!strcmp(n,names[i]))return val(NATIVE,M_SQRT+i);}
  if(v.t==MOD&&v.n==WEBSERVER&&!strcmp(n,"Server"))return val(NATIVE,WEB_C);
  if(v.t==SERVO){int id=!strcmp(n,"write")?SERVO_WRITE:!strcmp(n,"write_us")?SERVO_US:!strcmp(n,"read")?SERVO_READ:!strcmp(n,"read_us")?SERVO_READ_US:!strcmp(n,"detach")||!strcmp(n,"deinit")?SERVO_DETACH:0;if(id){Val r=val(NATIVE,id);r.tag=v.tag;return r;}}
  if(v.t==WEB){int id=!strcmp(n,"route")?WEB_ROUTE:!strcmp(n,"run")?WEB_RUN:!strcmp(n,"serve_once")?WEB_ONCE:0;if(id){Val r=val(NATIVE,id);r.tag=v.tag;return r;}}
  if(v.t==MOD&&v.n==SOCKET){if(!strcmp(n,"socket"))return val(NATIVE,S_C);if(!strcmp(n,"AF_INET"))return val(INT,2);if(!strcmp(n,"SOCK_STREAM"))return val(INT,1);if(!strcmp(n,"SOCK_DGRAM"))return val(INT,2);}
  if(v.t==MOD&&v.n==REQUESTS){if(!strcmp(n,"get"))return val(NATIVE,H_GET);if(!strcmp(n,"post"))return val(NATIVE,H_POST);}
  if(v.t==SOCK||v.t==RESPONSE){int k=netSlot(v.tag);if(k<0)return val();if(v.t==RESPONSE&&!strcmp(n,"status_code"))return val(INT,nets[k].status);int id=0;if(v.t==SOCK){const char* names[]={"connect","bind","listen","accept","send","sendall","recv","sendto","recvfrom","close","settimeout"};for(int i=0;i<11;i++)if(!strcmp(n,names[i]))id=S_CONNECT+i;}else{if(!strcmp(n,"read"))id=H_READ;if(!strcmp(n,"close"))id=H_CLOSE;}if(id){Val r=val(NATIVE,id);r.tag=v.tag;return r;}}
  if(v.t==BYTES&&!strcmp(n,"decode")){Val r=v;r.aux=1;return r;}
  if(v.t==STR&&!strcmp(n,"encode")){Val r=v;r.aux=1;return r;}
  if(v.t==NATIVE&&v.n==PIN_C){if(!strcmp(n,"IN"))return val(INT,0);if(!strcmp(n,"OUT"))return val(INT,1);if(!strcmp(n,"PULL_UP"))return val(INT,2);if(!strcmp(n,"IRQ_RISING"))return val(INT,1);if(!strcmp(n,"IRQ_FALLING"))return val(INT,2);}
  int id=0;if(v.t==BUS){if(v.n==1){if(!strcmp(n,"writeto"))id=I_WRITE;if(!strcmp(n,"readfrom"))id=I_READ;if(!strcmp(n,"writeto_mem"))id=I_WRITEMEM;if(!strcmp(n,"readfrom_mem"))id=I_READMEM;if(!strcmp(n,"scan"))id=I_SCAN;}if(v.n==2){if(!strcmp(n,"write"))id=SP_WRITE;if(!strcmp(n,"read"))id=SP_READ;if(!strcmp(n,"transfer"))id=SP_TRANSFER;}if(v.n==3){if(!strcmp(n,"write"))id=U_WRITE;if(!strcmp(n,"read"))id=U_READ;if(!strcmp(n,"any"))id=U_ANY;}}if(v.t==PIN){if(v.aux==0){if(!strcmp(n,"value"))id=P_VALUE;if(!strcmp(n,"on"))id=P_ON;if(!strcmp(n,"off"))id=P_OFF;if(!strcmp(n,"toggle"))id=P_TOGGLE;if(!strcmp(n,"irq"))id=P_IRQ;}if(v.aux==1&&!strcmp(n,"read_u16"))id=P_READ;if(v.aux==2&&!strcmp(n,"duty_u16"))id=P_DUTY;if(v.aux==3){if(!strcmp(n,"write"))id=DAC_WRITE;if(!strcmp(n,"write_u16"))id=DAC_U16;}}
  if(v.t==WLAN){if(!strcmp(n,"active"))id=W_ACTIVE;if(!strcmp(n,"connect"))id=W_CONNECT;if(!strcmp(n,"disconnect"))id=W_DISCONNECT;if(!strcmp(n,"isconnected"))id=W_CONNECTED;if(!strcmp(n,"ifconfig"))id=W_CONFIG;if(!strcmp(n,"start_ap"))id=W_START_AP;}
  if(id){Val r=val(NATIVE,id);r.aux=(uint8_t)v.n;return r;}fail("unknown attribute");return val();}
// Functions with large local buffers stay out of line: call(), calc() and atom()
// are recursive, and every nested level would otherwise carry the buffers.
__attribute__((noinline)) UnoVM::Val UnoVM::decodeBytes(const Val& f){char b[MAX_PACKET+1];memcpy(b,f.bytes->data,f.bytes->len);b[f.bytes->len]=0;return str(b);}
__attribute__((noinline)) UnoVM::Val UnoVM::concat(const Val& a,const Val& b){char tmp[192];size_t x=strlen(cstr(a)),y=strlen(cstr(b));if(x+y>=sizeof(tmp)){fail("string too long");return val();}memcpy(tmp,cstr(a),x);memcpy(tmp+x,cstr(b),y+1);return str(tmp);}
UnoVM::Val UnoVM::call(const Val& f,Val* a,int n){int fid=(int)f.n;if(f.t==NATIVE&&fid>=100&&fid<106){if(f.tag!=runGeneration){fail("function is only valid in its source run");return val();}return functionCall(fid-100,a,n);}return callNative(f,a,n);}
__attribute__((noinline)) UnoVM::Val UnoVM::callNative(Val f,Val* a,int n){if(f.t==CLASS||f.t==BOUND_METHOD)return objectCall(f,a,n);if(f.t==COLMETHOD)return collectionCall(f,a,n);if((f.t==BYTES||f.t==STR)&&f.aux==1){if(n!=0){fail("encode/decode accepts no arguments");return val();}if(f.t==STR)return makeBytes((const uint8_t*)cstr(f),strlen(cstr(f)));if(memchr(f.bytes->data,0,f.bytes->len)){fail("NUL cannot be decoded into UnoPython str");return val();}return decodeBytes(f);}if(f.t!=NATIVE){fail("object is not callable");return val();}int id=(int)f.n;if(id>=100&&id<106){if(f.tag!=runGeneration){fail("function is only valid in its source run");return val();}return functionCall(id-100,a,n);}if(id>=BLE_C&&id<=BLE_POLL)return bleCall(id,a,n);if(id==I_SCAN)return peripheralCall(id,f,a,n);if(id>=SERVO_C&&id<=SERVO_DETACH)return servoCall(id,f,a,n);if(id>=WEB_C&&id<W_START_AP)return webCall(id,f,a,n);if(id>=I2C_C&&id<W_START_AP)return peripheralCall(id,f,a,n);if(id>=S_C&&id<W_START_AP)return netCall(id,f,a,n);
  if(id==STR_C){if(n!=1){fail("str expects one argument");return val();}return scalarString(a[0]);}
  if(id==MIN_C||id==MAX_C){if(n<1||(n==1&&a[0].t!=LIST)){fail("min/max expects a numeric list or multiple numbers");return val();}int count=n==1?a[0].col->len:n;if(!count){fail("min/max of empty list");return val();}Val best;int cell=n==1?a[0].col->head:CELL_END;for(int i=0;i<count;i++){const Val& item=n==1?cells[cell]:a[i];if(n==1)cell=links[cell];if(!numeric(item)){fail("min/max expects numeric items");return val();}if(!i||(id==MIN_C?item.n<best.n:item.n>best.n))best=item;}return best;}
  if(id>=M_SQRT&&id<=M_CEIL){if(n!=1||!numeric(a[0])){fail("math function expects one number");return val();}double x=a[0].n,y=0;switch(id){case M_SQRT:y=sqrt(x);break;case M_SIN:
#if UNOPYTHON_SMALL_MATH
 y=sine(x,0);break;case M_COS:y=sine(x,1);break;case M_TAN:y=sine(x,0)/sine(x,1);break;
#else
 y=sin(x);break;case M_COS:y=cos(x);break;case M_TAN:y=tan(x);break;
#endif
case M_FLOOR:y=floor(x);break;case M_CEIL:y=0-floor(-x);break;}bool integer=id==M_FLOOR||id==M_CEIL;if(!isfinite(y)||(integer&&(y<-2147483648.0||y>2147483647.0))){fail("math domain or range error");return val();}return val(integer?INT:FLOAT,y);}
  if(id==TICKS_DIFF||id==TICKS_ADD){if(n!=2||!whole(a[0])||!whole(a[1])||a[0].n<0||a[0].n>=1073741824.0||(id==TICKS_DIFF&&(a[1].n<0||a[1].n>=1073741824.0))||(id==TICKS_ADD&&(a[1].n<-536870912.0||a[1].n>=536870912.0))){fail("invalid ticks arguments");return val();}int64_t x=(int64_t)a[0].n,y=(int64_t)a[1].n;uint32_t r=(uint32_t)(id==TICKS_DIFF?x-y:x+y)&0x3fffffffUL;return val(INT,id==TICKS_DIFF&&r>=0x20000000UL?(int64_t)r-1073741824LL:(int64_t)r);}
  if(id==LIST_C||id==DICT_C){if(n>1||(n&&id==DICT_C&&a[0].t!=DICT)||(n&&id==LIST_C&&a[0].t!=LIST&&a[0].t!=DICT&&a[0].t!=IPTUP&&a[0].t!=ADDR&&a[0].t!=BYTES&&a[0].t!=STR)){fail("unsupported collection constructor arguments");return val();}Val out=newCollection(id==LIST_C?LIST:DICT);if(err)return val();if(n){int count=length(a[0]);for(int i=0;i<count&&!err;i++){if(id==DICT_C){Val key=iterationItem(a[0],i);putItem(out,key,subscript(a[0],key));}else {Val item=(a[0].t==LIST||a[0].t==DICT)?iterationItem(a[0],i):index(a[0],i);if(!err)addItem(out,item,val());}}}return err?val():out;}
  if(id==SUM_C){if(n!=1||a[0].t!=LIST){fail("sum expects a list");return val();}Val total=val(INT,0);Parser q(*this,"");for(int cell=a[0].col->head;cell!=CELL_END&&!err;cell=links[cell]){const Val& item=cells[cell];if(!numeric(item)){fail("sum expects numeric items");return val();}total=q.calc(total,item,"+");}return total;}
  if(id==PRINT){for(int i=0;i<n;i++){if(i)io.text(" ");show(a[i]);}io.text("\n");return val();}
  if(id==INT_C||id==FLOAT_C||id==BOOL_C||id==ABS_C||id==LEN_C){if(n!=1){fail("expected one argument");return val();}if(id==BOOL_C)return val(BOOL,truth(a[0]));if(id==LEN_C){int len=length(a[0]);if(len>=0)return val(INT,len);fail("len expects a sequence or dictionary");return val();}double x=0;if(a[0].t==STR&&(id==INT_C||id==FLOAT_C)){const char* p=cstr(a[0]);while(isspace((unsigned char)*p))p++;const char* start=p;if(*p=='+'||*p=='-')p++;bool digits=false;while(isdigit((unsigned char)*p)){digits=true;p++;}if(id==FLOAT_C&&*p=='.'){p++;while(isdigit((unsigned char)*p)){digits=true;p++;}}if(!digits){fail("invalid numeric string");return val();}if(id==FLOAT_C&&(*p=='e'||*p=='E')){p++;if(*p=='+'||*p=='-')p++;if(!isdigit((unsigned char)*p)){fail("invalid numeric string");return val();}while(isdigit((unsigned char)*p))p++;}while(isspace((unsigned char)*p))p++;if(*p){fail("invalid numeric string");return val();}x=decimal(start);if(!isfinite(x)){fail("numeric string out of range");return val();}}else if(!numeric(a[0])){fail("expected number");return val();}else x=a[0].n;if(id==FLOAT_C)return val(FLOAT,x);if(id==ABS_C){x=fabs(x);if(a[0].t!=FLOAT&&x>2147483647.0){fail("integer overflow");return val();}return val(a[0].t==FLOAT?FLOAT:INT,x);}x=trunc(x);if(x<-2147483648.0||x>2147483647.0){fail("integer overflow");return val();}return val(INT,x);}
  if(id==DAC_C){if(n!=1||((a[0].t!=PIN||a[0].aux!=0)&&!whole(a[0]))||a[0].n!=14){fail("DAC requires A0 (14)");return val();}Val r=val(PIN,14);r.aux=3;return r;}
  if(id==DAC_WRITE||id==DAC_U16){int top=id==DAC_WRITE?4095:65535;if(n!=1||!whole(a[0])||a[0].n<0||a[0].n>top){fail("invalid DAC value");return val();}uint32_t value=(uint32_t)a[0].n;if(id==DAC_U16)value=(value*4095UL+32767UL)/65535UL;io.dac(f.aux,(int)value);return val();}
  if(id==PIN_C||id==ADC_C||id==PWM_C){if(n<1||n>(id==PIN_C?3:1)){fail("invalid constructor arguments");return val();}if(a[0].t!=PIN&&!whole(a[0])){fail("expected pin number");return val();}double pin=a[0].n;if(pin<0||pin>19){fail("pin must be 0..19 (A0..A5 = 14..19)");return val();}if(servoPinBusy((int)pin)&&(id!=PIN_C||n>1)){fail("pin is in use by Servo");return val();}if(id==ADC_C&&(pin<14||pin>19)){fail("ADC requires A0..A5 (14..19)");return val();}if(id==PWM_C&&!(pin==3||pin==5||pin==6||pin==9||pin==10||pin==11)){fail("not a PWM pin");return val();}Val r=val(PIN,pin);r.aux=id==ADC_C?1:id==PWM_C?2:0;if(id==PIN_C&&n>=2){if(!whole(a[1])||(a[1].n!=0&&a[1].n!=1)){fail("invalid Pin mode");return val();}int mode=(int)a[1].n;if(n==3){if(mode!=0||!whole(a[2])||a[2].n!=2){fail("only Pin.PULL_UP on input supported");return val();}mode=2;}io.mode(pin,mode);}if(id==PWM_C)io.mode(pin,1);return r;}
  if((id==P_VALUE||id==P_ON||id==P_OFF||id==P_TOGGLE||id==P_READ||id==P_DUTY||id==P_IRQ)&&servoPinBusy(f.aux)){fail("pin is in use by Servo");return val();}
  if(id==P_VALUE){if(n==0)return val(INT,io.read(f.aux)!=0);if(n==1&&numeric(a[0])){io.write(f.aux,truth(a[0]));return val();}}
  if((id==P_ON||id==P_OFF||id==P_TOGGLE)&&n==0){io.write(f.aux,id==P_ON?1:id==P_OFF?0:!io.read(f.aux));return val();}
  if(id==P_READ&&n==0)return val(INT,io.adc(f.aux));
  if(id==P_DUTY&&n==1&&whole(a[0])&&a[0].n>=0&&a[0].n<=65535){io.pwm(f.aux,(int)(a[0].n*255.0/65535.0+0.5));return val();}
  if((id==SLEEP||id==SLEEP_MS)&&n==1&&numeric(a[0])){double ms=a[0].n*(id==SLEEP?1000:1);if(!isfinite(ms)||ms<0||ms>2147483647.0){fail("invalid sleep duration");return val();}io.pause((uint32_t)ms);if(io.interrupted())fail("KeyboardInterrupt");return val();}
  if(id==TICKS_MS&&n==0)return val(INT,io.ticks()&0x3fffffffUL);
  if(bleActive&&id>=W_ACTIVE&&id<=W_CONFIG){fail("disable BLE before using Wi-Fi");return val();}
  if(bleActive&&id==W_START_AP){fail("disable BLE before using Wi-Fi");return val();}
  if(id==WLAN_C&&n==1&&whole(a[0])&&(a[0].n==0||a[0].n==1))return val(WLAN,a[0].n);
  if(webRunning&&(id==W_CONNECT||id==W_DISCONNECT||id==W_START_AP||(id==W_ACTIVE&&n))){fail("cannot reconfigure Wi-Fi inside web handler");return val();}
  if(id==W_ACTIVE){bool& enabled=f.aux?apActive:stationActive;if(n==0)return val(BOOL,enabled);if(n==1&&numeric(a[0])){enabled=truth(a[0]);if(!enabled){if(f.aux&&io.wifiAPRunning()){closeAll();io.wifiStopAP();}else if(!f.aux&&!io.wifiAPRunning()){closeAll();io.wifiDisconnect();}}return val();}}
  if(id==W_CONNECT&&(!n||((n==1||n==2)&&a[0].t==STR&&(n==1||a[1].t==STR)))){if(f.aux||!stationActive){fail("connect requires active STA_IF");return val();}char ownName[33],ownPass[64];if(!n&&!io.wifiSaved(ownName,ownPass)){fail("no saved Wi-Fi settings");return val();}const char* ssid=n?cstr(a[0]):ownName;const char* pass=n==2?cstr(a[1]):n?"":ownPass;if(!*ssid||strlen(ssid)>32||strlen(pass)>63||strpbrk(ssid,"\r\n")||strpbrk(pass,"\r\n")){fail("invalid Wi-Fi credentials");return val();}closeAll();if(io.wifiAPRunning())io.wifiStopAP();apActive=false;if(!io.wifiConnect(ssid,pass))fail("Wi-Fi connection failed");return val();}
  if(id==W_START_AP&&n==2&&a[0].t==STR&&a[1].t==STR){if(!f.aux||!apActive){fail("start_ap requires active AP_IF");return val();}const char* ssid=cstr(a[0]);const char* pass=cstr(a[1]);bool valid=*ssid&&strlen(ssid)<=32&&strlen(pass)>=8&&strlen(pass)<=63;for(const char* p=ssid;*p;p++)if((unsigned char)*p<32||(unsigned char)*p>=127||*p=='"'||*p=='\\')valid=false;for(const char* p=pass;*p;p++)if((unsigned char)*p<32||(unsigned char)*p>=127||*p=='"'||*p=='\\')valid=false;if(!valid){fail("AP needs ASCII SSID and password (8..63 characters; no quotes/backslash)");return val();}closeAll();if(io.wifiAPRunning())io.wifiStopAP();else io.wifiDisconnect();stationActive=false;if(!io.wifiStartAP(ssid,pass)){io.wifiStopAP();fail("Wi-Fi AP start failed");}return val();}
  if(id==W_DISCONNECT&&n==0){if(f.aux){if(io.wifiAPRunning()){closeAll();io.wifiStopAP();}}else if(!io.wifiAPRunning()){closeAll();io.wifiDisconnect();}return val();}
  if(id==W_CONNECTED&&n==0)return val(BOOL,f.aux?apActive&&io.wifiAPHasClient():stationActive&&io.wifiConnected());
  if(id==W_CONFIG&&n==0){uint8_t ips[4][4];io.wifiConfig(ips);Val r=val(IPTUP);for(int i=0;i<4;i++){char b[16];snprintf(b,sizeof(b),"%u.%u.%u.%u",(unsigned)ips[i][0],(unsigned)ips[i][1],(unsigned)ips[i][2],(unsigned)ips[i][3]);r.s[i]=str(b).s[0];}return r;}
  fail("invalid arguments or unsupported call");return val();}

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
UnoVM::Val UnoVM::Parser::logicNot(bool e){if(word(p,"not")){if(!m.enterExpr())return val();Val v=logicNot(e);--m.exprDepth;return e?val(BOOL,!m.truth(v)):val();}return comparison(e);}
UnoVM::Val UnoVM::Parser::comparison(bool e){
 Val left=sum(e);bool result=true,seen=false;
 while(!m.err){
  ws(p);const char* op=nullptr;
  switch(*p){
   case '=':if(p[1]=='='){op="==";p+=2;}break;
   case '!':if(p[1]=='='){op="!=";p+=2;}break;
   case '<':if(p[1]=='='){op="<=";p+=2;}else{op="<";p++;}break;
   case '>':if(p[1]=='='){op=">=";p+=2;}else{op=">";p++;}break;
   case 'i':if(word(p,"in"))op="in";break;
   case 'n':{const char* save=p;if(word(p,"not")&&word(p,"in"))op="not in";else p=save;break;}
  }
  if(!op)break;
  bool active=e&&result;Val right=sum(active);if(active)result=m.truth(compare(left,right,op));left=right;seen=true;
 }
 return seen?val(BOOL,e&&result):left;
}
UnoVM::Val UnoVM::Parser::sum(bool e){
 Val v=product(e);while(!m.err){ws(p);const char* op=*p=='+'?"+":*p=='-'?"-":nullptr;if(!op)break;++p;Val r=product(e);if(e&&!m.err)v=calc(v,r,op);}return v;
}
UnoVM::Val UnoVM::Parser::product(bool e){
 Val v=unary(e);while(!m.err){ws(p);const char* op=nullptr;
  if(*p=='*'){if(p[1]=='*')break;op="*";++p;}
  else if(*p=='/'){if(p[1]=='/'){op="//";p+=2;}else{op="/";++p;}}
  else if(*p=='%'){op="%";++p;}else break;
  Val r=unary(e);if(e&&!m.err)v=calc(v,r,op);
 }return v;
}
UnoVM::Val UnoVM::Parser::unary(bool e){ws(p);if(*p=='+'||*p=='-'){char op=*p++;if(!m.enterExpr())return val();Val v=unary(e);--m.exprDepth;if(e){if(!m.numeric(v)){m.fail("expected number");return val();}double x=op=='-'?-v.n:v.n;if(v.t!=FLOAT&&(x<-2147483648.0||x>2147483647.0)){m.fail("integer overflow");return val();}return val(v.t==FLOAT?FLOAT:INT,x);}return val();}return power(e);}
UnoVM::Val UnoVM::Parser::power(bool e){Val v=atom(e);ws(p);if(!m.err&&*p=='*'&&p[1]=='*'){p+=2;if(!m.enterExpr())return val();Val r=unary(e);--m.exprDepth;if(e&&!m.err)v=calc(v,r,"**");}return v;}
__attribute__((noinline)) UnoVM::Val UnoVM::Parser::literal(bool e){Val v=val();bool binary=*p=='b';if(binary)p++;char quote=*p++;uint8_t b[192];int i=0;while(*p&&*p!=quote&&!m.err){unsigned char c=*p++;if(c=='\\'){c=*p++;if(!c){m.fail("unterminated escape");break;}if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='x'){if(!p[0]||!p[1]||!isxdigit((unsigned char)p[0])||!isxdigit((unsigned char)p[1])){m.fail("invalid hex escape");break;}char h[3]={p[0],p[1],0};c=(unsigned char)strtoul(h,nullptr,16);p+=2;}else if(c!='\\'&&c!='\''&&c!='"'){m.fail("unsupported escape");break;}}if(i>=191){m.fail("literal too long");break;}if(!binary&&!c){m.fail("NUL not supported in str");break;}b[i++]=c;}if(*p!=quote)m.fail("unterminated literal");else p++;b[i]=0;if(e&&!m.err)v=binary?m.makeBytes(b,i):m.str((const char*)b);return v;}
UnoVM::Val UnoVM::Parser::atom(bool e){ws(p);Val v=val();if(*p=='['){++p;if(hasComprehension(']'))v=comprehension(false,e);else{if(e)v=m.newCollection(LIST);if(!symbol(p,"]")){while(!m.err){Val item=expr(e);if(e&&!m.err)m.addItem(v,item,val());if(symbol(p,"]"))break;if(!symbol(p,",")){m.fail("expected , or ]");break;}if(symbol(p,"]"))break;}}}}
  else if(*p=='{'){++p;if(hasComprehension('}'))v=comprehension(true,e);else{if(e)v=m.newCollection(DICT);if(!symbol(p,"}")){while(!m.err){Val key=expr(e);if(!symbol(p,":")){m.fail("expected : in dictionary");break;}Val item=expr(e);if(e&&!m.err)m.putItem(v,key,item);if(symbol(p,"}"))break;if(!symbol(p,",")){m.fail("expected , or }");break;}if(symbol(p,"}"))break;}}}}
  else if(*p=='('){++p;v=expr(e);if(symbol(p,",")){Val port=expr(e);symbol(p,",");if(e&&!m.err){if(v.t!=STR||!m.whole(port)||port.n<0||port.n>65535)m.fail("only (host, port) tuples supported");else v=m.address(m.cstr(v),(int)port.n);}}if(!symbol(p,")"))m.fail("expected )");}
  else if(*p=='\''||*p=='"'||(*p=='b'&&(p[1]=='\''||p[1]=='"')))v=literal(e);
  else if(isdigit((unsigned char)*p)||(*p=='.'&&isdigit((unsigned char)p[1]))){const char* start=p;while(isdigit((unsigned char)*p))p++;bool f=false;if(*p=='.'){f=true;p++;while(isdigit((unsigned char)*p))p++;}if(*p=='e'||*p=='E'){f=true;p++;if(*p=='+'||*p=='-')p++;if(!isdigit((unsigned char)*p))m.fail("invalid exponent");while(isdigit((unsigned char)*p))p++;}if(!f&&p-start>1&&*start=='0'){for(const char* q=start;q<p;q++)if(*q!='0')m.fail("leading zero in decimal integer");}if(e&&!m.err){if(f){double x=decimal(start);if(!isfinite(x))m.fail("numeric literal out of range");v=val(FLOAT,x);}else{uint32_t x=0;for(const char* q=start;q<p;q++){uint32_t d=(uint32_t)(*q-'0');if(x>(2147483647UL-d)/10){m.fail("numeric literal out of range");break;}x=x*10+d;}if(!m.err)v=val(INT,x);}}}
  else {char n[24];if(!identifier(p,n,sizeof(n))){m.fail("expected expression");return val();}if(e){if(*n=='T'&&!strcmp(n,"True"))v=val(BOOL,1);else if(*n=='F'&&!strcmp(n,"False"))v=val(BOOL,0);else if(*n=='N'&&!strcmp(n,"None"))v=val();else if(!m.get(n,v))m.fail("unknown name");}}
  while(!m.err){ws(p);if(*p=='.'){++p;char n[24];if(!identifier(p,n,sizeof(n))){m.fail("expected attribute");break;}if(e)v=m.member(v,n);}
    else if(*p=='('){++p;Val args[6];int n=0;if(!symbol(p,")")){do{if(n==6){m.fail("maximum 6 arguments");break;}args[n++]=expr(e);if(m.err)break;if(symbol(p,")"))goto called;}while(symbol(p,","));if(!m.err)m.fail("expected , or )");}called:if(e&&!m.err)v=m.call(v,args,n);}
    else if(*p=='['){++p;Val first;ws(p);if(*p!=':')first=expr(e);if(symbol(p,":")){Val stop,step;ws(p);if(*p!=']'&&*p!=':')stop=expr(e);if(symbol(p,":")){ws(p);if(*p!=']')step=expr(e);}if(!symbol(p,"]"))m.fail("expected ]");if(e&&!m.err)v=m.slice(v,first,stop,step);}else {if(!symbol(p,"]"))m.fail("expected ]");if(e&&!m.err)v=m.subscript(v,first);}}
    else break;}return v;}
UnoVM::Val UnoVM::Parser::calc(const Val& a,const Val& b,const char* op){if(a.t==STR&&b.t==STR&&*op=='+')return m.concat(a,b);if(!m.numeric(a)||!m.numeric(b)){m.fail("expected numeric operands");return val();}if(a.t!=FLOAT&&b.t!=FLOAT&&op[0]!='/'&&op[0]!='%'&&op[1]!='*'){int64_t x=(int32_t)a.n,y=(int32_t)b.n,z=op[0]=='+'?x+y:op[0]=='-'?x-y:x*y;if(z<INT32_MIN||z>INT32_MAX){m.fail("numeric result out of range");return val();}return val(INT,(double)z);}if(a.t!=FLOAT&&b.t!=FLOAT&&(op[0]=='%'||op[1]=='/')){int32_t x=(int32_t)a.n,y=(int32_t)b.n;if(!y){m.fail("division by zero");return val();}if(x==INT32_MIN&&y==-1){if(op[0]=='%')return val(INT,0);m.fail("numeric result out of range");return val();}int32_t q=x/y,r=x%y;if(r&&((r<0)!=(y<0))){q--;r+=y;}return val(INT,op[0]=='%'?r:q);}double x=a.n,y=b.n,z=0;bool f=a.t==FLOAT||b.t==FLOAT;if(!strcmp(op,"+"))z=x+y;else if(!strcmp(op,"-"))z=x-y;else if(!strcmp(op,"*"))z=x*y;else if(!strcmp(op,"**")){z=powerNumber(x,y);f=f||y<0;}else{if(y==0){m.fail("division by zero");return val();}if(!strcmp(op,"/")){z=x/y;f=true;}else if(!strcmp(op,"//"))z=floor(x/y);else z=x-floor(x/y)*y;}if(!isfinite(z)||(!f&&(z<-2147483648.0||z>2147483647.0))){m.fail("numeric result out of range");return val();}return val(f?FLOAT:INT,z);}
UnoVM::Val UnoVM::Parser::compare(const Val& a,const Val& b,const char* op){if(!strcmp(op,"in")||!strcmp(op,"not in")){bool r=m.contains(b,a);return val(BOOL,!strcmp(op,"in")?r:!r);}if((a.t==LIST||a.t==DICT||a.t==INSTANCE||b.t==LIST||b.t==DICT||b.t==INSTANCE)&&(!strcmp(op,"==")||!strcmp(op,"!="))){bool r=m.equal(a,b);return val(BOOL,!strcmp(op,"==")?r:!r);}int c=0;bool comparable=true;if(m.numeric(a)&&m.numeric(b))c=a.n<b.n?-1:a.n>b.n?1:0;else if(a.t==STR&&b.t==STR)c=strcmp(m.cstr(a),m.cstr(b));else if(a.t==BYTES&&b.t==BYTES){size_t n=a.bytes->len<b.bytes->len?a.bytes->len:b.bytes->len;c=memcmp(a.bytes->data,b.bytes->data,n);if(!c)c=(int)a.bytes->len-(int)b.bytes->len;}else if(a.t==NONE&&b.t==NONE)c=0;else comparable=false;if(!strcmp(op,"=="))return val(BOOL,comparable&&c==0);if(!strcmp(op,"!="))return val(BOOL,!comparable||c!=0);if(!comparable||a.t==NONE){m.fail("incomparable operands");return val();}return val(BOOL,!strcmp(op,"<")?c<0:!strcmp(op,">")?c>0:!strcmp(op,"<=")?c<=0:c>=0);}

// One reversible terminator per nonempty line, with the original character
// packed into the high bits of its offset. Blank/comment-only lines are untouched.
bool UnoVM::prepare(char* source){
 sourceBase=source;lineCount=0;int physical=0;char* p=source;
 while(*p){
  char* start=p;while(*p&&*p!='\n')p++;char* eol=p;if(*p)p++;
  physical++;currentLine=physical;
  if(physical>255)return fail("maximum 255 physical lines");
  if(eol-start>=MAXLINE)return fail("line too long (191 bytes max)");
  char* q=start;int indent=0;while(q<eol&&*q==' '){q++;indent++;}
  if(q<eol&&*q=='\t')return fail("use spaces for indentation");
  char quote=0;char* stop=eol;
  for(char* c=q;c<eol;c++){
   if(quote){if(*c=='\\'&&c+1<eol){c++;continue;}if(*c==quote)quote=0;}
   else if(*c=='\''||*c=='"')quote=*c;else if(*c=='#'){stop=c;break;}
  }
  char* content=q;while(content<stop&&(*content==' '||*content=='\t'||*content=='\r'))content++;
  if(content==stop)continue;
  if(lineCount==MAXLINES)return fail("maximum 96 nonempty lines");
  uint16_t packed=(uint16_t)(stop-sourceBase);
  if(*stop=='#')packed|=0x8000;else if(*stop=='\n')packed|=0x4000;
  lines[lineCount++]={(uint16_t)(q-sourceBase),packed,(uint8_t)indent,(uint8_t)physical};
  *stop=0;
 }
 return true;
}
void UnoVM::restoreSource(){
 for(int i=0;i<lineCount;i++){uint16_t stop=lines[i].stop;
  if(stop&0xc000)sourceBase[stop&0x3fff]=(stop&0x8000)?'#':'\n';
 }
}
int UnoVM::blockEnd(int first,int parent){int j=first;while(j<lineCount&&lines[j].indent>parent)j++;return j;}
bool UnoVM::execute(char* source,bool interactive){io.beginRun();clearIRQ();webId=0;routeCount=0;funcCount=classCount=0;compactStrings();if(++runGeneration==0)++runGeneration;webRunning=false;err=nullptr;errLine=0;currentLine=1;exprDepth=blockDepth=0;frameCount=funcCount=0;if(strlen(source)>=SOURCE)return fail("source too large");if(!prepare(source)){restoreSource();return false;}if(!lineCount)return true;Result r=run(0,lineCount,0,interactive);if(!err&&r.flow!=NORMAL)fail("break/continue/return outside appropriate block");clearIRQ();if(err&&errKind==E_INTERRUPT)stopOutputs();webId=0;routeCount=0;collect();restoreSource();return !err;}
UnoVM::Result UnoVM::run(int first,int last,int indent,bool interactive){if(++blockDepth>12){--blockDepth;fail("block nesting limit");return {FAILED,val()};}if(io.stackLow()){--blockDepth;fail("not enough memory for this nesting");return {FAILED,val()};}Result r={NORMAL,val()};for(int i=first;i<last&&!err;){currentLine=lines[i].num;if(io.interrupted()){fail("KeyboardInterrupt");break;}dispatchIRQ();if(err)break;if(lines[i].indent!=indent){fail("unexpected indentation");break;}r=statement(i,last,indent,interactive);if(r.flow!=NORMAL)break;maybeCompactStrings();}--blockDepth;if(err)r.flow=FAILED;return r;}
UnoVM::Val UnoVM::functionCall(int index,Val* a,int n){if(index>=funcCount){fail("function is only valid in its source run");return val();}Func& f=funcs[index];if(f.owner&&(n<1||!instanceOf(a[0],f.owner-1))){fail("method requires an instance of its class");return val();}if(n!=f.argc){fail("wrong number of function arguments");return val();}if(frameCount>=3){fail("function call depth limit");return val();}int saved=currentLine;Frame& frame=frames[frameCount++];frame.count=0;for(int i=0;i<n;i++)set(strings+f.args[i],a[i]);Result r=run(f.first,f.end,lines[f.first].indent,false);for(auto& g:frame.vars)g=val();frame.count=0;frameCount--;currentLine=saved;if(r.flow==BREAK||r.flow==CONTINUE)fail("loop control outside loop");return r.flow==RETURN?r.value:val();}
UnoVM::Result UnoVM::statement(int& i,int last,int indent,bool interactive){const int start=i++;const char* p=sourceBase+lines[start].offset;ws(p);Result ok={NORMAL,val()},bad={FAILED,val()};
  auto body=[&](int head,int& stop)->bool{stop=blockEnd(head+1,indent);if(stop==head+1||stop>last)return fail("expected indented block");return true;};
  if(*p=='c'&&word(p,"class"))return classStatement(i,last,indent,p);
  if(*p=='t'&&word(p,"try"))return tryStatement(i,last,indent,p);
  if(*p=='r'&&word(p,"raise"))return raiseStatement(p);
  if(*p=='i'&&word(p,"if")){bool taken=false;int h=start;bool isElse=false;while(true){currentLine=lines[h].num;bool take=false;if(isElse){if(!colon(p)){fail("expected :");return bad;}take=!taken;}else{Parser q(*this,p);Val v=q.expr(!taken);if(!err&&!colon(q.p))fail("expected :");if(err)return bad;take=!taken&&truth(v);}int stop;if(!body(h,stop))return bad;i=stop;if(take){taken=true;Result r=run(h+1,stop,lines[h+1].indent,false);if(r.flow!=NORMAL)return r;}if(isElse||i>=last||lines[i].indent!=indent)break;const char* next=sourceBase+lines[i].offset;if(word(next,"elif")){h=i;p=next;}else if(word(next,"else")){h=i;p=next;isElse=true;}else break;}return ok;}
  if(*p=='w'&&word(p,"while")){int stop;if(!body(start,stop))return bad;i=stop;while(!err){maybeCompactStrings();currentLine=lines[start].num;if(io.interrupted()){fail("KeyboardInterrupt");break;}Parser q(*this,p);Val v=q.expr();if(!err&&!colon(q.p))fail("expected :");if(err||!truth(v))break;Result r=run(start+1,stop,lines[start+1].indent,false);if(r.flow==BREAK)break;if(r.flow==RETURN||r.flow==FAILED)return r;}return err?bad:ok;}
  if(*p=='f'&&word(p,"for")){char name[24];if(!identifier(p,name,sizeof(name))||!word(p,"in") ){fail("expected for name in iterable:");return bad;}const char* saved=p;if(!word(p,"range")||!symbol(p,"(")){p=saved;Parser q(*this,p);Val iterable=q.expr();if(!err&&!colon(q.p))fail("expected :");if(err)return bad;if(length(iterable)<0){fail("for expects an iterable");return bad;}int stop;if(!body(start,stop))return bad;i=stop;int initial=length(iterable);Val* loopVar=nullptr;for(int j=0;j<length(iterable);j++){maybeCompactStrings(&iterable);currentLine=lines[start].num;if(io.interrupted()){fail("KeyboardInterrupt");return bad;}if(iterable.t==DICT&&iterable.col->len!=initial){fail("dictionary changed size during iteration");return bad;}Val item=(iterable.t==LIST||iterable.t==DICT)?iterationItem(iterable,j):index(iterable,j);if(err)return bad;if(!loopVar)loopVar=variableSlot(name);if(!loopVar)return bad;*loopVar=item;Result r=run(start+1,stop,lines[start+1].indent,false);if(r.flow==BREAK)break;if(r.flow==RETURN||r.flow==FAILED)return r;if(iterable.t==DICT&&iterable.col->len!=initial){fail("dictionary changed size during iteration");return bad;}}return ok;}Parser q(*this,p);Val a[3];int n=0;do{if(n==3){fail("range expects 1..3 arguments");return bad;}a[n++]=q.expr();}while(!err&&symbol(q.p,","));if(err)return bad;if(!symbol(q.p,")")||!colon(q.p)){fail("expected ): after range");return bad;}for(int j=0;j<n;j++)if(!whole(a[j])){fail("range expects integers");return bad;}int64_t x=n==1?0:(int64_t)a[0].n,limit=(int64_t)a[n==1?0:1].n,step=n==3?(int64_t)a[2].n:1;if(!step){fail("range step cannot be zero");return bad;}int stop;if(!body(start,stop))return bad;i=stop;Val* loopVar=nullptr;for(;step>0?x<limit:x>limit;x+=step){maybeCompactStrings();currentLine=lines[start].num;if(io.interrupted()){fail("KeyboardInterrupt");return bad;}if(!loopVar)loopVar=variableSlot(name);if(!loopVar)return bad;*loopVar=val(INT,x);Result r=run(start+1,stop,lines[start+1].indent,false);if(r.flow==BREAK)break;if(r.flow==RETURN||r.flow==FAILED)return r;}return ok;}
  if(*p=='d'&&word(p,"def")){if(indent||frameCount){fail("only top-level def supported");return bad;}return defineFunction(start,last,indent,p,0,i)?ok:bad;}
  if(*p=='b'&&word(p,"break")){if(!end(p)){fail("unexpected text after break");return bad;}return {BREAK,val()};}if(*p=='c'&&word(p,"continue")){if(!end(p)){fail("unexpected text after continue");return bad;}return {CONTINUE,val()};}if(*p=='r'&&word(p,"return")){if(!frameCount){fail("return outside function");return bad;}if(end(p))return {RETURN,val()};Parser q(*this,p);Val v=q.expr();if(!err&&!end(q.p))fail("unexpected text after return");return {err?FAILED:RETURN,v};}if(*p=='p'&&word(p,"pass")){if(!end(p)){fail("unexpected text after pass");return bad;}return ok;}
  if(*p=='i'&&word(p,"import")){char n[24];if(!identifier(p,n,sizeof(n))){fail("expected module name");return bad;}int mod=module(n);if(!mod){fail("unknown module");return bad;}char alias[24];strcpy(alias,n);if(word(p,"as")&&!identifier(p,alias,sizeof(alias))){fail("expected import alias");return bad;}if(!end(p)){fail("only single module import supported");return bad;}return set(alias,val(MOD,mod))?ok:bad;}
  if(*p=='f'&&word(p,"from")){char n[24],name[24];if(!identifier(p,n,sizeof(n))||!word(p,"import")){fail("expected from module import name");return bad;}int mod=module(n);if(!mod){fail("unknown module");return bad;}do{if(!identifier(p,name,sizeof(name))){fail("expected imported name");return bad;}Val v=member(val(MOD,mod),name);char alias[24];strcpy(alias,name);if(word(p,"as")&&!identifier(p,alias,sizeof(alias))){fail("expected import alias");return bad;}if(err||!set(alias,v))return bad;}while(symbol(p,","));if(!end(p)){fail("unexpected import syntax");return bad;}return ok;}
  const char* a=p;char name[24];if(identifier(a,name,sizeof(name))){ws(a);if(*a=='.'){
 const char* after=a+1;char attr[24];if(identifier(after,attr,sizeof attr)){ws(after);char op=0;if(*after=='='&&after[1]!='='){op='=';after++;}else if(*after&&after[1]=='='&&strchr("+-*/%",*after)){op=*after;after+=2;}if(op){
  Parser rhs(*this,after);Val v=rhs.expr();if(!err&&!end(rhs.p))fail("unexpected text after attribute assignment");if(err)return bad;Val target;if(!get(name,target)){fail("unknown name");return bad;}
  if(op!='='){Val old=objectMember(target,attr);char operation[2]={op,0};if(err)return bad;v=rhs.calc(old,v,operation);}
  return !err&&putAttribute(target,attr,v)?ok:bad;
 }}}
 if(*a=='['){const char* scan=a;int depth=0;char quote=0;do{char c=*scan++;if(quote){if(c=='\\'&&*scan)scan++;else if(c==quote)quote=0;}else if(c=='\''||c=='"')quote=c;else if(c=='[')depth++;else if(c==']')depth--;if(!depth&&!quote){ws(scan);if(*scan!='[')break;}}while(*scan);if(!depth&&!quote&&*scan=='='&&scan[1]!='='){Parser rhs(*this,scan+1);Val item=rhs.expr();if(!err&&!end(rhs.p))fail("unexpected text after assignment");if(err)return bad;Val target;if(!get(name,target)){fail("unknown name");return bad;}Parser q(*this,a);Val key;while(symbol(q.p,"[")){key=q.expr();if(!symbol(q.p,"]")){fail("expected ]");return bad;}if(err)return bad;const char* next=q.p;ws(next);if(*next!='[')break;target=subscript(target,key);if(err)return bad;}if(!symbol(q.p,"=")){fail("expected =");return bad;}return !err&&putItem(target,key,item)?ok:bad;}}const char* op=nullptr;if(*a=='='&&a[1]!='='){a++;op="=";}else if(a[0]&&a[1]=='='&&strchr("+-*/%",a[0])){switch(*a){case '+':op="+";break;case '-':op="-";break;case '*':op="*";break;case '/':op="/";break;case '%':op="%";break;}a+=2;}if(op){if(!strcmp(name,"True")||!strcmp(name,"False")||!strcmp(name,"None")){fail("cannot assign to constant");return bad;}Parser q(*this,a);Val v=q.expr();if(!err&&!end(q.p))fail("unexpected text after assignment");if(err)return bad;if(strcmp(op,"=")){Val old;if(!get(name,old)){fail("unknown name");return bad;}v=q.calc(old,v,op);}if(v.t==NATIVE&&v.n>=100&&v.n<106){fail("function aliases not supported");return bad;}return !err&&set(name,v)?ok:bad;}}
  Parser q(*this,p);Val v=q.expr();if(!err&&!end(q.p))fail("unexpected text after expression");if(err)return bad;if(interactive&&v.t!=NONE){show(v,true);io.text("\n");}return ok;
}
