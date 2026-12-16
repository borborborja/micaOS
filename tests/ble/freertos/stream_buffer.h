#pragma once
#include <deque>
#include <functional>
using portMUX_TYPE=int;
constexpr portMUX_TYPE portMUX_INITIALIZER_UNLOCKED=0;
inline void portENTER_CRITICAL(int *lock) {assert(!*lock);*lock=1;}
inline void portEXIT_CRITICAL(int *lock) {assert(*lock);*lock=0;}
struct StaticStreamBuffer_t {size_t size;std::deque<uint8_t> bytes;};
using StreamBufferHandle_t=StaticStreamBuffer_t *;
inline auto xStreamBufferCreateStatic(size_t n,int,void *,StaticStreamBuffer_t *s) {s->size=n-1;return s;}
inline size_t xStreamBufferBytesAvailable(StreamBufferHandle_t s) {return s->bytes.size();}
inline size_t xStreamBufferSpacesAvailable(StreamBufferHandle_t s) {return s->size-s->bytes.size();}
inline size_t xStreamBufferSend(StreamBufferHandle_t s,const void *data,size_t len,int) {
  len=min(len,xStreamBufferSpacesAvailable(s));
  auto *p=static_cast<const uint8_t *>(data);
  s->bytes.insert(s->bytes.end(),p,p+len);return len;
}
inline size_t xStreamBufferReceive(StreamBufferHandle_t s,void *data,size_t n,int) {
  size_t len=min(n,s->bytes.size());
  for (size_t i=0;i<len;i++){static_cast<uint8_t *>(data)[i]=s->bytes.front();s->bytes.pop_front();}
  return len;
}
inline void vStreamBufferDelete(StreamBufferHandle_t) {}
inline std::function<void()> scheduled;
inline std::function<void(int)> onTick;
inline void delay(int n) {hostms+=n;if(onTick)onTick(n);}
inline int xTaskCreatePinnedToCore(void (*fn)(void*),const char*,int,void *args,int,void *,int) {
  assert(!scheduled);scheduled=[=](){fn(args);};return pdPASS;
}
inline void runJob() {assert(scheduled);auto job=scheduled;scheduled=nullptr;job();}
