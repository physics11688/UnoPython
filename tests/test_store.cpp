// Exercise the saved-program store against a flash model with wear counts and power loss.
#include "stubs/DataFlashBlockDevice.h"
#include "../UnoPython/UnoStore.h"
#include <assert.h>
#include <iostream>
#include <string>
typedef DataFlashBlockDevice Flash;
typedef UnoStore<Flash> Store;
static unsigned tests=0;
static const size_t CAP=2048;
static void check(bool ok){assert(ok);(void)ok;++tests;}
static std::string text(size_t n,int seed){std::string s;for(size_t i=0;i<n;i++)s+=(char)('a'+(i*7+seed+i/26)%26);return s;}
static bool load(Store& s,std::string& out){char b[CAP];size_t n=0;if(!s.load(b,CAP,n))return false;assert(!b[n]);out.assign(b,n);return true;}
static bool save(Store& s,const std::string& p){return s.save(p.data(),p.size())!=Store::FAILED;}
// The per-byte writer of v0.12, to prove that its data still loads.
static void legacySave(Flash& f,const std::string& p){
  auto w=[&](int a,uint32_t v){for(int i=0;i<4;i++)f.bytes[a+i]=(uint8_t)(v>>(8*i));};
  uint32_t h=2166136261UL;for(char c:p){h^=(uint8_t)c;h*=16777619UL;}
  memcpy(f.bytes+12,p.data(),p.size());w(4,p.size());w(8,h);w(0,0x31595055UL);
}
static int sum(const int* n){int total=0;for(int i=0;i<8;i++)total+=n[i];return total;}
int main(){
  std::string got;
  {Flash f;Store s(f);check(!load(s,got));check(s.erase()&&!sum(f.erases));}
  // Every size around the block boundaries, over short and long predecessors.
  const size_t sizes[]={1,2,500,1007,1008,1009,1010,2031,2032,2033,2034,2046,2047};
  for(size_t before:sizes)for(size_t n:sizes){
    Flash f;Store s(f);
    for(int round=0;round<4;round++){
      std::string p=text(round%2?n:before,round);f.resetCounts();
      check(s.save(p.data(),p.size())==Store::SAVED);check(load(s,got)&&got==p);check(!f.misuse);
      for(int b=0;b<8;b++)check(f.erases[b]<=1&&f.programs[b]<=1);
      check(sum(f.erases)<=3);
    }
  }
  // An unchanged save costs nothing; an edit at the start rewrites one block
  // once both slots hold the same tail.
  {Flash f;Store s(f);std::string p=text(1500,3);save(s,p);f.resetCounts();
   check(s.save(p.data(),p.size())==Store::UNCHANGED);check(!sum(f.erases)&&!sum(f.programs));
   p[0]='#';save(s,p);f.resetCounts();p[0]='!';check(save(s,p));check(sum(f.erases)==1&&sum(f.programs)==1);}
  // Wear is shared by both slots.
  {Flash f;Store s(f);for(int i=0;i<100;i++)check(save(s,text(300,i%2)+std::to_string(i)));check(f.erases[0]==50&&f.erases[4]==50);}
  // v0.12 programs load, are recognised as unchanged, and survive a failed upgrade.
  for(size_t n:{1,300,1012,1013,1800,2047}){
    Flash f;Store s(f);std::string p=text(n,4);legacySave(f,p);check(load(s,got)&&got==p);
    check(s.save(p.data(),p.size())==Store::UNCHANGED);
    f.operationsLeft=1;check(!save(s,text(1500,5)));check(load(s,got)&&got==p);
    f.operationsLeft=-1;check(save(s,"new"));check(load(s,got)&&got=="new");
    check(s.erase());check(!load(s,got));
  }
  // Bounds.
  {Flash f;Store s(f);check(s.save("",0)==Store::FAILED);static char big[9000]={};check(s.save(big,sizeof(big))==Store::FAILED);check(!f.misuse&&!sum(f.erases));
   std::string p=text(3000,1);check(save(s,p));char small[100]="keep";size_t n=4;check(!s.load(small,100,n)&&!strcmp(small,"keep")&&n==4);}
  // Power loss at every flash operation, cleanly or half way through it: the old
  // program stays until the new one is complete, and a retry works.
  for(bool torn:{false,true})for(int rounds=1;rounds<=2;rounds++)for(size_t n:{300,1500,2047})for(size_t before:{300,2047})for(int k=0;k<8;k++){
    Flash f;Store s(f);std::string old,p=text(n,9);for(int i=0;i<rounds;i++){old=text(before,5+i);save(s,old);}
    f.torn=torn;f.operationsLeft=k;const bool ok=save(s,p);f.operationsLeft=-1;
    // A short program can be complete even if its last write was cut off.
    check(load(s,got)&&(got==p||(!ok&&got==old)));
    check(save(s,p));check(load(s,got)&&got==p&&!f.misuse);
  }
  // Power loss while disabling: the older program must not come back.
  for(bool torn:{false,true})for(int k=0;k<3;k++){
    Flash f;Store s(f);save(s,"old");save(s,"current");f.torn=torn;f.operationsLeft=k;const bool ok=s.erase();f.operationsLeft=-1;
    const bool loaded=load(s,got);check(ok?!loaded:!loaded||got=="current");check(s.erase());check(!load(s,got));
  }
  // Damage to the newest copy falls back to the previous one, then to nothing.
  {Flash f;Store s(f);std::string p=text(1500,7);save(s,p);save(s,text(1500,8));f.bytes[4096+1200]^=1;check(load(s,got)&&got==p);
   f.bytes[1200]^=1;char b[CAP]="keep";size_t n=4;check(!s.load(b,CAP,n)&&!strcmp(b,"keep")&&n==4);}
  std::cout<<tests<<" program store checks passed\n";
}
