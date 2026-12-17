#pragma once
#include "backup_policy.h"

namespace Studio { struct Ticket; }
namespace VoiceBackup {
struct View {
  uint32_t revision=0, clip=0;
  uint8_t targets=0,flags=0,pending[2]{},active=0;
  Issue issues[2]{};
  bool paused=false;
};
enum Action { Pause, Resume, Retry, Disable, ForgetPhone };
#if defined(ARDUINO_ARCH_ESP32) && !defined(MICA_BACKUP_TEST)
void initMemory();
#else
inline void initMemory(){}
#endif
#if defined(ARDUINO_ARCH_ESP32) || defined(MICA_BACKUP_TEST)
// Called on the recording task before recovering an interrupted recording.
uint32_t mount();
void poll();
View view();
bool running();
bool busyPhone();
bool background();
void action(Action command);
void disconnected();
bool input(const char *data,unsigned length);
bool status(char *out,size_t cap);
const char *configure(const uint8_t *raw,size_t n,bool phone,Studio::Ticket &offer,bool commit);
#else
inline void poll(){}
inline View view(){return {};}
inline bool running(){return false;}
inline bool busyPhone(){return false;}
inline bool background(){return false;}
inline void action(Action){}
inline void disconnected(){}
inline bool input(const char *,unsigned){return false;}
inline bool status(char *,size_t){return false;}
inline const char *configure(const uint8_t *,size_t,bool,Studio::Ticket &,bool){return "!physical";}
#endif
} // namespace VoiceBackup
