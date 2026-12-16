#include "device.h"
#include "ota.h"
#include "recordings.h"
#include "openclaw_link.h"
#include "../localization.h"
#include <Halo.h>
#include <WiFi.h>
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

void publish(const PortalInfo &value) {
  portENTER_CRITICAL(&infoLock);
  info = value;
  portEXIT_CRITICAL(&infoLock);
}

bool allowed() {
  return wanted && !locked && radio == Radio::Portal;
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

esp_err_t details(httpd_req_t *r) {
  auto *json = cJSON_CreateObject();
  const Options o = options();
  cJSON_AddStringToObject(json,"version",version);
  cJSON_AddStringToObject(json,"name",o.name);
  cJSON_AddStringToObject(json,"city",o.city);
  cJSON_AddStringToObject(json,"ssid",network().ssid);
  cJSON_AddNumberToObject(json,"lang",int(watch_language()));
  cJSON_AddNumberToObject(json,"face",o.face);
  cJSON_AddNumberToObject(json,"color",o.color);
  cJSON_AddNumberToObject(json,"pixel",o.pixel);
  cJSON_AddNumberToObject(json,"zone",o.zone);
  cJSON_AddNumberToObject(json,"idle",o.idle);
  cJSON_AddNumberToObject(json,"dark",o.dark);
  cJSON_AddNumberToObject(json,"shortcut",o.shortcut);
  cJSON_AddNumberToObject(json,"volume",o.volume);
  cJSON_AddNumberToObject(json,"alarm",o.alarm);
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
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text) return fail(r,"503 Service Unavailable","Memòria insuficient");
  httpd_resp_set_type(r,"application/json");
  const auto ret = httpd_resp_sendstr(r,text);
  free(text);
  return ret;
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
  char pin[8] = {};
  if (httpd_req_get_hdr_value_str(r,"X-Mica-PIN",pin,sizeof(pin))!=ESP_OK || strcmp(pin,portal().pin)) {
    if (++attempts>=5) wanted = false;
    return fail(r,"403 Forbidden","PIN incorrecte");
  }
  attempts = 0;
  activity = millis();
  if (portal().phase!=PortalInfo::Ready) return fail(r,"409 Conflict","Revisa la pantalla del dispositiu");
  if (r->method==HTTP_GET && !strcmp(r->uri,"/state")) return details(r);
  if (r->method==HTTP_POST && !strcmp(r->uri,"/update")) return update(r);
  if (r->method==HTTP_POST && !strcmp(r->uri,"/settings")) {
    if (!r->content_len || r->content_len>4096) return fail(r,"413 Payload Too Large","Mida incorrecta");
    auto *body = static_cast<char *>(ps_calloc(1,r->content_len+1));
    cJSON *json = nullptr;
    if (body && receive(r,body,r->content_len)) json = cJSON_ParseWithLength(body,r->content_len);
    const bool ok = applyConfig(json);
    cJSON_Delete(json);
    free(body);
    return ok ? httpd_resp_sendstr(r,"OK") : fail(r,"400 Bad Request","Revisa la configuració i l’espai disponible");
  }
  if (!strncmp(r->uri,"/note/",6)) {
    char *end;
    const auto id = strtoul(r->uri+6,&end,10);
    if (!id || !recordings_find(id).id) return fail(r,"404 Not Found","Nota inexistent");
    if (r->method==HTTP_POST && !strcmp(end,"/delete")) {
      if (!recordings_delete(id)) return fail(r,"409 Conflict","Gravadora ocupada");
      const auto start = millis();
      while (recordings_state()==RecordingState::Deleting && millis()-start<5000) delay(20);
      return !recordings_find(id).id ? httpd_resp_sendstr(r,"OK") : fail(r,"500 Internal Server Error","No s’ha suprimit");
    }
    if (r->method!=HTTP_GET) return fail(r,"405 Method Not Allowed","Operació incorrecta");
    ClipFormat format;
    if (!strcmp(end,".wav")) format = ClipFormat::Wav;
    else if (!strcmp(end,".ogg")) format = ClipFormat::Ogg;
    else if (!strcmp(end,".txt")) format = ClipFormat::Marks;
    else return fail(r,"404 Not Found","Format desconegut");
    httpd_resp_set_type(r, format==ClipFormat::Wav ? "audio/wav" : format==ClipFormat::Ogg ? "audio/ogg" : "text/plain");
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
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_AP)) return false;
  snprintf(p.ssid,sizeof(p.ssid),"micaOS-%04X",unsigned(ESP.getEfuseMac() & 65535));
  snprintf(p.pass,sizeof(p.pass),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
  snprintf(p.pin,sizeof(p.pin),"%06lu",(unsigned long)(esp_random()%1000000));
  if (!WiFi.softAP(p.ssid,p.pass,6,false,1)) return false;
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
  staged = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  release();
  PortalInfo p;
  if (failed) p.phase = PortalInfo::Failed;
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
void portalClose() { wanted = false; }
void portalConfirm(bool ok) { answer = ok ? 1 : -1; }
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
