#pragma once
#include <stdint.h>
#include <string.h>

namespace Mica::Factory {
// The USB writer uses the otherwise unused label in the new OTA selector.
// Only the pending boot of this exact image and sequence can consume it.
// An OTA library may carry a previous label forward when rotating slots.
inline constexpr char usbLabel[]="MicaFR02";
inline bool requested(const uint8_t label[20],uint32_t sequence,const uint8_t *elf) {
  uint32_t inverse;
  memcpy(&inverse,label+8,sizeof(inverse));
  return sequence && sequence<0x80000000u && inverse==~sequence &&
    !memcmp(label,usbLabel,8) && !memcmp(label+12,elf,8);
}

// The first media sector is the last thing erased. If power fails, a
// committed request on the device survives until every user area is blank.
struct Journal {
  char signature[28]="micaOS/1.75C/format/data/v1";
  uint8_t language=0, inverse=255, tail[2]={0xa7,0x2d};
  bool valid() const {
    const Journal sample;
    return language<4 && uint8_t(~language)==inverse &&
      !memcmp(signature,sample.signature,sizeof(signature)) && !memcmp(tail,sample.tail,sizeof(tail));
  }
};
static_assert(sizeof(Journal)==32);

enum class Boot { Normal, Verify, Resume };
#if defined(ARDUINO_ARCH_ESP32)
Boot inspect(uint8_t &language);
bool commit(uint8_t language);
bool erase(void (*progress)(unsigned));
void restart();
#else
// The browser preview and desktop renderer must never access real flash.
inline Boot inspect(uint8_t &){return Boot::Normal;}
inline bool commit(uint8_t){return false;}
inline bool erase(void (*)(unsigned)){return false;}
inline void restart(){}
#endif
}
