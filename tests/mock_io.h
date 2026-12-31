#pragma once
#include "../UnoPython/UnoVM.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
struct Mock:UnoIO{
 std::string out;int pins[20]={},modes[20]={},duties[20]={};uint32_t time=0;bool connected=false,stopped=false;int calls=0,interruptAfter=-1;
 void text(const char* s)override{out+=s;} void number(double v,bool f)override{std::ostringstream s;if(f){s<<v;if(std::isfinite(v)&&std::trunc(v)==v&&s.str().find_first_of("eE.")==std::string::npos)s<<".0";}else s<<(int32_t)v;out+=s.str();}
 int stackChecks=0,stackLimit=-1;bool stackLow()override{return stackLimit>=0&&stackChecks++>=stackLimit;}
 bool interrupted()override{return stopped||(interruptAfter>=0&&++calls>=interruptAfter);} void pause(uint32_t n)override{time+=n;} uint32_t ticks()override{return time;}
 void mode(int p,int m)override{modes[p]=m;} int read(int p)override{return pins[p];} void write(int p,int v)override{pins[p]=v;}
 int adc(int)override{return 32768;} void pwm(int p,int d)override{duties[p]=d;}
 int dacValue=-1;void dac(int p,int d)override{assert(p==14);dacValue=d;}
 bool bleAvailable=true,bleOn=false,bleLinked=false,bleAdv=false;std::string bleIn,bleOut,bleName;
 bool bleSupported()const override{return bleAvailable;}
 bool bleBegin()override{return bleOn=true;}
 void bleEnd()override{bleOn=bleLinked=bleAdv=false;}
 bool bleAdvertise(const char* name)override{bleName=name;return bleAdv=true;}
 void bleStopAdvertising()override{bleAdv=false;}
 bool bleConnected()override{return bleLinked;}
 int bleRead(uint8_t* p,size_t n)override{if(n>bleIn.size())n=bleIn.size();memcpy(p,bleIn.data(),n);bleIn.erase(0,n);return n;}
 bool bleWrite(const uint8_t* p,size_t n)override{bleOut.assign((const char*)p,n);return true;}
 int servoPins[4]={-1,-1,-1,-1},servoPulses[4]={};bool servoOK=true;
 bool servoAttach(int i,int p,int lo,int hi)override{assert(i>=0&&i<4&&servoPins[i]<0&&lo<=1500&&hi>=1500);if(!servoOK)return false;servoPins[i]=p;servoPulses[i]=1500;return true;}
 void servoPulse(int i,int us)override{assert(servoPins[i]>=0);servoPulses[i]=us;}
 void servoDetach(int i,int p)override{assert(servoPins[i]==p);servoPins[i]=-1;servoPulses[i]=0;}
 bool wifiConnect(const char* s,const char* p)override{return connected=!strcmp(s,"TEST")&&!strcmp(p,"password");} void wifiDisconnect()override{connected=false;} bool wifiConnected()override{return connected;}
 bool ap=false,apClient=false,apOK=true;std::string apName,apPass;
 bool wifiStartAP(const char* n,const char* p)override{apName=n;apPass=p;return ap=apOK;}
 void wifiStopAP()override{ap=false;apClient=false;}
 bool wifiAPRunning()override{return ap;}
 bool wifiAPHasClient()override{return ap&&apClient;}
 void wifiConfig(uint8_t o[4][4])override{uint8_t x[4][4]={{192,168,1,50},{255,255,255,0},{192,168,1,1},{1,1,1,1}};memcpy(o,x,sizeof x);}
 std::string incoming, sent, host; size_t pos=0;bool block=false, partial=false;size_t readLimit=512;int netReadCalls=0;bool netReadFail=false;int acceptWait=0,accepted=0,blockAfter=-1;bool sendFail=false,readBlock=false;int closed=0;uint16_t port=0;
 bool netConnect(int,const char* h,uint16_t p)override{host=h;port=p;pos=0;sent.clear();return true;}
 bool netListen(int,uint16_t p)override{port=p;return true;}
 int netAccept(int,int,uint8_t ip[4],uint16_t& p)override{if(block||acceptWait-->0||(blockAfter>=0&&accepted>=blockAfter))return -2;++accepted;ip[0]=10;ip[1]=0;ip[2]=0;ip[3]=2;p=12345;pos=0;return 1;}
 bool netBindUDP(int,uint16_t p)override{port=p;return true;}
 int netSend(int,const uint8_t* p,size_t n)override{if(sendFail)return -1;if(partial&&n>3)n=3;sent.append((const char*)p,n);return n;}
 int netRead(int,uint8_t* p,size_t n)override{++netReadCalls;if(netReadFail)return -1;if(block||readBlock)return -2;if(n>readLimit)n=readLimit;if(n>incoming.size()-pos)n=incoming.size()-pos;if(n){memcpy(p,incoming.data()+pos,n);pos+=n;}return n;}
 int netSendTo(int,const char* h,uint16_t p,const uint8_t* b,size_t n)override{host=h;port=p;sent.assign((const char*)b,n);return n;}
 int netRecvFrom(int,uint8_t* p,size_t n,uint8_t ip[4],uint16_t& port)override{if(block)return -2;ip[0]=10;ip[1]=0;ip[2]=0;ip[3]=3;port=42;if(n>incoming.size())n=incoming.size();memcpy(p,incoming.data(),n);return n;}
 void netClose(int)override{closed++;}
 bool tlsOK=true,tlsUsed=false;int bus=0,rate=0,pol=0,phase=0,irqPin=-1;bool irqPending=false,irqDetached=false;std::string wireSent;bool wireStop=true;
 bool tlsConnect(int k,const char* h,uint16_t p)override{tlsUsed=true;return tlsOK&&netConnect(k,h,p);}
 bool busBegin(int b,uint32_t r,int po,int ph)override{bus=b;rate=r;pol=po;phase=ph;return true;}
 int probeError=-1;
 int i2cProbe(int addr)override{if(addr==probeError)return -1;return addr==0x3c||addr==0x68;}
 int i2cWrite(int,const uint8_t* p,size_t n,bool stop)override{wireSent.assign((const char*)p,n);wireStop=stop;return n;}
 int i2cRead(int,uint8_t* p,size_t n)override{for(size_t i=0;i<n;i++)p[i]=i+1;return n;}
 int spiTransfer(const uint8_t* p,uint8_t* q,size_t n)override{if(q)for(size_t i=0;i<n;i++)q[i]=p[i]^255;return n;}
 int uartRead(uint8_t* p,size_t n)override{if(n>incoming.size()-pos)n=incoming.size()-pos;memcpy(p,incoming.data()+pos,n);pos+=n;return n;}
 int uartWrite(const uint8_t* p,size_t n)override{sent.assign((const char*)p,n);return n;}
 int uartAny()override{return incoming.size()-pos;}
 bool irqAttach(int pin,int)override{irqPin=pin;irqPending=true;irqDetached=false;return true;}
 void irqDetach(int)override{irqPin=-1;irqPending=false;irqDetached=true;}
 bool irqTake(int pin)override{if(pin!=irqPin||!irqPending)return false;irqPending=false;return true;}


};
