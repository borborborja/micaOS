#pragma once
#include "scene.h"
#include "pet.h"
#include "casa.h"
#include "productivity.h"
#include "portable_wire.h"

namespace Mica::Catalogue { struct Item; }
namespace Studio {
enum class Link : uint8_t { Phone, Panel, Demo, Usb, Catalogue };
constexpr unsigned petSlot=Mini::slots, menuSlot=petSlot+1,firstFace=menuSlot+1,
                   storageSlots=firstFace+Scene::faces;
inline bool isFace(unsigned slot){return slot>=firstFace && slot<storageSlots;}
constexpr size_t replySize=144,chunkSize=158;
struct Catalog {
  Mini::Info apps[Mini::slots],faces[Scene::faces];
  Pet::Info pet;
  uint16_t hidden=0,damaged=0;
  bool available=false;
};
enum class Kind : uint8_t { Install, Upgrade, Remove, Adopt, Restore, Home, Profile, Select, Layout, NetworkNames, NetworkEdit, TaskRead, TaskEdit, Backup, Repository };
enum ProfilePart : uint8_t { Preferences=1, Network=2, Assistant=4 };
struct Ticket {
  Kind kind{};
  uint8_t slot=0;
  bool face=false,graphic=false,seconds=false,local=false;
  uint32_t bytes=0;
  uint16_t revision=0;
  uint32_t token=0,stamp=0,crc=0;
  char host[81]{};
  uint16_t port=0;
  bool tls=true;
  uint8_t controls=0,entities=0,parts=0,trustedNetworks=0;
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
bool portableReady();
Mica::Portable::Code restoreRecord(unsigned slot,const uint8_t *raw,unsigned n,bool secrets);
uint32_t revision();
void catalog(Catalog &out);
bool submit(const Mica::Catalogue::Item &item,const uint8_t *bytes,size_t size,uint32_t token);
bool input(Link source,const void *frame,size_t bytes);
bool response(Link source,char (&out)[replySize]);
void cancel(Link source);
bool busy();
bool pending(Ticket &out);
bool decide(uint32_t token,bool accept);
bool open(unsigned slot);
// These two handlers share Studio's ownership, storage and uninstallation.
bool readTimer(Productivity::Timer &out,uint64_t now,time_t utc);
bool writeTimer(const Productivity::Timer &next,uint64_t now,time_t utc);
bool readTasks(Productivity::List &out,uint32_t &version);
bool writeTasks(const Productivity::List &list,uint32_t version);
bool widgetAvailable(char code);
Mica::HomeOrder visible(const Mica::HomeOrder &order,bool pin);
int homeSlot(bool pinnedOnly=false);
bool openHome(unsigned slot,Casa::View &out);
bool readHome(Casa::Profile &out);
unsigned homeCount();
bool pinHome(bool pinned);
bool saveLayout(const Mica::HomeOrder &order,unsigned face);
bool show(Screen &out,int button=-1);
// Active graphic apps are owned by the UI task until close(). Faces are
// copied on a revision change, so deletion cannot invalidate a DMA snapshot.
const Scene::Program *graphic(Scene::Session &session);
bool action(Scene::Session &session,const Scene::Data &data,int x,int y,Scene::Route &out);
bool faceInfo(unsigned dial,Mini::Info &info);
bool copyFace(unsigned dial,const Mini::Info &info,uint8_t *out);
uint16_t faceMask(bool *ready=nullptr);
bool useFace(Mica::Options &options,unsigned dial);
unsigned nextFace(unsigned dial,int direction);
int findApp(const char *id);
void close();
bool smoothPet();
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
