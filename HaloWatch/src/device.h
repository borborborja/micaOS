#pragma once
#include "model.h"
#include <atomic>

struct cJSON;
namespace Mica {
enum class Radio : uint8_t { Off, Sync, Portal, Voice, Phone, Nearby };
enum class Sync : uint8_t { Waiting, Joining, Clock, Forecast, Ready, WifiFailed, NoTime, WeatherFailed };
struct Wifi {
  char ssid[33] = {}, password[65] = {};
};
struct Forecast {
  uint32_t updated = 0, times[4] = {};
  int temperature[4] = {};
  uint8_t icon[4] = {};
};
struct Card {
  char title[60] = {}, body[182] = {};
  uint32_t utc = 0;
  uint32_t call = 0, uid = 0, received = 0;
  bool apple = false;
  char action[49] = {};
  uint32_t serial = 0;
};
struct PortalInfo {
  char ssid[24] = {}, pass[17] = {}, pin[7] = {}, digest[17] = {};
  enum Phase { Closed, Opening, Ready, Writing, Review, Failed, Restart } phase = Closed;
  int progress = 0;
};
extern std::atomic<Radio> radio;
extern std::atomic<Sync> sync;
extern std::atomic<bool> locked, needsSync, otaPending, storageError;
extern std::atomic<uint32_t> frames;
Options options();
void change(const Options &value);
void publishTraits(const Traits &value);
Traits traits();
Wifi network();
bool setNetwork(const Wifi &wifi);
bool acquire(Radio purpose);
void release();
extern std::atomic<bool> closing;
void begin();
bool flush();
void diagnostics(char *line,size_t capacity);
bool runningDigest(char (&hex)[65]);
void poll();
void booted(bool displayStarted);
void motionProbe(bool ready);
bool setClock(time_t when);
bool setLocalClock(const LocalClock &clock);
bool ensureClock(unsigned timeoutMs);
bool applyConfig(cJSON *json);
Forecast weather();
void publishWeather(const Forecast &data);
void pushCard(const Card &card, bool agenda);
void clearCards(bool agenda);
void removeAppleCard(uint32_t uid);
void withdrawCall(uint32_t nonce);
Card card(unsigned index, bool agenda);
unsigned cardCount(bool agenda);
void portalOpen();
void portalClose();
void portalConfirm(bool ok);
PortalInfo portal();
void portalPoll();
}
