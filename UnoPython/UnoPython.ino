#include <Arduino.h>
#include <DataFlashBlockDevice.h>
#include "UnoBoardIO.h"
#include "UnoStore.h"

static BoardIO hw;
static UnoVM vm(hw);
static char program[UnoVM::SOURCE], input[UnoVM::MAXLINE];
static size_t programLen=0,inputLen=0;
static bool paste=false,overflow=false,pasteError=false,previousCR=false;
static UnoStore<DataFlashBlockDevice> store(DataFlashBlockDevice::getInstance());
static bool loadProgram(){return store.load(program,sizeof(program),programLen);}
static void saveProgram(){
  if(!programLen){Serial.println("No program. Use :paste first.");return;}
  if(store.save(program,programLen)==store.FAILED)Serial.println("Save failed; the previously saved program is kept");
  else Serial.println("Saved main.py (plaintext in EEPROM)");
}
static bool runSource(char* source,bool interactive){bool ok=vm.execute(source,interactive);if(!ok){Serial.print("Error at line ");Serial.print(vm.errorLine());Serial.print(": ");Serial.println(vm.error());}if(hw.stopped)vm.stopOutputs();if(!interactive)Serial.println(ok?"[OK]":"[ERROR]");return ok;}
static void prompt(){Serial.print(paste?"... ":">>> ");}
static void help(){Serial.println("UnoPython 0.12 | :paste :end :store :run :save :load :erase :reset :list :mem :help");Serial.println("Paste: :end or Ctrl+D runs, :store keeps without running; Ctrl+C stops.");Serial.println("Saved main.py runs at boot unless serial input is received during the 2 s startup window.");}
// Optional eight-hex-digit transaction ID gives the PC uploader an unambiguous
// completion marker, even when the student's program prints REPL-like text.
static bool pasteCommand(const char* name,const char*& token){
  size_t n=strlen(name);if(strncmp(input,name,n))return false;
  if(!input[n]){token=nullptr;return true;}
  if(input[n]!=' '||strlen(input+n+1)!=8)return false;
  for(const char* p=input+n+1;*p;p++){char c=*p;if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;}
  token=input+n+1;return true;
}
static void finishPaste(bool run=true,const char* token=nullptr){
  paste=false;const char* status="ERROR";
  if(pasteError){programLen=0;program[0]=0;Serial.println("[ERROR] Paste rejected; upload again.");}
  else{program[programLen]=0;if(run){if(runSource(program,false))status="OK";}else{Serial.println("[STORED]");status="STORED";}}
  if(token){Serial.print("[RESULT ");Serial.print(token);Serial.print(" ");Serial.print(status);Serial.println("]");}
  pasteError=false;prompt();
}
static void lineReceived(){input[inputLen]=0;if(overflow){Serial.println("Line too long");if(paste)pasteError=true;}else if(paste){const char* token=nullptr;bool run=pasteCommand(":end",token);if(run||pasteCommand(":store",token)){finishPaste(run,token);inputLen=0;overflow=false;return;}size_t n=inputLen;if(!pasteError&&programLen+n+1<sizeof(program)){memcpy(program+programLen,input,n);programLen+=n;program[programLen++]='\n';program[programLen]=0;}else{pasteError=true;Serial.println("Program too large; use :end or Ctrl+C");}}else if(input[0]==':'){
  if(!strcmp(input,":paste")){paste=true;programLen=0;program[0]=0;pasteError=false;Serial.println("Paste Python source, then :end, :store or Ctrl+D");}
  else if(!strcmp(input,":run")){if(programLen)runSource(program,false);else Serial.println("No program");}
  else if(!strcmp(input,":save"))saveProgram();
  else if(!strcmp(input,":load"))Serial.println(loadProgram()?"Loaded main.py; use :run":"No valid saved program");
  else if(!strcmp(input,":erase"))Serial.println(store.erase()?"Saved program disabled (not securely wiped)":"Erase failed");
  else if(!strcmp(input,":list")){Serial.print(program);if(!programLen)Serial.println("No program");}
  else if(!strcmp(input,":reset")){vm.reset();Serial.println("VM variables, sockets, servos and BLE cleared; other pins and Wi-Fi unchanged");}
  else if(!strcmp(input,":mem"))vm.reportMemory();
  else if(!strcmp(input,":help"))help();else Serial.println("Unknown command; :help");
}else if(inputLen)runSource(input,true);inputLen=0;overflow=false;prompt();}
void setup(){Serial.begin(115200);analogReadResolution(14);analogWriteResolution(8);uint32_t start=millis();while(!Serial&&(uint32_t)(millis()-start)<500)delay(1);Serial.println("\nUnoPython 0.12 - UNO R4 WiFi");help();bool skip=false;start=millis();while((uint32_t)(millis()-start)<2000){if(Serial.available()){while(Serial.available())Serial.read();skip=true;break;}delay(5);}if(loadProgram()){if(skip)Serial.println("Autorun skipped; :run or :erase");else runSource(program,false);}prompt();}
void loop(){hw.radioTick();while(Serial.available()){int c=Serial.read();if(c==3){vm.stopOutputs();inputLen=0;overflow=false;previousCR=false;if(paste){paste=false;programLen=0;program[0]=0;pasteError=false;}Serial.println("\nKeyboardInterrupt");prompt();continue;}if(c==4&&paste){if(inputLen||overflow){lineReceived();}if(paste)finishPaste();previousCR=false;continue;}if(c=='\r'){lineReceived();previousCR=true;continue;}if(c=='\n'){if(!previousCR)lineReceived();previousCR=false;continue;}previousCR=false;if(c==8||c==127){if(inputLen&&!overflow)inputLen--;continue;}if(c==0||c<32){if(c!='\t')continue;}if(inputLen+1<sizeof(input))input[inputLen++]=(char)c;else overflow=true;}}
