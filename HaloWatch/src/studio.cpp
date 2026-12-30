#include "studio_store.h"
#include "portable_wire.h"
#include "backup.h"
#include "catalogue.h"
#include "device.h"
#include <new>
#include <mutex>

namespace Studio {
static bool writeLayout(const Mica::HomeOrder &order,unsigned face);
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
  unsigned nativeSize=0;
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
  char keyVersion=0;
  Buffer data;
  // Bound to the exact index entry, before a local download is offered on screen.
  char expectedId[13]{},expectedTitle[25]{};
  uint16_t expectedVersion=0;
  Mini::Info app;
  Pet::Info pet;
  Casa::View home;
  Mini::State saved;
  Ticket ticket;
  static_assert(Productivity::limit+2>=Mini::slots+Scene::faces+petCount+2 && Productivity::rowBytes+12<=replySize);
  char replies[Productivity::limit+2][replySize]{};
  unsigned sent=0,lines=0;
  void reset() {
    data.reset();
    if(op=='N' || op=='W' || op=='J' || op=='T' || op=='Q' || op=='Y')Casa::wipe(replies,sizeof(replies));
    phase=Idle;cancelled=false;keyVersion=0;
    lines=sent=position=size=slot=hidden=0;crc=token=0;op=0;
    expectedId[0]=expectedTitle[0]=0;expectedVersion=0;
    ticket={};app={};pet={};home=Casa::emptyView;saved={};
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
  Buffer pets[petCount],dials[Scene::faces];
  Scene::Program *graphic=nullptr;
  Transfer tx;
  Mini::Session run;
  int active=-1,homeAt=-1,focusAt=-1,tasksAt=-1;
  bool saving=false,timerLoaded=false;
  Productivity::Timer timer;
  unsigned homeSize=0;
  Casa::View home;
  Mini::Program *app=nullptr;
};
Desk *desk;
ProfileAdapter profile{};
std::mutex mutex;
using Guard=std::lock_guard<std::mutex>;
std::atomic<uint32_t> generation;
struct FreeProgram {
  template<class T> void operator()(T *p) const {p->~T();free(p);}
};
using Parser=std::unique_ptr<Mini::Program,FreeProgram>;
// Keep both validators off the small loop task stack, including at boot.
template<class T=Mini::Program> std::unique_ptr<T,FreeProgram> parser() {
  void *p=ps_malloc(sizeof(T));
  return std::unique_ptr<T,FreeProgram>(p ? new(p) T():nullptr);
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
// Boot and portable restore share the same parsers, including the saved VM
// registers and the native task/timer formats. No flash write before validation.
struct Checked {
  Mini::Info info;
  Pet::Info pet;
  Casa::View home;
  uint16_t hidden=0;
  bool list=false,focus=false,config=false;
};
static Files::Read checkPet(const uint8_t *raw,unsigned n,uint32_t crc,Pet::Info &info){
  auto scratch=n>=4 && raw[3]=='2'?parser<Pet::Scratch>():nullptr;
  if(n>=4 && raw[3]=='2' && !scratch)return Files::Retry;
  return Pet::read(raw,n,crc,info,scratch.get())?Files::Ok:Files::Invalid;
}
Files::Read inspect(unsigned slot,const Files::Record &record,Checked &out){
  auto *raw=record.body.get();
  const auto n=record.size;
  if(slot==menuSlot){
    out.hidden=uint16_t(Files::read16(raw));
    return (out.hidden&~Mini::hideable)?Files::Invalid:Files::Ok;
  }
  if(isPet(slot))return checkPet(raw,n,record.crc,out.pet);
  if(isFace(slot) || Scene::packed(raw,n)){
    auto scene=parser<Scene::Program>();
    if(!scene)return Files::Retry;
    if(!scene->load(raw,n,record.crc) || scene->face!=isFace(slot) || !scene->valid(record.saved))return Files::Invalid;
    out.info=scene->info;
    return Files::Ok;
  }
  auto p=parser();
  if(!p)return Files::Retry;
  out.config=n>=5 && !memcmp(raw,"MHA1\n",5);
  out.list=n>=4 && !memcmp(raw,"MTS1",4);
  out.focus=n>=4 && !memcmp(raw,"MPO1",4);
  if(out.list){
    auto board=parser<Productivity::List>();
    if(!board)return Files::Retry;
    if(!board->parse(raw,n) ||
       !p->load(Mini::tasksManifest,Mini::tasksBytes,checksum(Mini::tasksManifest,Mini::tasksBytes)))return Files::Invalid;
  }else if(out.focus){
    Productivity::Timer timer;
    if(!timer.unpack(raw,n,0,0) ||
       !p->load(Mini::focusManifest,Mini::focusBytes,checksum(Mini::focusManifest,Mini::focusBytes)))return Files::Invalid;
  }else if(out.config){
    Casa::Tail tail;
    if(!Casa::decode(raw,n,out.home,tail) ||
       !p->load(Mini::homeManifest,Mini::homeBytes,checksum(Mini::homeManifest,Mini::homeBytes)))return Files::Invalid;
  }else if(!p->load(raw,n,record.crc) || !p->valid(record.saved))return Files::Invalid;
  out.info=p->info;
  return Files::Ok;
}
bool compatible(const Catalog &index,unsigned slot,const Checked &check){
  if(slot==menuSlot || isPet(slot))return true;
  const auto *list=isFace(slot)?index.faces:index.apps;
  const unsigned pos=isFace(slot)?slot-firstFace:slot;
  // Restoring into an occupied position must not remove another app or face.
  for(unsigned j=0;j<(isFace(slot)?Scene::faces:Mini::slots);++j){
    if(!list[j].id[0])continue;
    if((j==pos)!=(!strcmp(list[j].id,check.info.id)))return false;
  }
  return true;
}
void publishRecord(Catalog &index,unsigned i,Files::Record &record,const Checked &check){
  index.damaged&=uint16_t(~(1u<<i));
  if(i==menuSlot)index.hidden=check.hidden;
  else if(isPet(i)){
    index.mascot(i)=check.pet;
    desk->pets[petNumber(i)]=std::move(record.body);
  }else if(isFace(i)){
    index.faces[i-firstFace]=check.info;
    desk->dials[i-firstFace]=std::move(record.body);
  }else{
    auto &entry=desk->slot[i];
    entry=Entry{};
    if(!strcmp(check.info.id,Mini::homeId)){
      desk->homeAt=int(i);desk->homeSize=check.config?record.size:0;
      desk->home=check.config?check.home:Casa::emptyView;
    }
    if(!strcmp(check.info.id,Mini::tasksId))desk->tasksAt=int(i);
    if(!strcmp(check.info.id,Mini::focusId)){desk->focusAt=int(i);desk->timerLoaded=false;}
    if(check.list || check.focus)entry.nativeSize=record.size;
    index.apps[i]=check.info;entry.body=std::move(record.body);entry.saved=record.saved;
  }
}
void mount() {
  if(desk->retry && !Mica::due(millis(),desk->mountAt))return;
  if(!Files::lock())return;
  // A transient read or allocation failure is not proof of corruption.
  // Never offer to delete a valid slot on account of memory pressure.
  const auto retry=[](bool cleaned) {
    Files::unlock(cleaned);
    for(auto &entry:desk->slot)entry=Entry{};
    for(auto &pet:desk->pets)pet.reset();
    for(auto &face:desk->dials)face.reset();
    desk->retry=true;
    desk->mountAt=millis()+5000;
  };
  const bool cleaned=Files::sweep();
  Catalog index;
  desk->tasksAt=desk->focusAt=desk->homeAt=-1;desk->homeSize=0;desk->home=Casa::emptyView;
  // Until the entire catalog is available no input can open a slot.
  for(unsigned i=0;i<storageSlots;++i) {
    Files::Record record;
    auto read=Files::load(i,record);
    if(read==Files::Missing)continue;
    Checked check;
    if(read==Files::Ok)read=inspect(i,record,check);
    if(read==Files::Retry)return retry(cleaned);
    if(read==Files::Ok && compatible(index,i,check))publishRecord(index,i,record,check);
    else index.damaged|=uint16_t(1u<<i);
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
  const bool all=t.keyVersion=='3';
  const unsigned profiles=all?petCount:1;
  unsigned pets=0;
  for(unsigned i=0;i<profiles;++i)if(idx.mascot(petAt(i)).bytes)++pets;
  snprintf(t.replies[t.lines++],replySize,"@%08lxH|%u|%u|%u|%u|%u|%u|%u|%u|%u|%u%s",token,
      unsigned(idx.hidden),Files::available(),Files::heapFree(),Files::lowest(),Files::psram(),
      count,pets,unsigned(Files::simulated),unsigned(idx.available),unsigned(idx.damaged & (all?0xffff:0x3fff)),all?"|3":"");
  for(unsigned slot=0;slot<Mini::slots;++slot) {
    const auto &app=idx.apps[slot];
    if(!app.bytes)continue;
    // The CRC identifies the installable package for replacement/removal.
    // Casa stores its profile in place of its manifest after provisioning.
    const auto size=int(slot)==desk->homeAt && desk->homeSize ? desk->homeSize:
        desk->slot[slot].nativeSize?desk->slot[slot].nativeSize:unsigned(app.bytes);
    snprintf(t.replies[t.lines++],replySize,"@%08lxA|%u|%s|%u|%u|%08lx|%s|%u%s",token,slot,app.id,
        unsigned(app.revision),size,(unsigned long)app.crc,app.title,unsigned(app.tint),app.graphic?"|2":"");
  }
  for(unsigned j=0;j<Scene::faces;++j) {
    const auto &face=idx.faces[j];
    if(!face.bytes)continue;
    snprintf(t.replies[t.lines++],replySize,"@%08lxF|%u|%s|%u|%u|%08lx|%s|%u|%u",token,j+firstFace,face.id,
        unsigned(face.revision),unsigned(face.bytes),(unsigned long)face.crc,face.title,unsigned(face.tint),
        unsigned(Mica::options().face==4+j));
  }
  for(unsigned i=0;i<profiles;++i){
    const auto &pet=idx.mascot(petAt(i));
    if(!pet.bytes)continue;
    auto *line=t.replies[t.lines++];
    const int n=snprintf(line,replySize,"@%08lxP|%u|%08lx|%u|%s",token,unsigned(pet.bytes),
        (unsigned long)pet.crc,unsigned(pet.frames),pet.name);
    if(all && n>0 && unsigned(n)<replySize)snprintf(line+n,replySize-n,"|%u",petAt(i));
  }
  snprintf(t.replies[t.lines++],replySize,"@%08lx=",token);
}
// Called from the main loop, separately from the generic app inventory.
// Only authorized peers can request the public configuration. No token,
// CA, state or device attributes ever go into a reply or the UI.
const char *homeDetails(Transfer &t) {
  if(desk->homeAt<0)return "!stale";
  const auto &v=desk->home;
  const auto &e=desk->slot[desk->homeAt];
  unsigned long crc=checksum(e.body.get(),desk->homeSize);
  const unsigned long token=t.token;
  t.sent=t.lines=0;
  snprintf(t.replies[t.lines++],replySize,"@%08lxD|%08lx|%u|%u|%u|%u|%u|%u|%s",token,
      crc,desk->homeSize,unsigned(v.tls),unsigned(v.pinned),unsigned(v.count),unsigned(v.custom),unsigned(v.port),v.host);
  for(unsigned i=0;i<v.count;i++) {
    const auto &tile=v.tiles[i];
    snprintf(t.replies[t.lines++],replySize,"@%08lxE|%s|%s|%u",token,tile.entity,tile.label,tile.permission());
  }
  snprintf(t.replies[t.lines++],replySize,"@%08lx=",token);
  return nullptr;
}
uint32_t networkId() {
  const auto wifi=Mica::network();
  return wifi.ssid[0]?checksum(wifi.ssid,strlen(wifi.ssid))|1u:0;
}
uint32_t boundNetwork(const Mini::State &saved){
  return uint32_t(saved.reg[0])|(uint32_t(saved.reg[1])<<16);
}
const char *prepareHome(Transfer &t) {
  if(desk->homeAt<0)return "!stale";
  t.slot=unsigned(desk->homeAt);
  t.app=desk->index.apps[t.slot];
  auto &v=t.home;
  Casa::Tail tail;
  if(!Casa::decode(t.data.get(),t.size,v,tail,true))return "!format";
  const auto network=v.tls?0:networkId();
  if(!v.tls && !network)return "!wifi";
  t.saved.reg[0]=uint16_t(network);t.saved.reg[1]=uint16_t(network>>16);
  if(tail.reuse) {
    const auto &entry=desk->slot[t.slot];
    const auto n=desk->homeSize;
    Casa::View previous;
    Casa::Tail secret;
    uint32_t crc;
    if(!hex(tail.token+1,8,crc) || !n || crc!=checksum(entry.body.get(),n) ||
       !Casa::decode(entry.body.get(),n,previous,secret) || strcmp(v.host,previous.host) ||
       v.port!=previous.port || v.tls!=previous.tls || network!=boundNetwork(entry.saved))return "!origin";
    const auto prefix=unsigned(tail.token-reinterpret_cast<const char *>(t.data.get()));
    const auto total=prefix+secret.size+1+secret.certSize;
    if(total>Casa::maxBytes)return "!format";
    Buffer replacement=Files::allocate(total);
    if(!replacement)return "!ram";
    memcpy(replacement.get(),t.data.get(),prefix);
    memcpy(replacement.get()+prefix,secret.token,total-prefix);
    t.data=std::move(replacement);t.size=total;
    v.custom=previous.custom;
  }
  auto &offer=t.ticket;
  offer.kind=Kind::Home;offer.slot=uint8_t(t.slot);
  offer.color=t.app.tint;offer.entities=v.count;
  strcpy(offer.title,t.app.title);strcpy(offer.id,t.app.id);
  memcpy(offer.icon,t.app.icon,8);
  strcpy(offer.host,v.host);
  offer.port=v.port;offer.tls=v.tls;
  for(unsigned i=0;i<v.count;i++)if(v.tiles[i].control)offer.controls++;
  return nullptr;
}
// K4 describes only the carousel. Include the four content identities so an
// old draft cannot silently pick a different face after reusing a slot.
static uint32_t layoutSnapshot(char (&line)[80]){
  const auto prefs=Mica::options();
  const unsigned pin=!homeCount()?0:homeSlot(true)<0?1:2;
  const auto visible=Studio::visible(prefs.home,pin==2);
  const unsigned face=visible.find(char('0'+prefs.face))>=0?prefs.face:visible.firstClock();
  int n=snprintf(line,sizeof(line),"K|4|%u|%s|%u",face,prefs.home.custom()?visible.pages:"",pin);
  for(unsigned i=0;i<Scene::faces;++i){
    const auto &info=desk->index.faces[i];
    line[n++]=i?',':'|';
    if(info.bytes)n+=snprintf(line+n,sizeof(line)-n,"%08lx",(unsigned long)info.crc);
    else line[n++]='-';
  }
  line[n]=0;
  return checksum(line,n);
}
static const char *layoutChange(Transfer &t,bool apply){
  const auto p=reinterpret_cast<const char *>(t.data.get());
  if(checksum(p,t.size)!=t.crc)return "!crc";
  uint32_t before;
  if(memcmp(p,"L1|",3) || !hex(p+3,8,before) || p[11]!='|' || !Mica::HomeOrder::clock(p[12]) ||
     p[13]!='|' || memchr(p,0,t.size))return "!format";
  Mica::HomeOrder order;
  memcpy(order.pages,p+14,t.size-14);
  if(!order.valid() || order.find(p[12])<0)return "!format";
  char snapshot[80];
  if(before!=layoutSnapshot(snapshot))return "!stale";
  const auto mask=faceMask();
  for(const char *c=order.pages;*c;++c){
    if(Mica::HomeOrder::clock(*c) && !(mask&(1u<<(*c-'0'))))return "!stale";
    if(!widgetAvailable(*c))return "!stale";
  }
  const unsigned face=p[12]-'0';
  if(apply){
    if(recordings_state()!=RecordingState::Idle || desk->active>=0)return "!busy";
    return writeLayout(order,face)?"+":"!storage";
  }
  auto &offer=t.ticket;
  offer.kind=Kind::Layout;offer.color=2;offer.slot=uint8_t(face);
  strcpy(offer.title,order.pages);
  return nullptr;
}
// Deliberate operation, never part of a passive inventory/status request.
// No credential or digest of a saved credential crosses this boundary.
void networkReply(Transfer &t,const Mica::Wireless::View &v){
  t.sent=0;t.lines=v.count+2;
  const bool labels=t.op=='N'?t.keyVersion=='2':t.data.get() && t.data.get()[1]==2;
  snprintf(t.replies[0],replySize,"@%08lxN|%c|%08lx|%u|%u|%u|%u",(unsigned long)t.token,labels?'2':'1',
    (unsigned long)v.revision,unsigned(v.enabled),unsigned(v.last),unsigned(v.state),unsigned(v.count));
  for(unsigned i=0;i<v.count;++i){
    const auto &name=v.names[i];
    auto *line=t.replies[i+1];
    const int prefix=snprintf(line,replySize,"@%08lxW|%u|",(unsigned long)t.token,unsigned(name.secured));
    const auto *p=(const unsigned char *)name.ssid;
    const char *digits="0123456789abcdef";
    auto *out=line+prefix;
    while(*p){*out++=digits[*p>>4];*out++=digits[*p&15];++p;}
    if(labels){*out++='|';*out++=char('0'+name.trust);}
    *out=0;
  }
  snprintf(t.replies[v.count+1],replySize,"@%08lx=",(unsigned long)t.token);
}
const char *networks(Transfer &t,bool commit){
  if(Mica::otaPending || Mica::closing || Mica::locked)return "!busy";
  auto &offer=t.ticket;
  offer.token=t.token;
  offer.color=0;
  if(t.op=='N'){
    offer.kind=Kind::NetworkNames;offer.crc=t.token;
    if(commit)networkReply(t,Mica::Wireless::read());
    return nullptr;
  }
  if(t.size<Mica::Wireless::header || t.data.get()[2]!=0)return "!format";
  if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
  Mica::Wireless::View next;
  if(auto error=Mica::Wireless::update(t.data.get(),t.size,next,commit))return error;
  if(commit)networkReply(t,next);
  else{
    offer.kind=Kind::NetworkEdit;offer.crc=t.crc;offer.bytes=t.size;
    offer.entities=next.count;offer.parts=next.enabled?1:0;
    for(unsigned i=0;i<next.count;i++)if(next.names[i].trust)offer.trustedNetworks++;
    if(next.count)strcpy(offer.host,next.names[0].ssid);
    const auto old=Mica::Wireless::read();
    for(unsigned i=0;i<old.count;i++)if(next.find(old.names[i].ssid)<0)offer.controls++;
  }
  return nullptr;
}
// UI edits and a confirmed transfer share the same transaction. The loop
// will not mutate the slot between the version check and the flash rename.
// No flash call holds the BLE mutex.
bool publish(Buffer raw,unsigned n,uint32_t expected,const Productivity::Timer *timer,bool transfer=false){
  if(!desk || !raw || !n || Mica::closing || Mica::otaPending || (!timer && Mica::locked))return false;
  int i;
  {
    Guard hold(mutex);
    i=timer?desk->focusAt:desk->tasksAt;
    if(i<0 || desk->saving || (!transfer && desk->tx.phase!=Idle && desk->tx.phase!=Done))return false;
    const auto &s=desk->slot[i];
    if(!timer && expected!=checksum(s.body.get(),s.nativeSize))return false;
    desk->saving=true;
  }
  bool ok=false;
  if(Files::lock()){
    ok=Files::put(unsigned(i),raw.get(),n);
    Files::unlock(true);
  }
  Guard hold(mutex);
  desk->saving=false;
  if(ok){
    auto &s=desk->slot[i];
    s.body=std::move(raw);s.nativeSize=n;
    if(timer){
      desk->timer=*timer;desk->timerLoaded=true;
#ifndef ARDUINO_ARCH_ESP32
      ++generation; // persist the web profile at control changes, never per second
#endif
    }else ++generation;
  }
  return ok;
}
const char *tasks(Transfer &t,bool commit){
  if(Mica::otaPending || Mica::closing || Mica::locked)return "!busy";
  if(desk->tasksAt<0)return "!stale";
  auto list=parser<Productivity::List>();
  if(!list)return "!ram";
  uint32_t version;
  if(!readTasks(*list,version))return "!busy";
  auto &offer=t.ticket;
  offer.token=t.token;
  offer.kind=t.op=='J'?Kind::TaskRead:Kind::TaskEdit;
  offer.crc=t.op=='J'?t.token:t.crc;
  offer.color=2;
  t.slot=unsigned(desk->tasksAt);
  if(t.op=='T'){
    if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
    uint32_t before;
    if(!hex(reinterpret_cast<const char *>(t.data.get()),8,before))return "!format";
    if(before!=version)return "!stale";
    auto next=parser<Productivity::List>();
    if(!next)return "!ram";
    if(!next->parse(t.data.get()+8,t.size-8))return "!format";
    if(!commit){
      offer.bytes=t.size;
      for(unsigned i=0;i<list->count;++i)if(next->find(list->rows[i].id)<0)++offer.controls;
    }else{
      auto raw=Files::allocate(t.size-8);
      if(!raw)return "!ram";
      memcpy(raw.get(),t.data.get()+8,t.size-8);
      if(!publish(std::move(raw),t.size-8,version,nullptr,true))return "!storage";
      version=checksum(t.data.get()+8,t.size-8);
    }
    list=std::move(next);
  }
  offer.entities=uint8_t(list->count);
  if(!commit)return nullptr;
  t.sent=0;t.lines=list->count+2;
  snprintf(t.replies[0],replySize,"@%08lxJ|%08lx|%s|%u",(unsigned long)t.token,
           (unsigned long)version,list->source,list->count);
  for(unsigned i=0;i<list->count;++i){
    auto *line=t.replies[i+1];
    const int prefix=snprintf(line,replySize,"@%08lxT|",(unsigned long)t.token);
    list->rows[i].write(line+prefix,replySize-prefix);
  }
  snprintf(t.replies[t.lines-1],replySize,"@%08lx=",(unsigned long)t.token);
  return nullptr;
}
// Only the loop task parses incoming packages. The lock protects short transfers
// of ownership and snapshots, never a flash read, file commit or radio write.
const char *repository(Transfer &t,bool commit) {
  Mica::Catalogue::Source entry;
  if(t.link!=Link::Phone || checksum(t.data.get(),t.size)!=t.crc ||
     !Mica::Catalogue::source(t.data.get(),t.size,entry))return "!format";
  if(!commit){
    auto &offer=t.ticket;
    offer.kind=Kind::Repository;
    const auto *host=entry.url+8;
    const size_t n=strcspn(host,"/:");
    memcpy(offer.host,host,n);offer.host[n]=0;
    if(strlen(entry.name)<sizeof(offer.title))strcpy(offer.title,entry.name);
    else strcpy(offer.title,"HTTPS");
  }
  const char *error=Mica::Catalogue::registerSource(entry,commit);
  return error || !commit?error:"+";
}
const char *prepare(Transfer &t) {
  const auto &idx=desk->index;
  if(t.op=='?'){inventory(t);return nullptr;}
  if(t.op=='Q'){
    char state[104];
    if(!VoiceBackup::status(state,sizeof(state)))return "!physical";
    t.sent=0;t.lines=2;
    snprintf(t.replies[0],replySize,"@%08lx%s",(unsigned long)t.token,state);
    snprintf(t.replies[1],replySize,"@%08lx=",(unsigned long)t.token);
    return nullptr;
  }
  if(t.op=='Y'){
    if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
    t.ticket.token=t.ticket.crc=t.token;
    t.ticket.bytes=t.size;
    return VoiceBackup::configure(t.data.get(),t.size,t.link==Link::Phone,t.ticket,false);
  }
  if(t.op=='N' || t.op=='W')return networks(t,false);
  if(!idx.available)return "!storage";
  if(t.op=='J' || t.op=='T')return tasks(t,false);
  if(t.op=='D')return homeDetails(t);
  if(t.op=='K'){
    if(t.keyVersion=='4'){
      char snapshot[80];
      const auto version=layoutSnapshot(snapshot);
      t.sent=0;t.lines=2;
      snprintf(t.replies[0],replySize,"@%08lx%s|%08lx",(unsigned long)t.token,snapshot,(unsigned long)version);
      snprintf(t.replies[1],replySize,"@%08lx=",(unsigned long)t.token);
      return nullptr;
    }
    // A public preference snapshot, with stable IDs for installed apps.
    const auto o=Mica::options();
    t.sent=0;t.lines=2;
    char extra[26]{};
    if(t.keyVersion=='3'){
      const auto order=o.home.custom()?Studio::visible(o.home,homeSlot(true)>=0):o.home;
      snprintf(extra,sizeof(extra),"|%u|%s",unsigned(o.swipes),order.pages);
    }else if(t.keyVersion=='2')snprintf(extra,sizeof(extra),"|%u",unsigned(o.swipes));
    snprintf(t.replies[0],replySize,"@%08lxK|%u|%u|%s|%u|%s|%u|%s|%u%s",(unsigned long)t.token,
        unsigned(t.keyVersion-'0'),unsigned(o.shortcut),o.targets[0],unsigned(o.triple),o.targets[1],
        unsigned(o.hold),o.targets[2],unsigned(o.face),extra);
    snprintf(t.replies[1],replySize,"@%08lx=",(unsigned long)t.token);
    return nullptr;
  }
  if(t.op=='I'){
    char info[replySize-9]{};
    if(Mica::otaPending || !profile.info || !profile.info(info,sizeof(info)))return "!busy";
    t.sent=0;t.lines=2;
    snprintf(t.replies[0],replySize,"@%08lx%s",(unsigned long)t.token,info);
    snprintf(t.replies[1],replySize,"@%08lx=",(unsigned long)t.token);
    return nullptr;
  }
  if(recordings_state()!=RecordingState::Idle || Mica::otaPending)return "!busy";
  if(t.op=='M')return nullptr;
  auto &ticket=t.ticket;
  ticket.token=t.token;ticket.crc=t.crc;
  ticket.local=t.link==Link::Catalogue;
  ticket.bytes=t.size;
  if(t.op=='-' || t.op=='S') {
    ticket.slot=uint8_t(t.slot);
    ticket.face=isFace(t.slot);
    ticket.kind=t.op=='S'?Kind::Select:isPet(t.slot)?Kind::Restore:Kind::Remove;
    if(idx.damaged&(1u<<t.slot)) {
      if(t.crc || t.op=='S')return "!stale";
      snprintf(ticket.title,sizeof(ticket.title),"#%u",t.slot+1);
      return nullptr;
    }
    if(isPet(t.slot)) {
      const auto &pet=idx.mascot(t.slot);
      if(!pet.bytes || pet.crc!=t.crc)return "!stale";
      ticket.bytes=pet.bytes;
      strcpy(ticket.title,pet.name);
    } else {
      const auto &app=ticket.face?idx.faces[t.slot-firstFace]:idx.apps[t.slot];
      if(!app.bytes || app.crc!=t.crc)return "!stale";
      ticket.bytes=app.bytes;ticket.revision=app.revision;ticket.color=app.tint;
      ticket.graphic=app.graphic;ticket.seconds=app.seconds;
      strcpy(ticket.title,app.title);strcpy(ticket.id,app.id);
      memcpy(ticket.icon,app.icon,8);
    }
    return nullptr;
  }
  if(t.op=='R')return repository(t,false);
  if(t.op=='L')return layoutChange(t,false);
  if(t.op=='B'){
    if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
    ticket.kind=Kind::Profile;ticket.color=2;
    return profile.review && profile.review(reinterpret_cast<const char *>(t.data.get()),t.size,ticket)
      && ticket.parts ? nullptr : "!format";
  }
  if(t.size+(Scene::packed(t.data.get(),t.size)?Files::extended:Files::header)+4096u>Files::available())return "!space";
  if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
  if(t.op=='H')return prepareHome(t);
  if(t.op=='P') {
    const auto checked=checkPet(t.data.get(),t.size,t.crc,t.pet);
    if(checked==Files::Retry)return "!ram";
    if(checked!=Files::Ok || strchr(t.pet.name,'|'))return "!format";
    if(ticket.local && strcmp(t.pet.name,t.expectedTitle))return "!format";
    if(!isPet(t.slot))return "!format";
    const auto &pet=idx.mascot(t.slot);
    if(pet.bytes && pet.crc==t.crc)return "!same";
    ticket.kind=Kind::Adopt;ticket.slot=t.slot;
    strcpy(ticket.title,t.pet.name);
    return nullptr;
  }
  ticket.face=t.op=='F';
  if(ticket.face || Scene::packed(t.data.get(),t.size)) {
    auto scene=parser<Scene::Program>();
    if(!scene)return "!ram";
    if(!scene->load(t.data.get(),t.size,t.crc) || scene->face!=ticket.face)return "!format";
    t.app=scene->info;t.saved=scene->initial;
    ticket.graphic=true;ticket.seconds=t.app.seconds;
  } else {
    auto p=parser();
    if(!p)return "!ram";
    if(!p->load(t.data.get(),t.size,t.crc))return "!format";
    t.app=p->info;
  }
  if(ticket.local && (strcmp(t.app.id,t.expectedId) || t.app.revision!=t.expectedVersion ||
      strcmp(t.app.title,t.expectedTitle)))return "!format";
  int empty=-1;
  ticket.kind=Kind::Install;
  const unsigned offset=ticket.face?firstFace:0;
  for(unsigned i=0;i<(ticket.face?Scene::faces:Mini::slots);++i) {
    const auto &entry=ticket.face?idx.faces[i]:idx.apps[i];
    if(!entry.bytes && empty<0 && !(idx.damaged&(1u<<(i+offset))))empty=int(i+offset);
    if(!strcmp(t.app.id,entry.id)) {
      if(entry.revision>=t.app.revision)return "!version";
      ticket.kind=Kind::Upgrade;
      empty=int(i+offset);
      break;
    }
  }
  if(empty<0)return ticket.face?"!faces":"!slots";
  t.slot=unsigned(empty);ticket.slot=uint8_t(empty);
  ticket.revision=t.app.revision;ticket.color=t.app.tint;
  strcpy(ticket.title,t.app.title);strcpy(ticket.id,t.app.id);
  memcpy(ticket.icon,t.app.icon,8);
  return nullptr;
}
const char *commit(Transfer &t) {
  if(Mica::otaPending || Mica::closing || Mica::locked)return "!busy";
  if(t.op=='Y'){
    if(checksum(t.data.get(),t.size)!=t.crc)return "!crc";
    return VoiceBackup::configure(t.data.get(),t.size,t.link==Link::Phone,t.ticket,true);
  }
  if(t.op=='N' || t.op=='W')return networks(t,true);
  if(t.op=='R')return repository(t,true);
  if(t.op=='L')return layoutChange(t,true);
  if(t.op=='J' || t.op=='T')return tasks(t,true);
  if(t.op=='B') {
    if(t.link!=Link::Phone || !profile.apply || !t.ticket.parts ||
       checksum(t.data.get(),t.size)!=t.crc)return "!format";
    return profile.apply(reinterpret_cast<const char *>(t.data.get()),t.size) ? "+" : "!profile";
  }
  if(t.op=='S'){
    auto o=Mica::options();
    if(!useFace(o,4+t.slot-firstFace))return "!stale";
    Mica::change(o);++generation;
#ifdef ARDUINO_ARCH_ESP32
    if(!Mica::flush())return "!storage";
#endif
    return "+";
  }
  if(!Files::lock())return "!busy";
  bool ok=false;
  if(t.op=='M') {
    uint8_t data[2];Files::write16(data,t.hidden);
    ok=Files::put(menuSlot,data,2);
  } else if(t.op=='-')ok=Files::drop(t.slot);
  else ok=Files::put(t.slot,t.data.get(),t.size,t.saved);
  Files::unlock(true);
  if(!ok)return "!storage";
  const bool petAction=t.op!='M' && isPet(t.slot);
  bool resetName=false,layoutChanged=false;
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
        resetName=t.slot==petSlot && !strcmp(prefs.name,idx.pet.name);
        desk->pets[petNumber(t.slot)]=std::move(t.data);idx.mascot(t.slot)=t.pet;
      } else if(isFace(t.slot)) {
        const auto j=t.slot-firstFace;
        desk->dials[j]=std::move(t.data);
        idx.faces[j]=t.app;
      } else {
        auto &slot=desk->slot[t.slot];
        slot=Entry{};
        slot.body=std::move(t.data);slot.saved=t.saved;
        if(!strcmp(t.app.id,Mini::homeId)) {
          desk->homeAt=int(t.slot);desk->home=t.home;
          desk->homeSize=t.op=='H'?t.size:0;
        } else if(desk->homeAt==int(t.slot)) {
          desk->homeAt=-1;desk->home=Casa::emptyView;desk->homeSize=0;
        }
        if(!strcmp(t.app.id,Mini::focusId)){desk->focusAt=int(t.slot);desk->timerLoaded=false;}
        else if(desk->focusAt==int(t.slot)){
          desk->focusAt=-1;desk->timerLoaded=false;desk->timer={};
          layoutChanged=prefs.home.remove('P');
        }
        if(!strcmp(t.app.id,Mini::tasksId))desk->tasksAt=int(t.slot);
        else if(desk->tasksAt==int(t.slot)){
          desk->tasksAt=-1;
          layoutChanged=prefs.home.remove('T');
        }
        idx.apps[t.slot]=t.app;
      }
    }
    ++generation;
  }
  if(layoutChanged)Mica::change(prefs);
  if(t.op!='M' && isFace(t.slot)) {
    const unsigned dial=4+t.slot-firstFace;
    if(t.op=='F')useFace(prefs,dial);
    else {
      prefs.home.uninstall(dial);
      if(prefs.face==dial)prefs.face=prefs.home.firstClock();
    }
    Mica::change(prefs);
  }
  if(petAction && t.slot==petSlot && (t.op=='P' || resetName)) {
    memset(prefs.name,0,sizeof(prefs.name));
    strcpy(prefs.name,t.op=='P'?t.pet.name:"Mica");
    if(t.op=='P'){prefs.pixel=1;useFace(prefs,0);}
    Mica::change(prefs);
  }
#ifdef ARDUINO_ARCH_ESP32
  // Persist the selected dial or restored mascot before acknowledging it.
  if((layoutChanged || isFace(t.slot) || (petAction && t.slot==petSlot)) && !Mica::flush())return "!storage";
#endif
  return "+";
}
} // namespace

bool portableReady(){
  Guard hold(mutex);
  return desk && desk->index.available && desk->active<0 && !desk->saving &&
    (desk->tx.phase==Idle || desk->tx.phase==Done);
}
Mica::Portable::Code restoreRecord(unsigned slot,const uint8_t *raw,unsigned n,bool secrets){
  using namespace Mica::Portable;
  if(!raw || slot>=storageSlots || n<Files::header)return Invalid;
  uint8_t h[Files::extended]{};
  const unsigned len=Files::prefix(raw);
  if(n<len)return Invalid;
  memcpy(h,raw,len);
  Files::Record record;
  if(!Files::unpack(record,slot,h,n) || record.crc!=checksum(raw+len,n-len) ||
     (slot<Mini::slots && Scene::packed(raw+len,n-len)!=(len==Files::extended)))return Damaged;
  record.body=Files::allocate(n-len);
  if(!record.body)return Space;
  memcpy(record.body.get(),raw+len,n-len);
  auto check=parser<Checked>();
  if(!check)return Space;
  auto result=inspect(slot,record,*check);
  if(result!=Files::Ok)return result==Files::Retry?Space:Damaged;
  if(check->config && !secrets)return Denied;
  if(!portableReady() || !Files::lock())return Busy;
  Code code=Ok;
  {
    Guard hold(mutex);
    if(!compatible(desk->index,slot,*check) ||
       (int(slot)==desk->homeAt && desk->homeSize && !check->config))code=Conflict;
    else if(desk->active>=0 || desk->saving || Mica::locked || Mica::closing)code=Busy;
    else if(Files::available()<n+4096u)code=Space;
    else desk->saving=true;
  }
  if(code==Ok){
    const bool saved=Files::put(slot,record.body.get(),record.size,record.saved);
    Guard hold(mutex);
    if(saved){publishRecord(desk->index,slot,record,*check);++generation;}
    else code=Storage;
    desk->saving=false;
  }
  Files::unlock(code==Ok);
  return code;
}
bool begin() {
  if(desk)return true;
  void *memory=ps_malloc(sizeof(Desk));
  if(!memory)return false;
  desk=new(memory) Desk{};
  return true;
}
void bindProfile(const ProfileAdapter &adapter){profile=adapter;}
uint32_t revision(){return generation;}
void catalog(Catalog &out) {
  Guard hold(mutex);
  out=desk ? desk->index : Catalog{};
}
bool flush(){return save(true);}
bool busy(){
  Guard hold(mutex);
  // A passive home refresh must not reset the idle clock, intercept a
  // button gesture or interrupt the local editor. The wire is still owned
  // until response() consumes its last line.
  return desk && desk->tx.phase!=Idle && desk->tx.phase!=Done &&
      !(desk->tx.op=='K' && desk->tx.keyVersion=='4');
}

// Local HTTPS data enters the same bounded parser and physical confirmation as BLE.
bool submit(const Mica::Catalogue::Item &item,const uint8_t *bytes,size_t size,uint32_t token,unsigned target) {
  if(!desk || Mica::locked || Mica::closing || !bytes || !size || !token || size!=item.bytes)return false;
  const char op=item.op();
  if(op=='P'?(!isPet(target) || !Files::validSize(target,size)):size>Scene::maxBytes)return false;
  auto buffer=Files::allocate(size);
  if(!buffer)return false;
  memcpy(buffer.get(),bytes,size);
  Guard hold(mutex);
  auto &t=desk->tx;
  if(t.phase!=Idle || Mica::locked || Mica::closing)return false;
  t.data=std::move(buffer);t.size=unsigned(size);t.crc=item.crc;
  if(op=='P')t.slot=target;
  t.link=Link::Catalogue;t.op=op;t.token=token;t.time=millis();
  memcpy(t.expectedTitle,item.title,sizeof(t.expectedTitle));t.expectedTitle[24]=0;
  memcpy(t.expectedId,item.id,sizeof(t.expectedId));t.expectedId[12]=0;
  t.expectedVersion=item.revision;t.phase=Ready;
  return true;
}

// @, verb, eight hex nonce digits, then verb-specific fields. Only a
// continuation carries binary data. Only a pet larger than 65535 bytes
// uses six hex digits for both its declared length and every offset.
bool input(Link source,const void *frame,size_t bytes) {
  if(!desk || !frame || bytes<10 || bytes>chunkSize+14 || Mica::locked || Mica::closing)return false;
  const auto *p=static_cast<const char *>(frame);
  uint32_t token;
  if(*p!='@' || !hex(p+2,8,token) || !token)return false;
  const auto op=p[1];
  if(source==Link::Catalogue && op!='S' && op!='-')return false;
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
      const unsigned prefix=t.size>65535?16:14;
      if(bytes<=prefix || !hex(p+10,prefix-10,offset) || offset!=t.position || bytes-prefix>t.size-t.position)return false;
      memcpy(t.data.get()+t.position,p+prefix,bytes-prefix);
      t.position+=unsigned(bytes-prefix);
    }
    t.time=now;
    return true;
  }
  if(t.phase!=Idle)return false;
  if(op=='K'){
    // Keep @K<nonce> and its v1 response byte-for-byte compatible with RC7.
    if(bytes!=10 && !(bytes==11 && p[10]>='2' && p[10]<='4'))return false;
    t.keyVersion=bytes==11?p[10]:'1';
  } else if(op=='N'){
    if(bytes!=10 && !(bytes==11 && p[10]=='2'))return false;
    t.keyVersion=bytes==11?'2':'1';
  } else if(op=='?'){
    if(bytes!=10 && !(bytes==11 && p[10]=='3'))return false;
    t.keyVersion=bytes==11?'3':'1';
  } else if(op=='D' || op=='I' || op=='J' || op=='Q') {
    if(bytes!=10 || (op=='I' && (source!=Link::Phone || !profile.info)))return false;
  } else if(op=='-' || op=='S') {
    if(bytes!=19)return false;
    const unsigned index=unsigned(Mini::digit(p[10]));
    if((!isFace(index) && (op=='S' || (index>=Mini::slots && !isPet(index)))) || !hex(p+11,8,t.crc))return false;
    t.slot=index;
  } else if(op=='M') {
    uint32_t mask;
    if(bytes!=13 || !hex(p+10,3,mask) || (mask&~Mini::hideable))return false;
    t.hidden=mask;
  } else if(op=='+') {
    uint32_t size;
    const bool large=bytes==25 && petOp(p[10]);
    if((!large && bytes!=23) || !hex(p+11,large?6:4,size) || !size ||
       large!=(size>65535) || !hex(p+(large?17:15),8,t.crc))return false;
    if(p[10]=='A' || p[10]=='F') {if(size>Scene::maxBytes)return false;}
    else if(petOp(p[10])){if(!Files::validSize(petSlot,size))return false;}
    else if(p[10]=='L'){if(size<15 || size>14+Mica::HomeOrder::limit)return false;}
    else if(p[10]=='T') {if(size<8+Productivity::header || size>8+Productivity::maxBytes)return false;}
    else if(p[10]=='R'){if(source!=Link::Phone || size>4+Mica::Catalogue::maxName+Mica::Catalogue::maxUrl)return false;}
    else if(p[10]=='Y'){if(size<18 || size>VoiceBackup::maximum || source==Link::Demo)return false;}
    else if(p[10]=='W') {if(size<Mica::Wireless::header || size>Mica::Wireless::maximum)return false;}
    else if(p[10]=='B') {if(source!=Link::Phone || !profile.review || !profile.apply || size>4096)return false;}
    else if(p[10]!='H' || size>Casa::maxBytes)return false;
    t.data=Files::allocate(size);
    if(!t.data)return false;
    t.size=size;t.position=0;
  } else return false;
  t.phase=op=='+'?Receiving:Ready;
  t.op=op=='+'?p[10]:op;
  if(op=='+' && petOp(t.op)){
    t.slot=petAt(t.op=='U'?1:t.op=='V'?2:0);t.op='P';
  }
  t.link=source;t.token=token;t.time=now;
  return true;
}
bool response(Link source,char (&out)[replySize]) {
  if(!desk || Mica::locked || Mica::closing)return false;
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
    if(desk->saving)return;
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
    else if(t.op=='?' || t.op=='D' || t.op=='I' || t.op=='K' || t.op=='Q') {t.phase=Done;t.time=millis();}
    else if(t.op=='Y'){t.result("?",Review);t.ticket.stamp=t.time;}
    else if(t.op=='M') {t.phase=Writing;write=true;}
    else if(t.op=='J' || t.op=='T'){
      if(t.link==Link::Demo || t.link==Link::Panel){t.phase=Writing;write=true;}
      else {t.result("?",Review);t.ticket.stamp=t.time;}
    }
    else if((t.op=='R'||t.op=='B'||t.op=='L'||t.op=='N'||t.op=='W')?desk->active>=0:int(t.slot)==desk->active)t.result("!active");
    else if((t.op=='N' || t.op=='W') && (t.link==Link::Demo || t.link==Link::Panel)){t.phase=Writing;write=true;}
    else if(t.op=='L' && t.link==Link::Demo){t.phase=Writing;write=true;}
    else {t.result("?",Review);t.ticket.stamp=t.time;}
  }
  if(write) {
    auto result=commit(t);
    Guard hold(mutex);
    if(t.cancelled || Mica::locked || Mica::closing)t.reset();
    else if(!result && (t.op=='N' || t.op=='W' || t.op=='J' || t.op=='T')){t.phase=Done;t.time=millis();}
    else t.result(result);
  }
  save(false);
}

bool widgetAvailable(char code){
  if(code=='H')return homeCount()!=0;
  if(code=='P')return findApp(Mini::focusId)>=0;
  if(code=='T')return findApp(Mini::tasksId)>=0;
  return true;
}
Mica::HomeOrder visible(const Mica::HomeOrder &order,bool pin){
  return order.visible(faceMask(),pin,widgetAvailable('P'),widgetAvailable('T'));
}
bool readTimer(Productivity::Timer &out,uint64_t now,time_t utc){
  Guard hold(mutex);
  if(!desk || desk->focusAt<0)return false;
  if(!desk->timerLoaded){
    auto &s=desk->slot[desk->focusAt];
    desk->timer={};
    if(s.nativeSize && !desk->timer.unpack(s.body.get(),s.nativeSize,now,utc))return false;
    desk->timerLoaded=true;
  }
  out=desk->timer;
  return true;
}
bool writeTimer(const Productivity::Timer &next,uint64_t now,time_t utc){
  auto raw=Files::allocate(Productivity::Timer::bytes);
  if(!raw || !next.pack(raw.get(),now,utc))return false;
  return publish(std::move(raw),Productivity::Timer::bytes,0,&next);
}
bool readTasks(Productivity::List &out,uint32_t &version){
  Guard hold(mutex);
  if(!desk || desk->tasksAt<0 || Mica::closing || Mica::locked)return false;
  auto &s=desk->slot[desk->tasksAt];
  version=checksum(s.body.get(),s.nativeSize);
  if(s.nativeSize)return out.parse(s.body.get(),s.nativeSize);
  out.count=0;strcpy(out.source,Productivity::zero);
  return true;
}
bool writeTasks(const Productivity::List &list,uint32_t version){
  auto raw=Files::allocate(Productivity::maxBytes);
  if(!raw)return false;
  const auto n=list.pack(raw.get());
  return publish(std::move(raw),n,version,nullptr);
}
int homeSlot(bool pinnedOnly) {
  Guard hold(mutex);
  return !desk || !desk->index.available || (pinnedOnly && !desk->home.pinned) ? -1 : desk->homeAt;
}
bool openHome(unsigned slot,Casa::View &out) {
  Guard hold(mutex);
  if(!desk || slot>=Mini::slots || Mica::locked || Mica::closing || !desk->index.available ||
     desk->homeAt!=int(slot) || desk->active>=0 ||
     (desk->tx.phase>=Review && desk->tx.phase<=Writing))return false;
  desk->active=int(slot);
  out=desk->home;
  return true;
}
bool readHome(Casa::Profile &out) {
  Guard hold(mutex);
  if(!desk || Mica::locked || Mica::closing || desk->homeAt<0 || desk->active!=desk->homeAt || !desk->homeSize)return false;
  const auto &slot=desk->slot[desk->homeAt];
  out.wifi=boundNetwork(slot.saved);
  return Casa::credentials(slot.body.get(),desk->homeSize,out);
}
unsigned homeCount() {
  Guard hold(mutex);
  return desk && desk->index.available && desk->homeAt>=0 && desk->homeSize ? desk->home.count : 0;
}
static bool writePin(bool pinned,bool editor) {
  if(!desk || Mica::locked || Mica::closing || Mica::otaPending || desk->homeAt<0 ||
     desk->active!=(editor?-1:desk->homeAt) || !desk->homeSize)return false;
  const auto pos=unsigned(desk->homeAt);
  auto &slot=desk->slot[pos];
  auto next=Files::allocate(desk->homeSize);
  if(!next)return false;
  memcpy(next.get(),slot.body.get(),desk->homeSize);
  next.get()[Casa::pinOffset]=pinned?'1':'0';
  if(!Files::lock())return false;
  bool ok=Files::put(pos,next.get(),desk->homeSize,slot.saved);
  Files::unlock(true);
  if(!ok)return false;
  {
    Guard hold(mutex);
    slot.body=std::move(next);desk->home.pinned=pinned;
    ++generation;
  }
  if(!editor){
    auto prefs=Mica::options();
    if(prefs.home.custom()){
      prefs.home=Studio::visible(prefs.home,pinned);
      Mica::change(prefs);
    }
  }
  return true;
}
bool pinHome(bool pinned){return !busy() && writePin(pinned,false);}
// The native editor and the remote consent screen use the same persistence
// path. Keep Casa credentials in place, only change its pin when needed.
static bool writeLayout(const Mica::HomeOrder &order,unsigned face){
  for(const char *p=order.pages;*p;++p)if(!widgetAvailable(*p))return false;
  const bool wasPinned=homeSlot(true)>=0,pin=order.find('H')>=0;
  if(pin!=wasPinned && !writePin(pin,true))return false;
  if(!Mica::setHome(order,face)){
    if(pin!=wasPinned)writePin(wasPinned,true);
    return false;
  }
  ++generation;
  return true;
}
bool saveLayout(const Mica::HomeOrder &order,unsigned face){
  return !busy() && writeLayout(order,face);
}
bool faceInfo(unsigned dial,Mini::Info &info) {
  Guard hold(mutex);
  if(!desk || !desk->index.available || dial<4 || dial>=4+Scene::faces)return false;
  info=desk->index.faces[dial-4];return info.bytes!=0;
}
bool copyFace(unsigned dial,const Mini::Info &info,uint8_t *out) {
  Guard hold(mutex);
  if(!desk || !desk->index.available || !out || dial<4 || dial>=4+Scene::faces)return false;
  const auto &current=desk->index.faces[dial-4];
  if(!current.bytes || current.bytes!=info.bytes || current.crc!=info.crc)return false;
  memcpy(out,desk->dials[dial-4].get(),current.bytes);
  return true;
}
uint16_t faceMask(bool *ready) {
  Guard hold(mutex);
  if(ready)*ready=desk && desk->index.available;
  uint16_t mask=0x30F; // Four classic dials, plus two optional built-ins.
  if(desk && desk->index.available){
    for(unsigned i=0;i<Scene::faces;++i)if(desk->index.faces[i].bytes)mask|=1u<<(4+i);
  }
  return mask;
}
bool useFace(Mica::Options &o,unsigned dial){
  const auto mask=faceMask();
  if(dial>9 || !(mask&(1u<<dial)))return false;
  o.face=uint8_t(dial);
  o.home.include(dial,mask);
  return true;
}
unsigned nextFace(unsigned dial,int direction) {
  const auto order=Mica::options().home.visible(faceMask(),false);
  return unsigned(order.adjacent(char('0'+dial),direction,true)-'0');
}
int findApp(const char *id) {
  Guard hold(mutex);
  if(!desk || !id || !*id || !desk->index.available)return -1;
  for(unsigned i=0;i<Mini::slots;++i)if(!strcmp(desk->index.apps[i].id,id))return int(i);
  return -1;
}

bool open(unsigned slot) {
  if(!desk || slot>=Mini::slots || Mica::locked)return false;
  const uint8_t *raw;
  Mini::Info info;
  {
    Guard hold(mutex);
    if(!desk->index.available || desk->active>=0 || desk->homeAt==int(slot) || !desk->index.apps[slot].bytes ||
       (desk->tx.phase>=Review && desk->tx.phase<=Writing))return false;
    desk->active=int(slot);
    if(desk->tasksAt==int(slot) || desk->focusAt==int(slot))return true;
    raw=desk->slot[slot].body.get();
    info=desk->index.apps[slot];
  }
  // Active pins this immutable source until close(), even if an install
  // request arrives in the middle of parsing.
  if(info.graphic) {
    auto *memory=ps_malloc(sizeof(Scene::Program));
    auto *scene=memory?new(memory) Scene::Program{}:nullptr;
    const bool ok=scene && scene->load(raw,info.bytes,info.crc) && !scene->face;
    Guard hold(mutex);
    if(!ok){if(scene){scene->~Program();free(scene);}desk->active=-1;return false;}
    desk->graphic=scene;
    return true;
  }
  auto p=parser();
  const bool valid=p && p->load(raw,info.bytes,info.crc);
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
const Scene::Program *graphic(Scene::Session &session) {
  Guard hold(mutex);
  if(!desk || !desk->graphic || desk->active<0)return nullptr;
  session={};session.state=desk->slot[desk->active].saved;
  session.entered=millis();
#ifdef ARDUINO_ARCH_ESP32
  session.seed=esp_random();
#else
  session.seed=millis()|1;
#endif
  return desk->graphic;
}
// As with MICA1, an open app pins its immutable bytecode. Only the UI
// task drives this session. Keep the lock away from expression evaluation.
bool action(Scene::Session &session,const Scene::Data &data,int x,int y,Scene::Route &out) {
  if(!desk || !desk->graphic || desk->active<0)return false;
  const auto &program=*desk->graphic;
  const auto now=millis();
  if(!session.tick(program,now) && !session.tap(program,data,x,y,now,out))return false;
  auto saved=session.state;
  if(program.pages[saved.page].timeout)saved.page=0;
  Guard hold(mutex);
  auto &entry=desk->slot[desk->active];
  if(entry.saved.page!=saved.page || memcmp(entry.saved.reg,saved.reg,sizeof(saved.reg))) {
    entry.saved=saved;entry.dirty=true;++entry.serial;
#ifdef MICA_WEB
    ++generation;
#endif
    entry.due=now+5000;
  }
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
#ifdef MICA_WEB
      // Prompt the browser to persist changed counters, even if the user
      // never opens a settings screen before closing the virtual watch.
      ++generation;
#endif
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
  if(desk->graphic){desk->graphic->~Program();free(desk->graphic);desk->graphic=nullptr;}
}
bool smoothPet(){
  Guard hold(mutex);
  return desk && desk->index.available && desk->index.pet.unit;
}
bool pose(Pet::Pose &out,Mica::Mood mood,Mica::Tone tone,uint32_t ms,int direction,bool preview,unsigned profile) {
  if(!desk || profile>=petCount)return false;
  Guard hold(mutex);
  auto &t=desk->tx;
  if(!desk->index.available || (preview && (t.phase!=Review || t.cancelled || t.op!='P')))return false;
  const auto &info=preview?t.pet:desk->index.mascot(petAt(profile));
  if(!info.bytes)return false;
  const auto *raw=preview?t.data.get():desk->pets[profile].get();
  if(!raw)return false;
  if(info.unit && !out.detail){
    auto *mem=ps_malloc(sizeof(Pet::Plane));
    if(!mem)return false;
    out.detail.reset(new(mem) Pet::Plane{});
  }
  return Pet::copy(out,info,raw,Pet::frame(info,mood,tone,ms,direction));
}
#ifndef ARDUINO_ARCH_ESP32
namespace Fixture {
void reboot() {
  if(desk){close();desk->~Desk();free(desk);desk=nullptr;}
  begin();poll();
}
void damage(unsigned slot) {
  if(slot<storageSlots && !Files::disk[slot].empty())Files::disk[slot].back()^=0x40;
}
void writeFailure(bool on){Files::failWrite=on;}
void readFailure(int slot){Files::retrySlot=slot;}
void full(bool on){Files::noRoom=on;}
unsigned bytes(){return Files::used();}
}
#endif
} // namespace Studio
