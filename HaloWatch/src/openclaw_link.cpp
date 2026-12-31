#include "openclaw_link.h"
#include "diagnosis.h"
#include "approval.h"
#include "facts.h"
#include "answer.h"

#include <Arduino.h>
#include <Halo.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <atomic>
#include <memory>
#include <new>
#include <mbedtls/base64.h>
#include <stdlib.h>
#include <string.h>
#include "watch_audio.h"
#include "device.h"
#include <cJSON.h>

namespace WatchClaw {
namespace {
constexpr size_t MaxPacket = 2048;
constexpr size_t AudioFrames = 960;  // 40 ms of 24 kHz mono PCM.
constexpr size_t PlaybackFrames = WATCH_AUDIO_RATE;  // The bridge targets a 160 ms audio queue.
constexpr uint32_t EchoTailMs = 180;
constexpr uint32_t LinkTimeoutMs = 15000;
constexpr uint32_t ReadyTimeoutMs = 50000;
constexpr size_t ConfigLimit = 2048;

struct Config {
  uint32_t version = 1;
  uint16_t port = 0;
  char ssid[33] = {};
  char password[65] = {};
  char host[96] = {};
  char token[64] = {};
  char ca[1400] = {};
};

struct Call {
  Config config;
  char language[3];
  bool textOnly=false;
  int16_t *speaker = nullptr;
  int16_t stereo[AudioFrames * 2];
  int16_t mono[AudioFrames];
  uint8_t packet[MaxPacket + 3];
  uint8_t input[MaxPacket];
};

static Config config;
static portMUX_TYPE configLock = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE snapshotLock = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE speakerLock = portMUX_INITIALIZER_UNLOCKED;
static std::atomic<bool> configured{false}, running{false}, stopped{false};
static Snapshot status;
static std::atomic<bool> muted, interruptNow, pushing, pushMode, reviewing;
static String upload;
static uint32_t uploadTime;
static int16_t *speakerBuffer;
static size_t readPos, writePos, queuedFrames;
static std::atomic<uint32_t> lastSpeakerAt{0};
static std::atomic<uint16_t> speakerLevel{0};

static void show(State state, uint16_t level = 0) {
  portENTER_CRITICAL(&snapshotLock);
  status.state = state;
  status.level = level;
  portEXIT_CRITICAL(&snapshotLock);
}

static void clearStatus(State state) {
  portENTER_CRITICAL(&snapshotLock);
  status = {};
  status.state = state;
  portEXIT_CRITICAL(&snapshotLock);
}

static void setExcerpt(bool assistant, const uint8_t *text, size_t length) {
  portENTER_CRITICAL(&snapshotLock);
  status.assistant = assistant;
  if (length>=sizeof(status.excerpt)) {
    length=sizeof(status.excerpt)-1;
    while (length && (text[length]&0xC0)==0x80) --length;
  }
  memcpy(status.excerpt, text, length);
  status.excerpt[length] = 0;
  if(!assistant)memcpy(status.question,status.excerpt,length+1);
  portEXIT_CRITICAL(&snapshotLock);
}

static void setTask(char value) {
  portENTER_CRITICAL(&snapshotLock);
  status.task=value;
  portEXIT_CRITICAL(&snapshotLock);
}

static void sessionReady() {
  portENTER_CRITICAL(&snapshotLock);
  status.started = millis();
  status.state = Listening;
  portEXIT_CRITICAL(&snapshotLock);
}

static void resetPlayback(int16_t *buffer) {
  portENTER_CRITICAL(&speakerLock);
  speakerBuffer = buffer;
  readPos = writePos = queuedFrames = 0;
  portEXIT_CRITICAL(&speakerLock);
  lastSpeakerAt.store(0);
  speakerLevel.store(0);
}

static bool enqueuePlayback(const uint8_t *bytes, size_t length) {
  if (!length || (length & 1)) return false;
  const size_t count = length / 2;
  portENTER_CRITICAL(&speakerLock);
  const bool fits = speakerBuffer && PlaybackFrames - queuedFrames >= count;
  if (fits) {
    const size_t first = min(count, PlaybackFrames - writePos);
    memcpy(speakerBuffer + writePos, bytes, first * 2);
    memcpy(speakerBuffer, bytes + first * 2, (count - first) * 2);
    writePos = (writePos + count) % PlaybackFrames;
    queuedFrames += count;
  }
  portEXIT_CRITICAL(&speakerLock);
  if (fits) lastSpeakerAt.store(millis());
  return fits;
}

static uint16_t meanLevel(const int16_t *samples, size_t count) {
  uint32_t sum = 0;
  for (size_t i = 0; i < count; ++i) sum += abs((int32_t)samples[i]);
  return count ? sum / count : 0;
}

static int fillPlayback(int16_t *out, int requested) {
  size_t count = 0;
  if (!stopped.load()) {
    portENTER_CRITICAL(&speakerLock);
    count = min((size_t)requested, queuedFrames);
    if (count) {
      const size_t first = min(count, PlaybackFrames - readPos);
      memcpy(out, speakerBuffer + readPos, first * 2);
      memcpy(out + first, speakerBuffer, (count - first) * 2);
      readPos = (readPos + count) % PlaybackFrames;
      queuedFrames -= count;
    }
    portEXIT_CRITICAL(&speakerLock);
  }
  if (count) lastSpeakerAt.store(millis());
  speakerLevel.store(meanLevel(out, count));
  return count;
}

static bool sendPacket(WiFiClientSecure &peer, Call &call, uint8_t type, const void *payload = nullptr,
                       size_t length = 0) {
  if (length>MaxPacket) return false;
  call.packet[0] = type;
  call.packet[1] = length >> 8;
  call.packet[2] = length;
  if (length) memcpy(call.packet + 3, payload, length);
  return peer.write(call.packet, length + 3) == length + 3;
}

struct Reader {
  uint8_t header[3] = {};
  size_t position = 0;
  size_t length = 0;
  uint8_t type = 0;

  // A full packet is returned as 1, an incomplete packet as 0, and a bad packet as -1.
  int poll(WiFiClientSecure &peer, uint8_t *payload) {
    int available = peer.available();
    if (available < 1) return peer.connected() ? 0 : -1;
    if (position < sizeof(header)) {
      const int got = peer.read(header + position, min((size_t)available, sizeof(header) - position));
      if (got < 0) return -1;
      position += got;
      if (position != sizeof(header)) return 0;
      available -= got;
      type = header[0];
      length = ((size_t)header[1] << 8) | header[2];
      if (length > MaxPacket) return -1;
    }
    if (position < sizeof(header) + length && available > 0) {
      const size_t received = position - sizeof(header);
      const int got = peer.read(payload + received, min((size_t)available, length - received));
      if (got < 0) return -1;
      position += got;
    }
    if (position != sizeof(header) + length) return 0;
    position = 0;
    return 1;
  }
};

static State remoteError(uint8_t code) {
  switch (code) {
    case 'P': return Pairing;
    case 'A': return BridgeAuth;
    case 'B': return Busy;
    case 'T': return TalkError;
    case 'N': return NoTranscript;
    case 'L': return RateLimited;
    case 'O': return TurnTimeout;
    default: return GatewayError;
  }
}

static State runSession(Call &call, WiFiClientSecure &peer, bool &speakerClaimed, bool &micStarted) {
  struct CaptureStats {
    MDiag::Levels levels;
    void finish(){if(levels.frames || levels.empty)levels.finish();levels=MDiag::Levels{};}
    ~CaptureStats(){finish();}
  } stats;
  if (!Mica::network().ssid[0]) return WiFiError;
  show(JoiningWiFi);
  const bool connected=Mica::Wireless::join([]{return stopped.load() || Mica::locked.load();},18500);
  if (stopped || Mica::locked) return Idle;
  if (!connected || WiFi.status() != WL_CONNECTED) return WiFiError;
  WiFi.setSleep(false);
  show(Securing);
  if (!Mica::validTime(time(nullptr)) && !Mica::ensureClock(5500)) return ClockError;
  if (stopped) return Idle;
  peer.setCACert(call.config.ca);
  peer.setHandshakeTimeout(6);
  if (!peer.connect(call.config.host,call.config.port,4000)) {
    if (WiFi.status()!=WL_CONNECTED) return WiFiError;
    peer.stop();
    delay(500);
    if (stopped || Mica::locked) return Idle;
    peer.setCACert(call.config.ca);
    if (!peer.connect(call.config.host,call.config.port,4000)) return TLSError;
  }
  if (stopped || Mica::locked) return Idle;
  char login[80];
  const int loginLength=snprintf(login,sizeof(login),call.textOnly?"3\n%s\n%s\ntext":"2\n%s\n%s",call.config.token,call.language);
  if (!sendPacket(peer, call, 'L', login, loginLength)) return TLSError;
  const uint32_t linkedAt = millis();
  uint32_t receivedAt = linkedAt, sentAt = linkedAt;
  show(Linking);
  bool thinking = false;
  bool speaking = false;
  size_t captured = 0;
  Reader reader;
  bool wasSending = false, ready = false, mayReport=false;
  uint32_t questionAt=0;
  while (!stopped.load() && !Mica::locked) {
    if (interruptNow.exchange(false)) {
      mayReport=false;
      if (!sendPacket(peer,call,'I')) return GatewayError;
      setTask(0);
      wasSending = false;
      captured = 0;
      resetPlayback(call.speaker);
      lastSpeakerAt.store(millis());
      speaking = thinking = false;
    }
    const uint32_t now = millis();
    if (now - receivedAt > LinkTimeoutMs || (!ready && now - linkedAt > ReadyTimeoutMs)) return GatewayError;
    if (now - sentAt > 4000) {
      if (!sendPacket(peer, call, 'H')) return GatewayError;
      sentAt = now;
    }
    for (int i = 0; i < 10; ++i) {
      const int result = reader.poll(peer, call.input);
      if (result < 0) return GatewayError;
      if (!result) break;
      receivedAt = millis();
      switch (reader.type) {
        case 'H': break;
        case 'R':
          if (ready) break;
          if (stopped.load()) return Idle;
          if (!call.textOnly) {
            call.speaker = static_cast<int16_t *>(ps_malloc(PlaybackFrames * sizeof(int16_t)));
            if (!call.speaker) return AudioError;
            resetPlayback(call.speaker);
            speakerClaimed = watch_audio_claim(fillPlayback);
            if (!speakerClaimed) return AudioError;
          }
          if (pushMode && !sendPacket(peer,call,'P')) return GatewayError;
          ready = true;
          sessionReady();
          break;
        case 'V':
          if (call.textOnly) break;
          if (!ready || !enqueuePlayback(call.input, reader.length)) return AudioError;
          speaking = true;
          thinking = false;
          break;
        case 'Z':
          if (!ready || !Mica::answer.part(call.input,reader.length)) return GatewayError;
          break;
        case 'J':
          if (!ready || !Mica::approval.receive(false,call.input,reader.length,millis())) return GatewayError;
          break;
        case 'W':
          if(ready && mayReport && millis()-questionAt<7000 && reader.length==10 && call.input[0]=='?') {
            Mica::Fact query;
            char response[161];
            mayReport=false;
            if(query.parse(call.input+1,9) && query.format(response,time(nullptr)) &&
               !sendPacket(peer,call,'K',response+1,strlen(response+1)))return GatewayError;
          }
          setTask(reader.length==1?call.input[0]:0);
          thinking = !speaking;
          break;
        case 'D': mayReport=false;setTask(0); speaking = thinking = false; break;
        case 'X':
          mayReport=false;
          setTask(0);
          resetPlayback(call.speaker);
          lastSpeakerAt.store(millis());
          speaking = thinking = false;
          break;
        case 'U': case 'A':
          if (reader.type=='U') {
            Mica::answer.clear();
            mayReport=reader.length>0;
            questionAt=millis();
          } else mayReport=false;
          setExcerpt(reader.type == 'A', call.input, reader.length);
          break;
        case 'E': return remoteError(reader.length ? call.input[0] : 0);
        case 'Q': return Idle;
        default: return GatewayError;
      }
    }
    if (!ready) {
      delay(5);
      continue;
    }
    char choice[11];
    if (Mica::approval.response(false,millis(),choice) && !sendPacket(peer,call,'J',choice+1,9)) return GatewayError;
    const bool sending = !Mica::approval.view().token && !muted && !reviewing && (!pushMode || pushing);
    if (!sending) {
      if (micStarted) { watch_mic_stop(); micStarted = false; stats.finish(); }
      if ((wasSending || captured) && pushMode && !reviewing && !muted) {
        if (captured && !sendPacket(peer,call,'M',call.mono,captured*sizeof(int16_t))) return GatewayError;
        if (!sendPacket(peer,call,'F')) return GatewayError;
        thinking = true;
      }
      wasSending = false;
      captured = 0;
      const auto played = lastSpeakerAt.load();
      if (speaking || (played && millis() - played < EchoTailMs)) show(Speaking, speakerLevel.load());
      else show(thinking ? Thinking : Listening);
      delay(5);
      continue;
    }
    if (!micStarted) {
      micStarted = watch_mic_start();
      MDiag::record(MDiag::MicStart,micStarted);
      if (!micStarted) return AudioError;
    }
    const int frames = watch_mic_read(call.stereo, AudioFrames - captured, 8);
    if (frames == HALO_AUDIO_OVERRUN) {
      captured = 0;
      continue;
    }
    if (frames < 0 || size_t(frames)>AudioFrames-captured){MDiag::record(MDiag::MicProblem,6);return AudioError;}
    stats.levels.sample(call.stereo,frames);
    const uint32_t playbackAt = lastSpeakerAt.load();
    const bool playback = speaking || (playbackAt && millis() - playbackAt < EchoTailMs);
    if (playback) {
      captured = 0;
      show(Speaking, speakerLevel.load());
    } else if (frames > 0 && !muted && !reviewing && (!pushMode || pushing)) {
      for (int i = 0; i < frames; ++i) {
        call.mono[captured + i] = ((int32_t)call.stereo[2 * i] + call.stereo[2 * i + 1]) / 2;
      }
      captured += frames;
      if (captured >= AudioFrames && !stopped.load()) {
        if (!sendPacket(peer, call, 'M', call.mono, captured * sizeof(int16_t))) return GatewayError;
        wasSending = true;
        show(thinking ? Thinking : Listening, meanLevel(call.mono, captured));
        sentAt = millis();
        captured = 0;
      }
    }
  }
  return Idle;
}

static void run(void *parameter) {
  Call &call = *static_cast<Call *>(parameter);
  auto peer = std::make_unique<WiFiClientSecure>();
  bool speakerClaimed = false, micStarted = false;
  const State end = runSession(call, *peer, speakerClaimed, micStarted);
  Mica::approval.clear(false);
  if (micStarted) watch_mic_stop();
  if (speakerClaimed) watch_audio_release(fillPlayback);
  resetPlayback(nullptr);
  free(call.speaker);
  if (stopped.load() && peer->connected()) sendPacket(*peer, call, 'C');
  peer->stop();
  peer.reset();
  Mica::Wireless::leave();
  delete &call;
  clearStatus(stopped.load() ? Idle : end);
  Mica::release();
  running.store(false);
  vTaskDelete(nullptr);
}

static bool valid(const Config &value) {
  return value.version == 1 && value.port && value.host[0] && value.token[0]
    && !value.ssid[sizeof(value.ssid) - 1] && !value.password[sizeof(value.password) - 1]
    && !value.host[sizeof(value.host) - 1] && !value.token[sizeof(value.token) - 1]
    && !value.ca[sizeof(value.ca) - 1] && !strncmp(value.ca, "-----BEGIN CERTIFICATE-----", 27);
}

static bool takeField(const uint8_t *&data, const uint8_t *end, char *out, size_t limit) {
  const uint8_t *nul = static_cast<const uint8_t *>(memchr(data, 0, end - data));
  if (!nul || (size_t)(nul - data) >= limit) return false;
  memcpy(out, data, nul + 1 - data);
  data = nul + 1;
  return true;
}

static bool saveConfiguration() {
  auto raw = std::make_unique<uint8_t[]>(ConfigLimit);
  size_t size = 0;
  if (mbedtls_base64_decode(raw.get(), ConfigLimit, &size,
                           reinterpret_cast<const uint8_t *>(upload.c_str()), upload.length())) return false;
  const uint8_t *data = raw.get(), *end = data + size;
  Config next;
  char portText[6];
  if (!takeField(data, end, next.ssid, sizeof(next.ssid))
      || !takeField(data, end, next.password, sizeof(next.password))
      || !takeField(data, end, next.host, sizeof(next.host))
      || !takeField(data, end, portText, sizeof(portText))
      || !takeField(data, end, next.token, sizeof(next.token))
      || !takeField(data, end, next.ca, sizeof(next.ca)) || data != end) return false;
  char *remaining;
  const unsigned long port = strtoul(portText, &remaining, 10);
  if (*remaining || port > 65535) return false;
  next.port = port;
  if (!valid(next) || !next.ssid[0]) return false;
  Mica::Wifi wifi;
  strlcpy(wifi.ssid,next.ssid,sizeof(wifi.ssid));
  strlcpy(wifi.password,next.password,sizeof(wifi.password));
  if (!Mica::setNetwork(wifi)) return false;
  memset(next.ssid,0,sizeof(next.ssid));
  memset(next.password,0,sizeof(next.password));
  Preferences prefs;
  if (!prefs.begin("openclaw", false) || prefs.putBytes("link", &next, sizeof(next)) != sizeof(next)) return false;
  portENTER_CRITICAL(&configLock);
  config = next;
  portEXIT_CRITICAL(&configLock);
  configured.store(true);
  if (!running.load()) clearStatus(Idle);
  return true;
}

static void provision(const char *args) {
  if (running.load() || Mica::locked) {
    uploadTime = 0;
    upload = "";
    Serial.println("CLAW ERR End the active call before setup");
    return;
  }
  if (!strcmp(args, "begin")) {
    upload = "";
    uploadTime = millis();
    Serial.println("CLAW READY");
    return;
  }
  if (!uploadTime || millis() - uploadTime > 30000) return;
  if (*args == '+') {
    if (upload.length() + strlen(args + 1) > (ConfigLimit + 2) / 3 * 4) {
      uploadTime = 0;
      upload = "";
      Serial.println("CLAW ERR Configuration is too large");
    } else if (!upload.concat(args + 1)) {
      uploadTime = 0;
      upload = "";
      Serial.println("CLAW ERR Out of memory");
    }
    return;
  }
  if (!strcmp(args, "end")) {
    const bool saved = saveConfiguration();
    uploadTime = 0;
    upload = "";
    Serial.println(saved ? "CLAW SAVED" : "CLAW ERR Invalid configuration or NVS write failed");
  }
}
}

void begin() {
  Preferences prefs;
  if (prefs.begin("openclaw", true) && prefs.getBytesLength("link") == sizeof(config)
      && prefs.getBytes("link", &config, sizeof(config)) == sizeof(config) && valid(config)) {
    if (config.ssid[0]) {
      Mica::Wifi legacy;
      strlcpy(legacy.ssid,config.ssid,sizeof(legacy.ssid));
      strlcpy(legacy.password,config.password,sizeof(legacy.password));
      const auto view=Mica::Wireless::read();
      // A paused or deliberately cleared list wins over stale bridge data.
      if (view.count || view.revision>1 || !view.enabled || Mica::setNetwork(legacy)) {
        memset(config.ssid,0,sizeof(config.ssid));
        memset(config.password,0,sizeof(config.password));
        prefs.end();
        if (prefs.begin("openclaw",false)) prefs.putBytes("link",&config,sizeof(config));
      }
    }
    configured.store(true);
    clearStatus(Idle);
  }
  halo_command("clawcfg", provision);
}

bool paired() { return configured; }
void mute(bool on) { muted = on; if (on) interruptNow = true; }
void interrupt() { interruptNow = true; }
void reading(bool enabled) { reviewing = enabled; }
void push(bool on) { pushing = on; }
void setPushMode(bool on) { pushMode = on; pushing = false; }

bool configure(cJSON *json) {
  if (active() || Mica::locked) return false;
  Config next;
  if (!cJSON_IsNull(json)) {
    auto field = [&](const char *key, char *out, size_t cap) {
      auto *f = cJSON_GetObjectItemCaseSensitive(json,key);
      return cJSON_IsString(f) && strlcpy(out,f->valuestring,cap) < cap;
    };
    auto *port = cJSON_GetObjectItemCaseSensitive(json,"port");
    if (!cJSON_IsNumber(port) || port->valueint<1 || port->valueint>65535 ||
        !field("host",next.host,sizeof(next.host)) || !field("token",next.token,sizeof(next.token)) ||
        !field("ca",next.ca,sizeof(next.ca))) return false;
    next.port = port->valueint;
    if (!valid(next) || strlen(next.token)<24 || strpbrk(next.token,"\r\n") ||
        strpbrk(next.host," /:@\r\n")) return false;
  }
  Preferences prefs;
  if (!prefs.begin("openclaw",false)) return false;
  if (cJSON_IsNull(json)) { if (!prefs.clear()) return false; }
  else if (prefs.putBytes("link",&next,sizeof(next))!=sizeof(next)) return false;
  portENTER_CRITICAL(&configLock);
  config = next;
  portEXIT_CRITICAL(&configLock);
  configured = next.port!=0;
  enter();
  return true;
}

void enter() {
  if (!running.load()) clearStatus(configured.load() ? Idle : Setup);
}

bool start(const char *language) {
  if (!paired() || Mica::locked || running.exchange(true)) return false;
  if (!Mica::acquire(Mica::Radio::Voice)) {
    running = false;
    clearStatus(Busy);
    return false;
  }
  muted = interruptNow = pushing = reviewing = false;
  Mica::answer.clear();
  auto *call = new (std::nothrow) Call;
  if (!call) {
    Mica::release();
    running.store(false);
    clearStatus(AudioError);
    return false;
  }
  portENTER_CRITICAL(&configLock);
  call->config = config;
  portEXIT_CRITICAL(&configLock);
  call->textOnly=Mica::options().textOnly();
  snprintf(call->language, sizeof(call->language), "%.2s", language);
  stopped.store(false);
  clearStatus(JoiningWiFi);
  if (xTaskCreatePinnedToCore(run, "OpenClaw", 10240, call, 2, nullptr, 0) == pdPASS) return true;
  delete call;
  Mica::release();
  running.store(false);
  clearStatus(AudioError);
  return false;
}

void stop() {
  if (running.load()) stopped.store(true);
  reviewing=false;
  Mica::approval.clear(false);
}

bool active() {
  return running.load();
}

Snapshot snapshot() {
  portENTER_CRITICAL(&snapshotLock);
  Snapshot value = status;
  portEXIT_CRITICAL(&snapshotLock);
  if (running.load() && stopped.load()) value.state = Ending, value.level = 0;
  value.muted = muted;
  value.push = pushMode;
  return value;
}
}
