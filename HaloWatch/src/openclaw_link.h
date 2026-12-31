#pragma once

#include <stdint.h>

struct cJSON;
namespace WatchClaw {
enum State : uint8_t {
  Setup, Idle, JoiningWiFi, Securing, Linking, Listening, Thinking, Speaking, Ending,
  WiFiError, TLSError, Pairing, BridgeAuth, Busy, GatewayError, TalkError, AudioError, ClockError, RateLimited, NoTranscript, TurnTimeout
};

struct Snapshot {
  State state = Setup;
  uint32_t started = 0;
  uint16_t level = 0;
  char task = 0;
  bool assistant = false;
  bool muted = false, push = false;
  char excerpt[152] = {};
  char question[152] = {};
};

void begin();
bool configure(cJSON *json);
bool paired();
void mute(bool on);
void interrupt();
void reading(bool enabled);
void push(bool on);
void setPushMode(bool on);
void enter();
bool start(const char *language);
void stop();
bool active();
Snapshot snapshot();
}
