#include "../UnoPython/UnoMiniBle.h"
#include <assert.h>
#include <deque>
#include <vector>
#include <stdio.h>
#include <string.h>
using Bytes=std::vector<uint8_t>;
static unsigned checks=0;
#define CHECK(x) do{++checks;assert(x);}while(0)
struct MockHci:UnoHciPort {
  std::deque<Bytes> rx;std::vector<Bytes> sent;uint32_t time=0;bool open=false;bool fail=false;
  bool begin()override{open=true;return true;}void end()override{open=false;}
  uint32_t ticks()override{return time;}void pause()override{++time;}
  bool send(const uint8_t* p,size_t n)override {
    sent.emplace_back(p,p+n);if(fail)return false;
    if(p[0]==1){
      Bytes evt={4,0x0e,4,1,p[1],p[2],0};
      if(p[1]==2&&p[2]==0x20){evt[2]=7;evt.insert(evt.end(),{27,0,4});}
      rx.push_back(evt);
    }
    return true;
  }
  int receive(void* c,void(*consume)(void*,const uint8_t*,size_t))override{
    if(rx.empty())return 0;Bytes v=rx.front();rx.pop_front();consume(c,v.data(),v.size());return (int)v.size();
  }
  void packet(Bytes b){rx.push_back(b);}
  void att(Bytes b,uint8_t cid=4){Bytes p={2,1,0x20,(uint8_t)(b.size()+4),0,(uint8_t)b.size(),0,cid,0};p.insert(p.end(),b.begin(),b.end());packet(p);}
  void complete(uint8_t n=1){packet({4,0x13,5,1,1,0,n,0});}
  void connect(){packet({4,0x3e,19,1,0,1,0,1,0,0,0,0,0,0,0,24,0,0,0,100,0,0});}
  Bytes payload(){const auto& s=sent.back();CHECK(s.size()>=9&&s[0]==2);return Bytes(s.begin()+9,s.end());}
};
static void gattTest(){
  UnoMiniGatt g;uint8_t out[23],data[20];
  auto req=[&](Bytes p){uint8_t n=g.process(p.data(),p.size(),out);CHECK(n<=23);return Bytes(out,out+n);};
  CHECK(g.setName("UnoPython"));CHECK(!g.setName("1234567890123"));
  CHECK(req({2,247,0})==Bytes({3,23,0}));
  CHECK(req({0x10,1,0,0xff,0xff,0,0x28})==Bytes({0x11,6,1,0,5,0,0,0x18,6,0,6,0,1,0x18}));
  auto s=req({0x10,7,0,0xff,0xff,0,0x28});CHECK(s.size()==22&&s[0]==0x11&&s[1]==20&&s[2]==7&&s[4]==12&&!memcmp(s.data()+6,UnoMiniGatt::serviceUUID,16));
  auto c=req({8,7,0,12,0,3,0x28});CHECK(c.size()==23&&c[1]==21&&c[2]==8&&c[4]==0x0c&&c[5]==9);
  c=req({8,9,0,12,0,3,0x28});CHECK(c.size()==23&&c[2]==10&&c[4]==0x12&&c[5]==11);
  CHECK(req({4,12,0,12,0})==Bytes({5,1,12,0,2,0x29}));
  CHECK(req({0x12,9,0,65,0,66})==Bytes({0x13}));CHECK(g.read(data,20)==3&&data[0]==65&&data[1]==0&&data[2]==66);CHECK(g.read(data,20)==0);
  CHECK(req({0x52,9,0,99}).empty());CHECK(g.read(data,20)==1&&data[0]==99);
  CHECK(req({0x12,12,0,1,0})==Bytes({0x13})&&g.subscribed());
  CHECK(req({0x0a,12,0})==Bytes({0x0b,1,0}));CHECK(g.setTx((const uint8_t*)"abc",3));CHECK(req({0x0a,11,0})==Bytes({0x0b,'a','b','c'}));
  CHECK(req({0x0c,11,0,1,0})==Bytes({0x0d,'b','c'}));CHECK(req({0x0c,11,0,4,0})==Bytes({1,0x0c,11,0,7}));
  CHECK(req({0x0a,9,0})==Bytes({1,0x0a,9,0,2}));CHECK(req({0x12,12,0,2,0})==Bytes({1,0x12,12,0,0x13}));
  g.reset();CHECK(!g.subscribed()&&g.read(data,20)==0);
  uint32_t rand=3;for(int z=0;z<4096;z++){rand=rand*1664525u+1013904223u;Bytes p(rand%32);for(auto& v:p){rand=rand*1664525u+1013904223u;v=rand>>24;}req(p);}
}
int main(){
  gattTest();
  MockHci p;UnoMiniBle b(p);CHECK(b.begin()&&p.open&&p.sent.size()==4);CHECK(b.advertise("UnoPython"));
  CHECK(p.sent.size()==8&&p.sent[5][1]==8&&p.sent[5][4]==21&&!memcmp(p.sent[5].data()+10,UnoMiniGatt::serviceUUID,16));
  CHECK(p.sent[6][1]==9&&p.sent[6][4]==11&&!memcmp(p.sent[6].data()+7,"UnoPython",9));
  p.connect();b.poll();CHECK(b.connected());
  p.att({2,100,0});b.poll();CHECK(p.payload()==Bytes({3,23,0}));
  p.att({0x12,9,0,'x',0,'y'});b.poll();CHECK(p.payload()==Bytes({0x13}));uint8_t buf[20];CHECK(b.read(buf,20)==3&&buf[0]=='x'&&buf[1]==0&&buf[2]=='y');
  p.att({0x12,12,0,1,0});b.poll();CHECK(p.payload()==Bytes({0x13}));
  CHECK(b.write((const uint8_t*)"ok",2));CHECK(p.payload()==Bytes({0x1b,11,0,'o','k'}));
  CHECK(!b.write((const uint8_t*)"a",1));size_t prev=p.sent.size();p.att({0x0a,11,0});b.poll();CHECK(p.sent.size()==prev);
  p.complete(4);b.poll();CHECK(p.payload()==Bytes({0x0b,'o','k'}));
  p.att({1,2,3,4,5,6,7},6);b.poll();CHECK(p.payload()==Bytes({5,5})&&p.sent.back()[7]==6);
  p.packet({4,0x3e,13,5,1,0,0,0,0,0,0,0,0,0,0,0});b.poll();CHECK(p.sent.back()[0]==1&&p.sent.back()[1]==0x1b&&p.sent.back()[2]==0x20);
  // Split H4 and L2CAP packets, then concatenate an unrelated event.
  p.packet({2,1,0x20,6});p.packet({0,5,0,4,0,0x52,9});p.packet({2,1,0x10,3,0,0,'A','B',4,0x04,0});
  b.poll();b.poll();b.poll();CHECK(b.read(buf,20)==2&&buf[0]=='A'&&buf[1]=='B');
  p.packet({4,5,4,0,1,0,0x13});b.poll();CHECK(!b.connected()&&p.sent.back()[0]==1&&p.sent.back()[1]==0x0a&&p.sent.back()[4]==1);
  p.connect();b.poll();CHECK(b.connected());b.end();CHECK(!p.open&&!b.connected());
  MockHci f;f.fail=true;UnoMiniBle bad(f);CHECK(!bad.begin()&&!f.open);
  printf("mini BLE: %u checks passed including 4096 malformed/random ATT inputs\n",checks);
}
