#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// The saved program, kept in two data flash slots that are written in turn.
// A save never touches the newest valid copy, so a power cut or a bad block
// leaves the previous program in place. Whole blocks are written: at most one
// erase per block and save, none if the program is unchanged.
//
// Slot: 0 magic, 4 length, 8 checksum, 12 sequence, 16 text (little endian).
// Checksum is FNV-1a over the text and then the sequence. The v0.12 layout
// (slot 0 only, other magic, no sequence, text at 12) can still be loaded.
//
// Flash has size(), read(), erase() and program(); the last three return 0 on
// success, like DataFlashBlockDevice in the Arduino core.
template<class Flash> class UnoStore {
public:
  static constexpr uint32_t BLOCK=1024, SLOT=4096, HEADER=16, OLD_HEADER=12;
  static constexpr uint32_t MAGIC=0x32595055UL, OLD_MAGIC=0x31595055UL;
  enum Status { SAVED, UNCHANGED, FAILED };
private:
  struct Copy { uint32_t text,length,sequence; bool valid; };
  Flash& flash;
  static uint32_t hash(uint32_t h,const uint8_t* p,size_t n){
    while(n--){h^=*p++;h*=16777619UL;}
    return h;
  }
  static uint32_t get(const uint8_t* p){
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
  }
  static void put(uint8_t* p,uint32_t v){for(int i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}

  Copy inspect(int slot){
    uint8_t part[64];const uint32_t base=(uint32_t)slot*SLOT;
    Copy c={0,0,0,false};
    if(flash.size()<2*SLOT||flash.read(part,base,HEADER))return c;
    const bool old=!slot&&get(part)==OLD_MAGIC;
    if(!old&&get(part)!=MAGIC)return c;
    const uint32_t want=get(part+8);
    c.length=get(part+4);c.text=base+(old?OLD_HEADER:HEADER);
    if(!old)c.sequence=get(part+12);
    if(!c.length||c.length>SLOT-HEADER)return c;
    uint32_t h=2166136261UL;
    for(uint32_t i=0,k;i<c.length;i+=k){
      k=c.length-i<sizeof(part)?c.length-i:sizeof(part);
      if(flash.read(part,c.text+i,k)||memchr(part,0,k))return c;
      h=hash(h,part,k);
    }
    if(!old){put(part,c.sequence);h=hash(h,part,4);}
    c.valid=h==want;return c;
  }
  // Newest valid slot, or -1.
  int newest(Copy& best){
    Copy a=inspect(0),b=inspect(1);
    const bool second=b.valid&&(!a.valid||b.sequence>a.sequence);
    best=second?b:a;
    return second?1:a.valid?0:-1;
  }
  bool same(uint32_t address,const void* data,uint32_t n){
    uint8_t part[64];const uint8_t* p=(const uint8_t*)data;
    for(uint32_t i=0,k;i<n;i+=k){
      k=n-i<sizeof(part)?n-i:sizeof(part);
      if(flash.read(part,address+i,k)||memcmp(part,p+i,k))return false;
    }
    return true;
  }
  // The aligned page buffer lives here, only while a save is running.
  __attribute__((noinline)) bool write(uint32_t slot,const uint8_t* head,const char* text,uint32_t n){
    alignas(4) uint8_t page[BLOCK];
    if(flash.erase(slot,BLOCK))return false;
    // The header block goes last: until then the slot is not a program.
    const uint32_t blocks=(HEADER+n+BLOCK-1)/BLOCK;
    for(uint32_t left=blocks;left--;){
      const uint32_t base=left*BLOCK,from=left?0:HEADER;
      uint32_t to=HEADER+n-base;if(to>BLOCK)to=BLOCK;
      memset(page,255,BLOCK);
      if(!left)memcpy(page,head,HEADER);
      memcpy(page+from,text+(base+from-HEADER),to-from);
      if(left&&same(slot+base,page,BLOCK))continue;
      if((left&&flash.erase(slot+base,BLOCK))||flash.program(page,slot+base,BLOCK)||!same(slot+base,page,BLOCK))return false;
    }
    return true;
  }
public:
  explicit UnoStore(Flash& f):flash(f){}

  // `out` and `length` only change after a stored program passed every check.
  bool load(char* out,size_t capacity,size_t& length){
    Copy c;
    if(newest(c)<0||c.length>=capacity||flash.read(out,c.text,c.length))return false;
    out[c.length]=0;length=c.length;return true;
  }

  // FAILED leaves the previously saved program loadable.
  Status save(const char* text,size_t n){
    if(!n||n>SLOT-HEADER||flash.size()<2*SLOT)return FAILED;
    Copy c;const int slot=newest(c);
    if(slot>=0&&c.length==n&&same(c.text,text,(uint32_t)n))return UNCHANGED;
    uint8_t head[HEADER];
    put(head,MAGIC);put(head+4,(uint32_t)n);put(head+12,slot<0?1:c.sequence+1);
    put(head+8,hash(hash(2166136261UL,(const uint8_t*)text,n),head+12,4));
    return write(slot==0?SLOT:0,head,text,(uint32_t)n)?SAVED:FAILED;
  }

  // Disable both copies, older one first so that it cannot come back if the
  // power fails in between. Not a secure wipe: later blocks keep their text.
  bool erase(){
    Copy c;const int slot=newest(c);
    if(slot<0)return true;
    const uint32_t current=slot?SLOT:0;
    return !flash.erase(SLOT-current,BLOCK)&&!flash.erase(current,BLOCK);
  }
};
