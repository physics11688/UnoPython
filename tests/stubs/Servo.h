#pragma once
#include <stdint.h>
class Servo {bool active=false;public: uint8_t attach(int,int,int){active=true;return 1;} bool attached(){return active;} void writeMicroseconds(int){} void detach(){active=false;}};
