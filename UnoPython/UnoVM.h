#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "UnoConfig.h"
#if UNOPYTHON_DEMAND
#include <new>
#endif
#ifdef UNOPYTHON_PACKED_ERRORS
extern const signed char unoMessages[];
const char* unoExplain(const char*,char (&)[80]);
#endif

// All persistent VM storage is bounded. Hardware access is injected by the host.
struct UnoIO {
  virtual void text(const char*)=0;
  virtual void number(double,bool)=0;
  virtual void beginRun(){} // each execute(): forget an earlier interrupt request
  virtual bool interrupted()=0;
  virtual void pause(uint32_t ms)=0;
#if UNOPYTHON_DEMAND
  virtual bool canReserve(size_t){return true;}
#endif
  virtual bool stackLow(){return false;}
  virtual uint32_t minStackGap() const{return UINT32_MAX;} // unavailable on generic hosts // asked before every nested block, call and expression
  virtual uint32_t ticks()=0;
  virtual void mode(int pin,int mode)=0;
  virtual int read(int pin)=0;
  virtual void write(int pin,int value)=0;
  virtual int adc(int pin)=0;
  virtual void pwm(int pin,int duty)=0;
  virtual void dac(int,int){} // A0, 12-bit
  virtual bool servoAttach(int,int,int,int){return false;}
  virtual void servoPulse(int,int){}
  virtual void servoDetach(int,int){}
  virtual bool bleSupported() const{return false;}
  virtual bool bleBegin(){return false;}
  virtual void bleEnd(){}
  virtual bool bleAdvertise(const char*){return false;}
  virtual void bleStopAdvertising(){}
  virtual bool bleConnected(){return false;}
  virtual int bleRead(uint8_t*,size_t){return -1;}
  virtual bool bleWrite(const uint8_t*,size_t){return false;}
  virtual void blePoll(){}
  virtual bool wifiConnect(const char*,const char*)=0;
  // Settings stored on the board, for connect() without arguments.
  virtual bool wifiSaved(char (&)[33],char (&)[64]){return false;}
  virtual void wifiDisconnect()=0;
  virtual bool wifiConnected()=0;
  virtual bool wifiStartAP(const char*,const char*){return false;}
  virtual void wifiStopAP(){}
  virtual bool wifiAPRunning(){return false;}
  virtual bool wifiAPHasClient(){return false;}
  bool wifiReady(){return wifiConnected()||wifiAPRunning();}
  // Whether Wi-Fi has to be left before BLE can start.
  virtual bool wifiBlocksBLE(){return wifiReady();}
  virtual void wifiConfig(uint8_t out[4][4])=0;
  // -2: would block, -1: error, 0: TCP EOF.
  virtual bool tlsConnect(int,const char*,uint16_t){return false;}
  virtual bool busBegin(int,uint32_t,int,int){return false;}
  virtual int i2cProbe(int){return -1;} // 1: ACK, 0: NACK, -1: bus error
  virtual int i2cWrite(int,const uint8_t*,size_t,bool){return -1;}
  virtual int i2cRead(int,uint8_t*,size_t){return -1;}
  virtual int spiTransfer(const uint8_t*,uint8_t*,size_t){return -1;}
  virtual int uartRead(uint8_t*,size_t){return -1;}
  virtual int uartWrite(const uint8_t*,size_t){return -1;}
  virtual int uartAny(){return -1;}
  virtual bool irqAttach(int,int){return false;}
  virtual void irqDetach(int){}
  virtual bool irqTake(int){return false;}
  virtual bool netConnect(int,const char*,uint16_t){return false;}
  virtual bool netListen(int,uint16_t){return false;}
  virtual int netAccept(int,int,uint8_t[4],uint16_t&){return -1;}
  virtual bool netBindUDP(int,uint16_t){return false;}
  virtual int netSend(int,const uint8_t*,size_t){return -1;}
  virtual int netRead(int,uint8_t*,size_t){return -1;}
  virtual int netSendTo(int,const char*,uint16_t,const uint8_t*,size_t){return -1;}
  virtual int netRecvFrom(int,uint8_t*,size_t,uint8_t[4],uint16_t&){return -1;}
  virtual void netClose(int){}
  virtual bool matrix(const uint16_t[8]){return false;} // rows from the top; bit 0 is the left LED
  virtual bool tone(int,int){return false;} // pin, frequency; 0 Hz: silence
  virtual bool strip(int,const uint8_t*,size_t){return false;} // NeoPixel bytes: green, red, blue
  virtual bool dht(int,uint8_t[5]){return false;} // raw bytes, not yet checked
  virtual int32_t echo(int,int){return -1;} // trigger, echo pin: microseconds, 0 without an echo
  virtual ~UnoIO(){}
};

class UnoVM {
public:
  static const int SOURCE=2048, MAXLINES=96, MAXLINE=192;
  // Longer programs run where they are stored, for example in Flash. The caller
  // lends room for the line table, four bytes per line that holds code.
  static const int LONG_SOURCE=16384, LONG_LINES=500;
  // Room one more block or function may need, with the library code below it.
  static constexpr int STACK_RESERVE=3072;
  explicit UnoVM(UnoIO& io):io(io){reset();}
  void reset();
#if UNOPYTHON_DEMAND
  UnoVM(const UnoVM&)=delete;
  UnoVM& operator=(const UnoVM&)=delete;
  ~UnoVM(){releaseTables();}
  size_t tableBytes() const;
#endif
  // Stop servo signals without erasing REPL variables or Wi-Fi state.
  void stopOutputs(){clearServos();stopTone();}
  bool execute(const char* source,bool interactive=false); // only reads source
  bool executeLong(const char* source,uint32_t* table,int entries);
  // A program may also lie in several parts, in the order in which they run: whole
  // lines of a text in Flash, and the lines that differ from it in RAM.
  struct Text {
    static const uint32_t RAM=0x4000;
    const char *flash,*ram; const uint32_t* parts; int count;
    static uint32_t part(size_t at,size_t length){return uint32_t(at)|uint32_t(length)<<15;}
    static size_t length(uint32_t part){return part>>15;}
    const char* at(uint32_t place) const{return (place&RAM?ram:flash)+(place&(RAM-1));}
  };
  bool executeText(const Text&,uint32_t* table,int entries);
  static int codeLines(const Text&,int limit);
  // Lines that hold code, stopping once there are more than limit.
  static int codeLines(const char* source,int limit);
  struct MemoryUsage {uint16_t strings,peakStrings,bytes,peakBytes;uint8_t cells,peakCells;};
  MemoryUsage memoryUsage() const{return {used,stringPeak,byteHigh,bytePeak,cellCount,cellPeak};}
  void reportMemory();
#ifdef UNOPYTHON_PACKED_ERRORS
  const char* error(char (&buf)[80]) const {return unoExplain(err,buf);}
  bool interruptedError() const {return err && !strcmp(err,"KeyboardInterrupt");}
#else
  const char* error() const {return err;}
#endif
  int errorLine() const {return errLine;}
  static double sine(double x,int turn); // small build only: turn 0 sine, 1 cosine
private:
  enum Type:uint8_t {NONE,INT,FLOAT,BOOL,STR,PIN,WLAN,MOD,NATIVE,IPTUP,BYTES,ADDR,SOCK,RESPONSE,ACCEPTED,DGRAM,BUS,WEB,SERVO,LIST,DICT,COLMETHOD,CLASS,INSTANCE,BOUND_METHOD,BLEOBJ,STRIP};
  enum Mod {MACHINE=1,TIME,NETWORK,SOCKET,REQUESTS,WEBSERVER,MATH,BLUETOOTH,MATRIX,MUSIC,NEOPIXEL,SENSOR};
  enum Native {PRINT=1, PIN_C, ADC_C, PWM_C, SLEEP, SLEEP_MS,TICKS_MS,WLAN_C,INT_C,FLOAT_C,BOOL_C,ABS_C,LEN_C,
    P_VALUE,P_ON,P_OFF,P_TOGGLE,P_READ,P_DUTY,W_ACTIVE,W_CONNECT,W_DISCONNECT,W_CONNECTED,W_CONFIG, S_C,S_CONNECT,S_BIND,S_LISTEN,S_ACCEPT,S_SEND,S_SENDALL,S_RECV,S_SENDTO,S_RECVFROM,S_CLOSE,S_TIMEOUT,H_GET,H_POST,H_READ,H_CLOSE, I2C_C=60,SPI_C,UART_C,I_WRITE,I_READ,I_WRITEMEM,I_READMEM,SP_WRITE,SP_READ,SP_TRANSFER,U_WRITE,U_READ,U_ANY,P_IRQ,WEB_C=80,WEB_ROUTE,WEB_RUN,WEB_ONCE,W_START_AP,SERVO_C=85,SERVO_WRITE,SERVO_US,SERVO_READ,SERVO_READ_US,SERVO_DETACH,LIST_C,DICT_C,SUM_C,STR_C,MIN_C,MAX_C,I_SCAN, M_SQRT=120,M_SIN,M_COS,M_TAN,M_FLOOR,M_CEIL,TICKS_DIFF,TICKS_ADD,DAC_C,DAC_WRITE,DAC_U16,BLE_C,BLE_ACTIVE,BLE_ADV,BLE_STOP_ADV,BLE_CONNECTED,BLE_READ,BLE_WRITE,BLE_POLL,
    MX_SHOW=140,MX_PIXEL,MX_FILL,MX_CLEAR,MX_IMAGE,MU_TONE,MU_PLAY,MU_STOP,NP_C,NP_FILL,NP_WRITE,SN_DHT11,SN_DHT22,SN_DISTANCE,T_SYNC,T_LOCAL,T_TIME};
  static constexpr int MAX_PACKET=512, BYTE_SLOTS=6, NET_SLOTS=UNO_WIFI?4:1;
  // One bounded arena, shared by all bytes objects. No heap allocations.
  static constexpr size_t BYTE_ARENA=1152;
  struct ByteBlock {uint16_t refs=0,len=0,port=0;uint8_t ip[4]={};uint16_t offset:15,literal:1; ByteBlock():offset(0),literal(0){}};
  // The low-RAM profile grows strings upward and byte blocks downward.
  // Offset is the distance from the high end to the first data byte.
  // Never derive that address from len: a short read can shrink len.
#if UNOPYTHON_SHARED_POOLS
  uint8_t* byteAddress(uint16_t offset){return reinterpret_cast<uint8_t*>(strings+sizeof(strings)-offset);}
  size_t byteRoom() const {
    size_t gap=sizeof(strings)-used-byteHigh;
    return gap<BYTE_ARENA-byteHigh ? gap : BYTE_ARENA-byteHigh;
  }
#else
  uint8_t byteArena[BYTE_ARENA];
  uint8_t* byteAddress(uint16_t offset){return byteArena+offset;}
  size_t byteRoom() const {return BYTE_ARENA-byteHigh;}
#endif
  static uint16_t blockOffset(uint16_t high,uint16_t len){
#if UNOPYTHON_SHARED_POOLS
    return high+len;
#else
    (void)len;return high;
#endif
  }
public:
  // The host can borrow this buffer ONLY between reset() and the next
  // execution, with no live VM values. Never use it for the program itself.
  template<size_t Required> char* idleScratch(){
    static_assert(Required<=BYTE_ARENA,"idle buffer too small");
    return reinterpret_cast<char*>(byteAddress(blockOffset(0,BYTE_ARENA)));
  }
private:
  uint16_t byteHigh=0,bytePeak=0;
  uint8_t* byteData(const ByteBlock& b){return byteAddress(b.offset);}
  void compactBytes();
  struct Collection {uint32_t generation=0;uint16_t refs=0;uint8_t type=0,head=254,len=0,tail=254,owner=0;};
  static_assert(STRIP<32,"type sets are 32-bit masks");
  static bool oneOf(uint8_t t,uint32_t set){return set>>t&1;}
  static bool collectionRef(uint8_t t){return oneOf(t,1UL<<LIST|1UL<<DICT|1UL<<COLMETHOD|1UL<<INSTANCE|1UL<<BOUND_METHOD);}
  // 12-byte, four-byte-aligned tagged value. Copy via memcpy rather than
  // dereferencing an unaligned double or pointer. Tagged native/class IDs
  // need only one word, so the other word holds the full generation/handle.
  // Instances keep their generation in the shared collection descriptor.
  // A strip method uses spare bits above the five-bit GPIO number.
  struct Val {
    union {uint32_t raw[2];uint16_t s[4];};
    uint8_t t=NONE,aux=0;
    // The last two bytes belong to the variable slot, never to its value.
    // Set before publishing a slot. Assignment and copies leave names alone.
    union { uint16_t slotName; uint8_t nextCell; }; // Cells have no variable name.
    Val():raw{0,0}{} Val(const Val& o):raw{0,0},t(o.t),aux(o.aux){copy(o);}
    double number()const{
      if(t==NATIVE||t==CLASS)return raw[0];
      if((t==INT||t==BOOL)&&!aux)return integer();
      double x;memcpy(&x,raw,sizeof x);return x;
    }
    int32_t integer()const{int32_t v;memcpy(&v,raw,sizeof v);return v;}
    void setInt(int32_t v){memcpy(raw,&v,sizeof v);raw[1]=0;aux=0;}
    void setNumber(double x){
      if(t==NATIVE||t==CLASS){raw[0]=(uint32_t)x;raw[1]=0;}
      else if(t==INT||t==BOOL){
        // Preserve any existing non-32-bit payloads (e.g. unsigned NTP time).
        // Ordinary integer bytecode paths use intVal and never convert twice.
        if(x>=-2147483648.0&&x<=2147483647.0){int32_t v=(int32_t)x;if(double(v)==x){setInt(v);return;}}
        aux=1;memcpy(raw,&x,sizeof x);
      }else memcpy(raw,&x,sizeof x);
    }
    ByteBlock* bytes()const{ByteBlock* p;memcpy(&p,raw,sizeof p);return p;}
    Collection* col()const{Collection* p;memcpy(&p,raw,sizeof p);return p;}
    void setBytes(ByteBlock* p){raw[0]=raw[1]=0;memcpy(raw,&p,sizeof p);}
    void setCol(Collection* p){raw[0]=raw[1]=0;memcpy(raw,&p,sizeof p);}
    uint32_t tag()const{
      if(t==INSTANCE||t==BOUND_METHOD)return col()->generation;
      if(t==STRIP)return (aux>>5)==1?NP_WRITE:(aux>>5)==2?NP_FILL:0;
      return raw[1];
    }
    void setTag(uint32_t v){
      if(t==INSTANCE||t==BOUND_METHOD)col()->generation=v;
      else if(t==STRIP)aux=uint8_t((aux&31)|(v==NP_WRITE?32:v==NP_FILL?64:0));
      else raw[1]=v;
    }
    bool pooled() const{return oneOf(t,1UL<<BYTES|1UL<<DGRAM|1UL<<STRIP)||collectionRef(t);}
    void count(int d){if(collectionRef(t)){if(col())col()->refs+=d;}else if(bytes())bytes()->refs+=d;}
    void copy(const Val& o){raw[0]=o.raw[0];raw[1]=o.raw[1];if(pooled())count(1);}
    void release(){if(pooled())count(-1);}
    ~Val(){release();}
    Val& operator=(const Val& o){if(this!=&o){release();t=o.t;aux=o.aux;copy(o);}return *this;}
  };
  static_assert(sizeof(double)==8 && sizeof(void*)<=8 && sizeof(Val)==12,"compact value layout");
  enum NetMode:uint8_t {FREE,TCP_NEW,TCP_BOUND,TCP_STREAM,TCP_LISTEN,UDP_NEW,UDP_BOUND,HTTP_STREAM};
  struct NetState {uint32_t generation=0,timeout=5000,remaining=0,chunk=0;uint16_t port=0,status=0;uint8_t mode=FREE;bool sized:1,chunked:1,done:1,chunkCRLF:1,rxFault:1;
    uint8_t rxPos=0,rxEnd=0,rx[64]={};
    NetState():sized(false),chunked(false),done(false),chunkCRLF(false),rxFault(false){}
  };
  ByteBlock bytePool[BYTE_SLOTS];
  static constexpr int COL_SLOTS=12,CELL_SLOTS=64;
  enum :uint8_t {CELL_END=254,CELL_FREE=255};
  Collection collections[COL_SLOTS];
#if UNOPYTHON_DEMAND
  // At most four fixed-size allocations per session. No resizing or
  // eviction: pointers stay valid until reset, even inside callbacks.
  template<class T> bool ensureTable(T*& p,size_t count){
    if(p)return true;
    if(io.canReserve(sizeof(T)*count))p=new(std::nothrow) T[count];
    return p || fail("not enough memory for VM table");
  }
  void releaseTables();
  Val* cells=nullptr;
#else
  Val cells[CELL_SLOTS];
#endif
  uint8_t freeHint=CELL_SLOTS,cellCount=0,cellPeak=0;
  void freeCell(int i){cells[i]=val();cells[i].nextCell=CELL_FREE;--cellCount;if(i<freeHint)freeHint=(uint8_t)i;}
  void collect(); void clearCollections(); Val newCollection(Type); bool addItem(const Val&,const Val&,const Val&);
  int itemCell(const Val&,int); int dictCell(const Val&,const Val&); bool keyOK(const Val&); bool equal(const Val&,const Val&,int=0);
  Val subscript(Val,Val); Val slice(const Val&,const Val&,const Val&,const Val&); bool putItem(Val,Val,Val); Val collectionMember(Val,const char*); Val collectionCall(Val,Val*,int);
  bool contains(const Val&,const Val&); void showCollection(Val,int); Val iterationItem(const Val&,int);
#if UNOPYTHON_DEMAND
  NetState* nets=nullptr;
#else
  NetState nets[NET_SLOTS];
#endif
  uint32_t nextHandle=0;
  Val makeBytes(const uint8_t*,size_t,bool=false);Val bytesBuffer(size_t need=MAX_PACKET);Val address(const char*,int);Val peerAddress(const uint8_t*,uint16_t);
  Val index(Val,int);int length(const Val&);bool payload(const Val&,const uint8_t*&,size_t&);
  int allocNet(NetMode);int netSlot(uint32_t);uint32_t handle(int);void closeNet(int);void closeAll();
  int readNetRaw(int,uint8_t*,size_t);int readNet(int,uint8_t*,size_t);int httpByte(int);bool sendAll(int,const uint8_t*,size_t);bool httpLine(int,char*,size_t,size_t&);
  Val httpRequest(bool,Val*,int);Val httpRead(int,size_t);Val netCall(int,const Val&,Val*,int);static int module(const char*);
  Val peripheralCall(int,const Val&,Val*,int);
  bool bleActive=false;Val bleCall(int,Val*,int);
  static constexpr int SERVO_SLOTS=4;
  struct ServoState {uint32_t tag=0;int16_t pin=-1,lo=1000,hi=2000,pulse=1500;};
  ServoState servos[SERVO_SLOTS];uint32_t nextServo=0;
  bool servoPinBusy(int) const;
  void clearServos();
  __attribute__((noinline)) Val servoCall(int,const Val&,Val*,int);
  // Built-in LEDs, sound, NeoPixel, sensors and clock (UnoParts.cpp).
  uint16_t picture[8]={};
  int8_t tonePin=-1;
  uint32_t clockBase=0,clockTicks=0;int32_t clockOffset=0; // UTC seconds at clockTicks; 0: not set
  __attribute__((noinline)) Val partCall(int,const Val&,Val*,int);
  void stopTone(){if(tonePin>=0){io.tone(tonePin,0);tonePin=-1;}}
  bool rest(uint32_t ms); // wait; false after Ctrl+C
  int partPin(const Val&);
  int drawText(const char*,int x);
  bool showText(const Val&,int speed);
  bool playNotes(const char*,int pin,int tempo);
  bool color(const Val*,int n,uint8_t out[3]);
  bool syncClock();uint32_t clockNow();
  int8_t irqHandlers[2]={-1,-1};bool inIRQ=false;void clearIRQ();void dispatchIRQ();
  // Four bytes describe a line of code: where it starts, its indentation and the
  // line after its block (leaf lines reuse this field for assignments).
  // A line ends at \n, # or NUL, so the source stays as it is.
  struct Line {
    uint32_t bits;
    uint16_t offset() const{return bits&0x7fffu;}
    uint8_t indent() const{return (bits>>15)&255u;}
    int block() const{return bits>>23;}
    void setBlock(int line){bits=(bits&0x7fffffu)|(uint32_t(line)<<23);}
  };
  static_assert(LONG_SOURCE<=int(Text::RAM) && LONG_LINES<512 && MAXLINE<=256,"packed line range");
  // At most 500 lines, four arguments and three classes (owner 0 = global).
  struct Func { uint16_t name,args[4]; uint16_t first:9,argc:3,owner:2; uint16_t end; };
  enum Flow {NORMAL,BREAK,CONTINUE,RETURN,FAILED};
  struct Result { Flow flow; Val value; };
  struct Frame {Val vars[8]; uint8_t count;};
  UnoIO& io;
  static constexpr int GLOBALS=40, FUNCS=16, FUNC_ID=100; // a function is NATIVE FUNC_ID+index
  static_assert(FUNC_ID+FUNCS<=M_SQRT,"function numbers");
#if UNOPYTHON_DEMAND
  Val* globals=nullptr;
#else
  Val globals[GLOBALS];
#endif
  
  // Hints only: slot indices survive string compaction. Always recheck names.
  uint8_t globalHint[8]={};
  Val* findSlot(Val*,int,const char*);
#if UNOPYTHON_TINY_RAM
  Frame* activeFrame=nullptr;
  Frame& localFrame(){return *activeFrame;}
#else
  Frame frames[3];
  Frame& localFrame(){return frames[frameCount-1];}
#endif
  Line* lines=nullptr; Text source={}; int lineCount=0;
  const char* lineText(int i) const{return source.at(lines[i].offset());}
#if UNOPYTHON_DEMAND
  Func* funcs=nullptr;
#else
  Func funcs[FUNCS];
#endif
   uint32_t runGeneration=0;
  struct ClassDef {uint16_t name; uint8_t base;};
  ClassDef classes[3];
  uint8_t globalCount,frameCount,funcCount,classCount=0;
#if UNOPYTHON_TINY_RAM
  static_assert(UNOPYTHON_SHARED_POOLS && BYTE_ARENA<=1344,"tiny RAM requires shared storage");
  char strings[1344];
#else
  char strings[2048];
#endif
  uint16_t used,stringPeak=0;
  uint16_t stringCache[16]; void clearStringCache();
  enum ErrKind:uint8_t {E_RUNTIME,E_VALUE,E_TYPE,E_INDEX,E_KEY,E_NAME,E_ZERO,E_OVERFLOW,E_IO,E_INTERRUPT,E_ANY};
  const char* err; int errLine,currentLine; uint8_t exprDepth,blockDepth;ErrKind errKind=E_RUNTIME;
  static ErrKind classifyError(const char*); static int exceptionKind(const char*);
  Result tryStatement(int&,int,int,const char*);
  Result raiseStatement(const char*);
  bool stationActive,apActive=false;
  struct Route {uint16_t path;uint8_t function;bool post;};
  Route routes[6];uint8_t routeCount=0;uint32_t webId=0;uint16_t webPort=80;bool webRunning=false;
  __attribute__((noinline)) Val webCall(int,const Val&,Val*,int);
  bool webServe(int,bool);
  void webClient(int);
  bool webReply(int,int,const char*,const uint8_t*,size_t);
  static Val boolVal(bool b){return intVal(b,BOOL);}
  // Zero-initialized values need no floating point argument or conversion.
  static Val val(Type t=NONE){Val v;v.t=t;return v;}
  static Val val(Type t,double n);
  static Val intVal(int32_t x,Type t=INT){Val v;v.t=t;v.setInt(x);return v;}
  static double decimal(const char*);
  static double powerNumber(double,double);
#ifdef UNOPYTHON_PACKED_ERRORS
  // Thumb-2 can pass an offset in a single instruction. Materialize
  // the full Flash address once per handler instead of once per caller.
  static const char* diagnostic(uint16_t offset){
    return reinterpret_cast<const char*>(unoMessages)+offset;
  }
  __attribute__((noinline)) bool failAt(uint16_t offset){return fail(diagnostic(offset));}
  __attribute__((noinline)) Val failedAt(uint16_t offset){return failed(diagnostic(offset));}
  __attribute__((noinline)) Result failureAt(uint16_t offset){return failure(diagnostic(offset));}
#endif
  bool fail(const char*);
  // Report an error and return an empty value; shared, as there are many callers.
  Val failed(const char*);
  Result failure(const char* message=nullptr);
  // Position (from 1) of a name in a list of words separated by spaces, or 0.
  static int position(const char* name,const char* words);
  bool enterExpr();
  void compactStrings(Val* root=nullptr);
  void maybeCompactStrings(Val* root=nullptr){
    if(blockDepth!=1 || frameCount)return;
    size_t capacity=sizeof(strings);
#if UNOPYTHON_SHARED_POOLS
    // A full byte pool leaves only part of the space for strings. The
    // normal threshold might never reclaim temporary strings.
    capacity-=byteHigh;
#endif
    if(used>capacity*3/4)compactStrings(root);
  }
  Val scalarString(Val);
  bool truth(const Val&);
  bool numeric(const Val&);
  bool whole(const Val&);
  Val str(const char*);
  const char* cstr(const Val&);
  void show(Val,bool repr=false,int depth=0);
  bool get(const char*,Val&);
  Result assignLine(int,const char*,const char*,char,Val*);
  Val* variableSlot(const char*);
  bool set(const char*,Val);
  bool prepare(int entries);
  bool execute(const Text&,Line* table,int entries,size_t limit,bool interactive);
  int physicalLine(int) const;
  int blockEnd(int,int);
  Result run(int,int,int,bool);
  Result statement(int&,int,int,bool);
  Val call(const Val&,Val*,int); Val callNative(const Val&,Val*,int); Val decodeBytes(const Val&); Val concat(const Val&,const Val&);
  Val member(Val,const char*);
  Val functionCall(int,Val*,int);
  bool defineFunction(int,int,int,const char*,uint8_t,int&);
  Result classStatement(int&,int,int,const char*);
  Val objectMember(Val,const char*);
  bool putAttribute(Val,const char*,Val);
  __attribute__((noinline)) Val objectCall(Val,Val*,int);
  int findMethod(int,const char*) const;
  bool instanceOf(const Val&,int) const;
  static bool identStart(char); static bool identChar(char);
  static void ws(const char*&); static bool word(const char*&,const char*);
  static bool symbol(const char*&,const char*); static bool identifier(const char*&,char*,size_t);
  static bool end(const char*); static bool colon(const char*);
  struct Parser {
    UnoVM& m; const char* p;
    Parser(UnoVM& m,const char* p):m(m),p(p){}
    Val expr(bool=true); Val logicOr(bool); Val logicAnd(bool); Val logicNot(bool);
    Val comparison(bool); Val sum(bool); Val product(bool); Val unary(bool); Val power(bool); Val atom(bool); Val literal(bool); void tuple(Val&,bool);
    bool hasComprehension(char) const; Val comprehension(bool,bool);
    // Single-character arithmetic uses its own character code.
    enum : char { FloorDiv=1, Power };
    enum Comparison : uint8_t { NoOp, Eq, Ne, Lt, Le, Gt, Ge, In, NotIn };
    Val calc(const Val&,const Val&,char);
    bool compare(const Val&,const Val&,Comparison);
  };
};
