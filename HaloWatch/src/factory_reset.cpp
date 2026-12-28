#include "factory_reset.h"
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <esp_app_desc.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_flash_partitions.h>
#include <nvs_flash.h>

namespace Mica::Factory {
namespace {
constexpr size_t sector=4096, chunk=65536;
constexpr size_t total=0x700000+0xfe0000+0x10000+0x5000;
static_assert(sizeof(esp_ota_select_entry_t)==32 && offsetof(esp_ota_select_entry_t,seq_label)==4);
const esp_partition_t *media,*notes,*crashes,*nvs,*selectors;

const esp_partition_t *data(const char *label,esp_partition_subtype_t type,uint32_t at,uint32_t size){
  const auto *p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,type,label);
  return p && p->address==at && p->size==size && !p->encrypted && !p->readonly ? p:nullptr;
}
bool layout(){
  if(ESP.getFlashChipSize()!=0x2000000)return false;
  nvs=data("nvs",ESP_PARTITION_SUBTYPE_DATA_NVS,0x9000,0x5000);
  selectors=data("otadata",ESP_PARTITION_SUBTYPE_DATA_OTA,0xe000,0x2000);
  media=data("ffat",ESP_PARTITION_SUBTYPE_DATA_FAT,0x910000,0x700000);
  notes=data("recordings",ESP_PARTITION_SUBTYPE_DATA_SPIFFS,0x1010000,0xfe0000);
  crashes=data("coredump",ESP_PARTITION_SUBTYPE_DATA_COREDUMP,0x1ff0000,0x10000);
  for(int i=0;i<2;++i){
    auto type=esp_partition_subtype_t(ESP_PARTITION_SUBTYPE_APP_OTA_0+i);
    auto *app=esp_partition_find_first(ESP_PARTITION_TYPE_APP,type,i?"app1":"app0");
    if(!app || app->size!=0x480000 || app->address!=(i?0x490000:0x10000))return false;
  }
  return nvs && selectors && media && notes && crashes;
}
bool stable(){
  const auto *app=esp_ota_get_running_partition();
  const auto *boot=esp_ota_get_boot_partition();
  esp_ota_img_states_t state;
  return app && boot && app->address==boot->address &&
    esp_ota_get_state_partition(app,&state)==ESP_OK &&
    (state==ESP_OTA_IMG_VALID || state==ESP_OTA_IMG_UNDEFINED);
}
bool readJournal(Journal &item){
  return esp_partition_read(media,0,&item,sizeof(item))==ESP_OK && item.valid();
}
enum class Block { Blank, Used, Error };
Block scan(const esp_partition_t *p,size_t offset,size_t size){
  uint32_t buf[512];
  for(size_t i=0;i<size;i+=sizeof(buf)){
    if(esp_partition_read(p,offset+i,buf,sizeof(buf))!=ESP_OK)return Block::Error;
    for(auto word:buf)if(word!=UINT32_MAX)return Block::Used;
  }
  return Block::Blank;
}
bool clear(const esp_partition_t *p,size_t start,size_t end,size_t &done,void (*progress)(unsigned)){
  for(size_t offset=start;offset<end;){
    const size_t n=min(chunk-offset%chunk,end-offset);
    const auto state=scan(p,offset,n);
    if(state==Block::Error)return false;
    if(state==Block::Used && (esp_partition_erase_range(p,offset,n)!=ESP_OK ||
                             scan(p,offset,n)!=Block::Blank))return false;
    offset+=n;done+=n;
    progress(unsigned(done*100/total));
    delay(1);
  }
  return true;
}
}

Boot inspect(uint8_t &language){
  if(!layout())return Boot::Normal;
  Journal entry;
  if(readJournal(entry)){language=entry.language;return Boot::Resume;}
  const auto *app=esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  if(!app || esp_ota_get_state_partition(app,&state)!=ESP_OK || state!=ESP_OTA_IMG_PENDING_VERIFY)
    return Boot::Normal;
  const auto *image=esp_app_get_description();
  for(unsigned i=0;i<2;i++){
    esp_ota_select_entry_t r{};
    if(esp_partition_read(selectors,i*sector,&r,sizeof(r))==ESP_OK &&
       r.ota_state==ESP_OTA_IMG_PENDING_VERIFY &&
       app->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_0+((r.ota_seq-1)&1) &&
       requested(r.seq_label,r.ota_seq,image->app_elf_sha256))return Boot::Verify;
  }
  return Boot::Normal;
}

bool commit(uint8_t language){
  if(language>=4 || !layout() || !stable())return false;
  Journal marker,check;
  marker.language=language;marker.inverse=uint8_t(~language);
  return esp_partition_erase_range(media,0,sector)==ESP_OK &&
    esp_partition_write(media,0,&marker,sizeof(marker))==ESP_OK &&
    readJournal(check) && check.language==language;
}

// Called only on a separate recovery boot, before Preferences, recordings,
// BLE or Wi-Fi start. Never erase a mounted filesystem or a live NVS handle.
bool erase(void (*progress)(unsigned)){
  Journal item;
  if(!layout() || !stable() || !readJournal(item))return false;
  const auto result=nvs_flash_deinit();
  if(result!=ESP_OK && result!=ESP_ERR_NVS_NOT_INITIALIZED)return false;
  size_t done=0;
  return clear(notes,0,notes->size,done,progress) &&
    clear(media,sector,media->size,done,progress) &&
    clear(crashes,0,crashes->size,done,progress) &&
    clear(nvs,0,nvs->size,done,progress) &&
    clear(media,0,sector,done,progress) && done==total;
}
void restart(){ESP.restart();}
}
#endif
