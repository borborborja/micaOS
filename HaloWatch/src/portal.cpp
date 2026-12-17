#include "device.h"
#include "wake.h"
#include "screen_code.h"
#include "ota.h"
#include "recordings.h"
#include "studio.h"
#include "note_format.h"
#include "openclaw_link.h"
#include "../localization.h"
#include <Halo.h>
#include "panel_radio.h"
#include <Arduino.h>
#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <cJSON.h>
#include <mica_portal.h>

namespace Mica {
namespace {
httpd_handle_t server;
portMUX_TYPE infoLock = portMUX_INITIALIZER_UNLOCKED;
PortalInfo info;
std::atomic<bool> wanted;
std::atomic<int> answer;
std::atomic<uint32_t> activity;
const esp_partition_t *staged;
unsigned attempts;
char sessionTag[17];

void publish(const PortalInfo &value) {
  portENTER_CRITICAL(&infoLock);
  info = value;
  portEXIT_CRITICAL(&infoLock);
}

bool allowed() {
  return wanted && !locked && !closing && radio == Radio::Portal;
}

esp_err_t fail(httpd_req_t *req, const char *status, const char *detail) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain; charset=UTF-8");
  httpd_resp_sendstr(req,detail);
  return ESP_FAIL;  // Close the socket, including any unread upload.
}

bool receive(httpd_req_t *r, void *target, size_t count) {
  char *out = static_cast<char *>(target);
  while (count && allowed()) {
    const int n = httpd_req_recv(r, out, count);
    if (n <= 0) return false;
    count -= n;
    out += n;
    activity = millis();
  }
  return count==0;
}

esp_err_t respond(httpd_req_t *r,cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text || !allowed()) {
    free(text);
    return fail(r,"503 Service Unavailable","Panell no disponible");
  }
  httpd_resp_set_type(r,"application/json");
  const auto ret = httpd_resp_sendstr(r,text);
  free(text);
  return ret;
}

esp_err_t networks(httpd_req_t *r) {
  PanelRadio::List list;
  if (!PanelRadio::search(list) || !allowed()) return fail(r,"503 Service Unavailable","No s’han trobat xarxes. Escriu-ne el nom.");
  auto *json=cJSON_CreateArray();
  for(unsigned i=0;i<list.count;++i){
    const auto &item=list.rows[i];
    auto *row=cJSON_CreateObject();
    cJSON_AddStringToObject(row,"ssid",item.ssid);
    cJSON_AddNumberToObject(row,"signal",item.signal);
    cJSON_AddBoolToObject(row,"password",item.password);
    cJSON_AddItemToArray(json,row);
  }
  return respond(r,json);
}

esp_err_t details(httpd_req_t *r) {
  auto *json = cJSON_CreateObject();
  const Options o = options();
  cJSON_AddStringToObject(json,"version",version);
  cJSON_AddStringToObject(json,"session",sessionTag);
  cJSON_AddNumberToObject(json,"brightness",brightness.load());
  cJSON_AddNumberToObject(json,"battery",batteryPercent());
  cJSON_AddBoolToObject(json,"screenPin",Screen::gate.enabled());
  cJSON_AddBoolToObject(json,"storageOK",!storageError.load());
  cJSON_AddBoolToObject(json,"clockOK",validTime(time(nullptr)));
  cJSON_AddNumberToObject(json,"flashBytes",ESP.getFlashChipSize());
  cJSON_AddNumberToObject(json,"psramBytes",ESP.getPsramSize());
  cJSON_AddNumberToObject(json,"freePsram",ESP.getFreePsram());
  cJSON_AddStringToObject(json,"name",o.name);
  cJSON_AddStringToObject(json,"city",o.city);
  const auto saved=Wireless::read();
  cJSON_AddStringToObject(json,"ssid",saved.count?saved.names[0].ssid:"");
  auto *wireless=cJSON_AddObjectToObject(json,"wireless");
  cJSON_AddNumberToObject(wireless,"revision",saved.revision);
  cJSON_AddBoolToObject(wireless,"enabled",saved.enabled);
  cJSON_AddNumberToObject(wireless,"last",saved.last);
  cJSON_AddNumberToObject(wireless,"status",unsigned(saved.state));
  auto *knownNetworks=cJSON_AddArrayToObject(wireless,"rows");
  for(unsigned i=0;i<saved.count;i++){
    auto *entry=cJSON_CreateObject();
    cJSON_AddStringToObject(entry,"ssid",saved.names[i].ssid);
    cJSON_AddBoolToObject(entry,"secured",saved.names[i].secured);
    cJSON_AddItemToArray(knownNetworks,entry);
  }
  cJSON_AddNumberToObject(json,"lang",int(watch_language()));
  cJSON_AddNumberToObject(json,"face",o.face);
  cJSON_AddNumberToObject(json,"color",o.color);
  cJSON_AddNumberToObject(json,"pixel",o.pixel);
  cJSON_AddNumberToObject(json,"zone",o.zone);
  cJSON_AddNumberToObject(json,"idle",o.idle);
  cJSON_AddNumberToObject(json,"dark",o.dark);
  cJSON_AddNumberToObject(json,"shortcut",o.shortcut);
  cJSON_AddNumberToObject(json,"triple",o.triple);
  cJSON_AddNumberToObject(json,"hold",o.hold);
  cJSON_AddNumberToObject(json,"swipes",o.swipes);
  cJSON_AddStringToObject(json,"doubleApp",o.targets[0]);
  cJSON_AddStringToObject(json,"tripleApp",o.targets[1]);
  cJSON_AddStringToObject(json,"holdApp",o.targets[2]);
  Studio::Catalog installed;
  Studio::catalog(installed);
  auto *apps=cJSON_AddArrayToObject(json,"apps");
  for(const auto &item:installed.apps)if(item.bytes){
    auto *row=cJSON_CreateObject();
    cJSON_AddStringToObject(row,"id",item.id);
    cJSON_AddStringToObject(row,"title",item.title);
    cJSON_AddItemToArray(apps,row);
  }
  auto *faces=cJSON_AddArrayToObject(json,"faces");
  for(const auto &item:installed.faces)cJSON_AddItemToArray(faces,cJSON_CreateString(item.bytes?item.title:""));
  cJSON_AddNumberToObject(json,"volume",o.volume);
  cJSON_AddNumberToObject(json,"speech",o.speech);
  cJSON_AddNumberToObject(json,"alarm",o.alarm);
  cJSON_AddNumberToObject(json,"alarmSound",Wake::shared.sound());
  cJSON_AddNumberToObject(json,"lightTone",o.lightTone);
  cJSON_AddNumberToObject(json,"lightLevel",o.lightLevel);
  cJSON_AddNumberToObject(json,"daily",o.daily);
  cJSON_AddNumberToObject(json,"aod",o.aod);
  cJSON_AddNumberToObject(json,"economy",o.economy);
  cJSON_AddNumberToObject(json,"dnd",o.dnd);
  cJSON_AddNumberToObject(json,"weather",o.useWeather);
  cJSON_AddNumberToObject(json,"lat",o.latE4);
  cJSON_AddNumberToObject(json,"lon",o.lonE4);
  cJSON_AddBoolToObject(json,"paired",WatchClaw::paired());
  cJSON_AddNumberToObject(json,"free",recordings_available(true));
  auto *array = cJSON_AddArrayToObject(json,"clips");
  const auto count = recordings_count();
  for (unsigned i=0;i<count;++i) {
    auto c = recordings_clip(i);
    auto *row = cJSON_CreateObject();
    cJSON_AddNumberToObject(row,"id",c.id);
    cJSON_AddNumberToObject(row,"seconds",c.frames/24000.);
    cJSON_AddNumberToObject(row,"kind",c.kind);
    cJSON_AddNumberToObject(row,"utc",c.utc);
    cJSON_AddItemToArray(array,row);
  }
  return respond(r,json);
}

// A .mica file is a signed envelope plus the unmodified app image. A physical tap
// after comparing the displayed digest is required to select the new boot slot.
esp_err_t update(httpd_req_t *r) {
  const auto bat = halo_battery();
  const auto *partition = esp_ota_get_next_update_partition(nullptr);
  if (!bat.ok || (!bat.usb && (!bat.present || bat.percent<35)) || otaPending ||
      (recordings_state()!=RecordingState::Idle && recordings_state()!=RecordingState::Unavailable))
    return fail(r,"409 Conflict","Connecta el cable i atura la gravadora");
  uint8_t header[Update::headerLength];
  if (!partition || r->content_len <= sizeof(header) || r->content_len > partition->size + sizeof(header) ||
      !receive(r,header,sizeof(header)))
    return fail(r,"400 Bad Request","Paquet incompatible");
  size_t size = r->content_len-sizeof(header);
  if (!Update::authenticate(header,r->content_len))
    return fail(r,"400 Bad Request","Revisa la signatura, el dispositiu i la versió");
  auto p = portal();
  p.phase = PortalInfo::Writing;
  p.progress = 0;
  publish(p);
  esp_ota_handle_t handle;
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  bool ok = esp_ota_begin(partition, OTA_WITH_SEQUENTIAL_WRITES, &handle) == ESP_OK;
  if (ok) {
    uint8_t buf[2048], digest[32];
    ok = mbedtls_sha256_starts(&sha,0)==0;
    for (size_t pos=0;ok && pos<size;) {
      const auto n = min(size-pos,sizeof(buf));
      ok = receive(r,buf,n) && !locked && esp_ota_write(handle,buf,n)==ESP_OK &&
           mbedtls_sha256_update(&sha,buf,n)==0;
      pos += n;
      p.progress = int(pos*100/size);
      publish(p);
    }
    ok = ok && mbedtls_sha256_finish(&sha,digest)==0 && !memcmp(header+16,digest,32);
    if (!ok) esp_ota_abort(handle);
    else ok = esp_ota_end(handle)==ESP_OK;
  }
  mbedtls_sha256_free(&sha);
  if (!ok || !allowed()) {
    p.phase = PortalInfo::Ready;
    publish(p);
    return fail(r,"422 Unprocessable Content","No s’ha pogut verificar la imatge");
  }
  for (int i=0;i<8;i++) snprintf(p.digest+i*2,3,"%02x",header[i+16]);
  staged = partition;
  answer = 0;
  activity = millis();
  p.phase = PortalInfo::Review;
  publish(p);
  return httpd_resp_sendstr(r,p.digest);
}

// The panel transports one complete file in a single request. Feed it in
// the same bounded, nonce-checked fragments used by Pocket over Bluetooth.
esp_err_t workshop(httpd_req_t *r) {
  constexpr auto source=Studio::Link::Panel;
  if(r->method==HTTP_GET) {
    char reply[Studio::replySize];
    httpd_resp_set_type(r,"text/plain; charset=UTF-8");
    while(allowed() && Studio::response(source,reply)) {
      const auto n=strlen(reply);
      reply[n]='\n';
      if(httpd_resp_send_chunk(r,reply,n+1)!=ESP_OK)return ESP_FAIL;
    }
    return httpd_resp_send_chunk(r,nullptr,0);
  }
  if(r->content_len<10 || r->content_len>23+Pet::maxBytes)
    return fail(r,"413 Payload Too Large","Mida incorrecta");
  char frame[14+Studio::chunkSize];
  if(!receive(r,frame,10) || frame[0]!='@' || !strchr("?DKMSNJQ+-X",frame[1]) || !frame[1])
    return fail(r,"400 Bad Request","Petició incorrecta");
  const auto remaining=r->content_len-10;
  if(frame[1]=='+') {
    if(remaining<=13 || !receive(r,frame+10,13) || !Studio::input(source,frame,23))
      return fail(r,"409 Conflict","Comprova la Mica i la mida del fitxer");
    bool valid=true;
    frame[1]=':';
    for(size_t pos=0;valid && pos<remaining-13;) {
      const auto n=min(Studio::chunkSize,size_t(remaining-13-pos));
      snprintf(frame+10,5,"%04x",unsigned(pos));
      valid=receive(r,frame+14,n) && allowed() && Studio::input(source,frame,14+n);
      pos+=n;
    }
    Casa::wipe(frame+10,sizeof(frame)-10);
    frame[1]='=';
    if(!valid || !allowed() || !Studio::input(source,frame,10)) {
      Studio::cancel(source);
      return fail(r,"400 Bad Request","Transferència incompleta");
    }
  } else if(remaining>9 || !receive(r,frame+10,remaining) || !allowed() ||
            (frame[1]=='K' && (remaining!=1 || frame[10]!='4')) ||
            !Studio::input(source,frame,r->content_len))
    return fail(r,"409 Conflict","El taller està ocupat");
  return httpd_resp_sendstr(r,"OK");
}

esp_err_t request(httpd_req_t *r) {
  char host[48];
  if (!allowed() || httpd_req_get_hdr_value_str(r,"Host",host,sizeof(host))!=ESP_OK ||
      (strcmp(host,"192.168.4.1") && strcmp(host,"192.168.4.1:80")))
    return fail(r,"403 Forbidden","Obre http://192.168.4.1");
  httpd_resp_set_hdr(r,"Cache-Control","no-store");
  httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
  httpd_resp_set_hdr(r,"X-Frame-Options","DENY");
  if (r->method==HTTP_GET && !strcmp(r->uri,"/")) {
    httpd_resp_set_type(r,"text/html; charset=utf-8");
    httpd_resp_set_hdr(r,"Content-Encoding","gzip");
    httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; media-src blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
    return httpd_resp_send(r,reinterpret_cast<const char *>(portal_html),sizeof(portal_html));
  }
  // A probe never extends the session or carries a PIN. It lets a suspended
  // browser discard its copy of settings when the access point is gone.
  if (r->method==HTTP_GET && !strcmp(r->uri,"/session")) return httpd_resp_sendstr(r,sessionTag);
  if (r->method==HTTP_GET && !strcmp(r->uri,"/favicon.ico")) {
    httpd_resp_set_status(r,"204 No Content");
    return httpd_resp_send(r,nullptr,0);
  }
  if (httpd_req_get_hdr_value_len(r,"Origin")) {
    char origin[40];
    if (httpd_req_get_hdr_value_str(r,"Origin",origin,sizeof(origin))!=ESP_OK ||
        (strcmp(origin,"http://192.168.4.1") && strcmp(origin,"http://192.168.4.1:80")))
      return fail(r,"403 Forbidden","Origen incorrecte");
  }
  if (portal().phase!=PortalInfo::Ready) return fail(r,"409 Conflict","Revisa la pantalla del dispositiu");
  char pin[8] = {};
  if (httpd_req_get_hdr_value_str(r,"X-Mica-PIN",pin,sizeof(pin))!=ESP_OK || strcmp(pin,portal().pin)) {
    if (++attempts>=5) wanted = false;
    return fail(r,"403 Forbidden","PIN incorrecte");
  }
  attempts = 0;
  activity = millis();
  if (r->method==HTTP_POST && !strcmp(r->uri,"/close")) {
    const auto sent=httpd_resp_sendstr(r,"OK");
    delay(180);
    portalClose();
    return sent;
  }
  if (!strcmp(r->uri,"/studio"))return workshop(r);
  if (Studio::busy() && r->method==HTTP_POST)return fail(r,"409 Conflict","Acaba primer el canvi del taller");
  if (r->method==HTTP_POST && !strcmp(r->uri,"/networks")) return networks(r);
  if (r->method==HTTP_GET && !strcmp(r->uri,"/state")) return details(r);
  if (r->method==HTTP_POST && !strcmp(r->uri,"/update")) return update(r);
  if (r->method==HTTP_POST && !strcmp(r->uri,"/settings")) {
    if (!r->content_len || r->content_len>4096) return fail(r,"413 Payload Too Large","Mida incorrecta");
    auto *body = static_cast<char *>(ps_calloc(1,r->content_len+1));
    const bool ok = body && receive(r,body,r->content_len) && allowed() && readConfig(body,r->content_len);
    if(body)Casa::wipe(body,r->content_len);
    free(body);
    if(!ok)return fail(r,"400 Bad Request","Revisa la configuració, la llista de xarxes i l’espai disponible.");
    auto p=portal();
    p.saved=true;
    publish(p);
    if (network().ssid[0]) { sync=Sync::Waiting; needsSync=true; }
    return httpd_resp_sendstr(r,"OK");
  }
  if (!strncmp(r->uri,"/note/",6)) {
    const char *end=r->uri+6;
    uint64_t id=0;
    for (;*end>='0' && *end<='9' && id<=UINT32_MAX;++end) id=id*10+(*end-'0');
    const auto clip = id && id<=UINT32_MAX ? recordings_find(uint32_t(id)):VoiceClip{};
    if (!clip.id) return fail(r,"404 Not Found","Nota inexistent");
    if (r->method==HTTP_POST && !strcmp(end,"/delete")) {
      if (!recordings_delete(id)) return fail(r,"409 Conflict","Gravadora ocupada");
      const auto start = millis();
      while (recordings_state()==RecordingState::Deleting && millis()-start<5000) delay(20);
      return !recordings_find(id).id ? httpd_resp_sendstr(r,"OK") : fail(r,"500 Internal Server Error","No s’ha suprimit");
    }
    if (r->method!=HTTP_GET) return fail(r,"405 Method Not Allowed","Operació incorrecta");
    ClipFormat format;
    if (!strcmp(end,".wav")) format = ClipFormat::Wav;
    else if (clip.compact() && !strcmp(end,".ogg")) format = ClipFormat::Ogg;
    else if (clip.compact() && !strcmp(end,".txt")) format = ClipFormat::Marks;
    else return fail(r,"404 Not Found","Format desconegut");
    httpd_resp_set_type(r, format==ClipFormat::Wav ? "audio/wav" : format==ClipFormat::Ogg ? "audio/ogg" : "text/plain");
    char bytes[16];
    if (format!=ClipFormat::Marks) {
      const auto size = format==ClipFormat::Wav ? clip.wavSize():NoteFormat::Ogg::bytes(clip.frames/NoteFormat::samples);
      snprintf(bytes,sizeof(bytes),"%u",unsigned(size));
      httpd_resp_set_hdr(r,"X-Mica-Bytes",bytes);
    }
    const auto send = [](void *ctx, const uint8_t *bytes, size_t count) {
      activity = millis();
      return allowed() && httpd_resp_send_chunk(static_cast<httpd_req_t *>(ctx),
                                reinterpret_cast<const char *>(bytes),count)==ESP_OK;
    };
    if (!recordings_export(id,format,send,r)) return ESP_FAIL;
    return httpd_resp_send_chunk(r,nullptr,0);
  }
  return fail(r,"404 Not Found","No trobat");
}

bool start() {
  PortalInfo p;
  p.phase = PortalInfo::Opening;
  publish(p);
  if (!PanelRadio::begin(p)) return false;
  snprintf(sessionTag,sizeof(sessionTag),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  cfg.stack_size = 16384;
  cfg.max_open_sockets = 3;
  cfg.lru_purge_enable = true;
  cfg.recv_wait_timeout = cfg.send_wait_timeout = 4;
  if (httpd_start(&server,&cfg)!=ESP_OK) return false;
  for (auto method : {HTTP_GET,HTTP_POST}) {
    httpd_uri_t u{};
    u.method = method;
    u.uri = "/*";
    u.handler = request;
    if (httpd_register_uri_handler(server,&u)!=ESP_OK) return false;
  }
  attempts = 0;
  p.phase = PortalInfo::Ready;
  activity = millis();
  publish(p);
  return true;
}
void closeServer(bool failed) {
  if (server) httpd_stop(server);
  server = nullptr;
  Studio::cancel(Studio::Link::Panel);
  staged = nullptr;
  PanelRadio::end();
  memset(sessionTag,0,sizeof(sessionTag));
  release();
  PortalInfo p;
  if (failed) p.phase = PortalInfo::Failed;
  else p.saved = !locked && portal().saved;
  publish(p);
}
}

PortalInfo portal() {
  portENTER_CRITICAL(&infoLock);
  auto copy = info;
  portEXIT_CRITICAL(&infoLock);
  return copy;
}
void portalOpen() { wanted = true; }
void portalClose() { wanted = false; Studio::cancel(Studio::Link::Panel); }
void portalConfirm(bool ok) {
  if (portal().phase!=PortalInfo::Review || !allowed() || (ok && millis()-activity<450)) return;
  int pending=0;
  answer.compare_exchange_strong(pending,ok ? 1 : -1);
}
void portalPoll() {
  if (locked) wanted = false;
  if (radio!=Radio::Portal) {
    if (!wanted || otaPending) return;
    if (acquire(Radio::Portal)) {
      if (!start()) { wanted = false; closeServer(true); }
    } else if (radio!=Radio::Sync) {
      wanted = false;
      PortalInfo p;
      p.phase = PortalInfo::Failed;
      publish(p);
    }
    return;
  }
  auto p = portal();
  const uint32_t ttl = p.phase==PortalInfo::Review ? 90000 : 300000;
  if (!wanted || due(millis(),activity+ttl)) { wanted = false; closeServer(false); return; }
  if (p.phase!=PortalInfo::Review || !answer) return;
  if (answer>0 && staged && allowed() && esp_ota_set_boot_partition(staged)==ESP_OK) {
    p.phase = PortalInfo::Restart;
    publish(p);
    delay(500);
    ESP.restart();
  }
  p.phase = answer>0 ? PortalInfo::Failed : PortalInfo::Ready;
  answer = 0;
  staged = nullptr;
  publish(p);
}
}
