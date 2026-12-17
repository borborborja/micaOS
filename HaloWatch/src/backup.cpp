#if defined(ARDUINO_ARCH_ESP32) || defined(MICA_BACKUP_TEST)
#include "backup.h"
#include "backup_transfer.h"
#include "device.h"
#include "phone.h"
#include "studio.h"
#include <Arduino.h>
#include <mutex>
#include <new>
#ifdef MICA_BACKUP_TEST
#include <backup_test_platform.h>
#else
#include "backup_platform.h"
#endif

namespace VoiceBackup {
namespace {
constexpr unsigned check=4;
enum class Stage { Idle, Announce, Radio, Challenge, Working, Receipt };
struct Queue {
  Policy policy;
  Ledger book;
  View current;
  Backoff retry[2],removeRetry;
  uint32_t first[2]{},after[2]{},cleanup=0,removing=0,scanAt=0,quiet=0;
  bool fault=false,unlocked=false;
  Stage stage=Stage::Idle;
  uint32_t until=0;
  // Only the worker touches result and proof until it publishes finished.
  VoiceClip clip{};
  unsigned target=0;
  uint32_t epoch=0;
  char nonce[33]{};
  Digest proof,expected;
  Issue result=Issue::Pending;
};
Queue *q;
std::atomic<bool> ready,stop,finished,working,usingPhone,lockedAccess;
std::atomic<int> request{-1};
std::mutex stateLock,mailLock;
using Guard=std::lock_guard<std::mutex>;
View published;
struct Reply {char type=0,nonce[33]{};Digest proof;};
Reply incoming;
void arm(const char *nonce){
  Guard hold(mailLock);
  incoming={};
  if(nonce)memcpy(incoming.nonce,nonce,sizeof(incoming.nonce));
}
Reply readReply(){
  Guard hold(mailLock);
  auto r=incoming;
  incoming.type=0;
  return r;
}
template<class T>uint32_t crc(const T &obj){return Studio::checksum(&obj,offsetof(T,crc));}
void publish(){
  auto &v=q->current;
  const auto &p=q->policy;
  v.revision=p.revision;v.targets=p.targets;v.flags=p.flags;
  v.active=uint8_t(q->target);v.clip=q->clip.id;v.paused=p.paused || q->fault;
  lockedAccess=q->unlocked && !v.paused && (p.flags&whileLocked);
  Guard guard(stateLock);published=v;
}
void scan(){
  auto &v=q->current;
  const auto &p=q->policy;
  q->first[0]=q->first[1]=q->cleanup=0;
  v.pending[0]=v.pending[1]=0;
  if(p.targets){
    // Start with the oldest. Rotate after a failed transfer so one
    // unreadable note or conflicting remote file cannot block later notes.
    for(unsigned n=recordings_count();n;--n){
      const uint32_t id=recordings_clip(n-1).id;
      if(id<=p.floor)continue;
      const uint8_t mask=q->book.saved(id);
      if(mask==p.targets && (p.flags&reclaim) && !q->cleanup)q->cleanup=id;
      for(unsigned i=0;i<2;++i)if(p.targets&~mask&(1u<<i)){
        if(!q->first[i] || (q->first[i]<=q->after[i] && id>q->after[i]))q->first[i]=id;
        ++v.pending[i];
      }
    }
  }
  // Deletion runs on the recorder task. If the file survived a flash
  // failure, back off instead of hashing the entire recording every second.
  if(q->removing && recordings_state()==RecordingState::Idle){
    if(recordings_find(q->removing).id)q->removeRetry.fail(millis());
    else q->removeRetry.reset();
    q->removing=0;
  }
  for(unsigned i=0;i<2;++i){
    if(!v.pending[i])q->after[i]=0;
    if(q->fault || (q->cleanup && (p.targets&(1u<<i)) && !q->removeRetry.ready(millis())))
      v.issues[i]=Issue::Storage;
    else if(!v.pending[i])v.issues[i]=Issue::Ok;
    else if(p.paused)v.issues[i]=Issue::Paused;
    else if(!Platform::power(p))v.issues[i]=Issue::Power;
    else if(q->retry[i].ready(millis())){
      if(!i && !Phone::backupReady())v.issues[i]=Issue::Phone;
      else if(i && !Mica::network().ssid[0])v.issues[i]=Issue::Wifi;
      else v.issues[i]=Issue::Pending;
    }
  }
  q->scanAt=millis()+1000;
  publish();
}
void resetBook(){
  Casa::wipe(&q->book,sizeof(q->book));
  q->book.revision=q->policy.revision;
  q->book.generation=q->policy.generation;
  q->book.highest=q->policy.floor;
}
void resetRetries(){
  for(auto &b:q->retry)b.reset();
  q->removeRetry.reset();q->after[0]=q->after[1]=q->removing=0;
  q->scanAt=0;
}
bool persist(Policy &next,bool replace){
  if(!recordings_lock_files())return false;
  next.crc=crc(next);
  const bool ok=Platform::save(next);
  if(ok){
    q->fault=false;q->policy=next;
    if(replace){resetBook();Platform::clear();}
    resetRetries();
    q->quiet=millis()+5000;
  }else q->fault=true;
  recordings_unlock_files(replace && ok);
  scan();
  return ok;
}
// Persist a verified receipt before even considering deletion. A failed
// flash write leaves the old ledger and the source recording intact.
bool remember(){
  if(!recordings_lock_files())return false;
  bool ok=false;
  if(auto *raw=ps_malloc(sizeof(Ledger))){
    auto *next=new(raw) Ledger(q->book);
    next->prune([](uint32_t id){return recordings_find(id).id==id;});
    if(next->confirm(q->policy,q->clip.id,q->target,q->proof)){
      next->crc=crc(*next);
      if(Platform::save(*next)){q->book=*next;ok=true;}
    }
    free(next);
  }
  recordings_unlock_files(true);
  return ok;
}
bool forbidden(){return (Mica::locked && !lockedAccess) || Mica::closing || Mica::otaPending || request.load()!=-1;}
bool stopped(){
  return stop || forbidden() || recordings_state()!=RecordingState::Idle ||
    (q->target==android && (Phone::backupEpoch()!=q->epoch || !Phone::backupReady()));
}
struct Source {
  template<class Sink>bool operator()(uint32_t id,ClipFormat format,Sink &sink){
    return !stopped() && recordings_copy(id,format,[](void *ctx,const uint8_t *data,size_t size){
      return !stopped() && (*static_cast<Sink *>(ctx))(data,size);
    },&sink,stopped);
  }
};
struct Mobile {
  bool line(const char *s){return !stopped() && Phone::backupSend(s,strlen(s),q->epoch);}
  bool chunk(const uint8_t *p,size_t n){
    if(stopped() || !Phone::backupSend(p,n,q->epoch))return false;
    delay(4);
    return true;
  }
};
void worker(void *){
  Source source;
  if(q->target==android){
    Mobile radio;
    q->result=sendPhone(q->clip,source,radio,q->nonce,q->proof);
  }else if(q->target==dav){
    q->result=Platform::upload(q->policy,q->clip,source,stopped,q->proof);
    Platform::leave();
  }else{
    // A restart can leave verified audio between the ledger commit and
    // unlink. Recompute its identity before finishing that operation.
    FileProof live;
    q->result=live.measure(q->clip,source)?Issue::Ok:Issue::Local;
    q->proof=live.content;
  }
  finished=true;
  vTaskDelete(nullptr);
}
void finish(Issue issue){
  const unsigned target=q->target;
  const unsigned index=target==dav;
  if(target==dav && q->stage!=Stage::Announce){
    if(q->stage==Stage::Working)Mica::release();
    Mica::wifiPending=false;
  }
  if(target==android){
    if(issue!=Issue::Ok && q->stage!=Stage::Challenge && Phone::backupReady()){
      char line[36];snprintf(line,sizeof(line),"^X%s",q->nonce);
      Phone::backupSend(line,strlen(line),q->epoch);
    }
    arm(nullptr);
  }
  const uint32_t id=q->clip.id;
  if(issue==Issue::Ok){
    if(forbidden() || stop || !recordings_find(id).id || recordings_state()!=RecordingState::Idle)
      issue=Issue::Interrupted;
    else if(target!=check && !remember())issue=Issue::Storage;
    else if(q->book.mayRemove(q->policy,id,q->proof)){
      if(!forbidden() && !stop){
        q->removing=id;
        recordings_delete(id);
      }
    }else if(target==check){
      // A stale or changed file must be transferred again, not removed.
      q->book.prune([&](uint32_t key){return key!=id;});
      issue=Issue::Mismatch;
    }
  }
  if(target==check && issue!=Issue::Ok && issue!=Issue::Interrupted){
    // Do not repeatedly hash a bad file.
    q->book.prune([&](uint32_t key){return key!=id;});
  }
  auto &b=q->retry[index];
  if(target!=check && (issue!=Issue::Ok || q->after[index]))q->after[index]=id;
  if(issue==Issue::Ok)b.reset();
  else if(issue!=Issue::Interrupted)b.fail(millis());
  else b.due=(millis()+15000)|1;
  q->current.issues[index]=issue;
  q->stage=Stage::Idle;q->target=0;q->clip={};
  usingPhone=working=false;stop=false;
  q->quiet=millis()+(target==dav?4000:1000);
  scan();
}
void launch(){
  q->stage=Stage::Working;
  finished=false;
  if(xTaskCreatePinnedToCore(worker,"mica_archive",q->target==dav?14336:10240,
                              nullptr,1,nullptr,0)!=pdPASS)finish(Issue::Storage);
}
void takeRadio(){
  if(Mica::wifiPending.exchange(true))return finish(Issue::Interrupted);
  q->stage=Stage::Radio;
  q->until=millis()+12000;
}
void start(unsigned target,uint32_t id){
  q->clip=recordings_find(id);
  if(!q->clip.id)return;
  stop=false;working=true;
  q->target=target;
  q->current.issues[target==dav]=Issue::Transfer;
  if(target==android){
    usingPhone=true;
    q->epoch=Phone::backupEpoch();
    Platform::random(q->nonce);
    q->stage=Stage::Challenge;
    q->until=millis()+10000;
    arm(q->nonce);
    char line[36];snprintf(line,sizeof(line),"^?%s",q->nonce);
    if(!challenge(q->policy.key,q->nonce,q->expected) || !Mobile{}.line(line))return finish(Issue::Phone);
  }else if(target==dav){
    q->stage=Stage::Announce;
    // Pocket normally treats a peer-initiated disconnect as final. Signal
    // this specific short Wi-Fi handover before stopping the BLE stack.
    if(Phone::backupReady() && Phone::backupSend("^W",2,Phone::backupEpoch()))
      q->until=millis()+220;
    else takeRadio();
  }else launch();
  publish();
}
void advance(){
  if(forbidden() || recordings_state()!=RecordingState::Idle || !Platform::power(q->policy) ||
     (q->target==android && (Phone::backupEpoch()!=q->epoch || !Phone::backupReady())))stop=true;
  const auto now=millis();
  if(q->stage==Stage::Working){
    if(!finished)return;
    if(stop)return finish(Issue::Interrupted);
    if(q->result!=Issue::Ok || q->target!=android)return finish(q->result);
    q->stage=Stage::Receipt;q->until=now+45000;
  }
  if(stop)return finish(Issue::Interrupted);
  if(q->stage==Stage::Announce){
    if(Mica::wifiPending || Studio::busy())return finish(Issue::Interrupted);
    if(Mica::due(now,q->until))takeRadio();
    return;
  }
  if(Mica::due(now,q->until))return finish(q->stage==Stage::Radio?Issue::Wifi:Issue::Phone);
  if(q->stage==Stage::Radio){
    if(Mica::radio==Mica::Radio::Off && Mica::acquire(Mica::Radio::Backup))launch();
    return;
  }
  const auto r=readReply();
  if(!r.type)return;
  if(r.type=='!')return finish(Issue::Phone);
  if(q->stage==Stage::Challenge){
    if(r.type!='+' || !q->expected.same(r.proof))return finish(Issue::Phone);
    launch();return;
  }
  if(q->stage==Stage::Receipt)finish(r.type=='=' && q->proof.same(r.proof)?Issue::Ok:Issue::Mismatch);
}
} // namespace
#ifndef MICA_BACKUP_TEST
void initMemory(){Platform::initMemory();}
#endif
uint32_t mount(){
  if(ready)return q->book.highest;
  void *mem=ps_malloc(sizeof(Queue));
  if(!mem)return 0;
  q=new(mem) Queue();
  char host[81]{};
  auto &p=q->policy;
  if(!Platform::load(p) || (p.revision && (p.crc!=crc(p) || !p.generation || !valid(p,host))) ||
       (!p.revision && (p.targets || p.crc || p.floor || p.flags))){
    Casa::wipe(&p,sizeof(p));p={};q->fault=true;
  }
  if(!p.targets || !Platform::load(q->book) || q->book.crc!=crc(q->book) || !q->book.validFor(p))
    resetBook();
  const auto last=q->book.highest;
  q->quiet=millis()+5000;
  publish();
  ready=true;
  return last;
}
View view(){Guard guard(stateLock);return published;}
bool running(){return working;}
bool busyPhone(){return usingPhone;}
bool background(){return lockedAccess;}
void action(Action command){
  if(!ready)return;
  request=int(command);
  if(command!=Retry)stop=true;
}
void disconnected(){if(usingPhone)stop=true;}
bool input(const char *data,unsigned length){
  if(!usingPhone || !data || ((length!=33 || *data!='!') &&
     (length!=98 || (*data!='+' && *data!='=') || data[33]!=',')))return false;
  Reply r;
  r.type=data[0];
  if(length==98){
    char hash[65]{};
    memcpy(hash,data+34,64);
    if(!digest(hash,r.proof))return false;
  }
  Guard hold(mailLock);
  if(incoming.type || !*incoming.nonce || memcmp(data+1,incoming.nonce,32))return false;
  incoming.proof=r.proof;incoming.type=r.type;
  return true;
}
bool status(char *out,size_t cap){
  if(!ready)return false;
  auto v=view();
  int n=snprintf(out,cap,"Q|1|%08lx|%u|%u|%u|%u|%u|%u|%u|%u|%lu|%u",
    (unsigned long)v.revision,v.targets,v.flags,unsigned(v.paused),v.pending[0],v.pending[1],
    unsigned(v.issues[0]),unsigned(v.issues[1]),v.active,(unsigned long)v.clip,
    unsigned(Mica::network().ssid[0]!=0));
  return n>0 && size_t(n)<cap;
}
const char *configure(const uint8_t *raw,size_t n,bool phone,Studio::Ticket &offer,bool commit){
  if(!ready || Mica::locked || forbidden() || working || recordings_state()!=RecordingState::Idle)return "!busy";
  struct Secret {Policy p;~Secret(){Casa::wipe(&p,sizeof(p));}} candidate;
  Policy &next=candidate.p;
  bool include=false;
  auto error=decode(raw,n,q->policy,phone,recordings_last_id(),next,offer.host,include);
  if(error)return error;
  if(!commit){
    offer.kind=Studio::Kind::Backup;
    offer.parts=next.targets;offer.controls=next.flags|(include?existing:0);
    offer.entities=include?uint8_t(recordings_count()):0;
    offer.color=2;
    return nullptr;
  }
  if(Mica::locked || next.targets!=offer.parts ||
     (next.flags|(include?existing:0))!=offer.controls ||
     (include && recordings_count()!=offer.entities))return "!stale";
  char tag[33];
  Platform::random(tag);
  parseHex(tag,8,next.generation);next.generation|=1;
  return persist(next,true)?"+":"!storage";
}
void poll(){
  if(!ready)return;
  if(!q->unlocked && !Mica::locked){q->unlocked=true;publish();}
  if(working){advance();return;}
  if(recordings_state()!=RecordingState::Idle)return;
  const auto cmd=request.exchange(-1);
  if(cmd>=0){
    if(cmd==Retry)resetRetries();
    else if(cmd==Disable || (cmd==ForgetPhone && (q->policy.targets&android))){
      Policy off;off.revision=q->policy.revision+1;off.floor=recordings_last_id();off.generation=1;
      if(!persist(off,true)){q->fault=true;publish();}
    }else if((cmd==Pause || cmd==Resume) && q->policy.targets){
      Policy next=q->policy;next.paused=cmd==Pause;
      if(!persist(next,false)){q->fault=true;publish();}
      Casa::wipe(&next,sizeof(next));
    }
    stop=false;
  }
  if(!q->policy.targets || q->fault)return;
  const auto now=millis();
  if(!q->scanAt || Mica::due(now,q->scanAt))scan();
  if(!q->cleanup && !q->first[0] && !q->first[1])return;
  if(q->policy.paused || forbidden() || Mica::wifiPending || Studio::busy() ||
      !Mica::due(now,q->quiet) || !Platform::power(q->policy))return;
  const auto radio=Mica::radio.load();
  if(radio!=Mica::Radio::Off && radio!=Mica::Radio::Phone)return;
  const auto phone=Phone::snapshot();
  if(phone.streaming || phone.transferring || phone.answering || phone.speaking || phone.access)return;
  if(q->cleanup && q->removeRetry.ready(now))return start(check,q->cleanup);
  if(q->first[0] && q->retry[0].ready(now) && Phone::backupReady())return start(android,q->first[0]);
  if(q->first[1] && q->retry[1].ready(now) && Mica::network().ssid[0])start(dav,q->first[1]);
}
} // namespace VoiceBackup
#endif
