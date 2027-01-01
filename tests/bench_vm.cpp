// Repeatable host-side interpreter benchmarks; no hardware latency included.
#include "../UnoPython/UnoVM.h"
#include <algorithm>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <cstdlib>

struct BenchIO : UnoIO {
 double result=0;
 void text(const char*) override {}
 void number(double n,bool) override {result=n;}
 bool interrupted() override {return false;}
 void pause(uint32_t) override {}
 uint32_t ticks() override {return 0;}
 void mode(int,int) override {}
 int read(int) override {return 0;}
 void write(int,int) override {}
 int adc(int) override {return 32768;}
 void pwm(int,int) override {}
 bool wifiConnect(const char*,const char*) override {return false;}
 void wifiDisconnect() override {}
 bool wifiConnected() override {return false;}
 void wifiConfig(uint8_t o[4][4]) override {memset(o,0,16);}
};

int main(){
 struct Case{const char* name;const char* source;double expected;};
 const Case cases[]={
  {"36 shared-prefix names","sensor0=0\nsensor1=1\nsensor2=2\nsensor3=3\nsensor4=4\nsensor5=5\nsensor6=6\nsensor7=7\nsensor8=8\nsensor9=9\nsensor10=10\nsensor11=11\nsensor12=12\nsensor13=13\nsensor14=14\nsensor15=15\nsensor16=16\nsensor17=17\nsensor18=18\nsensor19=19\nsensor20=20\nsensor21=21\nsensor22=22\nsensor23=23\nsensor24=24\nsensor25=25\nsensor26=26\nsensor27=27\nsensor28=28\nsensor29=29\nsensor30=30\nsensor31=31\nsensor32=32\nsensor33=33\nsensor34=34\nsensor35=35\ntotal=0\nfor i in range(50000):\n    total+=sensor1+sensor2+sensor3\nprint(total)",300000},
  {"24 variable loop","a=0\nb=0\nc=0\nd=0\ne=0\nf=0\ng=0\nh=0\nj=0\nk=0\nl=0\nm=0\nn=0\no=0\np=0\nq=0\nr=0\ns=0\nt=0\nu=0\nv=0\nw=0\ntotal=0\nfor i in range(100000):\n    total+=i%10\nprint(total)",450000},
  {"integer loop","total=0\nfor i in range(100000):\n    total+=(i%10)*3+1\nprint(total)",1450000},
  {"list allocation + append","total=0\nfor i in range(3000):\n    a=[]\n    for j in range(48):\n        a.append(j)\n    total+=sum(a)\nprint(total)",3384000},
  {"bytes allocation","total=0\nfor i in range(100000):\n    b=b'abcdef'\n    total+=len(b)\nprint(total)",600000},
  {"string conversion","total=0\nfor i in range(10000):\n    s=str(i)\n    total+=len(s)\nprint(total)",38890},
  {"nested branches","total=0\nfor i in range(100000):\n    if i%2==0:\n        total+=1\n        pass\n        pass\n    else:\n        total+=2\n        pass\n        pass\nprint(total)",150000},
  {"list copy","a=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19]\ntotal=0\nfor i in range(20000):\n    b=list(a)\n    total+=len(b)\nprint(total)",400000},
  {"dictionary lookup","d={'one':1,'two':2,'three':3,'four':4}\ntotal=0\nfor i in range(100000):\n    total+=d['four']\nprint(total)",400000}
 };
 for(const auto& c:cases){
  double times[5]={};
  for(double& ms:times){
   BenchIO io;UnoVM vm(io);char source[UnoVM::SOURCE];strcpy(source,c.source);
   auto a=std::clock();bool ok=vm.execute(source);auto b=std::clock();
   if(!ok||io.result!=c.expected){fprintf(stderr,"%s: expected %.0f, got %.0f (%s)\n",c.name,c.expected,io.result,vm.error()?vm.error():"ok");return 1;}
   ms=1000.0*(b-a)/CLOCKS_PER_SEC;
  }
  std::sort(times,times+5);printf("%-26s %8.2f ms (CPU ms, median 5)\n",c.name,times[2]);
 }
 printf("VM size: %zu bytes\n",sizeof(UnoVM));
}
