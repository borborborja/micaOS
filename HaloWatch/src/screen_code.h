#pragma once
#include <atomic>
#include <stdint.h>
#include <string.h>

// A screen access control, not flash encryption. A user with physical access
// to the boot ROM can still read/replace a development board's flash.
namespace Mica::Screen {
using Digits=uint8_t[6];
using Salt=uint8_t[16];
using Digest=uint8_t[32];
struct Entry {
  uint32_t version=1;
  Salt salt={};
  Digest verifier={};
  uint32_t failures=0;
};
static_assert(sizeof(Entry)==56);
enum State : uint8_t { Idle, Requested, Complete };
enum Job : uint8_t { Set, Remove, Verify };
enum Result : uint8_t { OK, Incorrect, Wait, Error };
enum Read : uint8_t { Absent, Loaded, Damaged };
Read load(Entry &);
bool persist(const Entry *);
bool derive(const Digits &,const Salt &,Digest &);
void randomSalt(Salt &);
uint32_t clockMs();
inline void wipe(void *data, size_t n) {
  auto *out=static_cast<volatile uint8_t *>(data);
  while(n--)*out++=0;
}
inline bool match(const uint8_t *a,const uint8_t *b,size_t n) {
  volatile uint8_t diff=0;
  for(size_t i=0;i<n;++i)diff=uint8_t(diff|(a[i]^b[i]));
  return !diff;
}

// Single UI producer and Arduino loop consumer. No KDF in the render task.
class Gate final {
  Entry entry;
  bool bad=false;
  std::atomic<bool> active{false};
  std::atomic<State> state{Idle};
  std::atomic<uint32_t> delayUntil{0};
  Digits digits={};
  Job job=Verify;
  Result result=Error;
  void limit() {
    if(entry.failures<4) {delayUntil=0;return;}
    uint32_t seconds=(entry.failures>=8)?300u:(30u<<(entry.failures-4));
    delayUntil=(clockMs()+seconds*1000u)|1u;
  }
  Result run() {
    if (bad || (job==Set)==enabled())return Error;
    if (remaining())return Wait;
    if (job==Set) {
      Entry next;
      randomSalt(next.salt);
      if(!derive(digits,next.salt,next.verifier) || !persist(&next))return Error;
      entry=next;active=true;limit();
      return OK;
    }
    Digest key={};
    const bool calculated=derive(digits,entry.salt,key);
    const bool correct=calculated && match(key,entry.verifier,sizeof(key));
    wipe(key,sizeof(key));
    if(!calculated)return Error;
    if(!correct){
      if(entry.failures<8)++entry.failures;
      limit();
      return persist(&entry)?Incorrect:Error;
    }
    if(job==Remove){
      if(!persist(nullptr))return Error;
      entry={};active=false;
    } else if(entry.failures) {
      Entry next=entry;next.failures=0;
      if(!persist(&next))return Error;
      entry=next;
    }
    limit();
    return OK;
  }
public:
  void begin() {
    const auto read=load(entry);
    bad=read==Damaged || (read==Loaded && (entry.version!=1 || entry.failures>8));
    active=read!=Absent;
    if(!bad && enabled())limit();
  }
  bool enabled() const { return active.load(); }
  bool damaged() const { return bad; }
  uint32_t remaining() {
    auto until=delayUntil.load();
    if(!until)return 0;
    int32_t left=int32_t(until-clockMs());
    if(left>0)return (uint32_t(left)+999)/1000;
    delayUntil.compare_exchange_strong(until,0);
    return 0;
  }
  bool submit(Job task,const Digits &pin) {
    if(state!=Idle || remaining() || bad || (task==Set)==enabled())return false;
    for (auto v:pin)if(v>9)return false;
    job=task;
    memcpy(digits,pin,sizeof(digits));
    state=Requested;
    return true;
  }
  void process(){
    if(state!=Requested)return;
    result=run();
    wipe(digits,sizeof(digits));
    state=Complete;
  }
  bool collect(Result &out) {
    if(state!=Complete)return false;
    out=result;
    state=Idle;
    return true;
  }
};
inline Gate gate;
}
