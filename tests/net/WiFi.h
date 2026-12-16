#pragma once
#include "Arduino.h"
constexpr int WIFI_STA=1,WL_CONNECTED=3;
inline struct Network {
  void persistent(bool){}
  void mode(int){}
  void setAutoReconnect(bool){}
  void begin(const char *,const char *){}
  int status(){return WL_CONNECTED;}
  void setSleep(bool){}
  void disconnect(bool,bool){}
} WiFi;
