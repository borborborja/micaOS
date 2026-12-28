#pragma once
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <sys/time.h>
#include <string>
#include <vector>
#include <map>
using std::min;
using std::max;
#define IRAM_ATTR
#define DRAM_ATTR
#define SET_LOOP_TASK_STACK_SIZE(x)
#define MALLOC_CAP_SPIRAM 1
#define pdPASS 1
#define constrain(v,a,b) std::min(std::max((v),(a)),(b))
inline void *ps_malloc(size_t n) { return malloc(n); }
inline void *heap_caps_calloc(size_t n, size_t m,int) { return calloc(n,m); }
inline int xPortGetCoreID() { return 0; }
inline unsigned esp_cpu_get_cycle_count() { return 0; }
inline int xTaskCreatePinnedToCore(...) { return 0; }
inline void vTaskDelete(void *) {}
inline bool hostBootHeld=false;
inline int digitalRead(int) { return !hostBootHeld; }
inline uint32_t hostms=200;
inline uint32_t millis() { return hostms; }
inline int64_t esp_timer_get_time() { return int64_t(hostms)*1000; }
[[maybe_unused]] inline struct { void println(const char *) {} } Serial;
#ifdef __linux__
#define strlcpy host_strlcpy
inline size_t host_strlcpy(char *out,const char *in,size_t cap) {
  size_t n=strlen(in);
  if (cap) { memcpy(out,in,min(cap-1,n)); out[min(cap-1,n)]=0; }
  return n;
}
#endif
