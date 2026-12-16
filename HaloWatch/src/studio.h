#pragma once
#include "mini.h"
#include "pet.h"
#include "casa.h"

namespace Studio {
enum class Link : uint8_t { Phone, Panel, Demo, Usb };
constexpr unsigned petSlot=Mini::slots, menuSlot=petSlot+1;
constexpr size_t replySize=144,chunkSize=158;
struct Catalog {
  Mini::Info apps[Mini::slots];
  Pet::Info pet;
  uint16_t hidden=0,damaged=0;
  bool available=false;
};
enum class Kind : uint8_t { Install, Upgrade, Remove, Adopt, Restore, Home, Profile };
enum ProfilePart : uint8_t { Preferences=1, Network=2, Assistant=4 };
struct Ticket {
  Kind kind{};
  uint8_t slot=0;
  uint16_t bytes=0,revision=0;
  uint32_t token=0,stamp=0,crc=0;
  char host[81]{};
  uint16_t port=0;
  bool tls=true;
  uint8_t controls=0,entities=0,parts=0;
  char title[25]{},id[13]{};
  uint8_t color=0,icon[8]{};
};
// Registered once at boot. Only the authenticated Phone link can submit
// a profile. Parsing, flash I/O and consent run outside the BLE callback.
struct ProfileAdapter {
  bool (*info)(char *,size_t);
  bool (*review)(const char *,size_t,Ticket &);
  bool (*apply)(const char *,size_t);
};
void bindProfile(const ProfileAdapter &adapter);
struct Screen {
  char title[23]{},value[48]{},detail[48]{},button[3][19]{};
  uint8_t icon[8]{},color=0,count=0;
  float progress=-1;
  bool storageError=false,timed=false;
};
uint32_t checksum(const void *p,size_t n);
bool begin();
void poll();
bool flush();
uint32_t revision();
void catalog(Catalog &out);
bool input(Link source,const void *frame,size_t bytes);
bool response(Link source,char (&out)[replySize]);
void cancel(Link source);
bool busy();
bool pending(Ticket &out);
bool decide(uint32_t token,bool accept);
bool open(unsigned slot);
int homeSlot(bool pinnedOnly=false);
bool openHome(unsigned slot,Casa::View &out);
bool readHome(Casa::Profile &out);
bool pinHome(bool pinned);
bool show(Screen &out,int button=-1);
void close();
bool pose(Pet::Pose &out,Mica::Mood mood,Mica::Tone tone,uint32_t ms,int direction,bool preview=false);
#ifndef ARDUINO_ARCH_ESP32
namespace Fixture {
void reboot();
void damage(unsigned slot);
void writeFailure(bool on);
void readFailure(int slot);
void full(bool on);
unsigned bytes();
}
#endif
}
