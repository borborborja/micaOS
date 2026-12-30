#ifdef ARDUINO_ARCH_ESP32
#include "catalogue.h"
#include "studio_store.h"
#include "tls_space.h"
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <mbedtls/sha256.h>
#include <mutex>

namespace Mica::Catalogue {
namespace {
using Guard=std::lock_guard<std::mutex>;
using Studio::Files::Buffer;
std::mutex state;
View info;
Review review;
std::atomic<bool> interrupted;
struct Job {
  Source target;
  Item item;
  bool add,install;
  unsigned petSlot;
};
Job job;
Buffer package;
struct Dispose { void operator()(Index *p)const{free(p);} };
using Catalog=std::unique_ptr<Index,Dispose>;
Catalog latest;

bool transferring(Phase p){return p==Phase::Fetching || p==Phase::Downloading;}
bool pending(Phase p){
  return transferring(p) || p==Phase::Prepared || p==Phase::Review || p==Phase::Adding || p==Phase::Removing || p==Phase::Saving;
}
bool stopped(){
  return interrupted || closing || locked || otaPending || recordings_state()!=RecordingState::Idle;
}

// Only the main loop writes this list. It never contains packages,
// passwords or the built-in address. Failed writes leave the previous list in place.
constexpr char path[]="/.catalogue",temp[]="/.catalogue-new";
Sources sources{};
bool loaded;
bool valid(const Sources &list){
  if(list.count>maxSources)return false;
  for(unsigned i=0;i<list.count;++i){
    const auto &s=list.saved[i];
    if(!memchr(s.url,0,sizeof(s.url)) || !memchr(s.name,0,sizeof(s.name)) ||
        !address(s.url) || !words(s.name,maxName) || list.find(s.url)!=int(i))return false;
  }
  return true;
}
bool load(){
  if(loaded)return true;
  if(!Studio::Files::lock())return false;
  bool touched=LittleFS.exists(temp) && LittleFS.remove(temp);
  Sources next{};
  bool validFile=!LittleFS.exists(path);
  if(!validFile){
    auto f=LittleFS.open(path,FILE_READ);
    uint8_t h[8];
    if(f && f.size()==sizeof(h)+sizeof(Sources) && f.read(h,sizeof(h))==sizeof(h) &&
       !memcmp(h,"MR01",4) && f.read(reinterpret_cast<uint8_t *>(&next),sizeof(next))==sizeof(next) &&
       Studio::Files::read32(h+4)==Studio::checksum(&next,sizeof(next)) && valid(next))validFile=true;
  }
  Studio::Files::unlock(touched);
  Guard guard(state);
  if(validFile){loaded=true;sources=next;}
  return loaded;
}
bool save(const Sources &next){
  if(!Studio::Files::lock())return false;
  uint8_t h[8]={'M','R','0','1'};
  const auto *p=reinterpret_cast<const uint8_t *>(&next);
  Studio::Files::write32(h+4,Studio::checksum(p,sizeof(next)));
  auto f=LittleFS.open(temp,FILE_WRITE);
  bool ok=f && f.write(h,sizeof(h))==sizeof(h) && f.write(p,sizeof(next))==sizeof(next);
  if(f){
    f.flush();
    ok=ok&&!f.getWriteError();
    f.close();
  }
  if(ok){
    auto test=LittleFS.open(temp,FILE_READ);
    uint8_t part[128];
    ok=test && test.size()==sizeof(h)+sizeof(next) && test.read(part,sizeof(h))==sizeof(h) &&
        !memcmp(h,part,sizeof(h));
    for(unsigned i=0;ok && i<sizeof(next);i+=sizeof(part)){
      const size_t n=min(sizeof(part),sizeof(next)-i);
      ok=test.read(part,n)==n && !memcmp(part,p+i,n);
    }
  }
  ok=ok && !locked && !closing && LittleFS.rename(temp,path);
  if(!ok)LittleFS.remove(temp);
  Studio::Files::unlock(true);
  if(ok){Guard guard(state);sources=next;}
  return ok;
}
const char *modify(const Source &entry,bool erase,bool commit){
  if(closing || locked || otaPending || recordings_state()!=RecordingState::Idle)return "!busy";
  if(!words(entry.name,maxName) || !address(entry.url))return "!format";
  if(!load())return "!storage";
  Sources next=sources;
  if(const char *error=next.change(entry,erase))return error;
  return commit && !save(next)?"!storage":nullptr;
}

struct Download {
  esp_http_client_handle_t client=nullptr;
  uint32_t started=millis();
  bool plain=true;
  Download()=default;
  Download(const Download &)=delete;
  ~Download(){if(client)esp_http_client_cleanup(client);}
  static esp_err_t event(esp_http_client_event_t *e){
    if(e->event_id==HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
        (!strcasecmp(e->header_key,"Content-Range") ||
         (!strcasecmp(e->header_key,"Content-Encoding") && strcasecmp(e->header_value,"identity"))))
      static_cast<Download *>(e->user_data)->plain=false;
    return ESP_OK;
  }
  Phase get(const char *url,Buffer &body,size_t &used){
    esp_http_client_config_t options{};
    options.url=url;
    options.method=HTTP_METHOD_GET;
    options.crt_bundle_attach=esp_crt_bundle_attach;
    options.timeout_ms=8000;
    options.disable_auto_redirect=true;
    options.buffer_size=2048;
    options.event_handler=event;
    options.user_data=this;
    client=esp_http_client_init(&options);
    if(!client)return Phase::Storage;
    if(esp_http_client_set_header(client,"Accept-Encoding","identity")!=ESP_OK ||
       esp_http_client_set_header(client,"Cache-Control","no-cache")!=ESP_OK ||
       esp_http_client_set_header(client,"Connection","close")!=ESP_OK ||
       stopped() || esp_http_client_open(client,0)!=ESP_OK)return Phase::Unreachable;
    const auto length=esp_http_client_fetch_headers(client);
    if(esp_http_client_get_status_code(client)!=200)return Phase::Unreachable;
    const bool chunked=esp_http_client_is_chunked_response(client);
    const size_t limit=job.install?job.item.bytes:maxIndex;
    if(!plain || (!chunked && (length<=0 || size_t(length)>limit ||
        (job.install && size_t(length)!=limit))))return Phase::Invalid;
    // One sentinel byte detects overflow even if a chunked stream has no length.
    body=Studio::Files::allocate(limit+1);
    if(!body)return Phase::Storage;
    used=0;
    while(used<=limit && !stopped() && millis()-started<45000u){
      if(!chunked && used==size_t(length))break;
      size_t want=min(size_t(2048),limit+1-used);
      if(!chunked)want=min(want,size_t(length)-used);
      const int got=esp_http_client_read(client,reinterpret_cast<char *>(body.get()+used),int(want));
      if(got<0 || size_t(got)>want)return Phase::Unreachable;
      if(!got)break;
      used+=unsigned(got);
      if(used>limit)return Phase::Invalid;
      if(job.install){
        Guard guard(state);
        info.percent=uint8_t(100*used/limit);
      }
      if(chunked && size_t(got)<want && esp_http_client_is_complete_data_received(client))break;
    }
    if(!used || stopped() || !esp_http_client_is_complete_data_received(client) ||
       (!chunked && used!=size_t(length)))return Phase::Unreachable;
    return Phase::Ready;
  }
};
Phase transfer(Buffer &body,Catalog &list){
  if(!Wireless::join(stopped,16500))return Phase::Wifi;
  if(!validTime(time(nullptr)) && !ensureClock(6500))return Phase::Clock;
  if(stopped())return Phase::Cancelled;
  char url[maxUrl+80];
  if(job.install){
    if(!resource(job.target.url,job.item,url))return Phase::Invalid;
  }else strcpy(url,job.target.url);
  size_t used=0;
  {
    [[maybe_unused]] TLS::TransferBuffers buffers;
    Download stream;
    const auto result=stream.get(url,body,used);
    if(result!=Phase::Ready)return result;
  }
  if(job.install){
    uint8_t sha[32];
    if(used!=job.item.bytes || Studio::checksum(body.get(),used)!=job.item.crc ||
        mbedtls_sha256(body.get(),used,sha,0))return Phase::Changed;
    constexpr char hex[]="0123456789abcdef";
    for(unsigned j=0;j<sizeof(sha);j++)
      if(job.item.digest[2*j]!=hex[sha[j]>>4] || job.item.digest[2*j+1]!=hex[sha[j]&15])return Phase::Changed;
    return Phase::Prepared;
  }
  void *area=ps_malloc(sizeof(Index));
  if(!area)return Phase::Storage;
  list.reset(new(area) Index{});
  if(!parse(reinterpret_cast<char *>(body.get()),used,*list))return Phase::Invalid;
  return job.add?Phase::Adding:Phase::Ready;
}
void work(){
  Buffer body;
  Catalog list;
  const auto phase=transfer(body,list);
  Wireless::leave();
  Guard guard(state);
  if(stopped())info={Phase::Cancelled};
  else {
    if(phase==Phase::Prepared)package=std::move(body);
    if(phase==Phase::Ready)latest=std::move(list);
    if(phase==Phase::Adding)strcpy(job.target.name,list->name);
    info={phase,100};
  }
  release();
}
void worker(void *){
  work();
  vTaskDelete(nullptr);
}
} // namespace

View view(){Guard guard(state);return info;}
bool running(){return pending(view().phase);}
unsigned sourceCount(){Guard guard(state);return sources.count+1;}
bool readSource(unsigned n,Source &out){
  Guard guard(state);
  if(n>sources.count)return false;
  out=n?sources.saved[n-1]:builtin;
  return true;
}
const char *registerSource(const Source &entry,bool commit){
  if(running())return "!busy";
  return modify(entry,false,commit);
}
void removeSource(const Source &entry){
  Guard guard(state);
  if(pending(info.phase))return;
  job.target=entry;
  info={Phase::Removing};
}
void request(const Source &entry,bool add,const Item *item,unsigned petSlot){
  Guard guard(state);
  if(pending(info.phase))return;
  interrupted=false;
  latest.reset();
  if(stopped() || Studio::busy()){info={Phase::Busy};return;}
  if(!address(entry.url) || (add && item)){info={Phase::Invalid};return;}
  if(add){
    if(!loaded){info={Phase::Storage};return;}
    if(sources.find(entry.url)!=-1){info={Phase::Duplicate};return;}
    if(sources.count==maxSources){info={Phase::Full};return;}
  }
  if(!network().ssid[0]){info={Phase::Wifi};return;}
  if(!acquire(Radio::Catalogue)){info={Phase::Busy};return;}
  job={entry,item?*item:Item{},add,item!=nullptr,petSlot};
  info={item?Phase::Downloading:Phase::Fetching};
  if(xTaskCreatePinnedToCore(worker,"mica_catalogue",14336,nullptr,1,nullptr,0)!=pdPASS){
    info={Phase::Storage};release();
  }
}
bool copyIndex(Index &out){
  Guard guard(state);
  if(info.phase!=Phase::Ready || !latest)return false;
  out=*latest;
  latest.reset();info={};
  return true;
}
void manage(unsigned slot,uint32_t crc,bool select){
  Guard guard(state);
  if(pending(info.phase))return;
  info={review.manage(slot,crc,select)};
}
void cancel(){
  Guard guard(state);
  if(transferring(info.phase)){interrupted=true;return;}
  if(info.phase==Phase::Saving)return;
  if(info.phase==Phase::Review)Studio::cancel(Studio::Link::Catalogue);
  package.reset();latest.reset();info={};
}
void poll(){
  static uint32_t attempt;
  if(!loaded && (!attempt || millis()-attempt>=5000) && recordings_state()==RecordingState::Idle){
    attempt=millis()|1;
    load();
  }
  bool erase=false;
  {
    Guard guard(state);
    const auto phase=info.phase;
    if(!pending(phase) || transferring(phase))return;
    if(locked || closing || otaPending){
      Studio::cancel(Studio::Link::Catalogue);
      package.reset();info={Phase::Cancelled};return;
    }
    // A validated package is handed off atomically with respect to leaving
    // the screen. The Studio parser and flash commits run on the next ticks.
    if(phase==Phase::Prepared){
      info={Studio::submit(job.item,package.get(),job.item.bytes,review.start(),job.petSlot)?Phase::Review:Phase::Busy};
      package.reset();
      return;
    }
    if(phase==Phase::Review){info={review.poll()};return;}
    erase=phase==Phase::Removing;
    info={Phase::Saving};
  }
  // Release the UI mutex during flash I/O. Saving cannot be cancelled.
  const auto result=problem(modify(job.target,erase,true));
  Guard guard(state);
  info={result};
}
} // namespace Mica::Catalogue
#endif
