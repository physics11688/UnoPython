#include "UnoVM.h"
#include <string.h>
void UnoVM::clearIRQ(){for(int i=0;i<2;i++){if(irqHandlers[i]>=0)io.irqDetach(i+2);irqHandlers[i]=-1;}inIRQ=false;}
void UnoVM::dispatchIRQ(){if(inIRQ||err)return;inIRQ=true;for(int i=0;i<2&&!err;i++)if(irqHandlers[i]>=0&&io.irqTake(i+2)){Val arg=val(PIN,i+2);functionCall(irqHandlers[i],&arg,1);}inIRQ=false;}
UnoVM::Val UnoVM::peripheralCall(int id,const Val& f,Val* a,int n){
 auto within=[&](int j,int lo,int hi){return j<n&&whole(a[j])&&a[j].integer()>=lo&&a[j].integer()<=hi;};
 auto bad=[&](const char* e)->Val{return failed(e);};
 if(id==P_IRQ){if(servoPinBusy(f.aux))return bad("pin is in use by Servo");if(f.aux!=2&&f.aux!=3)return bad("IRQ only on D2 and D3");int i=f.aux-2;
  if(n==1&&a[0].t==NONE){io.irqDetach(f.aux);irqHandlers[i]=-1;return val();}
  if(n!=2||a[0].t!=NATIVE||a[0].integer()<FUNC_ID||a[0].integer()>=FUNC_ID+funcCount||a[0].tag()!=runGeneration||!within(1,1,3)||funcs[(int)a[0].integer()-FUNC_ID].argc!=1)return bad("irq(handler, trigger) needs one-argument def and trigger 1..3");
  if(!io.irqAttach(f.aux,(int)a[1].integer()))return bad("IRQ attach failed");irqHandlers[i]=(int)a[0].integer()-FUNC_ID;return val();}
 if(id==I2C_C||id==SPI_C||id==UART_C){int bus=id==I2C_C?1:id==SPI_C?2:3;
  if(n<1||n>(bus==2?4:2)||!within(0,0,0))return bad("only bus 0 supported; use positional arguments");
  int rate=bus==1?100000:bus==2?1000000:9600;int polarity=0,phase=0;
  if(n>=2){if(!within(1,1,bus==1?400000:bus==2?8000000:1000000))return bad("invalid bus rate");rate=(int)a[1].integer();}
  if(n>=3){if(!within(2,0,1))return bad("SPI polarity must be 0 or 1");polarity=(int)a[2].integer();}
  if(n==4){if(!within(3,0,1))return bad("SPI phase must be 0 or 1");phase=(int)a[3].integer();}
  if(!io.busBegin(bus,rate,polarity,phase))return bad("bus initialization failed");return val(BUS,bus);}
 if(id==I_SCAN){if(n!=0)return bad("scan expects no arguments");Val result=newCollection(LIST);if(err)return val();for(int addr=8;addr<=119;addr++){if(io.interrupted())return bad("KeyboardInterrupt");int r=io.i2cProbe(addr);if(r<0)return bad("I2C scan bus error");if(r&& !addItem(result,intVal(addr),val()))return val();}return result;}
 const uint8_t* data=nullptr;size_t size=0;
 if(id==I_WRITE||id==I_WRITEMEM){bool mem=id==I_WRITEMEM;if(n!=(mem?3:2)||!within(0,8,119)||(mem&&!within(1,0,255)))return bad("invalid I2C address/register");if(!payload(a[mem?2:1],data,size))return val();if(size>(mem?31:32))return bad("I2C write limit 32 bytes including register");uint8_t b[32];if(mem){b[0]=(uint8_t)a[1].integer();memcpy(b+1,data,size);data=b;size++;}int r=io.i2cWrite((int)a[0].integer(),data,size,true);if(r!=(int)size)return bad("I2C write failed or NACK");return mem?val():intVal(r);}
 if(id==I_READ||id==I_READMEM){bool mem=id==I_READMEM;if(n!=(mem?3:2)||!within(0,8,119)||(mem&&!within(1,0,255))||!within(mem?2:1,1,32))return bad("I2C read expects address, optional register, 1..32 bytes");Val out=bytesBuffer((size_t)a[mem?2:1].integer());if(err)return val();int addr=(int)a[0].integer();int count=(int)a[mem?2:1].integer();if(mem){uint8_t reg=(uint8_t)a[1].integer();if(io.i2cWrite(addr,&reg,1,false)!=1)return bad("I2C register select failed");}int r=io.i2cRead(addr,byteData(*out.bytes()),count);if(r!=count)return bad("I2C short read or NACK");out.bytes()->len=r;return out;}
 if(id==SP_WRITE||id==SP_TRANSFER||id==U_WRITE){if(n!=1)return bad("expected one bytes argument");if(!payload(a[0],data,size))return val();if(size>MAX_PACKET)return bad("transfer limit 512 bytes");if(id==U_WRITE){int r=io.uartWrite(data,size);if(r<0||r>(int)size)return bad("UART write failed");return intVal(r);}if(id==SP_WRITE){if(io.spiTransfer(data,nullptr,size)!=(int)size)return bad("SPI write failed");return val();}Val out=bytesBuffer(size);if(err)return val();if(!payload(a[0],data,size))return val();int r=io.spiTransfer(data,byteData(*out.bytes()),size);if(r!=(int)size)return bad("SPI transfer failed");out.bytes()->len=r;return out;}
 if(id==SP_READ||id==U_READ){if(n<1||n>(id==SP_READ?2:1)||!within(0,1,MAX_PACKET)||(n==2&&!within(1,0,255)))return bad("read size must be 1..512");Val out=bytesBuffer((size_t)a[0].integer());if(err)return val();int count=(int)a[0].integer();int r;if(id==SP_READ){uint8_t b[MAX_PACKET];memset(b,n==2?(int)a[1].integer():0,count);r=io.spiTransfer(b,byteData(*out.bytes()),count);if(r!=count)return bad("SPI read failed");}else {r=io.uartRead(byteData(*out.bytes()),count);if(r==0)return val();}if(r<0||r>count)return bad("read failed");out.bytes()->len=r;return out;}
 if(id==U_ANY&&n==0){int r=io.uartAny();if(r<0)return bad("UART unavailable");return intVal(r);}return bad("invalid peripheral arguments");
}

// Servo handles survive REPL commands, but are invalidated by detach/reset.
bool UnoVM::servoPinBusy(int pin) const {for(const auto& s:servos)if(s.pin==pin)return true;return false;}
void UnoVM::clearServos(){for(int i=0;i<SERVO_SLOTS;i++)if(servos[i].pin>=0){io.servoDetach(i,servos[i].pin);servos[i].pin=-1;}}
UnoVM::Val UnoVM::servoCall(int id,const Val& f,Val* a,int n){
 auto bad=[&](const char* msg)->Val{return failed(msg);};
 auto within=[&](int j,int lo,int hi){return j<n&&whole(a[j])&&a[j].integer()>=lo&&a[j].integer()<=hi;};
 if(id==SERVO_C){
   if(n!=1&&n!=3)return bad("Servo(pin) or Servo(pin, min_us, max_us)");
   if((a[0].t!=PIN||a[0].aux!=0)&&!whole(a[0]))return bad("Servo requires a pin number or Pin");
   if(a[0].number()<2||a[0].number()>13)return bad("Servo signal pin must be D2..D13");
   int pin=(int)a[0].number(),lo=1000,hi=2000;
   if(n==3){if(!within(1,500,1500)||!within(2,1500,2500)||a[1].integer()>=a[2].integer())return bad("invalid Servo pulse range (500..2500 us, around 1500)");lo=(int)a[1].integer();hi=(int)a[2].integer();}
   if(servoPinBusy(pin))return bad("pin is in use by Servo");
   if((pin==2||pin==3)&&irqHandlers[pin-2]>=0)return bad("pin is in use by IRQ");
   int i=0;while(i<SERVO_SLOTS&&servos[i].pin>=0)++i;
   if(i==SERVO_SLOTS)return bad("maximum 4 active servos");
   if(!io.servoAttach(i,pin,lo,hi))return bad("Servo attach failed (timer unavailable)");
   auto& s=servos[i];s.pin=pin;s.lo=lo;s.hi=hi;s.pulse=1500;
   if(++nextServo==0)++nextServo;s.tag=nextServo;Val r=val(SERVO);r.setTag(s.tag);return r;
 }
 int i=0;while(i<SERVO_SLOTS&&(servos[i].pin<0||servos[i].tag!=f.tag()))++i;
 if(i==SERVO_SLOTS)return bad("Servo is detached");
 auto& s=servos[i];
 if(id==SERVO_DETACH&&n==0){io.servoDetach(i,s.pin);s.pin=-1;return val();}
 if(id==SERVO_READ&&n==0)return intVal(((s.pulse-s.lo)*180+(s.hi-s.lo)/2)/(s.hi-s.lo));
 if(id==SERVO_READ_US&&n==0)return intVal(s.pulse);
 if(id==SERVO_WRITE&&n==1&&within(0,0,180)){s.pulse=s.lo+((int)a[0].integer()*(s.hi-s.lo)+90)/180;io.servoPulse(i,s.pulse);return val();}
 if(id==SERVO_US&&n==1&&within(0,s.lo,s.hi)){s.pulse=(int)a[0].integer();io.servoPulse(i,s.pulse);return val();}
 return bad("invalid Servo arguments: angle 0..180 or pulse within configured range");
}
