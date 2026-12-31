#pragma once
#include <stdint.h>
#define WL_CONNECTED 3
#define WL_AP_LISTENING 7
#define WL_AP_CONNECTED 8
struct IPAddress{uint8_t operator[](int){return 0;}};
#include <string>
struct FakeWifi { std::string joined; bool up=true; int beginAP(const char*,const char*){return WL_AP_LISTENING;} void end(){} void setTimeout(unsigned long){} int begin(const char* s){joined=s;up=true;return 3;} int begin(const char* s,const char* p){joined=std::string(s)+"|"+p;up=true;return 3;} int disconnect(){up=false;return 0;} uint8_t status(){return up?3:6;} IPAddress localIP(){return {};} IPAddress subnetMask(){return {};} IPAddress gatewayIP(){return {};} IPAddress dnsIP(int=0){return {};}};extern FakeWifi WiFi;
#include <stddef.h>
struct WiFiClient{virtual ~WiFiClient(){} void setConnectionTimeout(int){} int connect(const char*,uint16_t){return 1;} operator bool(){return true;} int available(){return 0;} uint8_t connected(){return 0;} size_t write(const uint8_t*,size_t n){return n;} int read(uint8_t*,size_t){return 0;} void stop(){} IPAddress remoteIP(){return {};} uint16_t remotePort(){return 0;}};
struct WiFiServer{void begin(int){} explicit operator bool(){return true;} WiFiClient accept(){return {};} void end(){}};
struct WiFiUDP{uint8_t begin(uint16_t){return 1;} void stop(){} int beginPacket(const char*,uint16_t){return 1;} int endPacket(){return 1;} size_t write(const uint8_t*,size_t n){return n;} int parsePacket(){return 0;} int read(uint8_t*,size_t){return 0;} void flush(){} IPAddress remoteIP(){return {};} uint16_t remotePort(){return 0;}};
