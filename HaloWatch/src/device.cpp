#include "device.h"
#include "text_wire.h"
#include "panel_radio.h"
#include "wifi_station.h"
#include "phone.h"
#include "studio_usb.h"
#include "portable.h"
#include "catalogue.h"
#include "screen_sleep.h"
#include "agenda_alert.h"
#include "reminders.h"
#include "wake.h"
#include "openclaw_link.h"
#include "recordings.h"
#include "../localization.h"
#include <Arduino.h>
#include <Halo.h>
#include <WiFi.h>
#include <Preferences.h>
#include <mutex>
#include <cJSON.h>
#include <esp_crt_bundle.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>
#include <mbedtls/sha256.h>
#include <esp_sntp.h>
#include <mbedtls/base64.h>

// Defer the Arduino core's automatic OTA acceptance until the frame loop has run.
extern "C" bool verifyRollbackLater() { return true; }

namespace Mica {
std::atomic<Radio> radio{Radio::Off};
std::atomic<bool> closing;
std::atomic<Sync> sync{Sync::Waiting};
std::atomic<bool> locked, needsSync, otaPending, storageError;
std::atomic<uint32_t> frames;
namespace {
portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
Options prefs;
Traits character;
Wireless::Table known;
Wireless::View wireless;
Forecast forecast;
Card *feed[2];
Diary::Store diary;
unsigned counts[2];
constexpr int capacity = cardCapacity;
std::atomic<uint32_t> dirty, lastSync, lastNetworkEdit;
std::atomic<bool> cancelSync;
std::atomic<uint8_t> failures;
Connections::Policy route;
std::atomic<bool> stationDone;
bool stationJoined;
uint32_t stationChecked;
void finishSync(bool success) {
  failures = success ? 0 : (failures<7 ? failures+1 : 7);
  lastSync = millis() | 1;
  release();
}
uint32_t poweredAt;
bool displayOK;
std::atomic<bool> motionOK;
String upload;
uint32_t uploadTime;
Preferences store;
std::mutex preferenceWrite;

template<class T> T get(const T &obj) {
  portENTER_CRITICAL(&guard);
  T copy = obj;
  portEXIT_CRITICAL(&guard);
  return copy;
}
template<class T> void put(T &obj, const T &value) {
  portENTER_CRITICAL(&guard);
  obj = value;
  portEXIT_CRITICAL(&guard);
}
bool savePrefs() {
  std::lock_guard<std::mutex> hold(preferenceWrite);
  const Options o = options();
  const Traits t = traits();
  const bool ok = store.putBytes("prefs5", &o, sizeof(o)) == sizeof(o) &&
                  store.putBytes("traits", &t, sizeof(t)) == sizeof(t);
  storageError = !ok;
  return ok;
}
void applyZone(uint8_t idx) {
  setenv("TZ", zones[idx], 1);
  tzset();
}
void stopSntp() {
  if (esp_sntp_enabled()) esp_sntp_stop();
}

struct Body { char data[4096]; size_t len; };
esp_err_t response(esp_http_client_event_t *event) {
  if (event->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
  auto *b = static_cast<Body *>(event->user_data);
  if (event->data_len < 0 || b->len + event->data_len >= sizeof(b->data)) return ESP_FAIL;
  memcpy(b->data + b->len, event->data, event->data_len);
  b->len += event->data_len;
  return ESP_OK;
}
bool fetchWeather(const Options &o) {
  char url[300];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&hourly=temperature_2m,weather_code&forecast_hours=4&timeformat=unixtime",
           o.latE4 / 10000., o.lonE4 / 10000.);
  auto *body = static_cast<Body *>(ps_calloc(1, sizeof(Body)));
  if (!body) return false;
  esp_http_client_config_t config{};
  config.url = url;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.timeout_ms = 6000;
  config.disable_auto_redirect = true;
  config.event_handler = response;
  config.user_data = body;
  esp_http_client_handle_t client = esp_http_client_init(&config);
  bool ok = client && esp_http_client_perform(client) == ESP_OK && esp_http_client_get_status_code(client) == 200;
  if (client) esp_http_client_cleanup(client);
  cJSON *json = ok ? cJSON_ParseWithLength(body->data, body->len) : nullptr;
  free(body);
  const cJSON *hourly = cJSON_GetObjectItemCaseSensitive(json,"hourly");
  Forecast data;
  data.updated = time(nullptr);
  for (int i=0;i<4;i++) {
    auto field = [&](const char *key) { return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(hourly, key), i); };
    const auto *stamp = field("time"), *temp = field("temperature_2m"), *code = field("weather_code");
    if (!cJSON_IsNumber(stamp) || !cJSON_IsNumber(temp) || !cJSON_IsNumber(code) ||
        temp->valuedouble < -100 || temp->valuedouble > 80 || code->valueint < 0 || code->valueint > 99 ||
        fabs(stamp->valuedouble - data.updated - i*3600.) > 4000) {
      ok = false;
      break;
    }
    data.times[i] = stamp->valuedouble;
    data.temperature[i] = lround(temp->valuedouble);
    data.icon[i] = weatherIcon(code->valueint);
  }
  cJSON_Delete(json);
  if (ok) publishWeather(data);
  return ok;
}
void syncTask(void *) {
  const bool automatic=Connections::working;
  sync = Sync::Joining;
  const bool joined=Wireless::join([]{return cancelSync.load();},16500);
  if(automatic && joined)Connections::associated=true;
  if (!joined) sync = Sync::WifiFailed;
  else if (!cancelSync) {
    sync = Sync::Clock;
    if (!ensureClock(6500)) sync = Sync::NoTime;
    else {
      auto o = options();
      sync = Sync::Forecast;
      sync = !cancelSync && o.useWeather && !fetchWeather(o) ? Sync::WeatherFailed : Sync::Ready;
    }
  }
  stopSntp();
  if(automatic){
    // Keep an associated STA even if time or the forecast is unavailable.
    // The loop owns the lease until this worker has finished with the driver.
    stationJoined=joined && Wireless::Station::online() && Wireless::read().state==Wireless::Link::Connected;
    if(!stationJoined || closing)Wireless::leave();
    stationDone=true;
  }else{
    Wireless::leave();
    finishSync(sync==Sync::Ready && !cancelSync);
  }
  vTaskDelete(nullptr);
}

bool intField(cJSON *json, const char *key, long low, long high, long &val) {
  const cJSON *f = cJSON_GetObjectItemCaseSensitive(json,key);
  if (!f) return true;
  if (!cJSON_IsNumber(f) || f->valuedouble < low || f->valuedouble > high || trunc(f->valuedouble)!=f->valuedouble)
    return false;
  val = long(f->valuedouble);
  return true;
}
bool strField(cJSON *json, const char *key, char *dest, size_t n) {
  auto *f = cJSON_GetObjectItemCaseSensitive(json,key);
  if (!f) return true;
  if (!cJSON_IsString(f) || strlen(f->valuestring) >= n) return false;
  if(!cleanText(reinterpret_cast<const uint8_t *>(f->valuestring),strlen(f->valuestring)))return false;
  memset(dest,0,n);
  strlcpy(dest, f->valuestring, n);
  return true;
}

Studio::Usb::Packet webPacket;
void clearUpload() {
  if(upload.length())Casa::wipe(&upload[0],upload.length());
  upload.clear();
  uploadTime=0;
}
static void usbStudio(const char *arg,bool contentOnly) {
  using namespace Studio::Usb;
  if(!strcmp(arg,"wv")){
    Serial.println(halo_serial_capacity()>=4*277?"MICA WEB 4":"MICA WEB 1");
    return;
  }
  if(!strcmp(arg,"w") || !strcmp(arg,"w!")) {
    webPacket.reset();
    if(arg[1]=='!')Studio::cancel(Studio::Link::Usb);
    Serial.println("MICA WEB 1");
    return;
  }
  if(!strcmp(arg,"w?")) {
    char reply[Studio::replySize]{};
    if(Studio::response(Studio::Link::Usb,reply))Serial.printf("MICA WEB %s\n",reply);
    else Serial.println("MICA WEB -");
    return;
  }
  uint8_t part[36]{};
  size_t decoded=0;
  auto result=Result::Invalid;
  if(arg[1]>='0' && arg[1]<='4' && (arg[2]=='+' || arg[2]=='=') &&
     strlen(arg+3)<=48 && !mbedtls_base64_decode(part,sizeof(part),&decoded,
        reinterpret_cast<const uint8_t *>(arg+3),strlen(arg+3)))
    result=webPacket.append(unsigned(arg[1]-'0'),arg[2]=='=',part,decoded,contentOnly);
  Casa::wipe(part,sizeof(part));
  if(result==Result::More)return;
  if(result==Result::Received)Serial.println("MICA WEB OK");
  else {webPacket.reset();Serial.println("MICA ERR web");}
}

void usb(const char *arg) {
  if(arg[0]=='b' && arg[1]>='0' && arg[1]<='9'){
    Portable::console(arg+1);
    return;
  }
  if (!strcmp(arg,"status")) {
    const auto b = halo_battery();
    const auto inputs = halo_inputs();
    const auto *partition=esp_ota_get_running_partition();
    const auto rec=recordings_state();
    const uint32_t dma=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
    // Keep this one line anonymous, numeric and below the 512 byte USB client limit.
    halo_serial_binary(true);
    Serial.printf("MICA %s %s clock=%d wifi=%d ai=%d lock=%d battery=%d notes=%u heap=%u psram=%u frames=%lu ota=%d nvs=%d"
                  " flash=%u ram=%u minheap=%u dma=%u te=%u touch=%d taps=%u pmu=%d usb=%d mv=%u mic=%d spk=%d"
                  " imu=%d moves=%u rec=%u error=%u seconds=%u slot=%d uptime=%u reset=%d radio=%u\n",
      version, displayOK ? "ready" : "recovery", validTime(time(nullptr)), network().ssid[0]!=0, WatchClaw::paired(),
      int(locked.load()), b.ok && b.present ? int(b.percent) : -1, recordings_count(), ESP.getFreeHeap(), ESP.getFreePsram(),
      (unsigned long)frames.load(), int(otaPending.load()), !storageError.load(),
      ESP.getFlashChipSize(), ESP.getPsramSize(), ESP.getMinFreeHeap(), unsigned(dma), unsigned(halo_panel_pulses()),
      inputs.touch, unsigned(inputs.touches), b.ok, b.usb, unsigned(b.mv), inputs.microphone, inputs.speaker,
      motionOK.load(), unsigned(halo_motion_count()), unsigned(rec), unsigned(recordings_error()),
      unsigned(recordings_available(true)),partition ? int(partition->subtype)-ESP_PARTITION_SUBTYPE_APP_OTA_0 : -1,
      unsigned(millis()/1000), int(esp_reset_reason()),unsigned(radio.load()));
    halo_serial_binary(false);
    return;
  }
  const auto current=radio.load();
  // An idle Pocket link normally owns the radio for the entire session.
  // Allow the catalogue over a data cable without disconnecting the phone.
  // Keep the normal radio exclusion for configuration and other USB commands.
  const bool alongside=current==Radio::Phone && *arg=='w';
  if (locked || closing || (current!=Radio::Off && current!=Radio::Sync && !alongside)) {
    clearUpload();webPacket.reset();Studio::cancel(Studio::Link::Usb);
    Serial.println("MICA ERR locked or busy");
    return;
  }
  if (*arg=='w') {
    const auto phone=alongside?Phone::snapshot():Phone::Snapshot{};
    if(recordings_state()!=RecordingState::Idle || otaPending || !displayOK || Portable::busy() ||
       phone.streaming || phone.speaking || phone.answering || phone.transferring) {
      webPacket.reset();Studio::cancel(Studio::Link::Usb);
      Serial.println("MICA ERR busy");return;
    }
    clearUpload();
    halo_serial_binary(true);
    usbStudio(arg,alongside);
    halo_serial_binary(false);
    return;
  }
  if (!strcmp(arg,"image")) {
    char digest[65]={};
    halo_serial_binary(true);
    if (recordings_state()!=RecordingState::Idle || otaPending) Serial.println("MICA ERR busy");
    else if (!runningDigest(digest)) Serial.println("MICA ERR image");
    else Serial.printf("MICA IMAGE %s\n",digest);
    halo_serial_binary(false);
    return;
  }
  if (!strcmp(arg,"begin")) {
    clearUpload();webPacket.reset();
    uploadTime = millis() | 1;
    Serial.println("MICA READY");
    return;
  }
  if (!uploadTime || due(millis(),uploadTime+30000)) return;
  if (*arg=='+') {
    if (upload.length()+strlen(arg+1)>5500 || !upload.concat(arg+1)) {
      clearUpload();
      Serial.println("MICA ERR length");
    } else Serial.printf("MICA CHUNK %u\n",unsigned(upload.length()));
    return;
  }
  if (strcmp(arg,"end")) return;
  uploadTime = 0;
  auto *raw = static_cast<unsigned char *>(ps_calloc(1,4097));
  size_t len = 0;
  const bool ok = raw && !mbedtls_base64_decode(raw,4096,&len,(const uint8_t *)upload.c_str(),upload.length()) &&
      readConfig(reinterpret_cast<const char *>(raw),len);
  clearUpload();
  if(raw)Casa::wipe(raw,4097);
  free(raw);
  Serial.println(ok ? "MICA SAVED" : "MICA ERR config");
}
}

// Hash exactly the signed installer payload, including ESP-IDF's checksum.
// Keep the flash-cache pauses short while the renderer is active.
bool runningDigest(char (&hex)[65]) {
  const auto *app=esp_ota_get_running_partition();
  uint8_t bytes[32];
  if (!app) return false;
  const esp_partition_pos_t location={app->address,app->size};
  esp_image_metadata_t meta={};
  if (esp_image_get_metadata(&location,&meta)!=ESP_OK || !meta.image.hash_appended ||
      meta.image_len<64 || meta.image_len>app->size) return false;
  const size_t block=4096;
  auto *data=(uint8_t*)heap_caps_malloc(block,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if (!data) return false;
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  bool ok=mbedtls_sha256_starts(&sha,0)==0;
  for (size_t offset=0;ok && offset<meta.image_len;offset+=block) {
    const auto count=min(block,size_t(meta.image_len-offset));
    ok=esp_partition_read(app,offset,data,count)==ESP_OK && mbedtls_sha256_update(&sha,data,count)==0;
    if ((offset&0x7fff)==0) delay(1);
  }
  ok=ok && mbedtls_sha256_finish(&sha,bytes)==0;
  mbedtls_sha256_free(&sha);
  free(data);
  if (!ok) return false;
  static const char digits[]="0123456789abcdef";
  for (size_t i=0;i<sizeof(bytes);++i) {
    hex[2*i]=digits[bytes[i]>>4];
    hex[2*i+1]=digits[bytes[i]&15];
  }
  hex[64]=0;
  return true;
}

Options options() { return get(prefs); }
Traits traits() { return get(character); }
Wifi network() {
  portENTER_CRITICAL(&guard);
  Wifi row=known.count && known.enabled?known.rows[0]:Wifi{};
  portEXIT_CRITICAL(&guard);
  return row;
}
Wireless::View Wireless::read() {return get(wireless);}
Forecast weather() { return get(forecast); }
int batteryPercent() {
  const auto b=halo_battery();
  return b.ok && b.present && b.percent>=0 && b.percent<=100 ? int(b.percent):-1;
}
void publishWeather(const Forecast &data) { put(forecast,data); }
void change(const Options &value) {
  if (!value.valid()) return;
  std::lock_guard<std::mutex> hold(preferenceWrite);
  put(prefs,value);
  dirty = millis() | 1;
}
bool setHome(const HomeOrder &order,unsigned face) {
  if(locked || closing || otaPending || face>9 || !order.valid() || order.find(char('0'+face))<0)return false;
  std::lock_guard<std::mutex> hold(preferenceWrite);
  auto next=options();
  next.home=order;
  next.face=uint8_t(face);
  if(!next.valid() || store.putBytes("prefs5",&next,sizeof(next))!=sizeof(next))return false;
  put(prefs,next);
  return true;
}
bool setDaily(unsigned minutes,bool enabled) {
  if (minutes>=1440 || locked || closing)return false;
  std::lock_guard<std::mutex> hold(preferenceWrite);
  auto next=options();
  next.daily=enabled;
  next.alarm=minutes;
  if (!next.valid() || store.putBytes("prefs5",&next,sizeof(next))!=sizeof(next))return false;
  put(prefs,next);
  return true;
}
void publishTraits(const Traits &value) {
  put(character,value);
  dirty = millis() | 1;
}
namespace Wireless {
namespace {
struct Draft {
  Table table;
  ~Draft(){wipe(&table,sizeof(table));}
};
bool persist(Table &next) {
  if(closing || !next.good())return false;
  if(next.same(known))return true;
  next.advance();
  if(store.putBytes("wifi",&next,sizeof(next))!=sizeof(next))return false;
  auto current=next.view();
  if(radio==Radio::Sync || radio==Radio::Test || Connections::working)cancelSync=true;
  portENTER_CRITICAL(&guard);
  if(Connections::associated && !Connections::working)next.retain(current,known,wireless);
  known=next;
  wireless=current;
  portEXIT_CRITICAL(&guard);
  failures=0;
  sync=Sync::Waiting;
  lastNetworkEdit=millis();
  needsSync=next.count && next.enabled;
  return true;
}
void mark(uint32_t version,Link state,uint8_t index=0){
  portENTER_CRITICAL(&guard);
  if(wireless.revision==version){
    wireless.state=state;
    if(index)wireless.last=index;
  }
  portEXIT_CRITICAL(&guard);
}
}
const char *update(const uint8_t *raw,size_t size,View &result,bool apply){
  if(locked || closing || otaPending)return "!busy";
  std::lock_guard<std::mutex> hold(preferenceWrite);
  Draft next;
  if(auto error=decode(raw,size,known,next.table))return error;
  if(apply && (locked || !persist(next.table)))return "!storage";
  result=next.table.view();
  return nullptr;
}
bool legacy(const Wifi &row,bool apply){
  std::lock_guard<std::mutex> hold(preferenceWrite);
  Draft next{known};
  return next.table.prefer(row) && (!apply || persist(next.table));
}

// The caller owns the radio and always calls leave(), also after errors.
bool join(bool (*stop)(),unsigned timeout,const char *only){
  Draft snapshot{get(known)};
  const auto &list=snapshot.table;
  if(!list.enabled || !list.count || (only && strcmp(list.rows[0].ssid,only)))return false;
  const auto version=list.revision;
  const auto cancelled=[&](){return stop() || closing || version!=read().revision;};
  Station driver;
  // Transfer ownership only for this exact revision and SSID. In particular
  // Casa without TLS must never use a fallback network, even if it is live.
  if(Connections::associated){
    const auto v=read();
    if(v.state==Link::Connected && v.last && v.last<=list.count && (!only || v.last==1) &&
       driver.phase(list.rows[v.last-1])==Phase::Ready && !cancelled()){
      if(!Connections::working)Connections::associated=false;
      return true;
    }
    leave();
  }
  mark(version,Link::Trying);
  const unsigned position=associate(list,driver,cancelled,timeout,only);
  if(!position || cancelled()){
    mark(version,cancelled()?Link::Idle:Link::Failed);
    return false;
  }
  mark(version,Link::Connected,uint8_t(position));
  return true;
}
void leave(){
  // Also stop the driver if the STA had already lost association.
  Connections::associated=false;
  Station::off();
  portENTER_CRITICAL(&guard);
  if(wireless.state==Link::Connected)wireless.state=Link::Tried;
  portEXIT_CRITICAL(&guard);
}
}
bool setNetwork(const Wifi &value) {return Wireless::legacy(value,true);}

namespace PanelRadio {
namespace {
List results;
int resultCount=0;
void scanTask(void *){
  if(Connections::associated)Wireless::leave();
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  List list;
  const bool ok=WiFi.mode(WIFI_STA) && listen(list);
  WiFi.mode(WIFI_OFF);
  portENTER_CRITICAL(&guard);
  if(resultCount==-1 && !locked && !closing){
    results=list;
    resultCount=ok?int(list.count):-2;
  }
  portEXIT_CRITICAL(&guard);
  release();
  vTaskDelete(nullptr);
}
}
bool startScan(){
  if(locked || otaPending || !acquire(Radio::Scan))return false;
  put(resultCount,-1);
  if(xTaskCreatePinnedToCore(scanTask,"mica_scan",6144,nullptr,2,nullptr,0)==pdPASS)return true;
  put(resultCount,-2);
  release();
  return false;
}
int scanCount(){return get(resultCount);}
List::Row row(unsigned i){return i<List::limit && !locked?get(results.rows[i]):List::Row{};}
void clearScan(){
  portENTER_CRITICAL(&guard);
  resultCount=0;
  results=List{};
  portEXIT_CRITICAL(&guard);
}
bool probe(){
  if(locked || otaPending || !network().ssid[0] || !acquire(Radio::Test))return false;
  cancelSync=false;
  needsSync=false;
  sync=Sync::Joining;
  if(xTaskCreatePinnedToCore(syncTask,"mica_test",10240,nullptr,2,nullptr,0)==pdPASS)return true;
  sync=Sync::WifiFailed;
  finishSync(false);
  return false;
}
}
bool acquire(Radio purpose) {
  if (closing || Portable::busy()) return false;
  auto off = Radio::Off;
  if (!radio.compare_exchange_strong(off,purpose)) {
    if (off == Radio::Sync) cancelSync = true;
    return false;
  }
  // The AP and ESP-NOW both change radio mode from loop(), never in a frame.
  if((purpose==Radio::Portal || purpose==Radio::Nearby) && Connections::associated)Wireless::leave();
  return true;
}
void release() { radio = Radio::Off; }
bool setClock(time_t when) {
  if (!validTime(when)) return false;
  const timeval tv{when,0};
  return settimeofday(&tv,nullptr)==0;
}
bool setLocalClock(const LocalClock &clock) {
  if (locked || clock.zone<0 || clock.zone>=timezoneCount) return false;
  auto o=options();
  if (clock.zone!=o.zone) applyZone(clock.zone);
  if (!setClock(clock.epoch())) {
    if (clock.zone!=o.zone) applyZone(o.zone);
    return false;
  }
  if (clock.zone!=o.zone) {
    o.zone=clock.zone;
    change(o);
  }
  return true;
}
bool ensureClock(unsigned timeoutMs) {
  stopSntp();
  esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
  esp_sntp_setservername(0,"pool.ntp.org");
  esp_sntp_setservername(1,"time.cloudflare.com");
  sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
  esp_sntp_init();
  const uint32_t started = millis();
  while (millis()-started < timeoutMs && !((radio==Radio::Sync || Connections::working) && cancelSync) &&
         sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) delay(60);
  stopSntp();
  return validTime(time(nullptr));
}

static cJSON *parseConfig(const char *body,size_t length) {
  if (!configShape(body,length))return nullptr;
  const char *end=nullptr;
  auto *json=cJSON_ParseWithLengthOpts(body,length,&end,false);
  while (json && end<body+length && (*end==' ' || *end=='\t' || *end=='\n' || *end=='\r'))++end;
  if(json && (end!=body+length || !cJSON_IsObject(json))){cJSON_Delete(json);return nullptr;}
  return json;
}

static void clearConfig(cJSON *object) {
  for(auto *item=object?object->child:nullptr;item;item=item->next){
    if(cJSON_IsString(item))Casa::wipe(item->valuestring,strlen(item->valuestring));
    if(cJSON_IsObject(item))for(auto *part=item->child;part;part=part->next)
      if(cJSON_IsString(part))Casa::wipe(part->valuestring,strlen(part->valuestring));
  }
  cJSON_Delete(object);
}

bool readConfig(const char *body,size_t length) {
  auto *json=parseConfig(body,length);
  const bool ok=json && applyConfig(json);
  clearConfig(json);
  return ok;
}

// Keep the panel's extra controls separate from the generic USB/Studio
// profile. Changing priority never opens pairing or changes the screen lock.
bool readPanelConfig(const char *body,size_t length) {
  auto *json=parseConfig(body,length);
  long raise=0,cover=0,order=0;
  const bool ok=json && intField(json,"raise",0,1,raise) && intField(json,"cover",0,1,cover) &&
      intField(json,"order",0,2,order) && applyConfig(json);
  if(ok){
    if(cJSON_HasObjectItem(json,"raise"))Screen::raiseToWake=raise!=0;
    if(cJSON_HasObjectItem(json,"cover"))Screen::coverToSleep=cover!=0;
    if(cJSON_HasObjectItem(json,"order"))Connections::order=Connections::decode(uint8_t(order));
  }
  clearConfig(json);
  return ok;
}

// Only the authenticated GATT characteristic can enter this Studio path.
// Device info contains only a Wi-Fi flag. Names are a separate operation
// behind wrist consent. Neither response exposes keys or locations.
static bool phoneReady() {
  return radio==Radio::Phone && !locked && !closing && !otaPending && displayOK && !storageError;
}
static bool phoneStatus(char *line,size_t cap) {
  static char digest[65]{};
  if(!phoneReady() || (!digest[0] && !runningDigest(digest)))return false;
  const int n=snprintf(line,cap,"I|1|%s|%d|%d|%d|%d|%s",version,network().ssid[0]!=0,
                       WatchClaw::paired(),validTime(time(nullptr)),batteryPercent(),digest);
  return n>0 && size_t(n)<cap;
}
// A profile is additive. Destructive edits require the Wi-Fi manager's
// separate compare-and-swap command and explicit confirmation.
static bool profileNetworks(cJSON *json,bool apply,Wireless::View &result){
  const auto *item=cJSON_GetObjectItemCaseSensitive(json,"networks");
  if(!cJSON_IsString(item) || cJSON_HasObjectItem(json,"ssid") || cJSON_HasObjectItem(json,"password"))return false;
  const char *s=item->valuestring;
  const size_t n=strlen(s);
  if(n<2*Wireless::header || n>2*Wireless::maximum || n%2 || strspn(s,"0123456789abcdef")!=n)return false;
  uint8_t bytes[Wireless::maximum];
  auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
  for(unsigned i=0;i<n/2;i++)bytes[i]=uint8_t(digit(s[2*i])*16+digit(s[2*i+1]));
  const bool ok=bytes[2]==(radio==Radio::Portal?0:1) && !Wireless::update(bytes,n/2,result,apply);
  Wireless::wipe(bytes,sizeof(bytes));
  return ok;
}
static bool reviewPhoneProfile(const char *body,size_t length,Studio::Ticket &ticket) {
  if(!phoneReady())return false;
  auto *json=parseConfig(body,length);
  if(!json)return false;
  // Derive the consent labels from the payload, never from a client label.
  const auto review=[&](){
    for(auto *item=json->child;item;item=item->next){
      const char *key=item->string;
      if(!key || cJSON_GetObjectItemCaseSensitive(json,key)!=item)return false;
      if(!strcmp(key,"networks")){
        Wireless::View next;
        if(!profileNetworks(json,false,next))return false;
        ticket.parts|=Studio::Network;
        ticket.entities=next.count;
      }else if(!strcmp(key,"ssid") || !strcmp(key,"password")){
        ticket.parts|=Studio::Network;
      }else if(!strcmp(key,"bridge")){
        if(!cJSON_IsObject(item) || !strField(item,"host",ticket.host,sizeof(ticket.host)) ||
           !ticket.host[0] || strspn(ticket.host,"0123456789.")!=strlen(ticket.host) || strlen(ticket.host)>15)
          return false;
        long port=0;
        if(!intField(item,"port",1,65535,port) || !port)return false;
        ticket.port=uint16_t(port);
        ticket.parts|=Studio::Assistant;
      }else{
        static const char *fields[]={"name","city","lang","zone","lat","lon","weather","face","pages",
          "color","pixel","brightness","idle","dark","shortcut","volume","dnd","aod","speech",
          "daily","alarm","alarmSound","lightTone","lightLevel","economy","swipes","triple","hold","doubleApp","tripleApp","holdApp"};
        bool known=false;
        for(auto *field:fields)if(!strcmp(field,key)){known=true;break;}
        if(!known || !(cJSON_IsNumber(item) || cJSON_IsString(item)))return false;
        ticket.parts|=Studio::Preferences;
      }
    }
    if((ticket.parts&Studio::Network) && !ticket.entities) {
      auto *ssid=cJSON_GetObjectItemCaseSensitive(json,"ssid"),*pw=cJSON_GetObjectItemCaseSensitive(json,"password");
      if(!cJSON_IsString(ssid) || !ssid->valuestring[0] || !cJSON_IsString(pw))return false;
    }
    return ticket.parts!=0;
  };
  const bool ok=review();
  clearConfig(json);
  return ok;
}

bool applyConfig(cJSON *json) {
  if (!cJSON_IsObject(json) || locked) return false;
  Options next = options();
  Wifi credentials = network();
  long lang = long(watch_language());
  int level = brightness;
  int sound = Wake::shared.sound();
  auto number = [&](const char *key, long minv, long maxv, auto &dst) {
    long v = dst;
    if (!intField(json,key,minv,maxv,v)) return false;
    dst = v;
    return true;
  };
  if (!strField(json,"name",next.name,sizeof(next.name)) || !strField(json,"city",next.city,sizeof(next.city))
      || !strField(json,"ssid",credentials.ssid,sizeof(credentials.ssid))
      || !strField(json,"password",credentials.password,sizeof(credentials.password))
      || !number("lang",0,int(WatchLanguage::Count)-1,lang) || !number("zone",0,timezoneCount-1,next.zone)
      || !number("lat",-900000,900000,next.latE4) || !number("lon",-1800000,1800000,next.lonE4)
      || !number("weather",0,1,next.useWeather) || !number("face",0,9,next.face) || !number("color",0,4,next.color)
      || !number("pixel",0,1,next.pixel) || !number("brightness",0,brightnessSteps,level)
      || !number("idle",0,4,next.idle) || !number("dark",0,4,next.dark) || !number("shortcut",0,Buttons::App,next.shortcut)
      || !number("triple",0,Buttons::App,next.triple) || !number("hold",0,Buttons::App,next.hold)
      || !number("volume",0,100,next.volume) || !number("dnd",0,1,next.dnd) || !number("aod",0,1,next.aod)
      || !number("speech",0,3,next.speech) || !number("swipes",0,SwipeCount-1,next.swipes)
      || !number("daily",0,1,next.daily) || !number("alarm",0,1439,next.alarm)
      || !number("lightTone",0,2,next.lightTone) || !number("lightLevel",1,3,next.lightLevel)
      || !number("alarmSound",0,3,sound) || !number("economy",0,1,next.economy)) return false;
  static const char *const keys[]={"doubleApp","tripleApp","holdApp"};
  for(unsigned i=0;i<3;i++) {
    if (next.action(i)!=Buttons::App) memset(next.targets[i],0,sizeof(next.targets[i]));
    if (!strField(json,keys[i],next.targets[i],sizeof(next.targets[i]))) return false;
  }
  if(cJSON_HasObjectItem(json,"pages")){
    if(!strField(json,"pages",next.home.pages,sizeof(next.home.pages)) || !next.home.valid())return false;
    const auto mask=Studio::faceMask();
    for(char c:next.home.pages){
      if(!c)break;
      if(!Studio::widgetAvailable(c))return false;
      if(HomeOrder::clock(c) && !(mask&(1u<<(c-'0'))))return false;
    }
    if(next.home.custom() && next.home.find(char('0'+next.face))<0){
      if(cJSON_HasObjectItem(json,"face"))return false;
      next.face=next.home.firstClock();
    }
  }
  if(!next.valid() || !Studio::useFace(next,next.face))return false;
  auto *when = cJSON_GetObjectItemCaseSensitive(json,"utc");
  if (when && (!cJSON_IsNumber(when) || when->valuedouble<1704067200. || when->valuedouble>=4102444800.)) return false;
  auto *link = cJSON_GetObjectItemCaseSensitive(json,"bridge");
  const auto previous = network();
  const bool changed = strcmp(previous.ssid,credentials.ssid) || strcmp(previous.password,credentials.password);
  if (changed && (!cJSON_HasObjectItem(json,"ssid") || !cJSON_HasObjectItem(json,"password") ||
                  (!credentials.ssid[0] && credentials.password[0]))) return false;
  Wireless::View saved;
  const bool multiple=cJSON_HasObjectItem(json,"networks");
  if((multiple && !profileNetworks(json,false,saved)) || (changed && !Wireless::legacy(credentials,false)))return false;
  if (link && !WatchClaw::configure(link)) return false;
  if (multiple && !profileNetworks(json,true,saved))return false;
  if (changed && !setNetwork(credentials)) return false;
  if (when && !setClock(time_t(when->valuedouble))) return false;
  if(cJSON_HasObjectItem(json,"alarmSound") && sound!=Wake::shared.sound() && !Wake::shared.tune(uint8_t(sound)))return false;
  const Options old = options();
  if (old.latE4 != next.latE4 || old.lonE4 != next.lonE4 || old.useWeather != next.useWeather)
    publishWeather({});
  change(next);
  applyZone(next.zone);
  brightness=level;
  watch_set_language(WatchLanguage(lang));
  if (multiple || changed || next.useWeather || !validTime(time(nullptr))) needsSync = network().ssid[0] != 0;
  return savePrefs();
}

#include "portable_settings.h"

static void insertCard(const Card &value,bool agenda,uint32_t received) {
  static uint32_t serial=0;
  auto &n = counts[agenda];
  if (n < capacity) n++;
  if (!agenda) memmove(feed[0]+1,feed[0],(n-1)*sizeof(Card));
  auto &c = feed[agenda][agenda ? n-1 : 0];
  c = value;
  c.received = received;
  if (!++serial) ++serial;
  c.serial=serial;
  if(agenda)++diary.revision;
  c.action[sizeof(c.action)-1]=0;
  c.title[sizeof(c.title)-1] = c.body[sizeof(c.body)-1] = 0;
}
void pushCard(const Card &value,bool agenda) {
  const auto stamp=millis();
  portENTER_CRITICAL(&guard);
  if(feed[agenda] && !locked && (agenda || !prefs.dnd)) insertCard(value,agenda,stamp);
  portEXIT_CRITICAL(&guard);
}
Diary::Info Diary::info(){
  portENTER_CRITICAL(&guard);
  const auto status=locked?Info{}:diary.info(counts[1]);
  portEXIT_CRITICAL(&guard);
  return status;
}
Diary::Event Diary::read(unsigned i,uint32_t revision){
  Event value;
  portENTER_CRITICAL(&guard);
  if(!locked && diary.revision==revision){
    if(diary.book && diary.book->span.from){
      if(i<diary.book->span.count)value=diary.book->events[i];
    }else if(i<counts[1])value=diaryCard(feed[1][i]);
  }
  portEXIT_CRITICAL(&guard);
  return value;
}
bool replaceAgenda(const Card *list,unsigned count,Diary::Book **batch) {
  if (!feed[1] || !list || count>cardCapacity) return false;
  portENTER_CRITICAL(&guard);
  const bool ok=!locked;
  if (ok) {
    diary.publish(batch);
    AgendaAlert::replace(feed[1],counts[1],list,count);
    counts[0]=AgendaAlert::trim(feed[0],counts[0],feed[1],counts[1],0);
  }
  portEXIT_CRITICAL(&guard);
  return ok;
}
void removeAppleCard(uint32_t uid) {
  portENTER_CRITICAL(&guard);
  auto &n=counts[0];
  for (unsigned i=0;i<n;i++) if (feed[0][i].apple && feed[0][i].uid==uid) {
    --n;
    memmove(feed[0]+i,feed[0]+i+1,(n-i)*sizeof(Card));
    feed[0][n]={};
    break;
  }
  portEXIT_CRITICAL(&guard);
}
void removeAndroidCard(uint32_t uid){
  portENTER_CRITICAL(&guard);
  trimAndroid(feed[0],counts[0],uid);
  portEXIT_CRITICAL(&guard);
}
void withdrawCall(uint32_t nonce) {
  if (!nonce) return;
  portENTER_CRITICAL(&guard);
  auto &n=counts[0];
  for (unsigned i=n;i>0;--i) if (feed[0][i-1].call==nonce) {
    memmove(feed[0]+i-1,feed[0]+i,(n-i)*sizeof(Card));
    feed[0][--n]={};
  }
  portEXIT_CRITICAL(&guard);
}
bool dismissAlert(uint32_t serial) {
  const auto now=millis();
  portENTER_CRITICAL(&guard);
  bool ok=removeAlert(feed[0],counts[0],serial,now);
  portEXIT_CRITICAL(&guard);
  return ok;
}
void clearCards(bool agenda) {
  portENTER_CRITICAL(&guard);
  counts[agenda] = 0;
  if(agenda)diary.publish(nullptr);
  if (agenda) counts[0]=AgendaAlert::trim(feed[0],counts[0],nullptr,0,0);
  if (feed[agenda]) memset(feed[agenda],0,capacity*sizeof(Card));
  portEXIT_CRITICAL(&guard);
}
Card card(unsigned index,bool agenda) {
  portENTER_CRITICAL(&guard);
  auto value = index < counts[agenda] ? feed[agenda][index] : Card{};
  portEXIT_CRITICAL(&guard);
  if (value.call && millis()-value.received>=60000) value.call=0;
  return value;
}
unsigned cardCount(bool agenda) { return get(counts[agenda]); }

bool Wake::save(const Wake::Memory &value) {
  const bool ok=store.putBytes("wake",&value,sizeof(value))==sizeof(value);
  if(!ok)storageError=true;
  return ok;
}
bool storeReminder(unsigned slot,const Reminder &item) {
  if (slot>=Reminders::capacity) return false;
  char key[]="bell0";
  key[4]=char('0'+slot);
  const bool ok=item.utc?store.putBytes(key,&item,sizeof(item))==sizeof(item):store.remove(key);
  if (!ok) storageError=true;
  return ok;
}
void begin() {
  Studio::bindProfile({phoneStatus,reviewPhoneProfile,[](const char *body,size_t length){
    return phoneReady() && readConfig(body,length);
  }});
  storageError = !store.begin("mica",false);
  // Keep the old record available to an OTA rollback.
  const auto readPrefs=[](const char *key,size_t size,uint32_t schema) {
    prefs={};
    return store.getBytesLength(key)==size && store.getBytes(key,&prefs,size)==size &&
        prefs.schema==schema && (schema==5 ? prefs.valid() : migratePrefs(prefs));
  };
  if(!readPrefs("prefs5",sizeof(prefs),5) && !readPrefs("prefs4",prefsV4,4) && !readPrefs("prefs3",prefsV3,3) &&
      !readPrefs("prefs2",prefsV3,2) &&
      !readPrefs("prefs",legacyPrefs,1))prefs={};
  // Use one atomic NVS blob. Replacing the legacy key avoids restoring a
  // forgotten network if an older image is ever booted again.
  const auto bytes=store.getBytesLength("wifi");
  if(bytes==sizeof(Wifi)){
    Wifi old;
    if(store.getBytes("wifi",&old,sizeof(old))==sizeof(old) && Wireless::valid(old))known.prefer(old);
    Wireless::wipe(&old,sizeof(old));
  } else if(bytes==Wireless::legacySize){
    if(store.getBytes("wifi",&known,bytes)!=bytes || !known.migrate())known={};
  } else if(bytes==sizeof(known)){
    if(store.getBytes("wifi",&known,sizeof(known))!=sizeof(known) || !known.good())known={};
  }
  wireless=known.view();
  if (store.getBytesLength("traits")==sizeof(character)) store.getBytes("traits",&character,sizeof(character));
  if (!character.seed) { character.seed = esp_random() | 1; dirty = millis() | 1; }
  Wake::Memory wake;
  if(store.getBytesLength("wake")==sizeof(wake) && store.getBytes("wake",&wake,sizeof(wake))==sizeof(wake))
    Wake::shared.restore(wake);
  for (unsigned i=0;i<Reminders::capacity;++i) {
    char key[]="bell0";
    key[4]=char('0'+i);
    Reminder item;
    if (store.getBytesLength(key)==sizeof(item) && store.getBytes(key,&item,sizeof(item))==sizeof(item))
      reminders.restore(i,item);
  }
  for (auto &list : feed) list = static_cast<Card *>(ps_calloc(capacity,sizeof(Card)));
  applyZone(prefs.zone);
  halo_command("mica",usb);
  needsSync = wireless.enabled && wireless.count;
  esp_ota_img_states_t state;
  otaPending = esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK &&
               state==ESP_OTA_IMG_PENDING_VERIFY;
}

void motionProbe(bool ready) { motionOK=ready; }
void booted(bool displayStarted) { displayOK = displayStarted; poweredAt = millis(); }

bool flush() { return !dirty || savePrefs(); }
void diagnostics(char *line,size_t capacity) {
  const auto *partition=esp_ota_get_running_partition();
  snprintf(line,capacity,"%s · %u MB / %u MB",partition ? partition->label : "-",
           unsigned(ESP.getFlashChipSize()>>20),unsigned(ESP.getPsramSize()>>20));
}
namespace {
// Called only by loop(), before Phone::poll(). The ESP32-S3 can keep the
// bonded BLE link (or advertising) alongside a Wi-Fi station. All other
// radio users remain exclusive. They take over an idle station in join().
bool manageStation(uint32_t now,bool ready){
  using namespace Connections;
  const auto b=halo_battery();
  dock.sample(b.ok,b.usb,b.present,b.percent);
  const auto choice=dock.station(order.load());
  if(choice==Order::Manual && !associated && !working){
    if(route.previous!=Order::Manual)route={};
    return false;
  }
  const auto mobile=Phone::mobile();
  const auto view=Wireless::read();
  const bool enabled=view.enabled && view.count;
  const bool preferPhone=choice==Order::Bluetooth && mobile==Mobile::Linked;
  if(working){
    if(closing || otaPending || wifiPending || !enabled || preferPhone ||
       choice==Order::Manual || (radio==Radio::Phone && mobile==Mobile::Off))cancelSync=true;
    if(!stationDone)return true;
    if(stationJoined)route.joined();
    else if(!cancelSync)route.failed(now);
    if(!cancelSync){
      failures=sync==Sync::Ready?0:(failures<7?failures+1:7);
      lastSync=now|1;
    }else if(sync==Sync::Joining || sync==Sync::Clock || sync==Sync::Forecast)sync=Sync::Waiting;
    working=false;
    if(radio==Radio::Sync)release();
    // Let a waiting portal, USB command or foreground Wi-Fi request run
    // before retrying an interrupted association.
    if(cancelSync && !closing)return true;
  }
  const auto slot=radio.load();
  if(slot!=Radio::Off && slot!=Radio::Phone)return true;
  // Phone ownership changes only in this loop. Reserve an otherwise empty
  // slot before touching the driver, including when a foreground app races us.
  const auto reserve=[&](){return slot==Radio::Phone || acquire(Radio::Sync);};
  if(associated && (closing || !enabled || preferPhone || choice==Order::Manual ||
      view.state!=Wireless::Link::Connected || now-stationChecked>=1000)){
    if(slot==Radio::Off){
      auto empty=Radio::Off;
      if(!radio.compare_exchange_strong(empty,Radio::Sync))return true;
    }
    stationChecked=now;
    if(closing || !enabled || preferPhone || choice==Order::Manual ||
       view.state!=Wireless::Link::Connected || !Wireless::Station::online())Wireless::leave();
    if(slot==Radio::Off)release();
  }
  if(!ready || closing || wifiPending || otaPending ||
     (slot==Radio::Phone && mobile==Mobile::Off) || (slot==Radio::Off && mobile!=Mobile::Off))return true;
  const auto p=Phone::snapshot();
  const bool busy=p.streaming || p.transferring || p.speaking || p.answering || p.access ||
                  Studio::busy() || recordings_state()==RecordingState::Recording;
  const auto action=route.update(now,choice,mobile,view.revision,enabled,associated,busy);
  if(busy || (action!=Action::Keep && action!=Action::Join))return true;
  if(action==Action::Keep && !needsSync){
    const auto o=options();
    if(!lastSync || !due(now,lastSync+syncDelay(o.useWeather,o.economy,failures.load())))return true;
  }
  if(!reserve())return true;
  cancelSync=false;
  needsSync=false;
  stationDone=false;
  working=true;
  if(xTaskCreatePinnedToCore(syncTask,"mica_route",10240,nullptr,2,nullptr,0)!=pdPASS){
    working=false;
    sync=Sync::WifiFailed;
    if(!associated)route.failed(now);
    lastSync=now|1;
    if(slot==Radio::Off)release();
  }
  return true;
}
}
void poll() {
  const auto now = millis();
  const auto age = now-poweredAt;
  static uint32_t checkedAgenda;
  if (now-checkedAgenda>=1000u) {
    checkedAgenda=now;
    const auto utc=time(nullptr);
    Card pending;
    portENTER_CRITICAL(&guard);
    AgendaAlert::advance(diary,feed[1],counts[1],utc);
    counts[0]=AgendaAlert::trim(feed[0],counts[0],feed[1],counts[1],utc);
    if(!locked && !prefs.dnd && feed[0] && radio==Radio::Phone &&
        (!counts[0] || AgendaAlert::mayInterrupt(feed[0][0],now)) &&
        AgendaAlert::next(pending,feed[1],counts[1],utc))
      insertCard(pending,false,now);
    portEXIT_CRITICAL(&guard);
  }
  if (otaPending && age>=6000) {
    if (!displayOK || frames<30 || !psramFound() || ESP.getPsramSize()<0x780000 || storageError ||
        ESP.getFlashChipSize()!=0x2000000 || !halo_battery().ok || !halo_inputs().touch ||
        halo_panel_pulses()<3 || recordings_error()==RecordingError::Memory) {
      if (age>12000) esp_ota_mark_app_invalid_rollback_and_reboot();
    } else if (esp_ota_mark_app_valid_cancel_rollback()==ESP_OK) otaPending = false;
  }
  auto stamp = dirty.load();
  if (stamp && due(now,stamp+1200) && dirty.compare_exchange_strong(stamp,0)) {
    if (!savePrefs()) dirty = (now+30000) | 1;
  }
  if (uploadTime && (locked || due(now,uploadTime+30000)))clearUpload();
  webPacket.expire(locked || closing || (radio!=Radio::Off && radio!=Radio::Sync && radio!=Radio::Phone));
  portalPoll();
  if(closing || (wifiPending && radio!=Radio::Test))cancelSync=true;
  const bool ready=displayOK && !otaPending && age>=2000 && now-lastNetworkEdit.load()>=450;
  if(manageStation(now,ready))return;
  if (closing || wifiPending)return;
  if (!ready || radio!=Radio::Off || !network().ssid[0] ||
      recordings_state()==RecordingState::Recording) return;
  const auto opts = options();
  const uint32_t interval = syncDelay(opts.useWeather,opts.economy,failures.load());
  if ((needsSync || (lastSync && due(now,lastSync+interval))) && acquire(Radio::Sync)) {
    cancelSync = false;
    needsSync = false;
    if (xTaskCreatePinnedToCore(syncTask,"mica_sync",10240,nullptr,2,nullptr,0)!=pdPASS) {
      sync = Sync::WifiFailed;
      finishSync(false);
    }
  }
}
}
