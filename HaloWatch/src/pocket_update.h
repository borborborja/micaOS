#pragma once
#include "portable_wire.h"
#include "ota.h"
#include "device.h"
#include "studio.h"
#include "recordings.h"
#include <Halo.h>
#include <esp_ota_ops.h>
#ifdef MICA_POCKET_CHANNEL
#include <pocket_beta.h>
#endif

namespace Mica::Portable {
// The running slot, boot selector, bootloader, partition table and user data
// remain untouched until a verified image has a second local consent.
static_assert(proofBytes==Update::headerLength);
struct Upgrade {
  const esp_partition_t *target=nullptr;
  esp_ota_handle_t handle{};
  mbedtls_sha256_context sha{};
  uint8_t expected[32]{};
  bool writing=false,verified=false;
  uint32_t restartAt=0;

  static bool powered(){
    const auto b=halo_battery();
    return b.ok && (b.usb || (b.present && b.percent>=35));
  }
  static Code ready(){
    if(!powered())return Power;
    if(locked || closing || otaPending)return Locked;
    const auto r=radio.load();
    if((r!=Radio::Off && r!=Radio::Phone && r!=Radio::Sync) ||
       (recordings_state()!=RecordingState::Idle && recordings_state()!=RecordingState::Unavailable))return Busy;
    return Ok;
  }
  static unsigned version(uint8_t *out){
    put(out,Trust::minimum);
#ifdef MICA_POCKET_CHANNEL
    put(out+4,PocketBeta::version);
#else
    put(out+4,0);
#endif
    out[8]=powered()?1:0;
    return 9;
  }
  Code offer(const uint8_t *p,Request &request){
    const auto bytes=get(p+12),rev=get(p+52);
    if(bytes<256 || bytes>0x480000)return Image;
#ifdef MICA_POCKET_CHANNEL
    if(!memcmp(p,"MPKT-S3-175C",12)){
      if(!Update::verifySignature(p,PocketBeta::publicKey))return Signature;
      if(rev!=Trust::minimum || get(p+48)<=PocketBeta::version)return Current;
      request.beta=get(p+48);
    }else
#endif
    {
      if(!Update::authenticate(p,proofBytes+bytes))return Signature;
      if(!Update::newer(rev,Trust::minimum))return Current;
    }
    const auto status=ready();
    if(status!=Ok)return status;
    target=esp_ota_get_next_update_partition(nullptr);
    if(!target || target==esp_ota_get_running_partition() || bytes>target->size)return Space;
    request.revision=rev;
    memcpy(expected,p+16,sizeof(expected));
    // Show the same eight SHA-256 digits the owner can check in Pocket.
    request.digest=uint32_t(p[16])<<24|uint32_t(p[17])<<16|uint32_t(p[18])<<8|uint32_t(p[19]);
    return Ok;
  }
  Code append(const uint8_t *data,unsigned n){
    if(!target || verified)return Invalid;
    const auto status=ready();
    if(status!=Ok)return status;
    if(!writing){
      if(esp_ota_begin(target,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK)return Storage;
      writing=true;
      mbedtls_sha256_init(&sha);
      if(mbedtls_sha256_starts(&sha,0))return Storage;
    }
    if(esp_ota_write(handle,data,n)!=ESP_OK || mbedtls_sha256_update(&sha,data,n))return Storage;
    return Ok;
  }
  Code finish(){
    if(!writing)return Invalid;
    uint8_t actual[32];
    if(mbedtls_sha256_finish(&sha,actual) || memcmp(actual,expected,sizeof(expected)))return Image;
    writing=false;
    mbedtls_sha256_free(&sha);
    if(esp_ota_end(handle)!=ESP_OK)return Image;
    verified=true;
    return Ok;
  }
  Code commit(){
    if(!verified || !target || restartAt)return Invalid;
    const auto status=ready();
    if(status!=Ok)return status;
    if(Studio::busy() || !Studio::flush() || !Mica::flush() || ready()!=Ok ||
       esp_ota_set_boot_partition(target)!=ESP_OK)return Storage;
    restartAt=(millis()+1100u)|1u;
    return Ok;
  }
  void close(){
    if(writing){esp_ota_abort(handle);mbedtls_sha256_free(&sha);}
    writing=verified=false;target=nullptr;
  }
};
} // namespace Mica::Portable
