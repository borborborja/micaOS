#pragma once
#include "../host/Arduino.h"
#include <thread>
#include <chrono>
#include <mutex>
#include <atomic>
using portMUX_TYPE=std::recursive_mutex;
#define portMUX_INITIALIZER_UNLOCKED {}
#define portENTER_CRITICAL(p) (p)->lock()
#define portEXIT_CRITICAL(p) (p)->unlock()
struct String:std::string {
  using std::string::operator=;
  bool concat(const char *text){append(text);return true;}
};
inline uint32_t live_ms(){
  using namespace std::chrono;
  static auto boot=steady_clock::now()-milliseconds(150);
  return duration_cast<milliseconds>(steady_clock::now()-boot).count();
}
#define millis live_ms
void delay(int ms);
inline void halo_command(const char *,void(*)(const char *)){}
#define HALO_AUDIO_OVERRUN (-2)
