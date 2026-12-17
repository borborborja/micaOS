#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

namespace Mica::Online {
enum class Phase:uint8_t {
  Idle, Checking, Current, Available, Downloading, Staged, Restarting,
  Busy, Wifi, Clock, Battery, Missing, Unreachable, Invalid, Changed, Storage, Demo
};
struct View {
  Phase phase=Phase::Idle;
  uint8_t progress=0;
  uint32_t revision=0,bytes=0;
  char digest[17]{};
};
inline void format(uint32_t rev,char *out,size_t cap){
  const unsigned version=rev/1000,rc=rev%1000;
  snprintf(out,cap,rc==999?"%u.%u.%u":"%u.%u.%u-rc%u",version/10000,version/100%100,version%100,rc);
}
#if defined(ARDUINO_ARCH_ESP32)
View view();
void request(bool download);
void cancel();
void restart();
void poll();
#else
// The WASM preview has no flash slots. Never contact an update server,
// and do not simulate a successful installation on a real device.
inline View view(){return {Phase::Demo};}
inline void request(bool){}
inline void cancel(){}
inline void restart(){}
inline void poll(){}
#endif
} // namespace Mica::Online
