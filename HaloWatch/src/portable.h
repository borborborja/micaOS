#pragma once
#include "portable_wire.h"

namespace Mica::Portable {
#if defined(ARDUINO_ARCH_ESP32)
bool submit(const void *p,size_t n,uint32_t epoch);
void panelSession(uint32_t epoch);
unsigned panelExchange(uint8_t *frame,unsigned length);
void console(const char *arg);
void poll();
bool busy();
bool announcement(char *text,size_t cap);
bool prompt(Request &request,bool &approved);
void decide(const Request &shown,bool accept);
void cancel(const Request &shown);
bool settings(char *dest,size_t cap,bool secrets);
Code configure(const char *text,size_t size,bool secrets);
#else
inline bool submit(const void *,size_t,uint32_t){return false;}
inline void console(const char *){}
inline void poll(){}
inline bool busy(){return false;}
inline bool announcement(char *,size_t){return false;}
inline bool prompt(Request &,bool &){return false;}
inline void decide(const Request &,bool){}
inline void cancel(const Request &){}
#endif
}
