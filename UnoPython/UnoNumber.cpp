#include "UnoVM.h"
#include <math.h>
#include <stdlib.h>

double UnoVM::decimal(const char* p){
#if UNOPYTHON_SMALL_MATH
 // The parser validates syntax first. Retain up to 16 significant decimal
 // digits, enough for the VM's educational floating-point output.
 bool negative=false;if(*p=='-'||*p=='+'){negative=*p=='-';++p;}
 bool point=false,discarded=false;int kept=0,scale=0;double mantissa=0;
 while((*p>='0'&&*p<='9')||*p=='.'){
  if(*p=='.'){point=true;++p;continue;}
  unsigned d=(unsigned)(*p++-'0');
  if(!kept&&!d){if(point)--scale;continue;}
  if(kept<16){mantissa=mantissa*10+d;++kept;if(point)--scale;}
  else {if(!point)++scale;if(!discarded){if(d>=5)mantissa+=1;discarded=true;}}
 }
 if(*p=='e'||*p=='E'){
  ++p;bool minus=false;if(*p=='-'||*p=='+'){minus=*p=='-';++p;}
  int e=0;while(*p>='0'&&*p<='9'){if(e<1000)e=e*10+(*p-'0');++p;}
  scale+=minus?-e:e;
 }
 if(!kept)return negative?-0.0:0.0;
 if(scale>308)return negative?-INFINITY:INFINITY;
 if(scale< -350)return negative?-0.0:0.0;
 static const double powers[]={1e1,1e2,1e4,1e8,1e16,1e32,1e64,1e128,1e256};
 unsigned e=scale<0?(unsigned)-scale:(unsigned)scale;
 for(int i=8;i>=0;--i)if(e&(1u<<i))mantissa=scale<0?mantissa/powers[i]:mantissa*powers[i];
 return negative?-mantissa:mantissa;
#else
 return strtod(p,nullptr);
#endif
}

double UnoVM::powerNumber(double x,double y){
#if UNOPYTHON_SMALL_MATH
 // Whole powers use double exponentiation by squaring, even for integer
 // bases; integer bounds are checked by calc() without float32 rounding.
 if(y>=-2147483648.0&&y<=2147483647.0&&y==(int32_t)y){
  int32_t k=(int32_t)y;
  uint32_t n=k<0?0u-(uint32_t)k:(uint32_t)k;
  if(k<0)x=1/x;
  double result=1;
  while(n){if(n&1)result*=x;n>>=1;if(n)x*=x;}
  return result;
 }
 return (double)powf((float)x,(float)y);
#else
 return pow(x,y);
#endif
}
