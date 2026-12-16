#pragma once

#include <stdint.h>

namespace WatchClaw {
enum State : uint8_t {
  Setup, Idle, JoiningWiFi, Securing, Linking, Listening, Thinking, Speaking, Ending,
  WiFiError, TLSError, Pairing, BridgeAuth, Busy, GatewayError, TalkError, AudioError
};

struct Snapshot {
  State state = Setup;
  uint32_t started = 0;
  uint16_t level = 0;
  bool assistant = false;
  char excerpt[152] = {};
};

void begin();
void enter();
bool start(const char *language);
void stop();
bool active();
Snapshot snapshot();
}
