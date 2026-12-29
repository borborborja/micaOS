#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef MICA_SIM
#include "connections.h"
#endif

namespace Phone {
struct Peer;
namespace Lan {
// Only the main phone state machine grants or releases the logical session.
// The socket worker has no access to the watch command handlers.
uint32_t claim();
void release();
int deliver(char *data,uint16_t n);
bool report(const void *p,size_t n,uint32_t ticket);
#if defined(ARDUINO_ARCH_ESP32) || defined(MICA_LAN_TEST)
void tick(const Peer &peer,uint32_t session,bool signedIn,bool listen);
bool input(const void *p,size_t n,bool local,uint32_t ticket);
bool send(const void *p,size_t n,uint32_t ticket,bool allowLocked);
void remove();
void configure(uint8_t setting);
#else
inline void tick(const Peer &,uint32_t,bool,bool){}
inline bool input(const void *,size_t,bool,uint32_t){return false;}
inline bool send(const void *,size_t,uint32_t,bool){return false;}
inline void remove(){}
#ifdef MICA_SIM
inline void configure(uint8_t v){
  if(Mica::Connections::Dock::valid(v))Mica::Connections::dock.setting=v;
}
#else
inline void configure(uint8_t){}
#endif
#endif
}
}
