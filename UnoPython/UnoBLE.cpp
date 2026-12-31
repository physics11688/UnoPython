#include "UnoVM.h"
#include <string.h>

// A small BLE UART-style peripheral API. This is not MicroPython's complete
// BLE/GATT stack; all actual radio operations remain in the board adapter.
UnoVM::Val UnoVM::bleCall(int id,Val* a,int n){
 auto bad=[&](const char* msg){fail(msg);return val();};
 if(id==BLE_C&&n==0)return val(BLEOBJ);
 if(id==BLE_ACTIVE){
  if(!n)return val(BOOL,bleActive);
  if(n!=1||!numeric(a[0]))return bad("BLE.active expects a boolean");
  if(truth(a[0])){
   if(bleActive)return val();
   if(!io.bleSupported())return bad("BLE unavailable in this firmware profile");
   if(webRunning||io.wifiReady())return bad("disconnect Wi-Fi before enabling BLE");
   closeAll();
   if(!io.bleBegin())return bad("BLE initialization failed");
   bleActive=true;
  }else if(bleActive){io.bleEnd();bleActive=false;}
  return val();
 }
 if(!bleActive)return bad("BLE is not active");
 if(id==BLE_ADV&&n==1&&a[0].t==STR){
  const char* name=cstr(a[0]);size_t len=strlen(name);
  if(!len||len>12)return bad("BLE name must be 1..12 ASCII characters");
  for(size_t i=0;i<len;i++)if((unsigned char)name[i]<32||(unsigned char)name[i]>=127)return bad("BLE name must be ASCII");
  if(!io.bleAdvertise(name))return bad("BLE advertising failed");return val();
 }
 if(id==BLE_STOP_ADV&&n==0){io.bleStopAdvertising();return val();}
 if(id==BLE_CONNECTED&&n==0)return val(BOOL,io.bleConnected());
 if(id==BLE_POLL&&n==0){io.blePoll();return val();}
 if(id==BLE_READ&&n==0){uint8_t data[20];int count=io.bleRead(data,sizeof data);if(count<0||count>20)return bad("BLE read failed");return count?makeBytes(data,(size_t)count):val();}
 if(id==BLE_WRITE&&n==1){
  const uint8_t* data;size_t size;if(!payload(a[0],data,size))return val();
  if(!size||size>20)return bad("BLE write requires 1..20 bytes");
  if(!io.bleConnected())return bad("BLE central is not connected");
  if(!io.bleWrite(data,size))return bad("BLE write failed");return val(INT,size);
 }
 return bad("invalid BLE arguments");
}
