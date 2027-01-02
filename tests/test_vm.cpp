#include <sys/mman.h>
#include "mock_io.h"
int main(){Mock io;UnoVM vm(io);int count=0;auto test=[&](const char* code,const char* expected,bool interactive=false){char b[UnoVM::SOURCE];strcpy(b,code);io.out.clear();if(!vm.execute(b,interactive)){std::cerr<<"Unexpected error line "<<vm.errorLine()<<": "<<vm.error()<<"\n"<<code;abort();}assert(!strcmp(b,code));if(io.out!=expected){std::cerr<<"Expected: "<<expected<<"Actual: "<<io.out;abort();}count++;};auto error=[&](const char* code,const char* expected){char b[UnoVM::SOURCE];strcpy(b,code);if(vm.execute(b)||!strstr(vm.error(),expected)){std::cerr<<"Expected error "<<expected<<" got "<<(vm.error()?vm.error():"none")<<"\n"<<code;abort();}assert(!strcmp(b,code));count++;};
#if UNOPYTHON_DEMAND
 struct Budget:Mock {
   bool allow=true;
   bool canReserve(size_t) override {return allow;}
 } budget;
 UnoVM probe(budget);
 auto checkTable=[&](const char* code,bool ok){
   char src[256];strcpy(src,code);assert(probe.execute(src)==ok);
   if(!ok)assert(strstr(probe.error(),"not enough memory for VM table"));
 };
 for(int pass=0;pass<32;pass++){
   probe.reset();assert(!probe.tableBytes());
   budget.allow=false;
   checkTable("print(42)",true);
   checkTable("a=1",false);checkTable("print([1])",false);
   checkTable("def f():\n    pass",false);
   assert(!probe.tableBytes());
   budget.allow=true;
   checkTable("a=1",true);assert(probe.tableBytes()==480);
   checkTable("a=[]\na.append(a)",true);assert(probe.tableBytes()==1248);
   checkTable("def f():\n    pass",true);assert(probe.tableBytes()==1472);
   budget.allow=false;checkTable("import socket\ns=socket.socket()",false);
   budget.allow=true;checkTable("import socket\ns=socket.socket()",true);
   assert(probe.tableBytes()>1472);
 }
 probe.reset();assert(!probe.tableBytes());
#endif
 // Nested locals and reference-counted return values survive frame teardown.
 vm.reset();
 test("def walk(n):\n    x=[n]\n    if n>0:\n        y=walk(n-1)\n        x.append(y[0])\n    return x\nprint(walk(2))","[2, 1]\n");
 error("def deep(n):\n    return deep(n+1)\ndeep(0)","function call depth limit");
 test("def again(x):\n    return [x+i for i in range(2)]\nprint(again(3))","[3, 4]\n");
 vm.reset();
 // Colliding lookup hints, reused temporary slots, shadowing and reset.
 vm.reset();
 test("sensor1=11\nsensor9=19\na=1\nb=2\nc=3\nd=4\ne=5\nf=6\ng=7\nh=8\nfor k in range(20):\n    sensor1+=1\n    sensor9-=1\nprint(sensor1,sensor9)","31 -1\n");
 test("def local_sum(sensor1):\n    return sensor1+sensor9\nprint(local_sum(100),sensor1)","99 31\n");
 test("print([temp for temp in range(3)])\nother=42\nprint(other)","[0, 1, 2]\n42\n");
 error("print(temp)","unknown name");
 test("s='日本'+'語'\ndict1={s:7}\nfor i in range(1200):\n    t=str(i)\nprint(s=='日本語',dict1['日本語'],['日本語']==[s],s!='日本')","True 7 True True\n");
 test("print(None==None,1==True,1!=1.0,b'a'==b'b','a'<'b',None==0)","True True False False True False\n");
 error("None<None","incomparable");
 vm.reset();
 error("print(sensor1)","unknown name");
 // Repeated leaf assignments reuse metadata only for this source run.
 vm.reset();
 test("x=2\nfor i in range(4):\n    x += 3\n    x*=2\n    x -= 1\n    x%=17\nprint(x)","5\n");
 test("x=16\nfor i in range(3):\n    x /= 2\nprint(x)","2.0\n");
 test("for i in range(4):\n    abcdefghijklm = i\n    abcdefghijklmn = i*2\nprint(abcdefghijklm,abcdefghijklmn)","3 6\n");
 test("x=100\ndef inner(x):\n    for i in range(3):\n        x+=1\n    return x\nfor i in range(3):\n    y=inner(i)\nprint(x,y)","100 5\n");
 test("x='a'\nfor i in range(4):\n    x+='b'\nprint(x)","abbbb\n");
 test("for i in range(4):\n    z=[x for x in range(i)]\nprint(z,x)","[0, 1, 2] abbbb\n");
 test("x=0\nfor i in range(5):\n    x+=i","");
 test("print(x)","10\n");
 error("x=10\nfor i in range(3):\n    x/=2-i","division by zero");
 error("for i in range(2):\n    if True:\n    pass","expected indented block");
 vm.reset();
 test("a=4\nb=7\na=b\nb=9\nprint(a,b)","7 9\n");
 test("def swap(a,b):\n    c=a\n    a=b\n    b=c\n    print(a,b)\nswap(a,b)\nprint(a,b)","9 7\n7 9\n");
 vm.reset();
 test("print(2+3*4, -2**2, 2**3**2, 7/2, -7//3, -7%3)","14 -4 512 3.5 -3 2\n");
 test("print(1 < 2 < 3, 3 < 2 < missing, False and missing(), True or missing(), not 2==2)","True False False True False\n");
 test("x=0\nfor i in range(1,6):\n    if i==2:\n        continue\n    elif i==4:\n        break\n    else:\n        x+=i\nprint(x)","4\n");
 test("x=0\nwhile x<4:\n    x+=1\n    if x==2:\n        continue\n    if x==3:\n        break\nprint(x)","3\n");
 test("i=9\nfor i in range(0):\n    pass\nprint(i)\nfor i in range(3):\n    i=99\nprint(i)", "9\n99\n");
 test("total=0\nfor i in range(3):\n    for i in range(2):\n        total+=i\nprint(total,i)", "3 1\n");
 test("def local(n):\n    total=0\n    for k in range(n):\n        total+=k\n    return total\nfor k in range(3):\n    print(local(k),k)", "0 0\n0 1\n1 2\n");
 test("a=[1,2]\nfor v in a:\n    if v==1:\n        a.append(3)\n    print(v)", "1\n2\n3\n");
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
 vm.reset();test("from machine import Servo\ns=Servo(9)\n","");assert(io.servoPins[0]==9);
 io.calls=0;io.interruptAfter=8;error("while True:\n    pass","KeyboardInterrupt");io.interruptAfter=-1;assert(io.servoPins[0]==-1);
 test("s=Servo(9)","");vm.stopOutputs();assert(io.servoPins[0]==-1);test("print(42)","42\n");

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
#if UNOPYTHON_SMALL_MATH
 for(int i=-200000;i<=200000;i++){double x=i*0.0137;assert(fabs(UnoVM::sine(x,0)-sin(x))<1e-12&&fabs(UnoVM::sine(x,1)-cos(x))<1e-12);}
 for(double x=1;x<1e308;x*=7){double s=UnoVM::sine(x,0),c=UnoVM::sine(-x,1);assert(fabs(s)<=1.0000001&&fabs(c)<=1.0000001);}
 assert(UnoVM::sine(INFINITY,0)!=UnoVM::sine(INFINITY,0));
#endif
 test("import math as m\nfrom math import sqrt as root, floor\nprint(root(9),m.sin(0),m.cos(0),floor(-1.5),m.ceil(1.2))","3.0 0.0 1.0 -2 2\n");
 error("m.sqrt(-1)","domain");error("m.floor(1e20)","range");
 test("from time import ticks_diff, ticks_add\nprint(ticks_diff(2,1073741822),ticks_diff(1073741822,2),ticks_add(1073741823,2),ticks_add(0,-1))","4 -4 1 1073741823\n");
 test("print(ticks_diff(536870912,0),ticks_add(0,-536870912),ticks_add(0,536870911))","-536870912 536870912 536870911\n");
 error("ticks_add(0,-536870913)","invalid ticks");
 error("ticks_add(0,536870912)","invalid ticks");
 error("ticks_diff(0,-1)","invalid ticks");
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
 error("(-2147483647-1)-1","out of range");
 error("(-2147483647-1)*-1","out of range");
 error("46341*46341","out of range");
 test("print(-32768*65536,46340*46340,2147483646+1)","-2147483648 2147395600 2147483647\n");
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
#if UNOPYTHON_SHARED_POOLS
 // Temporary strings must be reclaimed even with 1152 live bytes.
 test("for i in range(1000):\n    label=str(i)\nprint(label,a[511],b[0],c[127])","999 250 5 255\n");
 // Fill from either end. Rejected allocations must not corrupt live data.
 std::string fill;
 for(int i=0;i<8;i++)fill+="txt"+std::to_string(i)+"='"+std::string(140,'A'+i)+"'\n";
 error(fill.c_str(),"shared string/bytes pool full");
 test("print(a[511],b[0],c[127])","250 5 255\n");
 vm.reset();
#if UNOPYTHON_TINY_RAM
 // Keep the same two-sided exhaustion check with the smaller shared limit.
 fill.clear();
 for(int i=0;i<8;i++)fill+="txt"+std::to_string(i)+"='"+std::string(72,'A'+i)+"'\n";
#endif
 test(fill.c_str(),"");
 test("from machine import SPI\ns=SPI(0)\na=s.read(512,5)","");
 error("b=s.read(512,6)","bytes pool full");
#if UNOPYTHON_TINY_RAM
 test("print(txt0[71],txt7[0],a[511])","A H 250\n");
 test("a=None","");
 test("print(txt7[71])","H\n");
#else
 test("print(txt0[139],txt7[0],a[511])","A H 250\n");
 test("a=None","");
 test("print(txt7[139])","H\n");
#endif
 assert(vm.memoryUsage().bytes==0);
 vm.reset();
 test("print('日本語',b'OK')","日本語 b'OK'\n");
#endif

 vm.reset();
 test("print(int('2147483647'),int('-2147483648'),float('1.25e2'),0.000125,1e-3)","2147483647 -2147483648 125.0 0.000125 0.001\n");
 test("print(3**19,(-2)**31,2**-3,9**0.5,2.5**2)","1162261467 -2147483648 0.125 3.0 6.25\n");
 error("2**31","out of range");error("1e999","out of range");
 test("print(1e-999,0e999,1e300>1e299,1.234567e1>12)","0.0 0.0 True True\n");
 test("import math\nprint(math.sin(0),math.cos(0),math.sqrt(9),math.floor(-1.1),math.ceil(-1.1))","0.0 1.0 3.0 -2 -1\n");
 vm.reset();
 // Run out of stack at every nesting check in turn: always a clean error, and
 // the same VM then runs the program correctly.
 {const char* nested="class C:\n    def __init__(self,n):\n        self.n=n\n    def add(self,v):\n        return [self.n,-(v**2)]\ndef f(x):\n    for i in range(2):\n        if not (x<0):\n            x+=C(i).add(x)[0]\n    return {'a':(x+1)}\nprint(f(1)['a'],[j*2 for j in range(3) if (j)])\n";
  int limit=0;for(;;limit++){char source[UnoVM::SOURCE];strcpy(source,nested);io.out.clear();io.stackChecks=0;io.stackLimit=limit;bool ok=vm.execute(source);io.stackLimit=-1;
   if(ok)break;assert(strstr(vm.error(),"not enough memory"));test(nested,"3 [2, 4]\n");}
  assert(limit>20);}
 // LED matrix.
 vm.reset();
 test("import matrix\nmatrix.pixel(0,0,1)\nmatrix.pixel(11,7,True)\nprint(matrix.pixel(0,0),matrix.pixel(1,0),matrix.pixel(11,7))","1 0 1\n");
 assert(io.leds[0]==1&&io.leds[7]==0x800);
 test("matrix.pixel(0,0,0)","");assert(io.leds[0]==0);
 test("matrix.fill(1)","");assert(io.leds[3]==0xfff);test("matrix.clear()","");assert(io.leds[3]==0);
 test("matrix.image('800 001 F00 000 000 000 000 fff')","");
 assert(io.leds[0]==1&&io.leds[1]==0x800&&io.leds[2]==0xf&&io.leds[7]==0xfff);
 error("matrix.image('800')","24 hexadecimal");error("matrix.image('g00000000000000000000000')","24 hexadecimal");error("matrix.image('0000000000000000000000000')","24 hexadecimal");
 error("matrix.pixel(12,0,1)","x 0..11");error("matrix.pixel(0,8)","x 0..11");error("matrix.pixel(-1,0,1)","x 0..11");
 io.film.clear();test("matrix.show('Hi')","");
 assert(io.film.size()==1&&io.film[0]=="............\n..#..#..#...\n..#..#......\n..####.##...\n..#..#..#...\n..#..#..#...\n..#..#.###..\n............\n");
 test("matrix.show(42)\nmatrix.show(-7)\nmatrix.show(1.5)\nmatrix.show('')\nmatrix.show(True)","");
 io.film.clear();{uint32_t t=io.time;test("matrix.show('HELLO',50)","");
  // Five letters of 4,4,4,4 and 4 columns with 4 gaps, entering and leaving completely.
  assert(io.film.size()>=30&&io.time-t==io.film.size()*50);assert(io.film.back()==std::string("............\n")+"............\n............\n............\n............\n............\n............\n............\n");
  assert(io.film[0]=="............\n...........#\n...........#\n...........#\n...........#\n...........#\n...........#\n............\n");}
 error("matrix.show('\xe3\x81\x82')","ASCII");error("matrix.show('A',5)","invalid matrix");error("matrix.show([1])","invalid matrix");
 io.ledsOK=false;error("matrix.clear()","unavailable");io.ledsOK=true;
 io.film.clear();io.calls=0;io.interruptAfter=12;error("matrix.show('HELLO')","KeyboardInterrupt");io.interruptAfter=-1;assert(io.film.size()>2&&io.film.size()<20);
 // Sound.
 vm.reset();io.melody.clear();io.time=0;
 test("import music\nmusic.tone(8,440,500)","");assert(io.melody=="8:440@0 8:0@500 ");
 io.melody.clear();test("music.tone(8,1000)","");assert(io.melody=="8:1000@500 ");test("music.stop()","");assert(io.melody=="8:1000@500 8:0@500 ");
 io.melody.clear();io.time=0;test("music.play(8,'C4 A4 A#4 Bb4:2 R:0.5 C',120)","");
 assert(io.melody=="8:262@0 8:0@450 8:440@500 8:0@950 8:466@1000 8:0@1450 8:466@1500 8:0@2400 8:0@2725 8:262@2750 8:0@3200 8:0@3250 ");
 for(const char* s:{"H4","C44","c4","C4:0","C4:","C4:99","C#x"})error((std::string("music.play(8,'")+s+"')").c_str(),"music note");
 error("music.tone(8,10)","invalid music");error("music.tone(20,440)","pin must be");error("music.play(8,'C4',5)","invalid music");
 io.melody.clear();test("music.tone(8,440)","");vm.stopOutputs();assert(io.melody.find("8:0@")!=std::string::npos);
 // Ctrl+C at every possible moment leaves no sound behind.
 {int cut=0;for(int k=1;k<60;k++){io.melody.clear();io.calls=0;io.interruptAfter=k;char source[]="music.play(8,'C4 C4 C4')";bool ok=vm.execute(source);io.interruptAfter=-1;
   if(ok)break;assert(strstr(vm.error(),"KeyboardInterrupt"));if(!io.melody.empty()){cut++;size_t at=io.melody.rfind(' ',io.melody.size()-2);assert(io.melody.find("8:0@",at==std::string::npos?0:at)!=std::string::npos);}}
  assert(cut>=5);}
 test("from machine import Servo\ns=Servo(9)","");error("music.tone(9,440)","in use by Servo");
 // NeoPixel. The bytes go out as green, red, blue.
 vm.reset();
 test("from neopixel import NeoPixel\nn=NeoPixel(6,3)\nn[0]=(1,2,3)\nn[2]=[255,0,9]\nprint(len(n),n[0],n[1],n)\nn.write()","3 [1, 2, 3] [0, 0, 0] <NeoPixel>\n");
 error("print(n[1431655766])","out of range");
 error("n[1431655766]=(1,2,3)","out of range");
 assert(io.stripPin==6&&io.stripData==std::string("\x02\x01\x03\0\0\0\0\xff\x09",9));
 test("n.fill(7,8,9)\nn.write()","");assert(io.stripData=="\x08\x07\x09\x08\x07\x09\x08\x07\x09");
 test("n.fill((1,1,1))\nw=n.write\nw()","");assert(io.stripData==std::string(9,1));
 error("n[3]=(1,2,3)","out of range");error("n[-1]=(1,2,3)","out of range");error("n[0]=(1,2,256)","colour");error("n[0]=5","colour");error("n[0]=(1,2,'a')","colour");error("n.fill(1,2)","colour");error("n['a']=(1,2,3)","integer");error("print(n[3])","out of range");
 error("NeoPixel(6,151)","invalid");error("NeoPixel(20,1)","pin must be");
 test("from machine import Pin\nm=NeoPixel(Pin(7),150)\nm[149]=(9,8,7)\nn=None\nq=NeoPixel(5,150)\nq=None\nr=NeoPixel(5,150)\nprint(m[149],len(r))","[9, 8, 7] 150\n");
 test("for i in range(300):\n    m[i%150]=(i%256,0,1)\nprint(m[0],m[149])","[150, 0, 1] [43, 0, 1]\n");
 test("print((1,2,3),(1,2,3,),('a',80),('a',1,None,2.5))","[1, 2, 3] [1, 2, 3] ('a', 80) ['a', 1, None, 2.5]\n");
 error("a=(1,2)","only (host, port)");
 // Sensors.
 vm.reset();
 {uint8_t d11[5]={55,0,23,4,82};memcpy(io.dhtBytes,d11,5);test("import sensor\nprint(sensor.dht11(2))","[23.4, 55.0]\n");
  uint8_t d22[5]={0x02,0x8c,0x80,0x65,0x73};memcpy(io.dhtBytes,d22,5);test("print(sensor.dht22(2))","[-10.1, 65.2]\n");}
 io.dhtBytes[4]++;error("sensor.dht22(2)","did not answer");io.dhtBytes[4]--;io.dhtOK=false;error("sensor.dht11(2)","did not answer");
 test("try:\n    sensor.dht11(2)\nexcept OSError:\n    print('again')","again\n");
 io.echoTime=582;test("print(sensor.distance(7,8))","10.0\n");io.echoTime=0;test("print(sensor.distance(7,8))","None\n");error("sensor.distance(7,7)","different pins");
 // Clock. The first answer belongs to another question and must be ignored.
 vm.reset();io.connected=true;
 error("import time\ntime.localtime()","call time.sync()");
 io.serverTime=1798729199;io.lost=1; // 2026-12-31 14:59:59 UTC
 test("import time\ntime.sync()\nprint(time.time(),time.localtime())","1798729199 [2026, 12, 31, 23, 59, 59, 3, 365]\n");assert(io.host=="pool.ntp.org");
 test("time.sleep_ms(500)\nprint(time.localtime())","[2027, 1, 1, 0, 0, 0, 4, 1]\n");
 test("time.sync(-5)\nprint(time.localtime())","[2026, 12, 31, 9, 59, 59, 3, 365]\n");
 test("time.sync(5.5)\nprint(time.localtime()[3:5])","[20, 29]\n");
 io.serverTime=1835395200;test("time.sync(0)\nprint(time.localtime())","[2028, 2, 29, 0, 0, 0, 1, 60]\n");
 io.time=0xfffff000u;test("time.sync(0)\nt=time.time()\ntime.sleep_ms(10000)\nprint(time.time()-t)","10\n");
 vm.reset();test("import time\nprint(time.time()>0)","True\n"); // :reset keeps the clock
 io.lost=9;error("time.sync()","time server did not answer");io.lost=0;io.connected=false;error("time.sync()","connect Wi-Fi");
 for(int i=0;i<6;i++){io.connected=true;io.lost=9;error("time.sync()","did not answer");}io.lost=0;io.serverTime=0; // no socket is lost
 // Compact value tags: exact integer extremes, doubles, bool and stale
 // native/class generations survive storage and aliases without truncation.
 vm.reset();
 test("a=2147483647\nb=-2147483647-1\nc=1.25\nprint(a,b,c,True+1,False==0)\nprint(a-1,b+1,b%3,b//3)","2147483647 -2147483648 1.25 2 True\n2147483646 -2147483647 1 -715827883\n");
 error("print(a+1)","out of range");error("print(b//-1)","out of range");
 test("print(b%-1,b/-1==2147483648.0)","0 True\n");
 // Copy shares nested values as before but not the outer dictionary/list.
 vm.reset();
 test("a=[1,[2],3]\nb=list(a)\nb[0]=9\nb[1].append(4)\nd={'a':a,'b':b}\ne=dict(d)\ne['a']=[5]\nprint(a,b,e['a'],d['a'])","[1, [2, 4], 3] [9, [2, 4], 3] [5] [1, [2, 4], 3]\n");
 // Packed line table: an unchanged source of 2047 bytes and
 // branch targets through comments, CRLF, blank lines, and deepest valid lines.
 vm.reset();
 {std::string source="#"+std::string(189,'a')+"\n";for(int i=0;i<9;i++)source+="#"+std::string(189,'b')+"\n";
  source+="if True: # branch\r\n    print(7)\r\n";
  size_t rest=2047-source.size();assert(rest>1&&rest<192);source+="#"+std::string(rest-1,'c');
  assert(source.size()==2047);test(source.c_str(),"7\n");}
 test("x=0\nfor i in range(10):\n    if i%2==0:\n        x+=i\n    elif i%3==0:\n        x-=i\n    else:\n        x+=1\nprint(x)","11\n");
 // Long programs only need a table for their lines. The source is never written:
 // here it lies in read-only memory. Error lines count comments and blank lines.
 vm.reset();
 {std::string source="t=0\n";for(int i=0;i<230;i++)source+="t+=1  # it's [1\n\n";
  for(int i=0;i<16;i++)source+="def f"+std::to_string(i)+"(x):\n    if x>1: # deep\n        return x+"+std::to_string(i)+"\n    return 0\n";
  char* page=(char*)mmap(nullptr,UnoVM::LONG_SOURCE+1,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(page!=MAP_FAILED);
  uint32_t table[512];auto run=[&](const std::string& text){assert(text.size()<=size_t(UnoVM::LONG_SOURCE));mprotect(page,UnoVM::LONG_SOURCE+1,PROT_READ|PROT_WRITE);strcpy(page,text.c_str());mprotect(page,UnoVM::LONG_SOURCE+1,PROT_READ);io.out.clear();return vm.executeLong(page,table,512);};
  assert(run(source+"print(t,f15(4),f0(1))\n")&&io.out=="230 19 0\n");
  assert(!run(source+"print(t)\n\nprint(nope) # x")&&!strcmp(vm.error(),"unknown name")&&vm.errorLine()==528);
  assert(!run(source+"def f16():\n    pass")&&strstr(vm.error(),"function table full"));
  source.clear();for(int i=0;i<500;i++)source+="pass\n";assert(run(source));assert(!run(source+"pass")&&strstr(vm.error(),"500 nonempty")&&vm.errorLine()==501);
  assert(run(std::string("#")+std::string(150,'c')+"\n"+std::string(16000,'\n')+"print(7)")&&io.out=="7\n");
  assert(!run(std::string(UnoVM::LONG_SOURCE,'\n'))&&strstr(vm.error(),"too large"));
  assert(UnoVM::codeLines("a\n\n # x\nb # '\n'#'\n",96)==3&&UnoVM::codeLines(source.c_str(),96)==97);
  // The same program in parts: lines of the first text, used again or left out, and lines from elsewhere.
  {const char *a="# a\nx=1\ndef f(y):\n    return y+1\nx=f(x)\nprint(x)\n",*b="\nx=f(x)*10 # b\nprint(nope)\n";using T=UnoVM::Text;
   uint32_t parts[]={T::part(0,40),T::part(T::RAM,15),T::part(33,7),T::part(40,9),T::part(T::RAM+15,12),T::part(0,4)};
   io.out.clear();assert(vm.executeText({a,b,parts,4},table,512)&&io.out=="31\n");assert(UnoVM::codeLines(T{a,b,parts,6},96)==8);
   io.out.clear();assert(!vm.executeText({a,b,parts,6},table,512)&&io.out=="31\n"&&vm.errorLine()==10);
   uint32_t again[]={T::part(40,0),T::part(0,4),T::part(0,4),T::part(4,4),T::part(0,8),T::part(40,9),T::part(40,9),T::part(T::RAM+15,12)};
   io.out.clear();assert(!vm.executeText({a,b,again,8},table,512)&&io.out=="1\n1\n"&&vm.errorLine()==8);}
  munmap(page,UnoVM::LONG_SOURCE+1);test("print(8)","8\n");}
 // Literal bytes reuse must not alias mutable NeoPixel buffers.
 vm.reset();test("from neopixel import NeoPixel\na=b'abc'\nn=NeoPixel(6,1)\nn[0]=(97,98,99)\nb=b'abc'\nn[0]=(1,2,3)\nprint(a,b,n[0])","b'abc' b'abc' [1, 2, 3]\n");
 vm.reset();test("b=b'abc'\nfor i in range(1000):\n    b=b'abc'\na=[1,2,3]\nprint(len(a))","3\n");auto mem=vm.memoryUsage();assert(mem.peakBytes==3&&mem.peakCells>=3&&mem.peakCells<=64);
 ++count;
 std::cout<<count<<" tests passed; UnoVM sizeof on host = "<<sizeof(UnoVM)<<" bytes\n";
}
