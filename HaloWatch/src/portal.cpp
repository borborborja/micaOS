#include "device.h"
#include "wake.h"
#include "screen_code.h"
#include "screen_sleep.h"
#include "node.h"
#include "diagnosis.h"
#include "agenda_wire.h"
#include "portable.h"
#if defined(MICA_POCKET_CHANNEL)
#include <pocket_beta.h>
#endif
#include "ota_stream.h"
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
constexpr unsigned maxAttempts=5;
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
#if defined(MICA_POCKET_CHANNEL)
  cJSON_AddNumberToObject(json,"beta",PocketBeta::version);
#endif
  cJSON_AddStringToObject(json,"session",sessionTag);
  cJSON_AddBoolToObject(json,"archive",true);
  cJSON_AddNumberToObject(json,"brightness",brightness.load());
  cJSON_AddNumberToObject(json,"battery",batteryPercent());
  const auto supply=halo_battery();
  if(supply.ok){
    cJSON_AddBoolToObject(json,"usb",supply.usb);
    cJSON_AddBoolToObject(json,"charging",supply.charging);
    cJSON_AddBoolToObject(json,"charged",supply.full);
  }
  cJSON_AddBoolToObject(json,"screenPin",Screen::gate.enabled());
  cJSON_AddNumberToObject(json,"lockMinutes",Screen::lockMinutes.load());
  cJSON_AddNumberToObject(json,"order",unsigned(Connections::order.load()));
  cJSON_AddBoolToObject(json,"sensor",Screen::sensorReady.load());
  cJSON_AddNumberToObject(json,"raise",int(Screen::raiseToWake.load()));
  cJSON_AddNumberToObject(json,"cover",int(Screen::coverToSleep.load()));
  cJSON_AddBoolToObject(json,"node",Node::status().paired);
  cJSON_AddBoolToObject(json,"diagnosis",Diag::log.enabled.load());
  cJSON_AddStringToObject(json,"pages",o.home.pages);
  cJSON_AddNumberToObject(json,"agenda",Diary::info().count);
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
  cJSON_AddBoolToObject(wireless,"labels",true);
  cJSON_AddBoolToObject(wireless,"enabled",saved.enabled);
  cJSON_AddNumberToObject(wireless,"last",saved.last);
  cJSON_AddNumberToObject(wireless,"status",unsigned(saved.state));
  auto *knownNetworks=cJSON_AddArrayToObject(wireless,"rows");
  for(unsigned i=0;i<saved.count;i++){
    auto *entry=cJSON_CreateObject();
    cJSON_AddStringToObject(entry,"ssid",saved.names[i].ssid);
    cJSON_AddBoolToObject(entry,"secured",saved.names[i].secured);
    cJSON_AddNumberToObject(entry,"trust",saved.names[i].trust);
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
bool checkPackage(const uint8_t *header,size_t total){
#ifdef MICA_POCKET_CHANNEL
  // This domain is only accepted by opt-in Pocket firmware, never by a
  // stable installation. The same anti-rollback rules apply as over BLE.
  if(!memcmp(header,"MPKT-S3-175C",12)){
    const auto bytes=Update::little(header+12);
    return bytes>=256 && bytes<=0x480000 && total==bytes+Update::headerLength &&
      Update::little(header+52)==Trust::minimum && Update::little(header+48)>PocketBeta::version &&
      Update::verifySignature(header,PocketBeta::publicKey);
  }
#endif
  return Update::authenticate(header,total);
}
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
  if (!checkPackage(header,r->content_len))
    return fail(r,"400 Bad Request","Revisa la signatura, el dispositiu i la versió");
  auto p = portal();
  p.phase = PortalInfo::Writing;
  p.progress = 0;
  publish(p);
  const auto result=Update::stage(partition,header,
    [&](uint8_t *buf,size_t n){return receive(r,buf,n) && allowed();},
    [&](unsigned value){p.progress=int(value);publish(p);});
  if (result!=Update::Result::Verified || !allowed()) {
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
  if(r->content_len<10 || r->content_len>25+Pet::maxBytes)
    return fail(r,"413 Payload Too Large","Mida incorrecta");
  char frame[14+Studio::chunkSize];
  if(!receive(r,frame,10) || frame[0]!='@' || !strchr("?DKMSNJQ+-X",frame[1]) || !frame[1])
    return fail(r,"400 Bad Request","Petició incorrecta");
  const auto remaining=r->content_len-10;
  if(frame[1]=='+') {
    const size_t extra=remaining>65535+13?2:0,head=13+extra;
    if(remaining<=head || !receive(r,frame+10,head) || !Studio::input(source,frame,10+head))
      return fail(r,"409 Conflict","Comprova la Mica i la mida del fitxer");
    bool valid=true;
    frame[1]=':';
    for(size_t pos=0;valid && pos<remaining-head;) {
      const auto n=min(Studio::chunkSize-extra,size_t(remaining-head-pos));
      snprintf(frame+10,5+extra,extra?"%06x":"%04x",unsigned(pos));
      valid=receive(r,frame+14+extra,n) && allowed() && Studio::input(source,frame,14+extra+n);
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

// An authenticated local calendar is one atomic snapshot. Only the extended
// calendar frames are accepted here. No other phone commands are dispatched.
bool replaceCalendar(char *body,size_t length){
  if(!allowed() || !length || memchr(body,0,length) || memchr(body,'\r',length))return false;
  if(length==1 && *body=='C'){clearCards(true);return true;}
  AgendaBatch batch;
  auto receiveBatch=[&](){
    auto *line=body,*end=body+length;
    for(unsigned n=0;n<Diary::limit+2 && line<end;++n){
      auto *next=strchr(line,'\n');
      if(next)*next++=0;
      const auto bytes=strlen(line);
      if(bytes<3 || bytes>172)return false;
      if(!n){
        if(!next || strncmp(line,"C*",2) || !batch.begin(line+2,true) || !batch.total)return false;
      }else if(!next){
        return !strncmp(line,"C=",2) && allowed() && batch.control(line+1);
      }else if(strncmp(line,"E+",2) || !batch.append(line+2))return false;
      line=next;
    }
    return false;
  };
  const bool ok=receiveBatch();
  batch.discard();
  free(batch.rows);
  // On success publish swapped in the new book. The previous staging
  // allocation now belongs to us, never the active calendar.
  free(batch.pending);
  return ok;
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
    httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src data: blob:; media-src blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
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
    if (++attempts>=maxAttempts) {
      wanted=false;
      return fail(r,"403 Forbidden","Panell tancat. Toca «Obre» a la Mica per obtenir un PIN nou.");
    }
    if (attempts+1==maxAttempts)
      return fail(r,"403 Forbidden","PIN incorrecte. Queda un intent. Toca el QR de la Mica per veure el PIN del panell.");
    char reason[72];
    snprintf(reason,sizeof(reason),"PIN incorrecte. Queden %u intents.",maxAttempts-attempts);
    return fail(r,"403 Forbidden",reason);
  }
  attempts = 0;
  activity = millis();
  if (r->method==HTTP_POST && !strcmp(r->uri,"/close")) {
    const auto sent=httpd_resp_sendstr(r,"OK");
    delay(180);
    portalClose();
    return sent;
  }
  if (r->method==HTTP_POST && !strcmp(r->uri,"/backup")) {
    char tag[17]{};
    if(httpd_req_get_hdr_value_str(r,"X-Mica-Session",tag,sizeof(tag))!=ESP_OK || strcmp(tag,sessionTag))
      return fail(r,"409 Conflict","La sessió ha canviat");
    if(r->content_len<Portable::header || r->content_len>Portable::panelBlock+Portable::header)
      return fail(r,"400 Bad Request","Mida de paquet incorrecta");
    if(Studio::busy())return fail(r,"409 Conflict","Acaba primer el canvi del taller");
    auto *frame=static_cast<uint8_t *>(ps_malloc(Portable::panelFrame));
    if(!frame)return fail(r,"503 Service Unavailable","No hi ha prou memòria lliure");
    const unsigned n=receive(r,frame,r->content_len) && allowed()?Portable::panelExchange(frame,r->content_len):0;
    httpd_resp_set_type(r,"application/octet-stream");
    const auto sent=n && allowed()?httpd_resp_send(r,reinterpret_cast<const char *>(frame),n):
      fail(r,"409 Conflict","La còpia s’ha interromput");
    Casa::wipe(frame,Portable::panelFrame);
    free(frame);
    return sent;
  }
  if (Portable::busy())return fail(r,"409 Conflict","Acaba primer la còpia del rellotge");
  if (!strcmp(r->uri,"/studio"))return workshop(r);
  if (Studio::busy() && r->method==HTTP_POST)return fail(r,"409 Conflict","Acaba primer el canvi del taller");
  if (r->method==HTTP_POST && !strcmp(r->uri,"/networks")) return networks(r);
  if (r->method==HTTP_GET && !strcmp(r->uri,"/state")) return details(r);
  if (r->method==HTTP_POST && !strcmp(r->uri,"/agenda")) {
    const auto length=r->content_len;
    if(!length || length>(Diary::limit+2)*173)
      return fail(r,"413 Payload Too Large","Mida d’agenda incorrecta");
    auto *body=static_cast<char *>(ps_calloc(1,length+1));
    const bool ok=body && receive(r,body,length) && replaceCalendar(body,length);
    if(body)Casa::wipe(body,length);
    free(body);
    if(!ok)return fail(r,"400 Bad Request","L’agenda no s’ha pogut desar. Revisa les cites i l’hora.");
    return httpd_resp_sendstr(r,"OK");
  }
  if (r->method==HTTP_GET && !strcmp(r->uri,"/diagnostics")) {
    auto *buf=static_cast<uint8_t *>(ps_malloc(Diag::reportBytes));
    const auto n=Diag::log.report(buf,Diag::reportBytes);
    httpd_resp_set_type(r,"application/octet-stream");
    const auto result=n && allowed()?httpd_resp_send(r,reinterpret_cast<char *>(buf),n):
      fail(r,"409 Conflict","Activa el diagnòstic al rellotge i torna-ho a provar.");
    free(buf);
    return result;
  }
  if (r->method==HTTP_POST && !strcmp(r->uri,"/update")) return update(r);
  if (r->method==HTTP_POST && !strcmp(r->uri,"/settings")) {
    if (!r->content_len || r->content_len>4096) return fail(r,"413 Payload Too Large","Mida incorrecta");
    auto *body = static_cast<char *>(ps_calloc(1,r->content_len+1));
    const bool ok = body && receive(r,body,r->content_len) && allowed() && readPanelConfig(body,r->content_len);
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
  Portable::panelSession(esp_random()|1u);
  p.phase = PortalInfo::Ready;
  activity = millis();
  publish(p);
  return true;
}
void closeServer(bool failed) {
  Portable::panelSession(0);
  if (server) httpd_stop(server);
  server = nullptr;
  Studio::cancel(Studio::Link::Panel);
  staged = nullptr;
  PanelRadio::end();
  memset(sessionTag,0,sizeof(sessionTag));
  release();
  PortalInfo p;
  if (failed) p.phase = PortalInfo::Failed;
  else if (!locked) {
    p.saved=portal().saved;
    p.pinLimit=attempts>=maxAttempts;
  }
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
void portalClose() { wanted = false; Portable::panelSession(0); Studio::cancel(Studio::Link::Panel); }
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
