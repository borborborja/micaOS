#pragma once
#include "../localization.h"
#include <cstdio>
#ifdef ARDUINO_ARCH_ESP32
#include <Preferences.h>
#endif

// Wire order is shared with Pocket. It differs from WatchLanguage.
// 00 means no explicit preference. 10 = ca only, 12 = ca with es, etc.
namespace Mica::Speech {
struct Languages {
  uint8_t primary=1,secondary=0;
  constexpr bool valid() const {
    return primary>=1 && primary<=4 && secondary<=4 && primary!=secondary;
  }
  constexpr uint8_t pack() const {return primary*10+secondary;}
  static constexpr Languages unpack(uint8_t n){return {uint8_t(n/10),uint8_t(n%10)};}
  static constexpr const char *code(uint8_t n){
    return n==1?"ca":n==2?"es":n==3?"en":n==4?"it":"";
  }
  static constexpr const char *name(uint8_t n){
    return n==1?"Català":n==2?"Castellano":n==3?"English":n==4?"Italiano":"";
  }
  const char *code() const {return code(primary);}
  void swap(){
    if(secondary){uint8_t t=secondary;secondary=primary;primary=t;}
  }
};
inline std::atomic<uint8_t> preference{0};
inline std::atomic_flag writing=ATOMIC_FLAG_INIT;
inline void begin(){
#ifdef ARDUINO_ARCH_ESP32
  Preferences settings;
  if(settings.begin("mica-chat",true)){
    const uint8_t n=settings.getUChar("speechLang",0);
    if(Languages::unpack(n).valid())preference=n;
    settings.end();
  }
#endif
}
inline Languages selected(){
  const auto langs=Languages::unpack(preference.load());
  if(langs.valid())return langs;
  // Preserve the behaviour of existing watches until a language is chosen.
  switch(watch_language()){
    case WatchLanguage::Spanish:return {2,0};
    case WatchLanguage::English:return {3,0};
    case WatchLanguage::Italian:return {4,0};
    default:return {1,0};
  }
}
inline bool save(Languages langs){
  if(!langs.valid() || writing.test_and_set())return false;
  bool ok=true;
#ifdef ARDUINO_ARCH_ESP32
  if(preference!=langs.pack()){
    Preferences settings;
    ok=settings.begin("mica-chat",false) && settings.putUChar("speechLang",langs.pack())==1;
    settings.end();
  }
#endif
  if(ok)preference=langs.pack();
  writing.clear();
  return ok;
}
inline Languages parse(const char *digits){
  if(digits[0]<'1' || digits[0]>'4' || digits[1]<'0' || digits[1]>'4')return {0,0};
  return {uint8_t(digits[0]-'0'),uint8_t(digits[1]-'0')};
}
}
