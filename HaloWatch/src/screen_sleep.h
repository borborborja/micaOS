#pragma once
#include <atomic>
#include <stdint.h>

namespace Mica::Screen {
// Store minutes rather than a menu index. Unknown values fail closed.
inline constexpr uint8_t delays[]={0,5,10,15,20,30};
constexpr uint8_t validDelay(uint8_t minutes){
  for(auto value:delays)if(value==minutes)return value;
  return 0;
}
inline std::atomic<uint8_t> lockMinutes{0};
inline std::atomic<bool> delaySaveFailed{false};
inline std::atomic<bool> raiseToWake{true},raiseSaveFailed{false};
inline std::atomic<bool> coverToSleep{false},coverSaveFailed{false};
inline std::atomic<bool> sensorReady{false};

// Only automatic standby starts a grace period. A notification, wrist
// movement or another fade must not repeatedly grant another full period.
// esp_timer_get_time includes light sleep and is independent of clock sync.
struct LockTimer {
  int64_t at=0;
  void clear(){at=0;}
  bool expired(int64_t now) const {return at && now>=at;}
  void start(int64_t now,uint8_t minutes){
    if(!at)at=now+int64_t(minutes)*60000000;
  }
  uint32_t wakeIn(int64_t now,uint32_t other) const {
    if(!at)return other;
    const uint32_t left=at<=now?1:uint32_t((at-now+999)/1000);
    return !other || left<other?left:other;
  }
};
}
