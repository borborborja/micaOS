#pragma once
#include <stdint.h>
#include <stddef.h>
#include "connections.h"
namespace Phone {
enum Mode { Off, Starting, Advertising, Connected, Busy, Error };
// Ephemeral readiness hint from this BLE connection. Access to the
// microphone and server is still checked independently at both ends.
enum class VoiceGate:uint8_t { Legacy, Ready, Node, Chat, Dictation, Permission, Microphone, Recover, OpenPocket };
struct Snapshot {
  Mode mode = Off;
  uint32_t pin = 0;
  bool streaming = false, transferring = false, local = false;
  bool access = false, permanent = false, resuming = false, saveFailed = false, forgetting = false;
  uint32_t session = 0;
  uint16_t level = 0;
  bool answering = false, speaking = false, chatReply = false;
  bool captureFailed = false, noMicSignal = false;
  uint32_t listeningAt = 0;
  char status[152] = {};
  VoiceGate voiceGate=VoiceGate::Legacy;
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
// OpenClaw grants belong to a specific authenticated, bonded handset.
uint32_t nodePeer(uint8_t peer[7]);
bool nodeSend(const void *p,size_t n,uint32_t epoch);
}
