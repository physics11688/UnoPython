#pragma once
#include "WiFiS3.h"
struct WiFiSSLClient:WiFiClient{void setCACert(const char*){}};
