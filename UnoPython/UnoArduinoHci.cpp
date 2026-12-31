#include "UnoArduinoHci.h"
#if defined(ARDUINO) && UNO_BLE && UNOPYTHON_DIRECT_BLE
#include <stdlib.h>
bool UnoArduinoHci::begin(){
  modem.begin();if(!modem.beginned)return false;
  std::string result;
  bool ok=modem.write(PROMPT(_HCI_BEGIN),result,"%s",CMD(_HCI_BEGIN));
  if(ok)delay(100);return ok;
}
bool UnoArduinoHci::send(const uint8_t* p,size_t n){
  if(!p||!n||n>259)return false;
  std::string ignored;
  modem.write_nowait(PROMPT(_HCI_WRITE),ignored,"%s%u\r\n",CMD_WRITE(_HCI_WRITE),(unsigned)n);
  return modem.passthrough(p,n);
}
int UnoArduinoHci::receive(void* ctx,void(*consume)(void*,const uint8_t*,size_t)){
  std::string r;
  if(!modem.write(PROMPT(_HCI_AVAILABLE),r,"%s",CMD_READ(_HCI_AVAILABLE)))return -1;
  char* end=nullptr;long count=strtol(r.c_str(),&end,10);
  if(end==r.c_str()||*end||count<0)return -1;
  if(!count)return 0;
  modem.avoid_trim_results();modem.read_using_size();
  if(!modem.write(PROMPT(_HCI_READ),r,"%s",CMD(_HCI_READ)))return -1;
  // The official transport returns H4 bytes from the modem. Deliver them
  // directly, rather than allocating a second host-side receive ring.
  consume(ctx,(const uint8_t*)r.data(),r.size());
  return (int)r.size();
}
#endif
