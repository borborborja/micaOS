#pragma once
#include "ota.h"
#include <esp_ota_ops.h>

namespace Mica::Update {
// The AP and the device's HTTPS client share the exact same flash path.
// The caller supplies the next slot and an already authenticated header.
// A successful write never selects a boot target.
enum class Result { Verified, Interrupted, Corrupt, Storage };
template<class Read,class Progress>
Result stage(const esp_partition_t *partition,const uint8_t *header,Read read,Progress progress) {
  const size_t size=little(header+12);
  if(!partition || partition==esp_ota_get_running_partition() || !size || size>partition->size)
    return Result::Storage;
  esp_ota_handle_t handle;
  if(esp_ota_begin(partition,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK)return Result::Storage;
  uint8_t buf[2048],digest[32];
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  auto result=mbedtls_sha256_starts(&sha,0)==0?Result::Verified:Result::Storage;
  for(size_t pos=0;result==Result::Verified && pos<size;){
    const size_t n=size-pos>sizeof(buf)?sizeof(buf):size-pos;
    if(!read(buf,n)){result=Result::Interrupted;break;}
    if(esp_ota_write(handle,buf,n)!=ESP_OK || mbedtls_sha256_update(&sha,buf,n)!=0){
      result=Result::Storage;break;
    }
    pos+=n;
    progress(unsigned(pos*100/size));
  }
  if(result==Result::Verified &&
     (mbedtls_sha256_finish(&sha,digest)!=0 || memcmp(header+16,digest,32)))result=Result::Corrupt;
  mbedtls_sha256_free(&sha);
  if(result!=Result::Verified)esp_ota_abort(handle);
  else if(esp_ota_end(handle)!=ESP_OK)result=Result::Corrupt;
  return result;
}
} // namespace Mica::Update
