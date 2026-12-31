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

#if UNOPYTHON_SMALL_MATH
// Sine (turn 0) and cosine (turn 1). The library versions need tables for
// reducing huge angles; this is a fraction of their size and, being double
// precision, also more accurate than their float versions.
double UnoVM::sine(double x,int turn){
 if(!isfinite(x))return NAN;
 // Angles this large carry no useful phase; only bring them into range.
 while(fabs(x)>1e9)x-=floor(x/6.283185307179586)*6.283185307179586;
 double k=floor(x*0.6366197723675814+0.5);
 double r=(x-k*1.57079632673412561417)-k*6.07710050650619224932e-11,z=r*r;
 turn+=(int)k;
 static const double S[]={1.58969099521155010221e-10,-2.50507602534068634195e-08,2.75573137070700676789e-06,-1.98412698298579493134e-04,8.33333333332248946124e-03,-1.66666666666666324348e-01,1};
 static const double C[]={-1.13596475577881948265e-11,2.08757232129817482790e-09,-2.75573143513906633035e-07,2.48015872894767294178e-05,-1.38888888888741095749e-03,4.16666666666666019037e-02,-0.5,1};
 const bool cosine=turn&1;const double* c=cosine?C:S;
 double y=0;for(int i=cosine?8:7;i;i--)y=y*z+*c++;
 if(!cosine)y*=r;
 return turn&2?-y:y;
}
#endif
