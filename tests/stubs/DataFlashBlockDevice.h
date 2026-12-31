#pragma once
#include <stdint.h>
#include <string.h>
// 8 KiB data flash: 1 KiB erase blocks that must be blank before programming.
// Counts wear and can lose power (every later operation fails) after N operations.
struct DataFlashBlockDevice {
  uint8_t bytes[8192]; int erases[8]={}, programs[8]={}, operationsLeft=-1; bool misuse=false;
  DataFlashBlockDevice(){memset(bytes,255,sizeof(bytes));}
  static DataFlashBlockDevice& getInstance(){static DataFlashBlockDevice d;return d;}
  uint32_t size()const{return sizeof(bytes);}
  uint32_t get_erase_size()const{return 1024;}
  uint32_t get_program_size()const{return 1024;}
  int read(void* p,uint32_t a,uint32_t n){if(a+n>sizeof(bytes)){misuse=true;return 1;}memcpy(p,bytes+a,n);return 0;}
  int erase(uint32_t a,uint32_t n){
    if(a%1024||n!=1024||a>=sizeof(bytes)){misuse=true;return 1;}
    if(!power()){if(torn)memset(bytes+a,255,512);torn=false;return 1;}
    memset(bytes+a,255,n);++erases[a/1024];return 0;
  }
  int program(const void* p,uint32_t a,uint32_t n){
    if(a%1024||n!=1024||a>=sizeof(bytes)||(uintptr_t)p%4){misuse=true;return 1;}
    for(uint32_t i=0;i<n;i++)if(bytes[a+i]!=255){misuse=true;return 1;}
    if(!power()){if(torn)memcpy(bytes+a,p,512);torn=false;return 1;}
    memcpy(bytes+a,p,n);++programs[a/1024];return 0;
  }
  bool torn=true; // the operation that loses power is left half done
  bool power(){if(operationsLeft<0)return true;if(!operationsLeft)return false;--operationsLeft;return true;}
  void resetCounts(){memset(erases,0,sizeof(erases));memset(programs,0,sizeof(programs));}
};
