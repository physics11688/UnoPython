// Things on and around the board: LED matrix, sound, NeoPixel, sensors, clock.
#include "UnoVM.h"
#include <string.h>

// X11 "5x7" (public domain), characters 32..126: five columns each, bit 0 on top.
static const char glyphs[]=
  "\000\000\000\000\000\000\000\057\000\000\000\007\000\007\000\024\076\024\076\024\004\052\076\052\020\023\010\004\062\000\024\052\024\040\000\000\000\007\000\000"
  "\000\036\041\000\000\000\041\036\000\000\000\052\034\052\000\010\010\076\010\010\000\100\060\020\000\010\010\010\010\000\000\060\060\000\000\020\010\004\002\000"
  "\000\036\041\036\000\000\042\077\040\000\042\061\051\046\000\021\045\045\033\000\014\012\077\010\000\027\045\045\031\000\036\045\045\030\000\001\061\015\003\000"
  "\032\045\045\032\000\006\051\051\036\000\000\066\066\000\000\100\066\026\000\000\000\010\024\042\000\024\024\024\024\000\000\042\024\010\000\000\002\051\006\000"
  "\036\041\055\016\000\076\011\011\076\000\077\045\045\032\000\036\041\041\022\000\077\041\041\036\000\077\045\045\041\000\077\005\005\001\000\036\041\051\072\000"
  "\077\004\004\077\000\000\041\077\041\000\020\040\040\037\000\077\014\022\041\000\077\040\040\040\000\077\006\006\077\000\077\006\030\077\000\036\041\041\036\000"
  "\077\011\011\006\000\036\061\041\136\000\077\011\031\046\000\022\045\051\022\000\000\001\077\001\000\037\040\040\037\000\017\060\060\017\000\077\030\030\077\000"
  "\063\014\014\063\000\000\007\070\007\000\061\051\045\043\000\000\077\041\041\000\002\004\010\020\000\000\041\041\077\000\000\002\001\002\000\040\040\040\040\000"
  "\000\001\002\000\000\030\044\024\074\000\077\044\044\030\000\030\044\044\000\000\030\044\044\077\000\030\064\054\010\000\010\076\011\002\000\050\124\124\114\000"
  "\077\004\004\070\000\000\044\075\040\000\000\040\100\075\000\077\010\024\040\000\000\041\077\040\000\074\010\014\070\000\074\004\004\070\000\030\044\044\030\000"
  "\174\044\044\030\000\030\044\044\174\000\074\004\004\010\000\050\054\064\024\000\004\037\044\040\000\034\040\040\074\000\000\034\040\034\000\074\060\060\074\000"
  "\044\030\030\044\000\014\120\040\034\000\044\064\054\044\000\000\004\036\041\000\000\000\077\000\000\000\041\036\004\000\002\001\002\001\000";

bool UnoVM::rest(uint32_t ms){io.pause(ms);return !io.interrupted()||fail("KeyboardInterrupt");}
int UnoVM::partPin(const Val& v){
  if((v.t!=PIN||v.aux)&&!whole(v)){fail("expected pin number");return -1;}
  if(v.number()<0||v.number()>19){fail("pin must be 0..19 (A0..A5 = 14..19)");return -1;}
  if(servoPinBusy((int)v.number())){fail("pin is in use by Servo");return -1;}
  return (int)v.number();
}

// Put a text into the picture with its left edge at x; returns its width.
// Blank columns around a letter are left out, so letters stand close together.
int UnoVM::drawText(const char* s,int x){
  memset(picture,0,sizeof picture);const int left=x;
  for(;*s;s++){
    const char* g=glyphs+(*s-32)*5;int a=0,b=5;
    while(a<b&&!g[a])a++;
    while(b>a&&!g[b-1])b--;
    if(a==b)x+=2;
    for(;a<b;a++,x++)if(x>=0&&x<12)for(int y=0;y<7;y++)if(g[a]>>y&1)picture[y+1]|=1U<<x;
    x++;
  }
  return x-left-1;
}
bool UnoVM::showText(const Val& text,int speed){
  Val v=text.t==STR?text:scalarString(text);if(err)return false;
  const char* s=cstr(v);
  for(const char* c=s;*c;c++)if(*c<32||*c>126)return fail("matrix can show only letters, digits and symbols of ASCII");
  int width=drawText(s,12);
  if(width<=12){drawText(s,(12-width+1)/2);return io.matrix(picture)||fail("LED matrix unavailable");}
  for(int x=11;x>=-width;x--){
    drawText(s,x);
    if(!io.matrix(picture))return fail("LED matrix unavailable");
    if(!rest(speed))return false;
  }
  return true;
}

// "C4 D#4 Bb3:2 R:0.5": note, octave (4 if left out), beats (1 if left out).
bool UnoVM::playNotes(const char* s,int pin,int tempo){
  static const char wrong[]="music note must look like C4, F#5, Bb3:2 or R";
  while(true){
    while(*s==' '||*s=='\n')s++;
    if(!*s)return true;
    static const int8_t semitones[]={9,11,0,2,4,5,7}; // A..G above C
    char letter=*s++;int note=0;double beats=1;
    if(letter!='R'){
      if(letter<'A'||letter>'G')return fail(wrong);
      note=semitones[letter-'A'];
      if(*s=='#'){note++;s++;}else if(*s=='b'){note--;s++;}
      note+=12*(*s>='0'&&*s<='9'?*s++-'0':4);
    }
    if(*s==':'){
      const char* p=++s;while((*s>='0'&&*s<='9')||*s=='.')s++;
      beats=s==p?0:decimal(p);
    }
    if((*s&&*s!=' '&&*s!='\n')||!(beats>0&&beats<=32))return fail(wrong);
    int hz=letter=='R'?0:(int)(440*powerNumber(2,(note-57)/12.0)+0.5);
    uint32_t ms=(uint32_t)(beats*60000/tempo),sound=ms-ms/10;
    if(hz&&!io.tone(pin,hz))return fail("sound unavailable");
    bool ok=rest(sound);
    io.tone(pin,0); // a short gap keeps equal notes apart
    if(!ok||!rest(ms-sound))return false;
  }
}

// Three numbers, or one list of them, into the order the LEDs expect.
bool UnoVM::color(const Val* a,int n,uint8_t out[3]){
  int cell=CELL_END;
  if(n==1){if(a->t!=LIST||a->col()->len!=3)return false;cell=a->col()->head;}
  else if(n!=3)return false;
  for(int i=0;i<3;i++){
    const Val& v=n==1?cells[cell]:a[i];
    if((v.t!=INT&&v.t!=BOOL)||v.number()<0||v.number()>255)return false;
    out[i==2?2:1-i]=(uint8_t)v.number();
    if(n==1)cell=cells[cell].nextCell;
  }
  return true;
}

// Ask a time server (SNTP) through a normal UDP slot.
bool UnoVM::syncClock(){
  if(bleActive||!io.wifiConnected())return fail("connect Wi-Fi before time.sync()");
  int k=allocNet(UDP_BOUND);if(k<0)return false;
  bool done=false;
  if(io.netBindUDP(k,2390))for(int attempt=0;attempt<3&&!done&&!err;attempt++){
    uint8_t b[48]={0x23};uint32_t asked=io.ticks();
    memcpy(b+40,&asked,4);b[44]=(uint8_t)(attempt+1); // comes back, so an old answer is recognized
    if(io.netSendTo(k,"pool.ntp.org",123,b,48)!=48)continue;
    while(!done&&!err&&(uint32_t)(io.ticks()-asked)<1500){
      uint8_t ip[4];uint16_t port;int n=io.netRecvFrom(k,b,48,ip,port);
      if(n==-1)break;
      if(n==48&&(b[0]&7)==4&&b[1]&&b[1]<16&&!memcmp(b+24,&asked,4)&&b[28]==attempt+1){
        uint32_t seconds=((uint32_t)b[40]<<24|(uint32_t)b[41]<<16|(uint32_t)b[42]<<8|b[43])-2208988800UL;
        if(seconds>1700000000UL&&seconds<2147400000UL){
          clockBase=seconds;clockTicks=io.ticks()-((uint32_t)b[44]*1000>>8);done=true;
        }
      }
      if(!done)rest(10);
    }
  }
  closeNet(k);
  return done||fail("time server did not answer");
}
uint32_t UnoVM::clockNow(){
  uint32_t s=(uint32_t)(io.ticks()-clockTicks)/1000;
  clockBase+=s;clockTicks+=s*1000; // keeps working when the millisecond counter wraps
  return clockBase;
}

UnoVM::Val UnoVM::partCall(int id,const Val& f,Val* a,int n){
  auto within=[&](int j,int lo,int hi){return j<n&&whole(a[j])&&a[j].integer()>=lo&&a[j].integer()<=hi;};
  if(id==MX_SHOW&&(n==1||(n==2&&within(1,10,2000)))&&(a[0].t==STR||numeric(a[0]))){showText(a[0],n==2?(int)a[1].integer():80);return val();}
  if(id<=MX_IMAGE){
    if(id==MX_PIXEL&&(n==2||(n==3&&numeric(a[2])))&&within(0,0,11)&&within(1,0,7)){
      uint16_t& row=picture[(int)a[1].integer()];const uint16_t led=1U<<(int)a[0].integer();
      if(n==2)return intVal((row&led)!=0);
      if(truth(a[2]))row|=led;else row&=~led;
    }else if((id==MX_FILL&&n==1&&numeric(a[0]))||(id==MX_CLEAR&&!n)){
      for(auto& row:picture)row=n&&truth(a[0])?0xfff:0;
    }else if(id==MX_IMAGE&&n==1&&a[0].t==STR){
      // Three hexadecimal digits for each row, as the editor's drawing board writes them.
      uint16_t rows[8]={};int count=0;
      for(const char* s=cstr(a[0]);*s;s++){
        int c=*s,digit=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
        if(c==' ')continue;
        if(digit<0||count==24)return failed("matrix image needs 24 hexadecimal digits");
        for(int i=0;i<4;i++)if(digit&8>>i)rows[count/3]|=1U<<(count%3*4+i);
        count++;
      }
      if(count!=24)return failed("matrix image needs 24 hexadecimal digits");
      memcpy(picture,rows,sizeof rows);
    }else return failed("invalid matrix arguments: x 0..11, y 0..7");
    if(!io.matrix(picture))return failed("LED matrix unavailable");
    return val();
  }
  if(id==MU_STOP&&n<=1){stopTone();return val();}
  if(id==MU_TONE||id==MU_PLAY){
    const bool play=id==MU_PLAY;
    if(n<2||n>3||(play?a[1].t!=STR||(n==3&&!within(2,20,600)):!within(1,31,20000)||(n==3&&!within(2,1,600000))))return failed("invalid music arguments: tone(pin, 31..20000, ms) or play(pin, notes, tempo)");
    int pin=partPin(a[0]);if(err)return val();
    if((pin==2||pin==3)&&irqHandlers[pin-2]>=0)return failed("pin is in use by IRQ");
    stopTone();
    tonePin=pin;
    if(play)playNotes(cstr(a[1]),pin,n==3?(int)a[2].integer():120);
    else if(!io.tone(pin,(int)a[1].integer()))fail("sound unavailable");
    else if(n==3)rest((uint32_t)a[2].integer());
    else return val(); // sounds until music.stop()
    stopTone();return val();
  }
  if(id==NP_C&&n==2&&within(1,1,150)){
    int pin=partPin(a[0]);if(err)return val();
    Val v=bytesBuffer((size_t)a[1].integer()*3);if(err)return val();
    v.bytes()->len=(uint16_t)a[1].integer()*3;memset(byteData(*v.bytes()),0,v.bytes()->len);
    v.t=STRIP;v.aux=(uint8_t)pin;return v;
  }
  if(id==NP_FILL){
    uint8_t c[3];if(!color(a,n,c))return failed("colour needs (red, green, blue), each 0..255");
    for(int i=0;i<f.bytes()->len;i++)byteData(*f.bytes())[i]=c[i%3];
    return val();
  }
  if(id==NP_WRITE&&!n){
    if(servoPinBusy(f.aux&31))return failed("pin is in use by Servo");
    if(!io.strip(f.aux&31,byteData(*f.bytes()),f.bytes()->len))return failed("NeoPixel unavailable");
    return val();
  }
  if((id==SN_DHT11||id==SN_DHT22)&&n==1){
    int pin=partPin(a[0]);if(err)return val();
    uint8_t b[5]={};
    if(!io.dht(pin,b)||(uint8_t)(b[0]+b[1]+b[2]+b[3])!=b[4]||!b[4])return failed("sensor did not answer; check the wires and wait 2 seconds between readings");
    double humidity=id==SN_DHT11?b[0]+b[1]*0.1:(b[0]*256+b[1])*0.1;
    double celsius=id==SN_DHT11?b[2]+(b[3]&127)*0.1:((b[2]&127)*256+b[3])*0.1;
    if((id==SN_DHT11?b[3]:b[2])&128)celsius=-celsius;
    Val out=newCollection(LIST);
    if(!err)addItem(out,val(FLOAT,celsius),val());
    if(!err)addItem(out,val(FLOAT,humidity),val());
    return out;
  }
  if(id==SN_DISTANCE&&n==2){
    int trigger=partPin(a[0]),pin=err?-1:partPin(a[1]);if(err)return val();
    if(trigger==pin)return failed("distance needs two different pins: trigger, echo");
    int32_t us=io.echo(trigger,pin);
    if(us<0)return failed("distance sensor unavailable");
    if(!us)return val(); // nothing within about 4 m
    return val(FLOAT,(int)(us*10/58.2+0.5)/10.0);
  }
  if(id==T_SYNC&&(!n||(n==1&&numeric(a[0])&&a[0].number()>=-12&&a[0].number()<=14))){
    if(syncClock())clockOffset=(int32_t)((n?a[0].number():9)*3600);
    return val();
  }
  if((id==T_TIME||id==T_LOCAL)&&!n){
    if(!clockBase)return failed("clock is not set; call time.sync() first");
    uint32_t s=clockNow();if(id==T_TIME)return val(INT,s);
    s+=clockOffset;
    int days=(int)(s/86400),rest=(int)(s%86400),year=1970,month=0,weekday=(days+3)%7;
    auto leap=[&]{return year%4==0;}; // enough until 2038
    for(int size;days>=(size=365+leap());year++)days-=size;
    const int yearDay=days+1;
    for(int size;days>=(size=month==1?28+leap():30+((0xad5>>month)&1));month++)days-=size;
    const int parts[]={year,month+1,days+1,rest/3600,rest/60%60,rest%60,weekday,yearDay};
    Val out=newCollection(LIST);
    for(int part:parts)if(!err)addItem(out,intVal(part),val());
    return out;
  }
  return failed("invalid arguments or unsupported call");
}
