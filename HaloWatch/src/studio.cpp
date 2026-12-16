#include "studio_store.h"
#include "device.h"
#include <new>
#include <mutex>

namespace Studio {
uint32_t checksum(const void *p,size_t n) {
  auto *data=static_cast<const uint8_t *>(p);
  uint32_t crc=0xffffffff;
  while(n--) {
    crc^=*data++;
    for(int j=0;j<8;++j)crc=(crc>>1)^(crc&1 ? 0xedb88320u:0);
  }
  return ~crc;
}
namespace {
using Files::Buffer;
constexpr uint32_t guardMs=450,reviewMs=45000,transferMs=15000;
struct Entry {
  Buffer body;
  Mini::State saved;
  uint32_t serial=0,due=0;
  bool dirty=false,error=false;
};
enum Phase { Idle, Receiving, Ready, Parsing, Review, Apply, Writing, Done };
struct Transfer {
  Phase phase=Idle;
  Link link{};
  char op=0;
  uint32_t token=0,time=0,crc=0;
  unsigned size=0,position=0,slot=0,hidden=0;
  bool cancelled=false;
  Buffer data;
  Mini::Info app;
  Pet::Info pet;
  Ticket ticket;
  char replies[Mini::slots+3][replySize]{};
  unsigned sent=0,lines=0;
  void reset() {
    data.reset();
    phase=Idle;cancelled=false;
    lines=sent=position=size=slot=hidden=0;crc=token=0;op=0;
    ticket={};app={};pet={};
  }
  void result(const char *code,Phase next=Done) {
    sent=0;lines=1;phase=next;time=millis();
    snprintf(replies[0],replySize,"@%08lx%s",(unsigned long)token,code);
  }
};
struct Desk {
  Catalog index;
  bool retry=false;
  uint32_t mountAt=0;
  Entry slot[Mini::slots];
  Buffer pet;
  Transfer tx;
  Mini::Session run;
  int active=-1;
  Mini::Program *app=nullptr;
};
Desk *desk;
std::mutex mutex;
using Guard=std::lock_guard<std::mutex>;
std::atomic<uint32_t> generation;
struct FreeProgram {
  void operator()(Mini::Program *p) const {p->~Program();free(p);}
};
using Parser=std::unique_ptr<Mini::Program,FreeProgram>;
Parser parser() {
  void *p=ps_malloc(sizeof(Mini::Program));
  return Parser(p ? new(p) Mini::Program():nullptr);
}
bool hex(const char *p,unsigned width,uint32_t &out) {
  out=0;
  for(unsigned i=0;i<width;++i) {
    auto v=Mini::digit(p[i]);
    if(v<0)return false;
    out=(out<<4)|unsigned(v);
  }
  return true;
}
void mount() {
  if(desk->retry && !Mica::due(millis(),desk->mountAt))return;
  if(!Files::lock())return;
  // A transient read or allocation failure is not proof of corruption.
  // Never offer to delete a valid slot on account of memory pressure.
  const auto retry=[](bool cleaned) {
    Files::unlock(cleaned);
    for(auto &entry:desk->slot)entry=Entry{};
    desk->pet.reset();
    desk->retry=true;
    desk->mountAt=millis()+5000;
  };
  const bool cleaned=Files::sweep();
  Catalog index;
  // Do not publish partially loaded slots. No input can open them before
  // index.available is true. App state and source are verified together.
  for(unsigned i=0;i<=menuSlot;++i) {
    Files::Record record;
    auto read=Files::load(i,record);
    if(read==Files::Missing)continue;
    if(read==Files::Retry)return retry(cleaned);
    bool ok=read==Files::Ok;
    if(ok && i==menuSlot) {
      auto hidden=Files::read16(record.body.get());
      ok=!(hidden&~Mini::hideable);
      if(ok)index.hidden=uint16_t(hidden);
    } else if(ok && i==petSlot) {
      ok=Pet::read(record.body.get(),record.size,record.crc,index.pet);
      if(ok)desk->pet=std::move(record.body);
    } else if(ok) {
      auto p=parser();
      if(!p)return retry(cleaned);
      ok=p->load(record.body.get(),record.size,record.crc) && p->valid(record.saved);
      for(unsigned j=0;j<i && ok;++j)
        if(!strcmp(index.apps[j].id,p->info.id))ok=false;
      if(ok) {
        index.apps[i]=p->info;
        desk->slot[i].body=std::move(record.body);
        desk->slot[i].saved=record.saved;
      }
    }
    if(!ok)index.damaged|=uint16_t(1u<<i);
  }
  Files::unlock(cleaned);
  Guard hold(mutex);
  index.available=true;desk->retry=false;
  desk->index=index;
  ++generation;
}
bool save(bool force) {
  if(!desk || !desk->index.available)return true;
  for(unsigned i=0;i<Mini::slots;++i) {
    auto &entry=desk->slot[i];
    Mini::State state;
    uint32_t version;
    {
      Guard hold(mutex);
      if(!entry.dirty || (!force && !Mica::due(millis(),entry.due)))continue;
      state=entry.saved;
      version=entry.serial;
    }
    if(!Files::lock())return false;
    const bool ok=Files::put(i,entry.body.get(),desk->index.apps[i].bytes,state);
    Files::unlock(true);
    Guard hold(mutex);
    if(version==entry.serial) {
      entry.dirty=entry.error=!ok;
      if(!ok)entry.due=millis()+30000;
    }
    if(!ok)return false;
  }
  return true;
}
void inventory(Transfer &t) {
  const auto &idx=desk->index;
  unsigned count=0;
  for(const auto &item:idx.apps)if(item.bytes)++count;
  const unsigned long token=t.token;
  t.sent=t.lines=0;
  snprintf(t.replies[t.lines++],replySize,"@%08lxH|%u|%u|%u|%u|%u|%u|%u|%u|%u|%u",token,
      unsigned(idx.hidden),Files::available(),Files::heapFree(),Files::lowest(),Files::psram(),
      count,unsigned(!!idx.pet.bytes),unsigned(Files::simulated),unsigned(idx.available),unsigned(idx.damaged));
  for(unsigned slot=0;slot<Mini::slots;++slot) {
    const auto &app=idx.apps[slot];
    if(!app.bytes)continue;
    snprintf(t.replies[t.lines++],replySize,"@%08lxA|%u|%s|%u|%u|%08lx|%s|%u",token,slot,app.id,
        unsigned(app.revision),unsigned(app.bytes),(unsigned long)app.crc,app.title,unsigned(app.tint));
  }
  if(idx.pet.bytes) {
    const auto &pet=idx.pet;
    snprintf(t.replies[t.lines++],replySize,"@%08lxP|%u|%08lx|%u|%s",token,unsigned(pet.bytes),
        (unsigned long)pet.crc,unsigned(pet.frames),pet.name);
  }
  snprintf(t.replies[t.lines++],replySize,"@%08lx=",token);
}
// Only the loop task parses or writes files. The lock protects short transfers
// of ownership and snapshots, never a flash read, file commit or radio write.
const char *prepare(Transfer &t) {
  const auto &idx=desk->index;
  if(t.op=='?'){inventory(t);return nullptr;}
  if(!idx.available)return "!storage";
  if(recordings_state()!=RecordingState::Idle || Mica::otaPending)return "!busy";
  if(t.op=='M')return nullptr;
  auto &ticket=t.ticket;
  ticket.token=t.token;ticket.crc=t.crc;
  ticket.bytes=uint16_t(t.size);
  if(t.op=='-') {
    ticket.slot=uint8_t(t.slot);
    ticket.kind=t.slot==petSlot?Kind::Restore:Kind::Remove;
    if(idx.damaged&(1u<<t.slot)) {
      if(t.crc)return "!stale";
      snprintf(ticket.title,sizeof(ticket.title),"#%u",t.slot+1);
      return nullptr;
    }
    if(t.slot==petSlot) {
      if(!idx.pet.bytes || idx.pet.crc!=t.crc)return "!stale";
      ticket.bytes=idx.pet.bytes;
      strcpy(ticket.title,idx.pet.name);
    } else {
      const auto &app=idx.apps[t.slot];
      if(!app.bytes || app.crc!=t.crc)return "!stale";
      ticket.bytes=app.bytes;ticket.revision=app.revision;ticket.color=app.tint;
      strcpy(ticket.title,app.title);strcpy(ticket.id,app.id);
      memcpy(ticket.icon,app.icon,8);
    }
    return nullptr;
  }
  if(t.size+Files::header+4096u>Files::available())return "!space";
  if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
  if(t.op=='P') {
    if(!Pet::read(t.data.get(),t.size,t.crc,t.pet) || strchr(t.pet.name,'|'))return "!format";
    if(idx.pet.bytes && idx.pet.crc==t.crc)return "!same";
    ticket.kind=Kind::Adopt;ticket.slot=petSlot;t.slot=petSlot;
    strcpy(ticket.title,t.pet.name);
    return nullptr;
  }
  auto p=parser();
  if(!p)return "!ram";
  if(!p->load(t.data.get(),t.size,t.crc))return "!format";
  t.app=p->info;
  int empty=-1;
  ticket.kind=Kind::Install;
  for(unsigned i=0;i<Mini::slots;++i) {
    const auto &entry=idx.apps[i];
    if(!entry.bytes && empty<0 && !(idx.damaged&(1u<<i)))empty=int(i);
    if(!strcmp(t.app.id,entry.id)) {
      if(entry.revision>=t.app.revision)return "!version";
      ticket.kind=Kind::Upgrade;
      empty=int(i);
      break;
    }
  }
  if(empty<0)return "!slots";
  t.slot=unsigned(empty);ticket.slot=uint8_t(empty);
  ticket.revision=t.app.revision;ticket.color=t.app.tint;
  strcpy(ticket.title,t.app.title);strcpy(ticket.id,t.app.id);
  memcpy(ticket.icon,t.app.icon,8);
  return nullptr;
}
const char *commit(Transfer &t) {
  if(Mica::otaPending || Mica::closing || Mica::locked || !Files::lock())return "!busy";
  bool ok=false;
  if(t.op=='M') {
    uint8_t data[2];Files::write16(data,t.hidden);
    ok=Files::put(menuSlot,data,2);
  } else if(t.op=='-')ok=Files::drop(t.slot);
  else ok=Files::put(t.slot,t.data.get(),t.size);
  Files::unlock(true);
  if(!ok)return "!storage";
  const bool petAction=t.op!='M' && t.slot==petSlot;
  bool resetName=false;
  auto prefs=Mica::options();
  {
    Guard hold(mutex);
    auto &idx=desk->index;
    if(t.op=='M') {
      idx.hidden=uint16_t(t.hidden);
      idx.damaged&=~(1u<<menuSlot);
    } else {
      idx.damaged&=~(1u<<t.slot);
      if(petAction) {
        resetName=!strcmp(prefs.name,idx.pet.name);
        desk->pet=std::move(t.data);idx.pet=t.pet;
      } else {
        auto &slot=desk->slot[t.slot];
        slot=Entry{};
        slot.body=std::move(t.data);
        idx.apps[t.slot]=t.app;
      }
    }
    ++generation;
  }
  if(petAction && (t.op=='P' || resetName)) {
    memset(prefs.name,0,sizeof(prefs.name));
    strcpy(prefs.name,t.op=='P'?t.pet.name:"Mica");
    if(t.op=='P'){prefs.pixel=1;prefs.face=0;}
    Mica::change(prefs);
  }
  return "+";
}
} // namespace

bool begin() {
  if(desk)return true;
  void *memory=ps_malloc(sizeof(Desk));
  if(!memory)return false;
  desk=new(memory) Desk{};
  return true;
}
uint32_t revision(){return generation;}
void catalog(Catalog &out) {
  Guard hold(mutex);
  out=desk ? desk->index : Catalog{};
}
bool flush(){return save(true);}
bool busy(){
  Guard hold(mutex);
  return desk && desk->tx.phase!=Idle && desk->tx.phase!=Done;
}

// @, verb, eight hex nonce digits, then verb-specific fields. Only a
// continuation carries binary data, starting after its four-digit offset.
bool input(Link source,const void *frame,size_t bytes) {
  if(!desk || !frame || bytes<10 || bytes>chunkSize+14 || Mica::locked || Mica::closing)return false;
  const auto *p=static_cast<const char *>(frame);
  uint32_t token;
  if(*p!='@' || !hex(p+2,8,token) || !token)return false;
  const auto op=p[1];
  Guard hold(mutex);
  auto &t=desk->tx;
  const uint32_t now=millis();
  if(op=='X') {
    if(bytes!=10 || source!=t.link || t.token!=token)return false;
    t.cancelled=true;
    return true;
  }
  if(op==':' || op=='=') {
    if(t.phase!=Receiving || source!=t.link || token!=t.token || t.cancelled || now-t.time>=transferMs)return false;
    uint32_t offset;
    if(op=='=') {
      if(bytes!=10 || t.position!=t.size)return false;
      t.phase=Ready;
    } else {
      if(bytes<=14 || !hex(p+10,4,offset) || offset!=t.position || bytes-14>t.size-t.position)return false;
      memcpy(t.data.get()+t.position,p+14,bytes-14);
      t.position+=unsigned(bytes-14);
    }
    t.time=now;
    return true;
  }
  if(t.phase!=Idle)return false;
  if(op=='?') {
    if(bytes!=10)return false;
  } else if(op=='-') {
    if(bytes!=19 || p[10]<'0' || p[10]>'0'+int(petSlot) || !hex(p+11,8,t.crc))return false;
    t.slot=unsigned(p[10]-'0');
  } else if(op=='M') {
    uint32_t mask;
    if(bytes!=13 || !hex(p+10,3,mask) || (mask&~Mini::hideable))return false;
    t.hidden=mask;
  } else if(op=='+') {
    uint32_t size;
    if(bytes!=23 || (p[10]!='A' && p[10]!='P') || !hex(p+11,4,size) ||
       !Files::validSize(p[10]=='P'?petSlot:0,size) || !hex(p+15,8,t.crc))return false;
    t.data=Files::allocate(size);
    if(!t.data)return false;
    t.size=size;t.position=0;
  } else return false;
  t.phase=op=='+'?Receiving:Ready;
  t.op=op=='+'?p[10]:op;
  t.link=source;t.token=token;t.time=now;
  return true;
}
bool response(Link source,char (&out)[replySize]) {
  if(!desk)return false;
  Guard hold(mutex);
  auto &t=desk->tx;
  if((t.phase!=Done && t.phase!=Review) || t.cancelled || t.link!=source || t.sent>=t.lines)return false;
  strcpy(out,t.replies[t.sent++]);
  if(t.phase==Done && t.sent==t.lines)t.reset();
  return true;
}
void cancel(Link source) {
  if(!desk)return;
  Guard hold(mutex);
  auto &t=desk->tx;
  if(t.phase!=Idle && source==t.link)t.cancelled=true;
}
bool pending(Ticket &out) {
  if(!desk || Mica::locked || Mica::closing)return false;
  Guard hold(mutex);
  auto &t=desk->tx;
  if(t.phase!=Review || t.cancelled || millis()-t.time>=reviewMs)return false;
  out=t.ticket;
  return true;
}
bool decide(uint32_t token,bool accept) {
  if(!desk || Mica::locked || Mica::closing)return false;
  Guard hold(mutex);
  auto &t=desk->tx;
  if(t.phase!=Review || t.token!=token || t.cancelled || millis()-t.time<guardMs ||
     millis()-t.time>=reviewMs)return false;
  if(accept)t.phase=Apply;
  else t.result("!declined");
  return true;
}
void poll() {
  if(!desk)return;
  if(!desk->index.available && recordings_state()==RecordingState::Idle)mount();
  auto &t=desk->tx;
  bool process=false,write=false;
  {
    Guard hold(mutex);
    const auto age=millis()-t.time;
    if(t.phase!=Idle && (t.cancelled || Mica::locked || Mica::closing ||
       (t.phase==Done && age>=transferMs)))t.reset();
    if(t.phase==Receiving && age>=transferMs)t.result("!timeout");
    if(t.phase==Review && age>=reviewMs)t.result("!timeout");
    if(t.phase==Ready) {t.phase=Parsing;process=true;}
    if(t.phase==Apply) {t.phase=Writing;write=true;}
  }
  if(process) {
    auto issue=prepare(t);
    Guard hold(mutex);
    if(t.cancelled || Mica::locked || Mica::closing)t.reset();
    else if(issue)t.result(issue);
    else if(t.op=='?') {t.phase=Done;t.time=millis();}
    else if(t.op=='M') {t.phase=Writing;write=true;}
    else if(int(t.slot)==desk->active)t.result("!active");
    else {t.result("?",Review);t.ticket.stamp=t.time;}
  }
  if(write) {
    auto result=commit(t);
    Guard hold(mutex);
    if(t.cancelled)t.reset();
    else t.result(result);
  }
  save(false);
}

bool open(unsigned slot) {
  if(!desk || slot>=Mini::slots || Mica::locked)return false;
  auto p=parser();
  if(!p)return false;
  const uint8_t *raw;
  Mini::Info info;
  {
    Guard hold(mutex);
    if(!desk->index.available || desk->active>=0 || !desk->index.apps[slot].bytes ||
       (desk->tx.phase>=Review && desk->tx.phase<=Writing))return false;
    desk->active=int(slot);
    raw=desk->slot[slot].body.get();
    info=desk->index.apps[slot];
  }
  // Active pins this immutable source until close(), even if an install
  // request arrives in the middle of parsing.
  const bool valid=p->load(raw,info.bytes,info.crc);
  Guard hold(mutex);
  if(!valid) {desk->active=-1;return false;}
  desk->app=p.release();
  desk->run={};
  desk->run.state=desk->slot[slot].saved;
  desk->run.entered=millis();
#ifdef ARDUINO_ARCH_ESP32
  desk->run.seed=esp_random();
#else
  desk->run.seed=millis()|1;
#endif
  return true;
}
bool show(Screen &out,int button) {
  if(!desk)return false;
  Guard hold(mutex);
  if(!desk->app || desk->active<0)return false;
  auto &app=*desk->app;
  auto &entry=desk->slot[desk->active];
  auto &run=desk->run;
  const auto now=millis();
  const bool advanced=run.tick(app,now);
  const bool pressed=!advanced && button>=0 && app.press(run.state,unsigned(button),run.seed);
  if(pressed)run.entered=now;
  const auto &panel=app.page[run.state.page];
  if(advanced || pressed) {
    auto saved=run.state;
    if(panel.seconds)saved.page=0; // a timed page cannot run in the background
    if(entry.saved.page!=saved.page || memcmp(entry.saved.reg,saved.reg,sizeof(saved.reg))) {
      entry.saved=saved;
      entry.dirty=true;
      ++entry.serial;
      entry.due=now+5000;
    }
  }
  const auto left=run.left(panel,now);
  out={};out.storageError=entry.error;
  strcpy(out.title,app.info.title);
  out.count=panel.count;out.color=app.info.tint;out.timed=panel.seconds!=0;
  memcpy(out.icon,panel.icon,8);
  run.format(out.value,panel.value,left);
  run.format(out.detail,panel.detail,left);
  for(unsigned i=0;i<panel.count;++i)strcpy(out.button[i],panel.row[i].label);
  if(panel.meterMax)out.progress=fminf(1,run.state.reg[panel.meter]/float(panel.meterMax));
  else if(panel.seconds)out.progress=1-left/float(panel.seconds);
  return true;
}
void close() {
  if(!desk)return;
  Guard hold(mutex);
  if(desk->active>=0)desk->slot[desk->active].due=millis();
  desk->active=-1;
  Parser previous(desk->app);desk->app=nullptr;
}
bool pose(Pet::Pose &out,Mica::Mood mood,Mica::Tone tone,uint32_t ms,int direction,bool preview) {
  if(!desk)return false;
  Guard hold(mutex);
  auto &t=desk->tx;
  if(!desk->index.available || (preview && (t.phase!=Review || t.cancelled || t.op!='P')))return false;
  const auto &info=preview?t.pet:desk->index.pet;
  if(!info.bytes)return false;
  const auto *raw=preview?t.data.get():desk->pet.get();
  if(!raw)return false;
  Pet::copy(out,info,raw,Pet::frame(info,mood,tone,ms,direction));
  return true;
}
#ifndef ARDUINO_ARCH_ESP32
namespace Fixture {
void reboot() {
  if(desk){close();desk->~Desk();free(desk);desk=nullptr;}
  begin();poll();
}
void damage(unsigned slot) {
  if(slot<=menuSlot && !Files::disk[slot].empty())Files::disk[slot].back()^=0x40;
}
void writeFailure(bool on){Files::failWrite=on;}
void readFailure(int slot){Files::retrySlot=slot;}
void full(bool on){Files::noRoom=on;}
unsigned bytes(){return Files::used();}
}
#endif
} // namespace Studio
