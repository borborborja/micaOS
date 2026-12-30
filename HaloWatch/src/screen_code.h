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
// Version 1 is the original six-digit PIN, including leading zeroes.
// Version 2 uses the same verifier and salt, with a separate input domain.
enum Kind : uint8_t { Pin=1, Pattern=2 };
struct Entry {
  uint32_t version=Pin;
  Salt salt={};
  Digest verifier={};
  uint32_t failures=0;
};
static_assert(sizeof(Entry)==56);
enum State : uint8_t { Idle, Requested, Processing, Complete };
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

// Nodes 1..9, ordered left to right. A straight stroke crossing an unused
// midpoint must select it even if the touch controller skipped a sample.
struct Trace {
  uint8_t nodes[9]={}, count=0;
  bool contains(int node) const {
    for(unsigned i=0;i<count;i++)if(nodes[i]==node)return true;
    return false;
  }
  void append(int node) {
    if(node<1 || node>9 || contains(node))return;
    if(count){
      const int prev=nodes[count-1]-1, next=node-1;
      if((prev%3+next%3)%2==0 && (prev/3+next/3)%2==0){
        const int center=(prev+next)/2+1;
        if(!contains(center))nodes[count++]=uint8_t(center);
      }
    }
    nodes[count++]=uint8_t(node);
  }
  bool encode(Digits &out) const {
    wipe(out,sizeof(out));
    if(count<4 || count>9)return false;
    out[0]=0xa0|count;
    for(unsigned i=0;i<count;i++)out[1+i/2]|=nodes[i]<<((i%2)*4);
    return true;
  }
  void clear(){wipe(this,sizeof(*this));}
};

// Single UI producer and verifier consumer. No KDF or flash writes in the render task.
class Gate final {
  Entry entry;
  bool bad=false;
  std::atomic<bool> active{false};
  std::atomic<Kind> method{Pin};
  std::atomic<State> state{Idle};
  std::atomic<uint32_t> delayUntil{0};
  Digits digits={};
  Job job=Verify;
  Kind requested=Pin;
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
      next.version=requested;
      randomSalt(next.salt);
      if(!derive(digits,next.salt,next.verifier) || !persist(&next))return Error;
      entry=next;method=requested;active=true;limit();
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
      entry={};active=false;method=Pin;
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
    bad=read==Damaged || (read==Loaded && ((entry.version!=Pin && entry.version!=Pattern) || entry.failures>8));
    method=entry.version==Pattern?Pattern:Pin;
    active=read!=Absent;
    if(!bad && enabled())limit();
  }
  bool enabled() const { return active.load(); }
  Kind kind() const { return method.load(); }
  bool damaged() const { return bad; }
  uint32_t remaining() {
    auto until=delayUntil.load();
    if(!until)return 0;
    int32_t left=int32_t(until-clockMs());
    if(left>0)return (uint32_t(left)+999)/1000;
    delayUntil.compare_exchange_strong(until,0);
    return 0;
  }
  bool submit(Job task,const Digits &pin,Kind type=Pin) {
    if(state!=Idle || remaining() || bad || (task==Set)==enabled())return false;
    if(task!=Set && type!=kind())return false;
    if(type==Pin){
      for (auto v:pin)if(v>9)return false;
    }else if(type==Pattern) {
      Trace trace;
      Digits normalized;
      for(int i=0;i<9;i++)trace.append((pin[1+i/2]>>((i%2)*4))&15);
      const bool valid=trace.encode(normalized) && match(normalized,pin,sizeof(pin));
      trace.clear();
      wipe(normalized,sizeof(normalized));
      if(!valid)return false;
    }else return false;
    requested=type;
    job=task;
    memcpy(digits,pin,sizeof(digits));
    state=Requested;
    return true;
  }
  void process(){
    State expected=Requested;
    if(!state.compare_exchange_strong(expected,Processing))return;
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
#ifdef ARDUINO_ARCH_ESP32
void prepareVerifier();
void requestVerification();
void pollVerifier();
#else
inline void prepareVerifier(){}
inline void requestVerification(){}
inline void pollVerifier(){gate.process();}
#endif
}
