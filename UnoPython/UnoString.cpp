#include "UnoVM.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// Compact only at safe interpreter boundaries, when no expressions, active
// function calls or hardware calls can hold untracked strings.
// Roots include global names/values, live collection cells, the current function
// table and route table, and an optional top-level loop iterable.
// All moves are toward the front, so updating an old offset cannot collide with
// any as-yet unprocessed old offset. No second string arena is required.
void UnoVM::compactStrings(Val* root){
  collect();
#if UNOPYTHON_SHARED_POOLS
  // Only relocate at a safe point, never from str() with live raw pointers.
  compactBytes();
#endif
  uint8_t live[(sizeof(strings)+7)/8]={};
  auto mark=[&](uint16_t off){live[off/8]|=(uint8_t)(1u<<(off%8));};
  auto markVal=[&](const Val& v){
    if(v.t==STR||v.t==ADDR||v.t==ACCEPTED)mark(v.s[0]);
    else if(v.t==IPTUP)for(int i=0;i<4;i++)mark(v.s[i]);
  };
  mark(0);
  if(root)markVal(*root);
  for(int i=0;i<classCount;i++)mark(classes[i].name);
  for(int i=0;i<funcCount;i++){mark(funcs[i].name);for(int j=0;j<funcs[i].argc;j++)mark(funcs[i].args[j]);}
  for(int i=0;i<routeCount;i++)mark(routes[i].path);
  for(int i=0;i<globalCount;i++){mark(globals[i].slotName);markVal(globals[i]);}
  if(cellCount)for(int i=0;i<CELL_SLOTS;i++)if(cells[i].nextCell!=CELL_FREE)markVal(cells[i]);
  uint16_t dest=0;
  for(uint16_t src=0;src<used;){
    size_t len=strlen(strings+src)+1;
    if(live[src/8]&(1u<<(src%8))){
      if(dest!=src){
        auto moveVal=[&](Val& v){
          if(v.t==STR||v.t==ADDR||v.t==ACCEPTED){if(v.s[0]==src)v.s[0]=dest;}
          else if(v.t==IPTUP)for(int i=0;i<4;i++)if(v.s[i]==src)v.s[i]=dest;
        };
        if(root)moveVal(*root);
        for(int i=0;i<classCount;i++)if(classes[i].name==src)classes[i].name=dest;
        for(int i=0;i<funcCount;i++){if(funcs[i].name==src)funcs[i].name=dest;for(int j=0;j<funcs[i].argc;j++)if(funcs[i].args[j]==src)funcs[i].args[j]=dest;}
        for(int i=0;i<routeCount;i++)if(routes[i].path==src)routes[i].path=dest;
        for(int i=0;i<globalCount;i++){if(globals[i].slotName==src)globals[i].slotName=dest;moveVal(globals[i]);}
        if(cellCount)for(int i=0;i<CELL_SLOTS;i++)if(cells[i].nextCell!=CELL_FREE)moveVal(cells[i]);
        memmove(strings+dest,strings+src,len);
      }
      dest+=len;
    }
    src+=len;
  }
  used=dest;clearStringCache();
}

// Portable float-to-text (including targets with integer-only printf).
// Seven significant decimal digits, rounded, with scientific notation for
// very small/large numbers; this is intentionally not CPython's exact repr.
UnoVM::Val UnoVM::scalarString(const Val& v){
  if(v.t==STR)return v;
  if(v.t==NONE)return str("None");
  if(v.t==BOOL)return str(v.number()?"True":"False");
  char b[40];
  if(v.t==INT){
    int32_t value;if(whole(v))value=v.integer();else return failed("integer overflow");
    uint32_t mag=value<0?0u-(uint32_t)value:(uint32_t)value;
    char* q=b+sizeof b;*--q=0;
    do{*--q=(char)('0'+mag%10);mag/=10;}while(mag);
    if(value<0)*--q='-';
    return str(q);
  }
  if(v.t!=FLOAT)return failed("str expects a scalar value");
  if(!isfinite(v.number()))return failed("nonfinite float");
  if(v.number()==0)return str(signbit(v.number())?"-0.0":"0.0");
  double x=fabs(v.number());int exponent=0;
  while(x>=10){x/=10;exponent++;}
  while(x<1){x*=10;exponent--;}
  uint32_t mantissa=(uint32_t)floor(x*1000000+0.5);
  if(mantissa>=10000000){mantissa/=10;exponent++;}
  char digits[8];snprintf(digits,sizeof digits,"%07lu",(unsigned long)mantissa);
  int n=7;while(n>1&&digits[n-1]=='0')n--;
  char* p=b;if(signbit(v.number()))*p++='-';
  if(exponent>=7||exponent<-4){
    *p++=digits[0];if(n>1){*p++='.';memcpy(p,digits+1,n-1);p+=n-1;}
    snprintf(p,sizeof(b)-(p-b),"e%+03d",exponent);
  }else if(exponent>=0){
    int whole=exponent+1;
    for(int i=0;i<whole;i++)*p++=i<n?digits[i]:'0';
    *p++='.';
    if(n<=whole)*p++='0';else{memcpy(p,digits+whole,n-whole);p+=n-whole;}
    *p=0;
  }else{
    *p++='0';*p++='.';for(int i=-1;i>exponent;i--)*p++='0';
    memcpy(p,digits,n);p+=n;*p=0;
  }
  return str(b);
}
