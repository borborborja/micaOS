#include "openclaw_link.h"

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
  length = min(length, sizeof(status.excerpt) - 1);
  memcpy(status.excerpt, text, length);
  status.excerpt[length] = 0;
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
    default: return GatewayError;
  }
}

static State runSession(Call &call, WiFiClientSecure &peer, bool &speakerClaimed, bool &micStarted) {
  show(JoiningWiFi);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.begin(call.config.ssid, call.config.password[0] ? call.config.password : nullptr);
  const uint32_t wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && !stopped.load() && millis() - wifiStart < 17000) delay(50);
  if (stopped.load()) return Idle;
  if (WiFi.status() != WL_CONNECTED) return WiFiError;
  WiFi.setSleep(false);
  show(Securing);
  peer.setCACert(call.config.ca);
  peer.setHandshakeTimeout(6);
  if (!peer.connect(call.config.host, call.config.port, 4000)) return TLSError;
  if (stopped.load()) return Idle;
  char login[80];
  const int loginLength = snprintf(login, sizeof(login), "1\n%s\n%s", call.config.token, call.language);
  if (!sendPacket(peer, call, 'L', login, loginLength)) return TLSError;
  const uint32_t linkedAt = millis();
  uint32_t receivedAt = linkedAt, sentAt = linkedAt;
  show(Linking);
  bool thinking = false;
  bool speaking = false;
  size_t captured = 0;
  Reader reader;
  while (!stopped.load()) {
    const uint32_t now = millis();
    if (now - receivedAt > LinkTimeoutMs || (!micStarted && now - linkedAt > ReadyTimeoutMs)) return GatewayError;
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
          if (micStarted) break;
          if (stopped.load()) return Idle;
          call.speaker = static_cast<int16_t *>(ps_malloc(PlaybackFrames * sizeof(int16_t)));
          if (!call.speaker) return AudioError;
          resetPlayback(call.speaker);
          speakerClaimed = watch_audio_claim(fillPlayback);
          if (!speakerClaimed) return AudioError;
          micStarted = watch_mic_start();
          if (!micStarted) return AudioError;
          sessionReady();
          break;
        case 'V':
          if (!micStarted || !enqueuePlayback(call.input, reader.length)) return AudioError;
          speaking = true;
          thinking = false;
          break;
        case 'W': thinking = !speaking; break;
        case 'D': speaking = thinking = false; break;
        case 'X':
          resetPlayback(call.speaker);
          lastSpeakerAt.store(millis());
          speaking = thinking = false;
          break;
        case 'U': case 'A':
          setExcerpt(reader.type == 'A', call.input, reader.length);
          break;
        case 'E': return remoteError(reader.length ? call.input[0] : 0);
        case 'Q': return Idle;
        default: return GatewayError;
      }
    }
    if (!micStarted) {
      delay(5);
      continue;
    }
    const int frames = watch_mic_read(call.stereo, AudioFrames - captured, 8);
    if (frames == HALO_AUDIO_OVERRUN) {
      captured = 0;
      continue;
    }
    if (frames < 0) return AudioError;
    const uint32_t playbackAt = lastSpeakerAt.load();
    const bool playback = speaking || (playbackAt && millis() - playbackAt < EchoTailMs);
    if (playback) {
      captured = 0;
      show(Speaking, speakerLevel.load());
    } else if (frames > 0) {
      for (int i = 0; i < frames; ++i) {
        call.mono[captured + i] = ((int32_t)call.stereo[2 * i] + call.stereo[2 * i + 1]) / 2;
      }
      captured += frames;
      if (captured >= AudioFrames && !stopped.load()) {
        if (!sendPacket(peer, call, 'M', call.mono, captured * sizeof(int16_t))) return GatewayError;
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
  if (micStarted) watch_mic_stop();
  if (speakerClaimed) watch_audio_release(fillPlayback);
  resetPlayback(nullptr);
  free(call.speaker);
  if (stopped.load() && peer->connected()) sendPacket(*peer, call, 'C');
  peer->stop();
  peer.reset();
  WiFi.disconnect(true, false);
  delete &call;
  clearStatus(stopped.load() ? Idle : end);
  running.store(false);
  vTaskDelete(nullptr);
}

static bool valid(const Config &value) {
  return value.version == 1 && value.port && value.ssid[0] && value.host[0] && value.token[0]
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
  if (!valid(next)) return false;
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
  if (running.load()) {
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
    configured.store(true);
    clearStatus(Idle);
  }
  halo_command("clawcfg", provision);
}

void enter() {
  if (!running.load()) clearStatus(configured.load() ? Idle : Setup);
}

bool start(const char *language) {
  if (!configured.load() || running.exchange(true)) return false;
  auto *call = new (std::nothrow) Call;
  if (!call) {
    running.store(false);
    clearStatus(AudioError);
    return false;
  }
  portENTER_CRITICAL(&configLock);
  call->config = config;
  portEXIT_CRITICAL(&configLock);
  snprintf(call->language, sizeof(call->language), "%.2s", language);
  stopped.store(false);
  clearStatus(JoiningWiFi);
  if (xTaskCreatePinnedToCore(run, "OpenClaw", 10240, call, 2, nullptr, 0) == pdPASS) return true;
  delete call;
  running.store(false);
  clearStatus(AudioError);
  return false;
}

void stop() {
  if (running.load()) stopped.store(true);
}

bool active() {
  return running.load();
}

Snapshot snapshot() {
  portENTER_CRITICAL(&snapshotLock);
  Snapshot value = status;
  portEXIT_CRITICAL(&snapshotLock);
  if (running.load() && stopped.load()) value.state = Ending, value.level = 0;
  return value;
}
}
