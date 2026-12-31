// Exercise the actual Arduino sketch's REPL with fake board headers.
#include "../UnoPython/UnoPython.ino"
#include <assert.h>
#include <iostream>
FakeSerial Serial, Serial1;
// Heap end as the sketch sees it; move it next to the stack to imitate low memory.
static char* heapEnd=nullptr;
extern "C" void* _sbrk(int){return heapEnd;}
FakeWifi WiFi;
FakeWire Wire;
FakeSPI SPI;

static unsigned tests=0;
static std::string send(const std::string& text){
  Serial.tx.clear();Serial.rx=text;loop();return Serial.tx;
}
static void has(const std::string& response,const std::string& expected){
  if(response.find(expected)==std::string::npos){std::cerr<<"Missing "<<expected<<" from "<<response<<"\n";abort();}
  ++tests;
}
int main(){
  has(send(":help\n"),"UnoPython 0.12");
  has(send(":mem\n"),"VM pools (last run; not total RAM)");
  has(send(":mem\n"),"Collection cells:");
  has(send("from machine import Servo\n"),">>> ");
  has(send("s=Servo(9)\n"),">>> ");
  has(send("\x03"),"KeyboardInterrupt");
  has(send("s.write(90)\n"),"Servo is detached");
  has(send(":paste\r\n"),"... ");
  has(send("print('>>> ')\r\n"),"... ");
  has(send(":end 01234567\r\n"),"[RESULT 01234567 OK]\r\n>>> ");
  has(send(":paste\n"),"... ");
  has(send("print(1/0)\n"),"... ");
  auto failed=send(":end abcdef01\n");has(failed,"Error at line 1");has(failed,"[RESULT abcdef01 ERROR]\r\n>>> ");
  has(send(":paste\n"),"... ");
  has(send("print(42)\n"),"... ");
  has(send(":store 1234abcd\n"),"[RESULT 1234abcd STORED]\r\n>>> ");
  has(send(":run\n"),"42\n[OK]\r\n>>> ");
  has(send(":paste\n"),"... ");
  has(send(std::string(192,'x')+"\n"),"Line too long");
  has(send(":end 12345678\n"),"[RESULT 12345678 ERROR]\r\n>>> ");
  has(send(":paste\n"),"... ");
  has(send("print(23)\n"),"... ");
  has(send(":end\n"),"23\n[OK]\r\n>>> "); // legacy terminal
  has(send(":paste\n"),"... ");
  has(send("print(24)\n"),"... ");
  has(send("\x03"),"KeyboardInterrupt");
  has(send(":run\n"),"No program");
  has(send(":paste\n"),"... ");
  has(send("print(25)\n"),"... ");
  has(send("\x04"),"25\n[OK]\r\n>>> ");
  // Save, survive a RAM change, load and disable.
  has(send(":load\n"),"No valid saved program");
  has(send(":save\n"),"Saved main.py");
  has(send(":paste\n"),"... ");has(send("print(26)\n"),"... ");has(send(":store\n"),"[STORED]");
  has(send(":load\n"),"Loaded main.py");has(send(":run\n"),"25\n[OK]");
  DataFlashBlockDevice::getInstance().operationsLeft=0;
  has(send(":paste\n"),"... ");has(send("print(27)\n"),"... ");has(send(":store\n"),"[STORED]");
  has(send(":save\n"),"Save failed");
  has(send(":load\n"),"Loaded main.py");has(send(":run\n"),"25\n[OK]"); // previous save survives
  has(send(":paste\n"),"... ");has(send("print(27)\n"),"... ");has(send(":store\n"),"[STORED]");
  DataFlashBlockDevice::getInstance().operationsLeft=-1;
  has(send(":save\n"),"Saved main.py");has(send(":erase\n"),"Saved program disabled");
  has(send(":load\n"),"No valid saved program");has(send(":run\n"),"27\n[OK]");
  // Ctrl+C typed during a run stops that run only (also for embedders calling the VM directly).
  {char loop[]="while True:\n    pass\n",next[]="print(5)\n";
   Serial.rx="\x03";assert(!vm.execute(loop)&&!strcmp(vm.error(),"KeyboardInterrupt"));++tests;
   Serial.rx.clear();Serial.tx.clear();assert(vm.execute(next)&&Serial.tx=="5\n");++tests;}
  // Low stack is reported as a Python error, and the REPL recovers.
  heapEnd=(char*)__builtin_frame_address(0)-UnoVM::STACK_RESERVE;
  has(send("print(1)\n"),"not enough memory");
  heapEnd=nullptr;
  has(send("print(1)\n"),"1\n");
  std::cout<<tests<<" sketch REPL checks passed\n";
}
