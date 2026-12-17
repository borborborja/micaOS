#ifdef ARDUINO_ARCH_ESP32
#include "online_update.h"
#include "device.h"
#include "recordings.h"
#include "studio.h"
#include "ota_stream.h"
#include "tls_space.h"
#include <Halo.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <mutex>

namespace Mica::Online {
namespace {
using Guard=std::lock_guard<std::mutex>;
std::mutex state;
View info;
std::atomic<bool> interrupted,commit;
uint8_t offer[Update::headerLength]{};
const esp_partition_t *staged;
uint32_t reviewAt;
bool powered(){
  auto b=halo_battery();
  return b.ok && (b.usb || (b.present && b.percent>=35));
}
bool stopped(){
  return interrupted || closing || locked || otaPending ||
    (recordings_state()!=RecordingState::Idle && recordings_state()!=RecordingState::Unavailable);
}
bool inFlight(Phase phase){return phase==Phase::Checking || phase==Phase::Downloading;}

struct Download {
  esp_http_client_handle_t client=nullptr;
  uint32_t started=millis();
  bool full,plain=true;
  char range[48]{};
  explicit Download(bool download):full(download){}
  ~Download(){if(client)esp_http_client_cleanup(client);}
  Download(const Download &)=delete;
  static esp_err_t event(esp_http_client_event_t *e){
    if(e->event_id==HTTP_EVENT_ON_HEADER && e->header_key && e->header_value){
      auto &d=*static_cast<Download *>(e->user_data);
      if(!strcasecmp(e->header_key,"Content-Range")){
        if(d.range[0] || strlen(e->header_value)>=sizeof(d.range))d.plain=false;
        else strcpy(d.range,e->header_value);
      }
      if(!strcasecmp(e->header_key,"Content-Encoding") && strcasecmp(e->header_value,"identity"))d.plain=false;
    }
    return ESP_OK;
  }
  bool read(uint8_t *into,size_t n){
    while(n && !stopped() && (!full || powered()) && millis()-started<(full?300000u:35000u)){
      const int got=esp_http_client_read(client,reinterpret_cast<char *>(into),n);
      if(got<=0 || size_t(got)>n)return false;
      into+=got;n-=got;
    }
    return n==0 && !stopped();
  }
  Phase get(View &result){
    esp_http_client_config_t options{};
    options.url=Trust::updateUrl;
    options.method=HTTP_METHOD_GET;
    options.crt_bundle_attach=esp_crt_bundle_attach;
    options.timeout_ms=10000;
    options.disable_auto_redirect=true;
    options.buffer_size=2048;
    options.event_handler=event;
    options.user_data=this;
    client=esp_http_client_init(&options);
    if(!client)return Phase::Storage;
    if(esp_http_client_set_header(client,"Accept-Encoding","identity")!=ESP_OK ||
       esp_http_client_set_header(client,"Cache-Control","no-cache")!=ESP_OK ||
       esp_http_client_set_header(client,"Connection","close")!=ESP_OK ||
       (!full && esp_http_client_set_header(client,"Range","bytes=0-131")!=ESP_OK) ||
       stopped() || esp_http_client_open(client,0)!=ESP_OK)return Phase::Unreachable;
    const auto length=esp_http_client_fetch_headers(client);
    const int status=esp_http_client_get_status_code(client);
    if(status==404)return Phase::Missing;
    const bool partial=status==206 && !full;
    if(!partial && status!=200)return Phase::Unreachable;
    if(!plain || esp_http_client_is_chunked_response(client) ||
       (partial?length!=int(sizeof(offer)):
        (length<=int(sizeof(offer)) || length>0x480000+int(sizeof(offer)) || range[0])))return Phase::Invalid;
    // A server without Range support may return 200. Only consume the
    // envelope on a check. No flash write or reboot is possible here.
    uint8_t head[sizeof(offer)];
    if(!read(head,sizeof(head)))return Phase::Unreachable;
    const uint32_t size=Update::little(head+12);
    if(size>0x480000 || !Update::authenticate(head,sizeof(head)+size))return Phase::Invalid;
    if(partial){
      char expected[sizeof(range)];
      snprintf(expected,sizeof(expected),"bytes 0-131/%u",unsigned(size+sizeof(head)));
      if(strcmp(expected,range) || !esp_http_client_is_complete_data_received(client))return Phase::Invalid;
    }else if(length!=int(size+sizeof(head)))return Phase::Invalid;
    result.revision=Update::little(head+52);
    result.bytes=size;
    for(unsigned i=0;i<8;i++)snprintf(result.digest+i*2,3,"%02x",head[i+16]);
    const bool newer=Update::newer(result.revision,Trust::minimum);
    if(!full){
      if(!newer)return Phase::Current;
      memcpy(offer,head,sizeof(head));
      return Phase::Available;
    }
    // Never install content that changed between the user's two taps,
    // even if the second release also has a valid signature.
    if(!newer || memcmp(offer,head,56))return Phase::Changed;
    if(stopped() || !powered())return Phase::Battery;
    const auto *partition=esp_ota_get_next_update_partition(nullptr);
    const auto code=Update::stage(partition,head,
      [&](uint8_t *p,size_t n){return read(p,n);},
      [](unsigned p){Guard guard(state);info.progress=uint8_t(p);});
    if(code==Update::Result::Storage)return Phase::Storage;
    if(code==Update::Result::Corrupt)return Phase::Invalid;
    if(code!=Update::Result::Verified || !esp_http_client_is_complete_data_received(client))
      return powered()?Phase::Unreachable:Phase::Battery;
    staged=partition;
    result.progress=100;
    return Phase::Staged;
  }
};

Phase transfer(bool full,View &result){
  if(!Wireless::join(stopped,16500))return Phase::Wifi;
  if(!validTime(time(nullptr)) && !ensureClock(6500))return Phase::Clock;
  if(stopped())return Phase::Busy;
  [[maybe_unused]] TLS::TransferBuffers buffers;
  Download stream(full);
  return stream.get(result);
}
void worker(void *){
  View result;
  result.phase=transfer(view().phase==Phase::Downloading,result);
  Wireless::leave();
  {
    Guard guard(state);
    if(stopped())result=View{};
    // Keep ownership, with Wi-Fi off, until the user either discards the
    // staged image or decides to boot it. This excludes a concurrent AP OTA.
    if(result.phase==Phase::Staged)reviewAt=millis();
    else {staged=nullptr;release();}
    info=result;
  }
  vTaskDelete(nullptr);
}
void discard(Phase phase){
  if(info.phase==Phase::Staged)release();
  staged=nullptr;info={phase};commit=false;
}
}
View view(){Guard guard(state);return info;}
void request(bool download){
  Guard guard(state);
  if(inFlight(info.phase) || info.phase==Phase::Staged || info.phase==Phase::Restarting)return;
  if(download && info.phase!=Phase::Available)return;
  interrupted=false;
  if(stopped() || Studio::busy()){info={Phase::Busy};return;}
  if(download && !powered()){info={Phase::Battery};return;}
  if(!network().ssid[0]){info={Phase::Wifi};return;}
  if(!acquire(Radio::Update)){info={Phase::Busy};return;}
  if(!download)info={};
  info.phase=download?Phase::Downloading:Phase::Checking;
  if(xTaskCreatePinnedToCore(worker,"mica_update",14336,nullptr,1,nullptr,0)!=pdPASS){
    info={Phase::Storage};release();
  }
}
void cancel(){
  Guard guard(state);
  if(info.phase==Phase::Restarting)return;
  if(inFlight(info.phase)){interrupted=true;return;}
  discard(Phase::Idle);
}
void restart(){
  Guard guard(state);
  if(info.phase==Phase::Staged && millis()-reviewAt>=600 && !stopped())commit=true;
}
void poll(){
  if(radio!=Radio::Update)return;
  bool reboot=false;
  {
    Guard guard(state);
    if(info.phase!=Phase::Staged)return;
    if(stopped() || millis()-reviewAt>90000){discard(Phase::Idle);return;}
    if(!commit.exchange(false))return;
    if(!powered()){discard(Phase::Battery);return;}
    if(!staged || Studio::busy() || !Studio::flush() || !flush() || stopped() ||
       esp_ota_set_boot_partition(staged)!=ESP_OK){discard(Phase::Storage);return;}
    info.phase=Phase::Restarting;reboot=true;
  }
  if(reboot){delay(500);ESP.restart();}
}
} // namespace Mica::Online
#endif
