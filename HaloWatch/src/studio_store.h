#pragma once
#include "studio.h"
#include "recordings.h"
#include <Arduino.h>
#include <memory>
#ifdef ARDUINO_ARCH_ESP32
#include <LittleFS.h>
#include <esp_heap_caps.h>
#else
#include <vector>
#endif

namespace Studio::Files {
struct Free {
  size_t size=0;
  void operator()(uint8_t *p) const {Casa::wipe(p,size);free(p);}
};
using Buffer=std::unique_ptr<uint8_t,Free>;
inline Buffer allocate(size_t n) {return Buffer(static_cast<uint8_t *>(ps_malloc(n)),Free{n});}
constexpr unsigned header=24,extended=36;
inline unsigned prefix(const uint8_t *h){return h[2]=='2'?extended:header;}
inline void write16(uint8_t *p,unsigned n){p[0]=uint8_t(n);p[1]=uint8_t(n>>8);}
inline unsigned read16(const uint8_t *p){return unsigned(p[0])|(unsigned(p[1])<<8);}
inline uint32_t read32(const uint8_t *p){return read16(p)|(uint32_t(read16(p+2))<<16);}
inline void write32(uint8_t *p,uint32_t n){write16(p,n);write16(p+2,n>>16);}
inline bool validSize(unsigned slot,unsigned n) {
  if(slot==petSlot)return Pet::packetSize(n);
  return slot==menuSlot?n==2:(slot<Mini::slots || isFace(slot)) && n && n<=Scene::maxBytes;
}
enum Read { Missing, Ok, Invalid, Retry };
struct Record {
  Buffer body;
  uint32_t size=0;
  uint32_t crc=0;
  Mini::State saved;
};
inline void pack(uint8_t (&h)[extended],unsigned slot,const uint8_t *body,unsigned n,const Mini::State &state) {
  const bool app=slot<Mini::slots && Scene::packed(body,n);
  const bool large=slot==petSlot && n>65535;
  memcpy(h,large?"MW3":app?"MW2":"MW1",3);h[3]=uint8_t(slot);
  write16(h+4,n);
  for(unsigned i=0;i<3;i++)write16(h+6+2*i,state.reg[i]);
  h[12]=state.page;
  if(large)write32(h+4,n); // Pets never use VM registers.
  if(app)for(unsigned i=3;i<8;i++)write16(h+16+2*(i-3),state.reg[i]);
  const unsigned length=prefix(h);
  write32(h+length-8,checksum(body,n));
  write32(h+length-4,checksum(h,length-4));
}
inline bool unpack(Record &out,unsigned slot,const uint8_t (&h)[extended],size_t size) {
  const bool large=slot==petSlot && !memcmp(h,"MW3",3);
  out.size=large?read32(h+4):read16(h+4);
  const unsigned length=prefix(h);
  if((large?out.size<=65535:(memcmp(h,"MW1",3) && (slot>=Mini::slots || memcmp(h,"MW2",3)))) ||
     h[3]!=slot || read32(h+length-4)!=checksum(h,length-4) ||
     !validSize(slot,out.size) || size!=length+out.size)return false;
  if(length==extended)for(unsigned i=3;i<8;i++)out.saved.reg[i]=uint16_t(read16(h+16+2*(i-3)));
  out.crc=read32(h+length-8);
  if(!large)for(unsigned i=0;i<3;i++)out.saved.reg[i]=uint16_t(read16(h+6+2*i));
  out.saved.page=h[12];
  return true;
}
#ifdef ARDUINO_ARCH_ESP32
constexpr bool simulated=false;
inline unsigned heapFree(){return heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);}
inline unsigned lowest(){return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);}
inline unsigned psram(){return ESP.getFreePsram();}
inline unsigned available(){return recordings_free_bytes();}
inline bool lock(){return recordings_lock_files();}
inline void unlock(bool dirty){recordings_unlock_files(dirty);}
constexpr char temp[]="/.mica-new";
inline void name(unsigned slot,char (&s)[12]){snprintf(s,sizeof(s),"/.mica-%u",slot%100);}
inline bool sweep(){return LittleFS.exists(temp) && LittleFS.remove(temp);}
inline Read load(unsigned slot,Record &out) {
  char file[12];name(slot,file);
  if(!LittleFS.exists(file))return Missing;
  auto f=LittleFS.open(file,FILE_READ);
  uint8_t h[extended]{};
  if(!f)return Retry;
  if(f.isDirectory() || f.size()<header)return Invalid;
  if(f.read(h,header)!=header)return Retry;
  if(prefix(h)==extended){
    if(f.size()<extended)return Invalid;
    if(f.read(h+header,extended-header)!=extended-header)return Retry;
  }
  if(!unpack(out,slot,h,f.size()))return Invalid;
  out.body=allocate(out.size);
  if(!out.body)return Retry;
  if(f.read(out.body.get(),out.size)!=out.size)return Retry;
  if(checksum(out.body.get(),out.size)!=out.crc ||
     (slot<Mini::slots && Scene::packed(out.body.get(),out.size)!=(prefix(h)==extended)))return Invalid;
  return Ok;
}
inline bool drop(unsigned slot) {
  char file[12];name(slot,file);
  return LittleFS.remove(file);
}
inline bool commit(unsigned slot,const uint8_t (&h)[extended],const uint8_t *body,unsigned n) {
  const auto length=prefix(h);
  if(available()<n+length+4096u)return false;
  char file[12];name(slot,file);
  auto f=LittleFS.open(temp,FILE_WRITE);
  if(!f)return false;
  bool ok=f.write(h,length)==length && f.write(body,n)==n;
  f.flush();
  ok=ok && !f.getWriteError();
  f.close();
  // Compare the entire staged file with RAM before replacing the old version.
  if(ok) {
    auto verify=LittleFS.open(temp,FILE_READ);
    uint8_t buf[512];
    ok=verify && verify.size()==n+length && verify.read(buf,length)==length && !memcmp(buf,h,length);
    for(size_t pos=0;ok && pos<n;) {
      const auto bytes=min(sizeof(buf),size_t(n-pos));
      ok=verify.read(buf,bytes)==bytes && !memcmp(buf,body+pos,bytes);
      pos+=bytes;
    }
  }
  if(ok && LittleFS.rename(temp,file))return true;
  sweep();
  return false;
}
#else
constexpr bool simulated=true;
inline std::vector<uint8_t> disk[storageSlots];
inline bool failWrite=false,noRoom=false;
inline int retrySlot=-1;
inline unsigned used(){
  unsigned total=0;
  for(const auto &entry:disk)total+=unsigned(entry.size());
  return total;
}
inline unsigned heapFree(){return 0;}
inline unsigned lowest(){return 0;}
inline unsigned psram(){return 0;}
inline unsigned available(){return noRoom?0:15u*1024*1024-used();}
inline bool lock(){return recordings_state()==RecordingState::Idle;}
inline void unlock(bool){}
inline bool sweep(){return false;}
inline Read load(unsigned slot,Record &out) {
  if(int(slot)==retrySlot)return Retry;
  const auto &src=disk[slot];
  if(src.empty())return Missing;
  uint8_t h[extended]{};
  if(src.size()<header)return Invalid;
  const auto length=prefix(src.data());
  if(src.size()<length)return Invalid;
  memcpy(h,src.data(),length);
  if(!unpack(out,slot,h,src.size()))return Invalid;
  out.body=allocate(out.size);
  if(!out.body)return Retry;
  memcpy(out.body.get(),src.data()+length,out.size);
  if(slot<Mini::slots && Scene::packed(out.body.get(),out.size)!=(length==extended))return Invalid;
  return checksum(out.body.get(),out.size)==out.crc?Ok:Invalid;
}
inline bool drop(unsigned slot) {
  if(failWrite)return false;
  disk[slot].clear();
  return true;
}
inline bool commit(unsigned slot,const uint8_t (&h)[extended],const uint8_t *body,unsigned n) {
  if(failWrite || available()<n+prefix(h)+4096u)return false;
  disk[slot].assign(h,h+prefix(h));
  disk[slot].insert(disk[slot].end(),body,body+n);
  return true;
}
#endif
inline bool put(unsigned slot,const uint8_t *body,unsigned n,const Mini::State &state={}) {
  if(!validSize(slot,n) || !body)return false;
  uint8_t h[extended]{};
  pack(h,slot,body,n,state);
  return commit(slot,h,body,n);
}
}
