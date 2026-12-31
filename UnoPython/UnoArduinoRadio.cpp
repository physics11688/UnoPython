#include "UnoArduinoRadio.h"
#if defined(ARDUINO) && UNO_WIFI && UNOPYTHON_DIRECT_WIFI
// Only operations exposed by UnoPython are mapped. Keep the official modem
// transport and its response parser; do not link its WiFi socket classes.
UnoArduinoRadio::WireCmd UnoArduinoRadio::spec(RadioCmd c){
#define R_WRITE(op,token) case RadioCmd::op:return {PROMPT(token),CMD_WRITE(token),true}
#define R_READ(op,token) case RadioCmd::op:return {PROMPT(token),CMD_READ(token),false}
#define R_CMD(op,token) case RadioCmd::op:return {PROMPT(token),CMD(token),false}
  switch(c){
    R_WRITE(SetMode,_MODE);R_READ(GetMode,_MODE);R_READ(Status,_GETSTATUS);
    R_WRITE(Station,_BEGINSTA);R_WRITE(AccessPoint,_BEGINSOFTAP);
    R_CMD(Disconnect,_DISCONNECT);R_CMD(Reset,_SOFTRESETWIFI);
    R_WRITE(LocalIP,_IPSTA);R_WRITE(Subnet,_IPSTA);R_WRITE(Gateway,_IPSTA);R_WRITE(DNS,_IPSTA);R_CMD(APIP,_IPSOFTAP);
    R_CMD(TCPNew,_BEGINCLIENT);R_WRITE(TCPConnect,_CLIENTCONNECT);R_WRITE(TCPAvailable,_AVAILABLE);
    R_WRITE(TCPRead,_CLIENTRECEIVE);R_WRITE(TCPSend,_CLIENTSEND);R_WRITE(TCPConnected,_CLIENTCONNECTED);R_WRITE(TCPClose,_CLIENTCLOSE);
    R_CMD(TLSNew,_SSLBEGINCLIENT);R_WRITE(TLSRoot,_SETCAROOT);R_WRITE(TLSConnect,_SSLCLIENTCONNECT);
    R_WRITE(TLSAvailable,_SSLAVAILABLE);R_WRITE(TLSRead,_SSLCLIENTRECEIVE);R_WRITE(TLSSend,_SSLCLIENTSEND);
    R_WRITE(TLSConnected,_SSLCLIENTCONNECTED);R_WRITE(TLSClose,_SSLCLIENTCLOSE);
    R_WRITE(Listen,_BEGINSERVER);R_WRITE(Accept,_SERVERACCEPT);R_WRITE(EndServer,_SERVEREND);
    R_WRITE(RemoteIP,_REMOTEIP);R_WRITE(RemotePort,_REMOTEPORT);
    R_WRITE(UDPNew,_UDPBEGIN);R_WRITE(UDPDestination,_UDPBEGINPACKETNAME);R_WRITE(UDPWrite,_UDPWRITE);
    R_WRITE(UDPEnd,_UDPENDPACKET);R_WRITE(UDPParse,_UDPPARSE);R_WRITE(UDPRead,_UDPREAD);
    R_WRITE(UDPIP,_UDPREMOTEIP);R_WRITE(UDPPort,_UDPREMOTEPORT);R_WRITE(UDPFlush,_UDPFLUSH);R_WRITE(UDPStop,_UDPSTOP);
  }
#undef R_WRITE
#undef R_READ
#undef R_CMD
  return {nullptr,nullptr,false};
}
bool UnoArduinoRadio::request(RadioCmd c,const char* args,uint8_t* out,size_t cap,size_t& received,bool binary){
  received=0;
  WireCmd w=spec(c);if(!w.prefix)return false;
  char selector[8];int address=-1;
  switch(c){
    case RadioCmd::LocalIP:address=IP_ADDR;break;
    case RadioCmd::Subnet:address=NETMASK_ADDR;break;
    case RadioCmd::Gateway:address=GATEWAY_ADDR;break;
    case RadioCmd::DNS:address=DNS1_ADDR;break;
    default:break;
  }
  if(address>=0){snprintf(selector,sizeof selector,"%d",address);args=selector;}
  // Modem::write uses its fixed MAX_BUFF_SIZE tx buffer. Never truncate.
  size_t len=strlen(w.prefix)+(w.args?strlen(args)+2:0);
  if(len>=MAX_BUFF_SIZE||(!w.args&&*args))return false;
  modem.begin();if(!modem.beginned)return false;
  std::string reply;
  if(binary){modem.avoid_trim_results();modem.read_using_size();}
  bool ok=w.args?modem.write(w.prompt,reply,"%s%s\r\n",w.prefix,args):modem.write(w.prompt,reply,"%s",w.prefix);
  if(!ok)return false;
  if(!out)return true;
  if(reply.size()>cap)return false;
  received=reply.size();if(received)memcpy(out,reply.data(),received);return true;
}
bool UnoArduinoRadio::send(RadioCmd c,const char* args,const uint8_t* data,size_t n){
  if(c!=RadioCmd::TCPSend&&c!=RadioCmd::TLSSend&&c!=RadioCmd::UDPWrite)return false;
  WireCmd w=spec(c);if(!w.prefix||!w.args||strlen(w.prefix)+strlen(args)+2>=MAX_BUFF_SIZE)return false;
  modem.begin();if(!modem.beginned)return false;
  std::string ignored;
  modem.write_nowait(w.prompt,ignored,"%s%s\r\n",w.prefix,args);
  return modem.passthrough(data,n);
}
#endif
