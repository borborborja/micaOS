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
constexpr unsigned header=24;
inline void write16(uint8_t *p,unsigned n){p[0]=uint8_t(n);p[1]=uint8_t(n>>8);}
inline unsigned read16(const uint8_t *p){return unsigned(p[0])|(unsigned(p[1])<<8);}
inline uint32_t read32(const uint8_t *p){return read16(p)|(uint32_t(read16(p+2))<<16);}
inline void write32(uint8_t *p,uint32_t n){write16(p,n);write16(p+2,n>>16);}
inline bool validSize(unsigned slot,unsigned n) {
  if(slot==petSlot)return n==Pet::smallBytes || n==Pet::maxBytes;
  return slot==menuSlot?n==2:slot<Mini::slots && n && n<=Casa::maxBytes;
}
enum Read { Missing, Ok, Invalid, Retry };
struct Record {
  Buffer body;
  uint16_t size=0;
  uint32_t crc=0;
  Mini::State saved;
};
inline void pack(uint8_t (&h)[header],unsigned slot,const uint8_t *body,unsigned n,const Mini::State &state) {
  memcpy(h,"MW1",3);h[3]=uint8_t(slot);
  write16(h+4,n);
  for(unsigned i=0;i<3;i++)write16(h+6+2*i,state.reg[i]);
  h[12]=state.page;
  write32(h+16,checksum(body,n));
  write32(h+20,checksum(h,20));
}
inline bool unpack(Record &out,unsigned slot,const uint8_t (&h)[header],size_t size) {
  out.size=uint16_t(read16(h+4));
  if(memcmp(h,"MW1",3) || h[3]!=slot || read32(h+20)!=checksum(h,20) ||
     !validSize(slot,out.size) || size!=header+out.size)return false;
  out.crc=read32(h+16);
  for(unsigned i=0;i<3;i++)out.saved.reg[i]=uint16_t(read16(h+6+2*i));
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
inline void name(unsigned slot,char (&s)[12]){snprintf(s,sizeof(s),"/.mica-%u",slot%10);}
inline bool sweep(){return LittleFS.exists(temp) && LittleFS.remove(temp);}
inline Read load(unsigned slot,Record &out) {
  char file[12];name(slot,file);
  if(!LittleFS.exists(file))return Missing;
  auto f=LittleFS.open(file,FILE_READ);
  uint8_t h[header];
  if(!f)return Retry;
  if(f.isDirectory() || f.size()<header)return Invalid;
  if(f.read(h,header)!=header)return Retry;
  if(!unpack(out,slot,h,f.size()))return Invalid;
  out.body=allocate(out.size);
  if(!out.body)return Retry;
  if(f.read(out.body.get(),out.size)!=out.size)return Retry;
  if(checksum(out.body.get(),out.size)!=out.crc)return Invalid;
  return Ok;
}
inline bool drop(unsigned slot) {
  char file[12];name(slot,file);
  return LittleFS.remove(file);
}
inline bool commit(unsigned slot,const uint8_t (&h)[header],const uint8_t *body,unsigned n) {
  if(available()<n+header+4096u)return false;
  char file[12];name(slot,file);
  auto f=LittleFS.open(temp,FILE_WRITE);
  if(!f)return false;
  bool ok=f.write(h,header)==header && f.write(body,n)==n;
  f.flush();
  ok=ok && !f.getWriteError();
  f.close();
  // Compare the entire staged file with RAM before replacing the old version.
  if(ok) {
    auto verify=LittleFS.open(temp,FILE_READ);
    uint8_t buf[512];
    ok=verify && verify.size()==n+header && verify.read(buf,header)==header && !memcmp(buf,h,header);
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
inline std::vector<uint8_t> disk[menuSlot+1];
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
  uint8_t h[header];
  if(src.size()<header)return Invalid;
  memcpy(h,src.data(),header);
  if(!unpack(out,slot,h,src.size()))return Invalid;
  out.body=allocate(out.size);
  if(!out.body)return Retry;
  memcpy(out.body.get(),src.data()+header,out.size);
  return checksum(out.body.get(),out.size)==out.crc?Ok:Invalid;
}
inline bool drop(unsigned slot) {
  if(failWrite)return false;
  disk[slot].clear();
  return true;
}
inline bool commit(unsigned slot,const uint8_t (&h)[header],const uint8_t *body,unsigned n) {
  if(failWrite || available()<n+header+4096u)return false;
  disk[slot].assign(h,h+header);
  disk[slot].insert(disk[slot].end(),body,body+n);
  return true;
}
#endif
inline bool put(unsigned slot,const uint8_t *body,unsigned n,const Mini::State &state={}) {
  if(!validSize(slot,n) || !body)return false;
  uint8_t h[header]{};
  pack(h,slot,body,n,state);
  return commit(slot,h,body,n);
}
}
