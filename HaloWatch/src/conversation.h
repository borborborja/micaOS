#pragma once
#include "agent_profiles.h"
#include "answer.h"
#include <atomic>
#include <initializer_list>
#include <mutex>
#include <new>
#include <cstdlib>

namespace Mica::Conversation {
// One bounded, local reading copy per destination. OpenClaw maintains the
// authoritative context. These quotes are never fed back as commands.
constexpr unsigned depth=8;
struct Turn {
  char question[1025],reply[Answer::limit+1];
  static bool copy(char *out,size_t cap,const char *in){
    size_t n=strnlen(in,cap);
    if(n==cap){
      --n;while(n && (uint8_t(in[n])&0xc0)==0x80)--n;
    }
    for(size_t i=0;i<n;++i)out[i]=(uint8_t(in[i])<32||in[i]==127)?' ':in[i];
    out[n]=0;
    return cleanText(reinterpret_cast<const uint8_t *>(out),n);
  }
  bool set(const char *q,const char *r){
    return r && *r && copy(reply,sizeof(reply),r) && copy(question,sizeof(question),q?q:"");
  }
};
struct Thread {
  uint8_t count;
  Turn turns[depth];
  void push(const Turn &t){
    if(count==depth){
      memmove(turns,turns+1,sizeof(Turn)*(depth-1));--count;
    }
    turns[count++]=t;
  }
};
struct Archive {
  Thread threads[Agents::slots];
  // Lengths are bounded by the fixed fields and checked before any copy.
  // Persist only the used text, not 69 kB of mostly empty storage.
  static constexpr size_t capacity=4+sizeof(threads);
  size_t encode(uint8_t *out) const {
    memcpy(out,"MCH1",4);
    size_t n=4;
    for(const auto &t:threads){
      out[n++]=t.count;
      for(unsigned i=0;i<t.count;++i){
        const auto &p=t.turns[i];
        for(auto text:{p.question,p.reply}){
          size_t bytes=strlen(text)+1;
          memcpy(out+n,text,bytes);n+=bytes;
        }
      }
    }
    return n;
  }
  bool decode(const uint8_t *in,size_t n){
    if(n<4 || n>capacity || memcmp(in,"MCH1",4))return false;
    size_t at=4;
    for(auto &t:threads){
      if(at==n || in[at]>depth)return false;
      memset(&t,0,sizeof(t));
      const unsigned count=in[at++];
      for(unsigned i=0;i<count;++i){
        auto field=[&](char *dst,size_t cap){
          const auto *end=static_cast<const uint8_t *>(memchr(in+at,0,n-at));
          if(!end)return false;
          const size_t len=end-(in+at);
          if(len>=cap || !cleanText(in+at,len))return false;
          memcpy(dst,in+at,len+1);at+=len+1;
          return true;
        };
        auto &p=t.turns[i];
        if(!field(p.question,sizeof(p.question)) || !field(p.reply,sizeof(p.reply)) || !*p.reply)return false;
        ++t.count;
      }
    }
    return at==n;
  }
};

class Journal {
  std::mutex guard;
  struct Area {Archive data;Turn next;Answer::Text incoming;};
  Area *area=nullptr;
  uint32_t version=0;
  bool dirty=false;
  void publish(unsigned slot){
    area->data.threads[slot].push(area->next);
    ++version;dirty=true;
  }
 public:
  bool begin(void *memory){
    if(!memory)return false;
    area=new(memory) Area{};
    return true;
  }
  static constexpr size_t bytes(){return sizeof(Area);}
  bool available()const{return area;}
  void add(unsigned slot,const char *question,const char *reply){
    if(!area||slot>=Agents::slots)return;
    std::lock_guard<std::mutex> hold(guard);
    if(area->next.set(question,reply))publish(slot);
    memset(&area->next,0,sizeof(Turn));
  }
  // Fragment assembly lives in Answer, never on a radio task's small stack.
  void capture(unsigned slot,Answer &question,Answer &reply){
    if(!area||slot>=Agents::slots)return;
    std::lock_guard<std::mutex> hold(guard);
    auto &scratch=area->incoming;
    bool ok=!question.copy(scratch)||Turn::copy(area->next.question,sizeof(area->next.question),scratch.value);
    if(ok && reply.copy(scratch) && *scratch.value &&
       Turn::copy(area->next.reply,sizeof(area->next.reply),scratch.value))publish(slot);
    memset(scratch.value,0,sizeof(scratch.value));
    memset(&area->next,0,sizeof(Turn));
  }
  void clear(unsigned slot=Agents::slots){
    if(!area)return;
    std::lock_guard<std::mutex> hold(guard);
    if(slot>=Agents::slots)memset(&area->data,0,sizeof(Archive));
    else memset(&area->data.threads[slot],0,sizeof(Thread));
    ++version;dirty=true;
  }
  unsigned count(unsigned slot,uint32_t &stamp){
    std::lock_guard<std::mutex> hold(guard);
    stamp=version;
    return area && slot<Agents::slots?area->data.threads[slot].count:0;
  }
  bool snapshot(unsigned slot,Thread &out,uint32_t &stamp){
    if(!area || slot>=Agents::slots)return false;
    std::lock_guard<std::mutex> hold(guard);
    stamp=version;out=area->data.threads[slot];return out.count;
  }
  bool changed(){
    std::lock_guard<std::mutex> hold(guard);
    return dirty;
  }
  size_t save(uint8_t *out,uint32_t &stamp){
    std::lock_guard<std::mutex> hold(guard);
    stamp=version;
    return area?area->data.encode(out):0;
  }
  void saved(uint32_t stamp){
    std::lock_guard<std::mutex> hold(guard);
    if(stamp==version)dirty=false;
  }
  bool restore(const uint8_t *data,size_t size){
    if(!area)return false;
    std::lock_guard<std::mutex> hold(guard);
    // A pairing change or deletion while mounting wins over the disk.
    if(dirty)return true;
    if(!area->data.decode(data,size)){memset(&area->data,0,sizeof(Archive));return false;}
    ++version;return true;
  }
};
inline Journal journal;
enum class Retention:uint8_t { Temporary, Permanent };
inline std::atomic<Retention> retention{Retention::Temporary};
inline std::atomic<bool> storageError{false},saving{false};
#ifdef ARDUINO_ARCH_ESP32
void begin();
void poll();
void choose(Retention next);
#else
inline void begin(){if(!journal.available())journal.begin(calloc(1,journal.bytes()));}
inline void poll(){}
inline void choose(Retention next){retention=next;}
#endif
} // namespace Mica::Conversation
