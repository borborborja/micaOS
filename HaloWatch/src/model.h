#pragma once
#include <stdint.h>
#include <stddef.h>
#include "buttons.h"
#include "home_order.h"
#include <time.h>
#include <string.h>
#include <math.h>

namespace Mica {
constexpr char version[] = "0.9.0-rc15";
constexpr uint32_t accents[] = {0x8BEBCC, 0xFFB36C, 0xADC8FF, 0xFF99AC, 0xCDB2FF};
constexpr char madrid[] = "CET-1CEST,M3.5.0,M10.5.0/3";
constexpr int timezoneCount = 8;
constexpr const char *zones[timezoneCount] = {
  madrid, "UTC0", "GMT0BST,M3.5.0/1,M10.5.0", "EST5EDT,M3.2.0,M11.1.0", "PST8PDT,M3.2.0,M11.1.0",
  "JST-9", "AEST-10AEDT,M10.1.0,M4.1.0/3", "CST6CDT,M3.2.0,M11.1.0"
};
constexpr const char *zoneLabels[] = {"Madrid","UTC","London","New York","Los Angeles","Tokyo","Sydney","Chicago"};
static_assert(sizeof(zoneLabels)/sizeof(*zoneLabels)==timezoneCount);
constexpr unsigned idleTimes[] = {10,15,30,60,120};
constexpr unsigned darkTimes[] = {0, 60, 300, 900, 3600};
// The same character set is rasterized into t24. Reject partial UTF-8,
// invisible labels and characters that would leave the talk button blank.
inline bool watchText(const char *s, size_t n) {
  constexpr char extra[]="ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·";
  if (!s || !n || *s==' ' || s[n-1]==' ') return false;
  while (n) {
    auto u=uint8_t(*s);
    if (u>=32 && u<127) { --n;++s;continue; }
    bool found=false;
    for (auto *p=extra; *p;) {
      const size_t width=uint8_t(*p)<0xe0?2:3;
      if (n>=width && memcmp(p,s,width)==0) {
        s+=width;n-=width;found=true;break;
      }
      p+=width;
    }
    if (!found) return false;
  }
  return true;
}
inline bool watchName(const char *s, size_t n) {return n<=24 && watchText(s,n);}
enum SwipeLayout : uint8_t { QuickApps, QuickAlerts, AlertsApps, SwipeCount };
struct Options {
  uint32_t schema = 5;
  char name[25] = "Mica", city[33] = {};
  int32_t latE4 = 0, lonE4 = 0;
  uint16_t alarm = 7*60;
  uint8_t face = 0, color = 0, zone = 0, idle = 1, dark = 0, shortcut = 0;
  uint8_t volume = 55;
  bool aod = true, dnd = false, economy = false, useWeather = false, daily = false;
  uint8_t pixel = 1;
  // Uses the last padding byte of schema 1. Bit 0 disables playback.
  // Bit 1 selects push-to-talk on Wi-Fi. Bluetooth is always PTT.
  uint8_t speech=0;
  uint8_t triple=Buttons::Menu, hold=Buttons::Quiet;
  char targets[3][13]{};
  // This was trailing padding in schema 2. Never interpret old padding.
  uint8_t swipes=QuickApps, lightTone=0, lightLevel=3;
  HomeOrder home;
  uint8_t action(unsigned key) const { return key==0 ? shortcut : key==1 ? triple : hold; }
  uint8_t &action(unsigned key) { return key==0 ? shortcut : key==1 ? triple : hold; }
  bool textOnly() const { return speech&1; }
  bool pushToTalk() const { return speech&2; }
  bool valid() const {
    return schema == 5 && home.valid() && swipes<SwipeCount && lightTone<3 && lightLevel>=1 && lightLevel<=3 &&
      !name[24] && watchName(name,strlen(name)) && !city[32] &&
      latE4 >= -900000 && latE4 <= 900000 && lonE4 >= -1800000 && lonE4 <= 1800000 &&
      alarm < 1440 && face < 10 && color < 5 && zone < timezoneCount && idle < 5 && dark < 5 &&
      volume <= 100 && pixel<=1 && speech<=3 && Buttons::valid(shortcut,targets[0]) &&
      Buttons::valid(triple,targets[1]) && Buttons::valid(hold,targets[2]);
  }
};

constexpr size_t legacyPrefs=offsetof(Options,triple);
constexpr size_t prefsV3=offsetof(Options,home);
constexpr size_t prefsV4=152;
static_assert(legacyPrefs==88 && offsetof(Options,swipes)==129 && prefsV3==132 && sizeof(Options)==156,"Preserve NVS layouts");
inline bool migratePrefs(Options &o) {
  if(o.schema==4){
    // The last byte was padding. Never interpret it as a new widget.
    if(o.home.pages[18] || strpbrk(o.home.pages,"PT"))return false;
    o.home.pages[19]=o.home.pages[20]=0;
    o.schema=5;
    return o.valid();
  }
  if(o.face>=8)return false;
  if(o.schema==1) {
    if(o.face>=4 || o.shortcut>=4)return false;
    if(o.speech>3)o.speech=0; // Padding on early releases
    o.triple=Buttons::Menu;
    o.hold=Buttons::Quiet;
    memset(o.targets,0,sizeof(o.targets));
  } else if(o.schema!=2 && o.schema!=3)return false;
  if(o.schema<3){o.swipes=QuickApps;o.lightTone=0;o.lightLevel=3;}
  o.home={};
  o.schema=5;
  return o.valid();
}
// Intervals fit a signed millisecond difference, including at the millis() rollover.
inline uint32_t syncDelay(bool weather, bool economy, uint8_t failures) {
  if (!failures) return weather && !economy ? 3600000u : 86400000u;
  const uint32_t retry=(economy ? 300000u : 60000u) << (failures>6 ? 6 : failures-1);
  return retry<3600000u ? retry : 3600000u;
}

struct Chrono {
  int64_t accumulated = 0, start = 0, split = 0, timer = 0, left = 0;
  bool running = false;
  uint32_t minutes = 5;
  int32_t alarmDay = -1, alarmMinute = -1;
  enum Bell { None, Timer, Alarm, Timed, Handset } bell = None;
  int64_t rang = 0;
  int64_t elapsed(int64_t now) const { return accumulated + (running ? now - start : 0); }
  void toggle(int64_t now) {
    accumulated = elapsed(now);
    start = now;
    running = !running;
  }
  void lapOrReset(int64_t now) {
    if (running) split = elapsed(now);
    else accumulated = split = 0;
  }
  void countdown(int64_t now) {
    if (timer) { left = timer > now ? timer - now : 0; timer = 0; }
    else { timer = now + (left ? left : minutes*60000); left = 0; }
  }
  void tick(int64_t now, const Options &o, const tm *local) {
    if (bell != None && now - rang >= 60000) bell = None;
    if (timer && now >= timer) { timer = left = 0; bell = Timer; rang = now; }
    if (!o.daily || alarmMinute!=o.alarm) {alarmDay=-1;alarmMinute=o.alarm;}
    if (local && o.daily && local->tm_hour*60 + local->tm_min == o.alarm) {
      const int day = local->tm_year*366 + local->tm_yday;
      if (alarmDay != day) { alarmDay = day; bell = Alarm; rang = now; }
    }
  }
  uint32_t wakeIn(int64_t now, uint32_t normal) const {
    if (timer && timer <= now) return 1;
    return timer && (!normal || timer - now < normal) ? uint32_t(timer - now) : normal;
  }
};

// Slowly adapting local behaviour. No audio or identifying events enter this state.
struct Traits {
  uint32_t seed = 0, day = 0, greeted = 0;
  uint16_t motion = 0, pats = 0, talks = 0;
  uint8_t bedtime = 22, evening = 0;
  float night = 22;
  void notice(int hour) {
    if (hour>=19 && hour<24 && hour>evening) evening=hour;
  }
  bool morning(int hour) {
    if (!day || day==greeted || hour<6 || hour>=12) return false;
    greeted=day;
    return true;
  }
  float energy = .5f, trust = .5f, curiosity = .5f, calm = .5f;
  static float clamp(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
  void nextDay(uint32_t today) {
    if (today<=day) return;
    if (day) {
      auto update = [](float &v, float t) { v = clamp(.965f*v + .035f*clamp(t)); };
      update(energy, motion / 70.f);
      update(trust, (pats + 2*talks)/24.f);
      update(curiosity, talks/8.f);
      update(calm, 1.f-motion/120.f);
      if (evening>=19) {
        night=.88f*night+.12f*(evening+.55f);
        bedtime=uint8_t(night+.5f);
        if (bedtime>23) bedtime=23;
      }
      evening=0;
      pats = talks = motion = 0;
    }
    day = today;
  }
};

// A caption reaches the board before synthesized audio. Also works on
// unstructured transcripts, without sending sentiment or voice anywhere.
enum class Tone : uint8_t { Calm, Joyful, Question, Gentle, Excited };
inline Tone inflection(const char *caption) {
  if (!caption || !caption[0]) return Tone::Calm;
  char sample[156]={' '};
  size_t n=1;
  bool ask=false,excited=false;
  for (;*caption && n<sizeof(sample)-2;++caption) {
    auto c=uint8_t(*caption);
    if (c=='?') ask=true;
    if (c=='!') excited=true;
    if (c>='A' && c<='Z') c+='a'-'A';
    if (c<128 && (c<'a' || c>'z')) c=' ';
    if (c!=' ' || sample[n-1]!=' ') sample[n++]=char(c);
  }
  sample[n++]=' ';sample[n]=0;
  auto contains=[&](const char *phrase){return bool(strstr(sample,phrase));};
  if (contains(" ho sento ") || contains(" greu ") || contains(" perdó ") || contains(" trist") ||
      contains(" error ") || contains(" unfortunately ") || contains(" sorry ") || contains(" lo siento ") ||
      contains(" preocupa") || contains(" mi dispiace ") || contains(" riposa ") || contains(" descansa ") ||
      contains(" bona nit ") || contains(" good night ") || contains(" buenas noches ") || contains(" buonanotte ")) return Tone::Gentle;
  if (ask) return Tone::Question;
  if (contains(" felicitats ") || contains(" congratulations ") || contains(" felicidades ") || contains(" auguri ") ||
      contains(" visca ") || contains(" wow ") || contains(" fantàstic") || contains(" increïble")) return Tone::Excited;
  if (excited || contains(" gràcies ") || contains(" bon dia ") || contains(" thanks ") || contains(" thank you ") ||
      contains(" happy ") || contains(" great ") || contains(" gracias ") || contains(" grazie ") ||
      contains(" buongiorno ") || contains(" buenos días ") || contains(" good morning ") || contains(" perfecte ")) return Tone::Joyful;
  return Tone::Calm;
}
enum Mood { Idle, Drowsy, Curious, Joy, Reading, Orbit, Spark, Listening, Thinking, Speaking, Oops, Sunrise, Bubbles, Stargaze, Hum };
struct Spirit {
  Traits traits;
  uint32_t lastMotion = 0, next = 0, previous = 0;
  Mood mood = Idle;
  uint32_t random() {
    uint32_t x = traits.seed;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return traits.seed = x;
  }
  void react(Mood value, uint32_t ms, uint32_t hold) {
    previous = ms;
    next = ms + hold;
    mood = value;
  }
  void tick(uint32_t ms, int hour, int battery, uint32_t motion, bool touch, bool linked) {
    const bool moved = lastMotion != motion;
    lastMotion = motion;
    if (touch || moved) traits.notice(hour);
    if (touch) {
      if (traits.pats < 1000) ++traits.pats;
      return react(Joy, ms, 1700);
    }
    if (moved && traits.motion < 1000) ++traits.motion;
    if (next && int32_t(ms-next) < 0) return;
    if (moved) return react(Curious, ms, 1400);
    // Compact two-layer network with hand-set weights, perturbed by a per-device PRNG.
    const float x[6] = {float(hour >= traits.bedtime || (hour >= 0 && hour < 7)), float(battery >= 0 && battery < 18),
                        traits.trust, traits.energy, float(linked), traits.calm};
    static constexpr float weights[4][7] = {
      {1.8f,1.5f,0,-.7f,0,.4f,-.5f}, {-.5f,-.4f,1,.4f,.7f,0,-.6f},
      {-1,-1,.3f,1.3f,.2f,-.4f,0}, {0,.1f,.2f,-.6f,.2f,1,-.2f}
    };
    float h[4];
    for (int i=0;i<4;i++) {
      float sum = weights[i][6];
      for (int j=0;j<6;j++) sum += weights[i][j]*x[j];
      h[i] = tanhf(sum);
    }
    float score[] = {.66f,1.6f*h[0],.72f*h[1]+.28f*h[2],.55f*h[1]+.26f*traits.curiosity,
                     h[3]-.24f, h[2]-.16f, .5f*h[2]+.3f*h[1]-.12f};
    unsigned chosen = 0;
    for (unsigned i=0;i<7;i++) {
      score[i] += (random()%1000)*.0008f;
      if (score[i] > score[chosen]) chosen = i;
    }
    auto wish=Mood(chosen);
    if (battery<0 || battery>18) {
      auto choice=random()%100;
      if (hour>=7 && hour<=10 && choice<28) wish=Sunrise;
      else if (hour>=19 && choice<21) wish=Stargaze;
      else if (wish!=Drowsy && choice>=77) wish=choice>88 ? Bubbles : Hum;
    }
    react(wish,ms,2600+random()%3700);
  }
};

inline bool validTime(time_t value) { return value >= 1704067200LL && value < 4102444800LL; }
// Wall-clock editor, independent from the monotonic stopwatch. Conversion
// is performed in the selected POSIX zone, including its DST transitions.
struct LocalClock {
  enum Field { Hour, Minute, Day, Month, Year, Zone };
  int hour=12,minute=0,day=1,month=1,year=2026,zone=0;
  static int cycle(int n,int d,int size,int first=0) {
    return first+(n-first+d+size)%size;
  }
  int days() const {
    static constexpr int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return month==2 && !(year%4) && (year%100 || !(year%400)) ? 29 : lengths[month-1];
  }
  void adjust(int index,int d) {
    if (d!=1 && d!=-1) return;
    switch(index) {
      case Hour:hour=cycle(hour,d,24);break;
      case Minute:minute=cycle(minute,d,60);break;
      case Day:day=cycle(day,d,days(),1);break;
      case Month:month=cycle(month,d,12,1);break;
      case Year:year=cycle(year,d,76,2024);break;
      case Zone:zone=cycle(zone,d,timezoneCount);break;
      default:return;
    }
    const int limit=days();
    if (day>limit) day=limit;
  }
  void load(time_t now,int z) {
    *this=LocalClock{};
    zone=z;
    tm local{};
    if (validTime(now) && localtime_r(&now,&local)) {
      hour=local.tm_hour; minute=local.tm_min;
      day=local.tm_mday; month=local.tm_mon+1; year=local.tm_year+1900;
    }
  }
  time_t epoch() const {
    tm value{};
    value.tm_year=year-1900;value.tm_mon=month-1;value.tm_mday=day;
    value.tm_hour=hour;value.tm_min=minute;value.tm_isdst=-1;
    const auto utc=mktime(&value);
    // Reject a skipped hour in spring rather than silently normalising it.
    tm round{};
    if (!validTime(utc) || !localtime_r(&utc,&round) || round.tm_year!=year-1900 ||
        round.tm_mon!=month-1 || round.tm_mday!=day || round.tm_hour!=hour ||
        round.tm_min!=minute) return 0;
    return utc;
  }
};

inline bool due(uint32_t now, uint32_t at) { return int32_t(now - at) >= 0; }
inline uint8_t weatherIcon(int code) {
  return code <= 0 ? 1 : code <= 2 ? 0 : code <= 48 ? 2 : 3;
}
}
