// The wire protocols of the simple sensors, against pins that change with time.
#include "../UnoPython/UnoBoardParts.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>
static std::vector<std::pair<unsigned long,int>> wave; // from this microsecond on, this level
static unsigned long released=0;static int written[20];
static int level(int){fakeMicros()+=1;int v=1;for(auto& e:wave)if(fakeMicros()-released>=e.first)v=e.second;return v;}
static void dhtWave(const uint8_t* bytes,int bits,int zero,int one){
  wave.clear();unsigned long t=30;wave.push_back({t,0});t+=80;wave.push_back({t,1});t+=80;
  for(int i=0;i<bits;i++){wave.push_back({t,0});t+=50;wave.push_back({t,1});t+=bytes[i/8]&0x80>>i%8?one:zero;}
  wave.push_back({t,0});wave.push_back({t+50,bits==40});released=fakeMicros();
}
int main(){
  fakeRead()=level;uint8_t out[5];int count=0;
  for(int zero=22;zero<=34;zero+=3)for(int one=62;one<=78;one+=4)for(int seed=0;seed<40;seed++){
    uint8_t in[5];for(int i=0;i<5;i++)in[i]=(uint8_t)(seed*37+i*91);
    dhtWave(in,40,zero,one);memset(out,0,5);assert(parts::dht(2,out)&&!memcmp(in,out,5));count++;
  }
  uint8_t in[5]={1,2,3,4,10};dhtWave(in,17,26,70);assert(!parts::dht(2,out)); // cut off
  wave.clear();assert(!parts::dht(2,out));wave={{0,0}};assert(!parts::dht(2,out)); // no sensor
  // Echo starts 450 us after the trigger and lasts for the distance.
  fakeWrite()=[](int p,int v){if(written[p]&&!v)released=fakeMicros();written[p]=v;};
  for(int us:{120,582,5820,23000}){wave={{0,0},{450,1},{450ul+us,0}};released=fakeMicros();int got=parts::echo(7,8);assert(got>us-12&&got<us+12);count++;}
  wave={{0,0},{450,1},{38450,0}};assert(parts::echo(7,8)==0); // nothing in front
  wave={{0,0}};assert(parts::echo(7,8)==0);wave={{0,1}};assert(parts::echo(7,8)==0); // not connected
  std::cout<<count+7<<" part protocol checks passed\n";
}
