// Exercise the actual Arduino sketch's REPL with fake board headers.
#include "../UnoPython/UnoPython.ino"
#include <assert.h>
#include <iostream>
FakeSerial Serial, Serial1;
FakeEEPROM EEPROM;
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
  std::cout<<tests<<" sketch REPL checks passed\n";
}
