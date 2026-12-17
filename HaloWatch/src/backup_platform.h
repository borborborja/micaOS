#pragma once
#include "backup_dav.h"
#include "device.h"
#include "studio.h"
#include <Halo.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>

namespace VoiceBackup::Platform {
// The pinned Arduino core allocates both full TLS records in internal RAM.
// Install the hook once at startup. Only large allocations owned by the
// WebDAV worker go to PSRAM. All other tasks retain the IDF memory policy.
#if CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC && defined(MBEDTLS_PLATFORM_MEMORY)
inline std::atomic<TaskHandle_t> tlsWorker{nullptr};
inline void *tlsCalloc(size_t count,size_t bytes){
  if(bytes && count>SIZE_MAX/bytes)return nullptr;
  const bool record=count*bytes>=CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN &&
                    tlsWorker.load()==xTaskGetCurrentTaskHandle();
  return heap_caps_calloc(count,bytes,MALLOC_CAP_8BIT|(record?MALLOC_CAP_SPIRAM:MALLOC_CAP_INTERNAL));
}
inline void initMemory(){
  mbedtls_platform_set_calloc_free(tlsCalloc,heap_caps_free);
}
struct TransferBuffers {
  TransferBuffers(){tlsWorker=xTaskGetCurrentTaskHandle();}
  ~TransferBuffers(){tlsWorker=nullptr;}
};
#else
inline void initMemory(){}
struct TransferBuffers {};
#endif
inline bool power(const Policy &p){
  const auto b=halo_battery();
  return b.ok && (b.usb || (!(p.flags&charging) && b.present && b.percent>=20));
}
inline void random(char (&out)[33]){
  uint8_t bytes[16];esp_fill_random(bytes,sizeof(bytes));
  for(unsigned i=0;i<16;++i){out[i*2]=hexDigits[bytes[i]>>4];out[i*2+1]=hexDigits[bytes[i]&15];}
  out[32]=0;
}
inline bool load(Policy &out){
  Preferences prefs;
  if(!prefs.begin("mica",true))return false;
  if(!prefs.isKey("archive"))return true;
  return prefs.getBytesLength("archive")==sizeof(out) &&
    prefs.getBytes("archive",&out,sizeof(out))==sizeof(out);
}
inline bool save(const Policy &next){
  Preferences prefs;
  if(!prefs.begin("mica",false) || prefs.putBytes("archive",&next,sizeof(next))!=sizeof(next))return false;
  Policy read;
  const bool ok=prefs.getBytes("archive",&read,sizeof(read))==sizeof(read) && !memcmp(&read,&next,sizeof(read));
  Casa::wipe(&read,sizeof(read));
  return ok;
}
constexpr char receipts[]="/.mica-copies",stage[]="/.mica-copies-new";
inline bool load(Ledger &out){
  if(!LittleFS.exists(receipts))return false;
  auto f=LittleFS.open(receipts,FILE_READ);
  return f && f.size()==sizeof(out) && f.read(reinterpret_cast<uint8_t *>(&out),sizeof(out))==sizeof(out);
}
inline bool save(const Ledger &next){
  // The recorder keeps a 96 KiB filesystem reserve, including room for
  // atomic receipt replacement even when it stopped because space ran out.
  auto f=LittleFS.open(stage,FILE_WRITE);
  if(!f)return false;
  auto *data=reinterpret_cast<const uint8_t *>(&next);
  bool ok=f.write(data,sizeof(next))==sizeof(next);
  f.flush();ok=ok && !f.getWriteError();f.close();
  if(ok){
    auto file=LittleFS.open(stage,FILE_READ);
    ok=file && file.size()==sizeof(next);
    uint8_t part[256];
    for(size_t pos=0;ok && pos<sizeof(next);pos+=sizeof(part)){
      const size_t n=min(sizeof(part),sizeof(next)-pos);
      ok=file.read(part,n)==n && !memcmp(data+pos,part,n);
    }
  }
  if(ok && LittleFS.rename(stage,receipts))return true;
  LittleFS.remove(stage);
  return false;
}
inline void clear(){if(LittleFS.exists(receipts))LittleFS.remove(receipts);if(LittleFS.exists(stage))LittleFS.remove(stage);}
template<class Source>
Issue upload(const Policy &p,const VoiceClip &clip,Source &source,bool (*stop)(),Digest &result){
  if(!Mica::Wireless::join(stop,16500))return Issue::Wifi;
  if(stop())return Issue::Interrupted;
  if(!Mica::validTime(time(nullptr)) && !Mica::ensureClock(6000))return Issue::Clock;
  [[maybe_unused]] TransferBuffers buffers;
  Dav http(p,stop);
  return toDav(p,clip,source,http,result);
}
inline void leave(){Mica::Wireless::leave();}
} // namespace VoiceBackup::Platform
