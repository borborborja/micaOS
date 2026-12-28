#pragma once
#include <stdint.h>
#include "connections.h"
namespace Phone {
enum Mode { Off, Starting, Advertising, Connected, Busy, Error };
struct Snapshot {
  Mode mode = Off;
  uint32_t pin = 0;
  bool streaming = false, transferring = false;
  bool access = false, permanent = false, resuming = false, saveFailed = false, forgetting = false;
  uint32_t session = 0;
  uint16_t level = 0;
  bool answering = false, speaking = false;
  uint32_t listeningAt = 0;
  char status[152] = {};
};
void enable(bool on);
void standalone();
void permanent(bool on,uint32_t session);
bool alwaysOn();
Mica::Connections::Mobile mobile();
void allowNotes(bool on);
void refreshWeather();
void eraseBonds();
void talk(bool down);
void cancel();
void decline(uint32_t call);
void poll();
Snapshot snapshot();
}
namespace Phone {
// Reserved exclusively for the paired, per-recording backup exchange.
bool backupReady();
bool backupSend(const void *p,unsigned n,uint32_t epoch);
uint32_t backupEpoch();
}
