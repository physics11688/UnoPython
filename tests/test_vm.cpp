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
int main(){Mock io;UnoVM vm(io);int count=0;auto test=[&](const char* code,const char* expected,bool interactive=false){char b[UnoVM::SOURCE];strcpy(b,code);io.out.clear();if(!vm.execute(b,interactive)){std::cerr<<"Unexpected error line "<<vm.errorLine()<<": "<<vm.error()<<"\n"<<code;abort();}assert(!strcmp(b,code));if(io.out!=expected){std::cerr<<"Expected: "<<expected<<"Actual: "<<io.out;abort();}count++;};auto error=[&](const char* code,const char* expected){char b[UnoVM::SOURCE];strcpy(b,code);if(vm.execute(b)||!strstr(vm.error(),expected)){std::cerr<<"Expected error "<<expected<<" got "<<(vm.error()?vm.error():"none")<<"\n"<<code;abort();}assert(!strcmp(b,code));count++;};
 test("print(2+3*4, -2**2, 2**3**2, 7/2, -7//3, -7%3)","14 -4 512 3.5 -3 2\n");
 test("print(1 < 2 < 3, 3 < 2 < missing, False and missing(), True or missing(), not 2==2)","True False False True False\n");
 test("x=0\nfor i in range(1,6):\n    if i==2:\n        continue\n    elif i==4:\n        break\n    else:\n        x+=i\nprint(x)","4\n");
 test("x=0\nwhile x<4:\n    x+=1\n    if x==2:\n        continue\n    if x==3:\n        break\nprint(x)","3\n");
 test("for k in range(3,0,-1):\n    print(k)","3\n2\n1\n");
 test("def square(x):\n    return x*x\ndef twice(y):\n    return square(y)*2\nprint(twice(3))", "18\n");
 test("def f(n):\n    if n>0:\n        return n+f(n-1)\n    return 0\nprint(f(2))", "3\n");
 test("a='a#b' # comment\nprint(a+'c', len(a), a[-1], bool(''), int(2.8))", "a#bc 3 b False 2\n");
 test("x=23", "",true);test("x+1", "24\n",true);
 test("from machine import Pin, ADC, PWM\nimport time\nled=Pin(13, Pin.OUT)\nled.on()\nfor i in range(3):\n    led.toggle()\n    time.sleep_ms(10)\nprint(led.value(),time.ticks_ms())\nbutton=Pin(2,Pin.IN,Pin.PULL_UP)\nprint(ADC(14).read_u16())\np=PWM(Pin(9))\np.duty_u16(32768)", "0 30\n32768\n");assert(io.pins[13]==0&&io.modes[13]==1&&io.modes[2]==2&&io.duties[9]==128);
 test("import network\nw=network.WLAN(network.STA_IF)\nw.active(True)\nw.connect('TEST','password')\nprint(w.isconnected())\nprint(w.ifconfig())\nprint(w.ifconfig()[0])\nw.disconnect()\nprint(w.isconnected())","True\n('192.168.1.50', '255.255.255.0', '192.168.1.1', '1.1.1.1')\n192.168.1.50\nFalse\n");assert(!io.connected);
 test("if True:\n    print('yes')\nelif missing():\n    print('no')\nelse:\n    print('no')", "yes\n");
 error("print(1/0)","division by zero");error("print(1e999)","out of range");error("if True:\nprint(1)","indented block");error("for i in range(1,2,0):\n    pass","step cannot be zero");error("Pin(20,Pin.OUT)","pin must");error("break","outside");error("return 1","outside");error("print(unknown)","unknown name");error("print((((((((((((1))))))))))))","nesting limit");error("w.connect('TEST','bad')","Wi-Fi connection failed");
 io.calls=0;io.interruptAfter=10;error("while True:\n    pass","KeyboardInterrupt");io.interruptAfter=-1;test("print(42)","42\n");
 vm.reset();error("print(x)","unknown name");
 io.connected=true;vm.reset();
 test("print(b'A\\x00B', len(b'A\\x00B'), b'A\\x00B'[1])", "b'A\\x00B' 3 0\n");
 test("print('abc'.encode(), b'abc'.decode(), b'abc'==b'abc')", "b'abc' abc True\n");
 error("print(b'\\x00'.decode())","NUL");
 io.incoming=std::string("A\0B",3);io.partial=true;
 test("import socket\ns=socket.socket()\ns.connect(('test.local',1234))\ns.sendall(b'abcdef')\nprint(s.recv(2), s.recv(2), s.recv(2))\ns.close()", "b'A\\x00' b'B' b''\n");assert(io.host=="test.local"&&io.port==1234&&io.sent=="abcdef");io.partial=false;
 test("s=socket.socket()\ns.bind(('',8080))\ns.listen(1)\np=s.accept()\nprint(p[1])\nc=p[0]\nprint(c.recv(3))\nc.close()\ns.close()", "('10.0.0.2', 12345)\nb'A\\x00B'\n");
 test("u=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)\nu.bind(('',9000))\nprint(u.sendto(b'x\\x00',('10.0.0.3',42)))\np=u.recvfrom(3)\nprint(p[0],p[1])\nu.close()", "2\nb'A\\x00B' ('10.0.0.3', 42)\n");assert(io.sent==std::string("x\0",2));
 test("s=socket.socket()\ns.connect(('x',1))\nold=s\ns.close()\ns=socket.socket()", "");error("old.send(b'x')","closed");test("s.close()", "");
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello";
 test("import requests\nr=requests.get('http://example.org:8080/a?q=1')\nprint(r.status_code,r.read(3),r.read(3),r.read(3))\nr.close()", "200 b'hel' b'lo' b''\n");assert(io.host=="example.org"&&io.port==8080&&io.sent.find("GET /a?q=1 HTTP/1.0\r\nHost: example.org:8080\r\n")==0);
 io.incoming="HTTP/1.1 201 Created\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2\r\nde\r\n0\r\nX-T: value\r\n\r\n";
 test("r=requests.post('http://example.org',b'x\\x00y')\nprint(r.status_code,r.read(2),r.read(9),r.read(9),r.read(9))\nr.close()", "201 b'ab' b'c' b'de' b''\n");assert(io.sent.find("Content-Length: 3\r\n")!=std::string::npos&&io.sent.substr(io.sent.size()-3)==std::string("x\0y",3));
 io.incoming="HTTP/1.0 200 OK\r\n\r\n"+std::string(6000,'x');
 test("r=requests.get('http://x/')\ntotal=0\nwhile True:\n    b=r.read(128)\n    if not b:\n        break\n    total+=len(b)\nprint(total)\nr.close()", "6000\n");
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nx";
 error("r=requests.get('http://x/')\nr.read(10)\nr.read(10)","truncated");
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 4\r\nTransfer-Encoding: chunked\r\n\r\n";error("requests.get('http://x/')","ambiguous");error("requests.get('ftp://x/')","URL");error("requests.get('http://x/\\r\\n')","path");
 io.block=true;test("s=socket.socket()\ns.connect(('x',1))\ns.settimeout(0.01)","");error("s.recv(3)","timeout");io.block=false;test("s.close()", "");
 test("a=b'hello'\nb=a\nfor i in range(100):\n    a=b'new'\nprint(b,a)", "b'hello' b'new'\n");
 vm.reset();io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
 test("import requests\nr=requests.get('https://example.org/')\nprint(r.status_code,r.read(2))\nr.close()", "200 b'ok'\n");assert(io.tlsUsed&&io.port==443);
 test("r=requests.post('https://example.org:8443/path',b'hi')\nprint(r.status_code)\nr.close()", "200\n");assert(io.port==8443&&io.sent.find("POST /path")==0);
 io.tlsOK=false;error("requests.get('https://x/')","certificate");io.tlsOK=true;
 test("from machine import I2C\ni=I2C(0,400000)\nprint(i.writeto(72,b'abc'))\nprint(i.readfrom(72,3))", "3\nb'\\x01\\x02\\x03'\n");assert(io.rate==400000&&io.wireSent=="abc");
 test("print(i.readfrom_mem(72,16,2))", "b'\\x01\\x02'\n");assert(io.wireSent==std::string(1,16)&&!io.wireStop);
 test("i.writeto_mem(72,16,b'xy')", "");assert(io.wireSent==std::string(1,16)+"xy"&&io.wireStop);
 error("i.readfrom(72,33)","1..32");error("i.writeto(128,b'x')","address");
 test("from machine import SPI\ns=SPI(0,1000000,1,1)\nprint(s.transfer(b'\\x00\\xff'),s.read(2,255))\ns.write(b'abc')", "b'\\xff\\x00' b'\\x00\\x00'\n");assert(io.pol==1&&io.phase==1);
 error("SPI(1)","bus 0");error("s.read(513)","512");
 io.incoming="xyz";io.pos=0;
 test("from machine import UART\nu=UART(0,9600)\nprint(u.write(b'hi'),u.any(),u.read(2),u.read(2),u.read(2))", "2 3 b'xy' b'z' None\n");assert(io.sent=="hi");
 test("from machine import Pin\ndef hit(pin):\n    print(pin.value())\np=Pin(2,Pin.IN)\np.irq(hit,Pin.IRQ_FALLING)\nprint('end')", "0\nend\n");assert(io.irqDetached);
 error("def hit(p):\n    pass\nPin(4).irq(hit,Pin.IRQ_RISING)","D2 and D3");
 test("def hit(p):\n    print('irq')\np=Pin(3,Pin.IN)\np.irq(hit,3)\np.irq(None)\nprint('end')", "irq\nend\n");assert(io.irqDetached);
 error("def hit():\n    pass\nPin(2).irq(hit,1)","one-argument");
 vm.reset();io.connected=false;io.ap=false;
 test("import network\na=network.WLAN(network.AP_IF)\nprint(a.active())\na.active(True)\na.start_ap('Classroom-01','lesson123')\nprint(a.active(),a.isconnected())", "False\nTrue False\n");assert(io.ap&&io.apName=="Classroom-01"&&io.apPass=="lesson123");
 io.apClient=true;test("print(a.isconnected())", "True\n");
 error("a.start_ap('x','short')","8..63");assert(io.ap);
 test("a.active(False)\nprint(a.active())", "False\n");assert(!io.ap);
 error("a.start_ap('x','lesson123')","active AP_IF");
 test("a.active(True)\na.start_ap('x','lesson123')\nw=network.WLAN(network.STA_IF)\nw.active(True)\nw.connect('TEST','password')", "");assert(!io.ap&&io.connected);
 test("a.active(True)\na.start_ap('x','lesson123')\nprint(w.isconnected())", "False\n");assert(io.ap&&!io.connected);
 // AP without any associated client must still be able to listen.
 vm.reset();io.ap=true;io.apClient=false;io.connected=false;
 const std::string setup="from webserver import Server\nfrom machine import Pin\nled=Pin(13,Pin.OUT)\ndef home():\n    return '<h1>Hello</h1>'\ndef on():\n    led.on()\n    return 'ON'\ndef value():\n    return led.value()\napp=Server(80)\napp.route('/',home)\napp.route('/on',on,'POST')\napp.route('/value',value)\n";
 auto web=[&](std::string req,int status,const std::string& body){io.incoming=req;io.sent.clear();int old=io.closed;test((setup+"app.serve_once()\n").c_str(),"");assert(io.port==80&&io.closed==old+2);assert(io.sent.find("HTTP/1.0 "+std::to_string(status)+" ")==0);assert(io.sent.find("Content-Length: "+std::to_string(body.size())+"\r\n")!=std::string::npos);assert(io.sent.substr(io.sent.find("\r\n\r\n")+4)==body);};
 io.readLimit=3;io.partial=true;io.acceptWait=5;web("GET / HTTP/1.1\r\nHost: uno\r\n\r\n",200,"<h1>Hello</h1>");io.readLimit=512;io.partial=false;
 web("POST /on HTTP/1.1\r\nHost: uno\r\nContent-Length: 0\r\n\r\n",200,"ON");assert(io.pins[13]==1);
 web("GET /value?x=1 HTTP/1.0\r\n\r\n",200,"1");
 web("GET /on HTTP/1.0\r\n\r\n",405,"Method not allowed");
 web("GET /missing HTTP/1.0\r\n\r\n",404,"Page not found");
 web("GET / HTTP/1.1\r\n\r\n",400,"Host required");
 web("GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n",400,"Invalid Host");
 web("POST /on HTTP/1.0\r\nContent-Length: 3\r\n\r\nabc",413,"Request body not supported");
 web("POST /on HTTP/1.0\r\nTransfer-Encoding: chunked\r\n\r\n",400,"Request encoding unsupported");
 web("GET / HTTP/1.0\r\nX: "+std::string(256,'a')+"\r\n\r\n",431,"Invalid or incomplete HTTP headers");
 web("GET / HTTP/1.0\r\n",400,"Invalid or incomplete HTTP headers");
 io.readBlock=true;web("",408,"Invalid or incomplete HTTP headers");io.readBlock=false;
 web("PUT / HTTP/1.0\r\n\r\n",405,"Only GET and POST supported");
 error((setup+"app.route('/',home)\n").c_str(),"duplicate");
 error((setup+"app.route('/bad',print)\n").c_str(),"zero_argument");
 io.incoming="GET / HTTP/1.0\r\n\r\n";io.sent.clear();io.sendFail=true;test((setup+"app.serve_once()\n").c_str(),"");io.sendFail=false;
 io.incoming="GET / HTTP/1.0\r\n\r\n";io.sent.clear();int old=io.closed;
 error("from webserver import Server\ndef f():\n    return 1/0\napp=Server()\napp.route('/',f)\napp.serve_once()","division by zero");assert(io.sent.find("HTTP/1.0 500 ")==0&&io.closed==old+2);
 // run() accepts several clients, then waits indefinitely until Ctrl+C. Both sockets close.
 io.incoming="GET / HTTP/1.0\r\n\r\n";io.sent.clear();io.accepted=0;io.blockAfter=3;io.calls=0;io.interruptAfter=100;old=io.closed;
 error((setup+"app.run()\n").c_str(),"KeyboardInterrupt");assert(io.accepted==3&&io.closed==old+5);assert(io.sent.find("HTTP/1.0 200 ")!=std::string::npos);io.blockAfter=-1;io.interruptAfter=-1;
 // After cancellation a new listener can be started.
 web("GET / HTTP/1.0\r\n\r\n",200,"<h1>Hello</h1>");
 error("app.run()","this program run");
 io.ap=false;error((setup+"app.run()\n").c_str(),"start AP first");
 // Servo: REPL persistence, calibrated pulse ranges, independent channels, stale handles.
 vm.reset();
 test("from machine import Servo, Pin, PWM\ns=Servo(9)\nprint(s.read(),s.read_us())","90 1500\n");assert(io.servoPins[0]==9);
 test("s.write(0)\nprint(s.read_us())\ns.write(90)\nprint(s.read_us())\ns.write(180)\nprint(s.read_us())","1000\n1500\n2000\n");assert(io.servoPulses[0]==2000);
 test("s.write_us(1250)\nprint(s.read())","45\n");assert(io.servoPulses[0]==1250);
 test("t=Servo(Pin(10),600,2400)\nt.write(180)\nprint(t.read_us(),s.read_us())","2400 1250\n");assert(io.servoPins[1]==10&&io.servoPulses[1]==2400);
 error("s.write(181)","invalid Servo");error("s.write(-1)","invalid Servo");error("s.write(0.5)","invalid Servo");error("s.write_us(999)","invalid Servo");assert(io.servoPulses[0]==1250);
 error("Servo(9)","in use");error("Servo(1)","D2..D13");error("Servo(20)","D2..D13");error("Servo(6,2000,1000)","invalid Servo pulse");error("Servo(PWM(Pin(5)))","requires a pin");
 error("Pin(9,Pin.OUT)","in use");error("PWM(9)","in use");error("Pin(9).on()","in use");
 test("u=Servo(5)\nv=Servo(6)","");error("Servo(7)","maximum 4");
 test("s.detach()\nw=Servo(9)\nw.write(30)\nprint(w.read_us())","1167\n");assert(io.servoPins[0]==9);
 error("s.write(90)","detached");test("w.deinit()","");
 vm.reset();for(int i=0;i<4;i++)assert(io.servoPins[i]==-1);
 test("from machine import Servo", "");io.servoOK=false;error("Servo(9)","attach failed");assert(io.servoPins[0]==-1);io.servoOK=true;
 test("s=Servo(9)\ns.write(90)","");assert(io.servoPulses[0]==1500);vm.reset();assert(io.servoPins[0]==-1);
 // Collections: literals, mutation, aliasing, iteration, bounds, shared storage and GC.
 vm.reset();
 test("a=[1,2,3,]\nd={'x':1,'y':2,}\nprint(a,d,len(a),len(d))", "[1, 2, 3] {'x': 1, 'y': 2} 3 2\n");
 test("print(a[-1],d['y'])\na[1]=9\nd['x']=5\nd['z']=a\nprint(a,d)","3 2\n[1, 9, 3] {'x': 5, 'y': 2, 'z': [1, 9, 3]}\n");
 test("b=a\nb.append(4)\nd['z'][0]=7\nprint(a,b,d['z'])","[7, 9, 3, 4] [7, 9, 3, 4] [7, 9, 3, 4]\n");
 test("print(a.pop(),a.pop(0),a)\nprint(d.pop('x'),d.get('missing'),d.get('missing',42))","4 7 [9, 3]\n5 None 42\n");
 test("print(d.keys(),d.values())\nprint('z' in d,'x' not in d,9 in a,0 not in a)","['y', 'z'] [2, [9, 3]]\nTrue True True True\n");
 test("for x in a:\n    print(x)\nfor k in d:\n    print(k)","9\n3\ny\nz\n");
 test("print([]==[],{}=={},a==[9,3],{'b':2,'a':1}=={'a':1,'b':2})", "True True True True\n");
 test("print(bool([]),bool({}),bool(a),bool(d))\nprint(False and [unknown], True or {unknown:unknown})", "False False True True\nFalse True\n");
 test("print(list(a),list(d),dict(d),sum(a))", "[9, 3] ['y', 'z'] {'y': 2, 'z': [9, 3]} 12\n");
 test("x={1:'first',True:'second'}\nprint(len(x),x[1],x.pop(2,'none'))", "1 second none\n");
 test("a.clear()\nprint(b,d['z'])\nd.clear()\nprint(d)","[] []\n{}\n");
 error("a[0]","list index out of range");error("d['missing']","dictionary key not found");error("d[[]]=1","unhashable");error("a['x']=1","index must be integer");error("a.pop()","list index out of range");error("[1,2","expected");error("{'x'}","expected :");
 test("a=[]\na.append(a)\nprint(a)\na=None\nfor i in range(100):\n    a=[]\n    a.append(a)\n    a=None\nprint('cycle reclaimed')", "[[...]]\ncycle reclaimed\n");
 vm.reset();
 test("a=[]\nfor i in range(64):\n    a.append(i)\nprint(len(a),a[-1])", "64 63\n");
 error("a.append(64)","item pool full");test("print(a.pop(),len(a))\na.append(99)\nprint(a[-1])","63 63\n99\n");
 test("a=None\nd={}\nfor i in range(32):\n    d[i]=i\nprint(len(d))", "32\n");error("d[32]=32","item pool full");test("d.clear()\nprint(len(d))","0\n");
 vm.reset();
 test("a=[]\nfor i in range(11):\n    a.append([])\nprint(len(a))","11\n");
 error("a.append([])","collection pool full");test("a=None\nprint([1])","[1]\n");
 vm.reset();
 test("from machine import Pin\na=[Pin(13,Pin.OUT)]\na[0].on()\nd={'led':a[0]}\nd['led'].off()", "");assert(io.pins[13]==0);
 test("a=[b'abc']\nfor i in range(50):\n    x=[b'x']\n    x.append(x)\n    x=None\nprint(a[0])", "b'abc'\n");
 test("d={'x':1}\nfor k in d:\n    d['y']=2\n    break", "");
 error("for k in d:\n    d['z']=3", "dictionary changed size");
 vm.reset();
 test("print(str(42),str(-2147483647),str(True),str(None),str('abc'))","42 -2147483647 True None abc\n");
 test("print(str(1.25),str(-0.0),str(1e20),str(0.0000125),str(12.0))","1.25 -0.0 1e+20 1.25e-05 12.0\n");
 test("print(int(' -23 '),int('+012'),float('1.25e2'),float('.5'))","-23 12 125.0 0.5\n");
 error("int('1.5')","invalid numeric");error("float('nan')","invalid numeric");error("int('2147483648')","overflow");error("float('1e999')","out of range");
 test("print(min([3,2,5]),max(1,4,3),min(True,0),max([1,2.5]))","2 4 0 2.5\n");
 error("min([])","empty");error("max(3,'a')","numeric");
 test("import math as m\nfrom math import sqrt as root, floor\nprint(root(9),m.sin(0),m.cos(0),floor(-1.5),m.ceil(1.2))","3.0 0.0 1.0 -2 2\n");
 error("m.sqrt(-1)","domain");error("m.floor(1e20)","range");
 test("from time import ticks_diff, ticks_add\nprint(ticks_diff(2,1073741822),ticks_diff(1073741822,2),ticks_add(1073741823,2),ticks_add(0,-1))","4 -4 1 1073741823\n");
 error("ticks_add(0,536870912)","invalid ticks");
 test("for c in 'abc':\n    print(c)\nfor b in b'A\\x00':\n    print(b)","a\nb\nc\n65\n0\n");
 test("print(65 in b'ABC',b'BC' in b'ABC',b'' in b'A',b'ABCD' not in b'ABC')","True True True True\n");
 error("256 in b'A'","bytes membership");
 test("from machine import I2C\ni=I2C(0)\nprint(i.scan())","[60, 104]\n");io.probeError=60;error("i.scan()","I2C scan bus error");io.probeError=-1;
 vm.reset();
 // Keep live references in globals, dictionary cells, bound string methods and IP tuples.
 test("import network\nw=network.WLAN(network.STA_IF)\nips=w.ifconfig()\nx={'key':['kept',('host',80)]}\nenc='hello'.encode\nfor i in range(1000):\n    s=str(i)\nprint(s,x,ips[0],enc())","999 {'key': ['kept', ('host', 80)]} 192.168.1.50 b'hello'\n");
 test("def f(a):\n    return a+1\nfor i in range(1000):\n    s=str(f(i))\nprint(s,f(5))","1000 6\n");
 test("i=0\nwhile i<1000:\n    s=str(i)\n    i+=1\nprint(s)","999\n");
 // Garbage from separate REPL commands must not exhaust the shared string arena.
 for(int i=0;i<500;i++){std::string code="s='unique-"+std::to_string(i)+"'";test(code.c_str(),"",true);}
 test("print(s,x['key'][0],ips[1],enc())","unique-499 kept 255.255.255.0 b'hello'\n");
 test("def f():\n    return 'old'\na=[f]\nprint(a[0]())","old\n");
 error("def f():\n    return 'new'\na[0]()","only valid in its source run");
 test("print('x#y') #comment\r\n# only comment\r\n\r\nprint('z')  \r\n","x#y\nz\n");
 error("print('good') # preserve this\n\tbad","spaces for indentation");
 char repeat[]="print('same#') # trailing comment\r\n";
 io.out.clear();assert(vm.execute(repeat)&&vm.execute(repeat));assert(io.out=="same#\nsame#\n");assert(!strcmp(repeat,"print('same#') # trailing comment\r\n"));count++;
 vm.reset();io.connected=true;io.ap=false;
 io.incoming="HTTP/1.1 200 OK\r\nX-Padding: "+std::string(180,'a')+"\r\nContent-Length: 5\r\n\r\nabcde";
 io.netReadCalls=0;
 test("import requests\nr=requests.get('http://x/')\nprint(r.read(0),r.read(5),r.read(5))\nr.close()","b'' b'abcde' b''\n");
 assert(io.netReadCalls==(int)((io.incoming.size()+63)/64));
 std::cout<<"Buffered HTTP: "<<io.incoming.size()<<" wire bytes, "<<io.netReadCalls<<" transport reads\n";
 io.readLimit=1;
 io.incoming="HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n";
 test("r=requests.get('http://x/')\nwhile True:\n    b=r.read(1)\n    if not b:\n        break\n    print(b)\nr.close()","b'a'\nb'b'\nb'c'\nb'd'\nb'e'\n");
 io.readLimit=512;
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\none";
 test("r1=requests.get('http://a/')","");
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\ntwo";
 test("r2=requests.get('http://b/')\nprint(r1.read(3),r2.read(3))\nr1.close()\nr2.close()","b'one' b'two'\n");
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\na";
 test("r=requests.get('http://x/')","");
 io.netReadFail=true;
 test("print(r.read(5))","b'a'\n");
 error("r.read(4)","socket read failed");io.netReadFail=false;
 io.incoming="HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nnew";
 test("r=requests.get('http://x/')\nprint(r.read(3))\nr.close()","b'new'\n");
 vm.reset();
 test("a=[1,2,3]\na.pop()\na.append(4)\na.pop(0)\na.append(5)\nprint(a)\na.clear()\na.append(6)\nprint(a)","[2, 4, 5]\n[6]\n");
 test("d={'a':1,'b':2}\nd.pop('b')\nd['c']=3\nd.pop('a')\nd['d']=4\nprint(d)\nd.clear()\nd['e']=5\nprint(d)","{'c': 3, 'd': 4}\n{'e': 5}\n");
 test("print((-2147483647-1)%-1, 7//-3, 7%-3, -7//3, -7%3)","0 -3 -2 -3 2\n");
 error("(-2147483647-1)//-1","out of range");
 error("2147483647+1","out of range");
 error("50000*50000","out of range");
 error("2147483648","literal out of range");
 test("print(1<=2<3, 3>=2>1, 1!=2, 2==2, 2**3**2, 4.5/2)","True True True True 512 2.25\n");
 test("print(000, 2147483647, -2147483647)","0 2147483647 -2147483647\n");
 test("print(str(-2147483647-1),str(0),str(2147483647))","-2147483648 0 2147483647\n");
 error("01","leading zero");
 vm.reset();
 test("from machine import DAC, Pin\nout=DAC(14)\nout.write(4095)\nprint(out)","DAC(14)\n");assert(io.dacValue==4095);
 test("out.write_u16(32768)","");assert(io.dacValue==2048);
 test("DAC(Pin(14)).write(0)","");assert(io.dacValue==0);
 error("DAC(15)","requires A0");error("out.write(4096)","invalid DAC");error("out.write_u16(-1)","invalid DAC");
 test("a=[0,1,2,3,4,5]\nprint(a[1:5:2],a[::-1],a[-3:],a[:-3],a[None:None])","[1, 3] [5, 4, 3, 2, 1, 0] [3, 4, 5] [0, 1, 2] [0, 1, 2, 3, 4, 5]\n");
 test("print('hello'[1:4], 'hello'[::-1], b'ABCDEF'[::2],b'ABC'[5:1])","ell olleh b'ACE' b''\n");
 test("print(a[100:-100:-2],a[-100:100:2],a[2:2],a[:-1:-1])","[5, 3, 1] [0, 2, 4] [] []\n");
 error("a[::0]","slice step");error("a[1.5:]","slice indices");error("{'x':1}[:]","slice requires");
 vm.reset();
 test("print([i*i for i in range(6) if i%2==0],{i:i*i for i in range(3)})","[0, 4, 16] {0: 0, 1: 1, 2: 4}\n");
 test("i=99\na=[i+1 for i in [1,2,3]]\nprint(a,i)","[2, 3, 4] 99\n");
 test("print([c for c in 'abc'],[x+1 for x in b'AB'],[x for x in range(2,0,-1)])","['a', 'b', 'c'] [66, 67] [2, 1]\n");
 test("print([[j+i for j in range(2)] for i in range(3)])","[[0, 1], [1, 2], [2, 3]]\n");
 error("print(c)","unknown name");error("a=[x for x in range(70)]","item pool full");test("print(i)","99\n");error("print(x)","unknown name");
 test("def f(n):\n    a=[n+i for i in range(3)]\n    return a\nprint(f(4))","[4, 5, 6]\n");
 test("print(False and [i/0 for i in missing], True or {i:missing for i in range(3)})","False True\n");
 vm.reset();
 test("try:\n    print(1/0)\nexcept ValueError:\n    print('bad')\nexcept ZeroDivisionError as e:\n    print(e)\nfinally:\n    print('done')\nprint('after')","division by zero\ndone\nafter\n");
 test("try:\n    print('ok')\nexcept:\n    print('bad')\nelse:\n    print('else')\nfinally:\n    print('finally')","ok\nelse\nfinally\n");
 test("try:\n    int('wrong')\nexcept ValueError:\n    print('caught')","caught\n");
 test("try:\n    raise ValueError('bad value')\nexcept ValueError as e:\n    print(e)","bad value\n");
 error("try:\n    print(1/0)\nexcept ValueError:\n    pass","division by zero");
 test("def f():\n    try:\n        return 3\n    finally:\n        print('cleanup')\nprint(f())","cleanup\n3\n");
 test("for i in range(3):\n    try:\n        if i==1:\n            continue\n        print(i)\n    finally:\n        print('f')","0\nf\nf\n2\nf\n");
 test("try:\n    try:\n        raise ValueError('nested')\n    finally:\n        print('inner')\nexcept Exception as e:\n    print(e)","inner\nnested\n");
 error("try:\n    raise KeyboardInterrupt\nexcept:\n    print('no')","raised exception");
 error("try:\n    pass","requires except");error("try:\n    pass\nexcept:\n    pass\nexcept ValueError:\n    pass","clause order");
 vm.reset();
 test("class Counter:\n    def __init__(self,n):\n        self.n=n\n    def add(self,v):\n        self.n+=v\n        return self.n\nclass Twice(Counter):\n    def add(self,v):\n        return Counter.add(self,2*v)\na=Counter(1)\nb=Twice(3)\nprint(a.add(2),b.add(2),a.n,b.n,a==b,a==a)","3 7 3 7 False True\n");
 error("a.add(1)","only valid in its source run");
 vm.reset();
 test("class Item:\n    def __init__(self,v):\n        self.v=v\n    def value(self):\n        return self.v\nclass Child(Item):\n    pass\nx=Child(7)\nf=x.value\nx=None\nprint(f())","7\n");
 test("class Thing:\n    pass\nfor i in range(100):\n    t=Thing()\n    t.v=t\n    t=None\nprint('reclaimed')","reclaimed\n");
 error("class A:\n    def f():\n        pass","self parameter");
 error("class A(Missing):\n    pass","unknown base");
 error("class A:\n    pass\na=A(1)","takes no arguments");
 error("class A:\n    def __init__(self):\n        return 1\na=A()","must return None");
 vm.reset();
 test("class A:\n    def __init__(self):\n        self.v='kept'\n    def get(self):\n        return self.v\na=A()\nfor i in range(1000):\n    s=str(i)\nprint(a.get())","kept\n");
 vm.reset();io.connected=false;io.ap=false;io.bleAvailable=false;
 test("import bluetooth\nb=bluetooth.BLE()\nprint(b.active())","False\n");
 error("b.active(True)","unavailable");io.bleAvailable=true;io.connected=true;
 error("b.active(True)","disconnect Wi-Fi");io.connected=false;
 test("b.active(True)\nb.advertise('UnoPython')\nprint(b.active(),b.connected(),b.read())","True False None\n");assert(io.bleAdv&&io.bleName=="UnoPython");
 error("b.advertise('1234567890123')","1..12");error("b.write(b'hi')","not connected");
 io.bleLinked=true;io.bleIn="abc";
 test("print(b.connected(),b.read(),b.read(),b.write(b'hello'))\nb.poll()","True b'abc' None 5\n");assert(io.bleOut=="hello");
 error("b.write(b'123456789012345678901')","1..20");
 error("import network\nw=network.WLAN(network.STA_IF)\nw.connect('TEST','password')","disable BLE");
 test("b.stop_advertising()\nb.active(False)\nprint(b.active())","False\n");assert(!io.bleOn&&!io.bleAdv);
 test("b.active(True)","");vm.reset();assert(!io.bleOn);
 vm.reset();
 test("from machine import SPI\ns=SPI(0)\na=s.read(33)\nb=s.read(512)\nc=s.read(32)\nprint(len(a),len(b),len(c),len(b[:32]))","33 512 32 32\n");
 test("d=s.read(512)\nprint(len(d),len(b),len(c))","512 512 32\n");
 error("e=s.read(64)","bytes pool full");
 test("b=None\ne=s.read(64)\nprint(len(e),len(d),len(c))","64 512 32\n");
 vm.reset();
 test("a=[b'a',b'b',b'c',b'd',b'e',b'f']\nprint(len(a),a[5])","6 b'f'\n");
 error("a.append(b'g')","bytes pool full");
 test("a.pop()\na.append(b'z')\nprint(a[5])","b'z'\n");
 vm.reset();
 // Compaction must preserve a raw SPI transmit buffer, slices and alias references.
 test("from machine import SPI\ns=SPI(0)\na=s.read(500,1)\nb=s.read(400,7)\na=None\nc=s.transfer(b)\nprint(len(c),c[0],b[0],len(b))","400 7 248 400\n");
 test("x=b[10:30]\ny=[b,x]\nfor i in range(100):\n    z=s.read(128,4)\nprint(y[0][399],y[1][19],len(z),z[0])","248 248 128 251\n");
 vm.reset();
 test("from machine import SPI\ns=SPI(0)\na=s.read(512,5)\nb=s.transfer(a)\nprint(len(b),b[511])","512 5\n");
 error("c=s.read(129)","bytes pool full");
 test("c=s.read(128)\nprint(len(c),c[127])","128 255\n");

 vm.reset();
 test("print(int('2147483647'),int('-2147483648'),float('1.25e2'),0.000125,1e-3)","2147483647 -2147483648 125.0 0.000125 0.001\n");
 test("print(3**19,(-2)**31,2**-3,9**0.5,2.5**2)","1162261467 -2147483648 0.125 3.0 6.25\n");
 error("2**31","out of range");error("1e999","out of range");
 test("print(1e-999,0e999,1e300>1e299,1.234567e1>12)","0.0 0.0 True True\n");
 test("import math\nprint(math.sin(0),math.cos(0),math.sqrt(9),math.floor(-1.1),math.ceil(-1.1))","0.0 1.0 3.0 -2 -1\n");
 vm.reset();
 std::cout<<count<<" tests passed; UnoVM sizeof on host = "<<sizeof(UnoVM)<<" bytes\n";
}
