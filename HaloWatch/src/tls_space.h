#pragma once
#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>

namespace Mica::TLS {
inline std::atomic<TaskHandle_t> nodeOwner{nullptr};
inline std::atomic<TaskHandle_t> pocketOwner{nullptr};
// The pinned Arduino core allocates both full TLS records in internal RAM.
// The node's TLS buffers and large archive and OTA records use PSRAM.
// Other tasks retain the IDF memory policy.
#if CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC && defined(MBEDTLS_PLATFORM_MEMORY)
inline std::atomic<TaskHandle_t> owner{nullptr};
inline void *tlsCalloc(size_t count,size_t bytes){
  if(bytes && count>SIZE_MAX/bytes)return nullptr;
  const auto task=xTaskGetCurrentTaskHandle();
  const bool record=nodeOwner.load()==task || pocketOwner.load()==task ||
                    (count*bytes>=CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN &&
                    owner.load()==task);
  return heap_caps_calloc(count,bytes,MALLOC_CAP_8BIT|(record?MALLOC_CAP_SPIRAM:MALLOC_CAP_INTERNAL));
}
inline void initMemory(){
  mbedtls_platform_set_calloc_free(tlsCalloc,heap_caps_free);
}
struct TransferBuffers {
  TransferBuffers(){owner=xTaskGetCurrentTaskHandle();}
  ~TransferBuffers(){owner=nullptr;}
};
#else
inline void initMemory(){}
struct TransferBuffers {};
#endif
} // namespace Mica::TLS
