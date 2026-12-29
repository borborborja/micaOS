#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The USB console and encrypted Pocket GATT link carry the same stop-and-wait
// stream. Names are logical records, never paths supplied to the file system.
namespace Mica::Portable {
enum Code : uint8_t { Ok, Wait, Denied, Locked, Busy, Invalid, End, Space,
                      Damaged, Storage, Expired, Conflict, Unsupported, Same,
                      Signature, Current, Power, Image };
constexpr unsigned proofBytes=132;
constexpr unsigned header=10, prefix=header+1, bluetooth=172, usb=1036, nameLimit=36;
constexpr unsigned files=1, credentials=2;
constexpr uint32_t reviewMs=45000, idleMs=18000;
inline uint32_t get(const uint8_t *p){
  return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
inline void put(uint8_t *p,uint32_t x){
  for(unsigned i=0;i<4;i++)p[i]=uint8_t(x>>(8*i));
}
inline void wipe(void *data,unsigned n){
  auto *p=static_cast<volatile uint8_t *>(data);
  while(n--)*p++=0;
}
inline uint32_t update(uint32_t crc,const uint8_t *p,unsigned n){
  crc=~crc;
  while(n--){
    crc^=*p++;
    for(unsigned i=0;i<8;i++)crc=(crc>>1)^(crc&1?0xedb88320u:0);
  }
  return ~crc;
}
struct Console {
  uint8_t bytes[usb]{};
  unsigned used=0,part=0;
  uint32_t last=0;
  void reset(){wipe(bytes,used);used=part=last=0;}
  void expire(uint32_t now){if(part && now-last>2500)reset();}
  bool append(unsigned i,bool final,const uint8_t *p,unsigned n,uint32_t now){
    expire(now);
    if(!i)reset();
    if(i!=part || !p || n>36 || !n || (!final && n!=36) ||
       used+n>usb || (used+n==usb && !final)){reset();return false;}
    memcpy(bytes+used,p,n);used+=n;++part;last=now;
    return true;
  }
};
struct Request {
  bool write=false,cable=false;
  uint8_t flags=0;
  uint32_t id=0,epoch=0,stamp=0;
  uint32_t revision=0,beta=0,digest=0;
  uint8_t percent=0;
  bool staged=false;
  // The phone chooses the wire id. A tap also belongs to this local prompt,
  // on this connection, and to exactly one of the two OTA approvals.
  bool samePrompt(const Request &other)const{
    return id==other.id && stamp==other.stamp && epoch==other.epoch && cable==other.cable &&
      write==other.write && flags==other.flags && staged==other.staged &&
      revision==other.revision && beta==other.beta && digest==other.digest;
  }
};
struct Item {
  uint32_t size=0;
  char name[nameLimit+1]{};
};
// Run on the loop task. The radio callback can only deposit a bounded packet.
// Replays of the last packet return its cached reply without touching flash.
template<class Store> struct Session {
  Store store;
  Request owner{};
  uint32_t last=0,sequence=0,offset=0,length=0,expected=0,crc=0;
  bool pending=false,approved=false,finished=false;
  uint8_t answer[usb]{},previous[usb]{};
  unsigned answerSize=0,previousSize=0;
  bool active()const{return owner.id && !finished;}
  void clear(){
    if(active())store.close();
    wipe(previous,previousSize);wipe(answer,answerSize);
    previousSize=answerSize=0;owner={};
    pending=approved=finished=false;
    sequence=last=offset=length=crc=expected=0;
  }
  void tick(uint32_t now,bool available){
    if(owner.id && (!available || now-last>=idleMs || (pending && now-owner.stamp>=reviewMs)))clear();
  }
  void decide(uint32_t id,bool allow,uint32_t now){
    if(!pending || id!=owner.id || now-owner.stamp>=reviewMs)return;
    pending=false;approved=allow;
  }
  Code step(char op,const uint8_t *body,unsigned n,uint8_t *out,unsigned &used,uint32_t now){
    if(op=='X' && !n)return Ok;
    if(pending)return Wait;
    if(!approved)return Denied;
    if(op=='?' && !n)return owner.staged?store.upgrade.commit():Ok;
    if(owner.revision){
      // Firmware is a distinct, signed stream. No preferences, files or
      // format commands can be carried on an update grant (or vice versa).
      if(owner.staged)return Invalid;
      if(op=='D' && n && n<=length-offset){
        const auto status=store.upgrade.append(body,n);
        if(status!=Ok)return status;
        offset+=n;owner.percent=uint8_t(offset*100/length);
        return Ok;
      }
      if(op=='F' && !n && offset==length){
        const auto status=store.upgrade.finish();
        if(status!=Ok)return status;
        owner.staged=true;owner.stamp=now;
        pending=true;approved=false;
        return Wait;
      }
      return Invalid;
    }
    if(!owner.write && op=='I' && !n && !length){
      Item item;
      const auto status=store.next(item);
      if(status!=Ok)return status;
      if(!item.size || !item.name[0] || item.name[nameLimit])return Invalid;
      length=item.size;offset=crc=0;
      put(out,length);used=4+unsigned(strlen(item.name));
      memcpy(out+4,item.name,used-4);
      return Ok;
    }
    if(!owner.write && op=='R' && !n && offset<length){
      const unsigned limit=owner.cable?1024:160;
      unsigned amount=length-offset<limit?unsigned(length-offset):limit;
      if(!store.read(out,amount))return Storage;
      crc=update(crc,out,amount);offset+=amount;used=amount;
      return Ok;
    }
    if(owner.write && op=='W' && n>8 && n<=8+nameLimit && !memchr(body+8,0,n-8) && !length){
      Item item;
      item.size=get(body);expected=get(body+4);
      if(!item.size)return Invalid;
      memcpy(item.name,body+8,n-8);
      auto status=store.create(item,expected);
      if(status==Ok){length=item.size;offset=crc=0;}
      return status;
    }
    if(owner.write && op=='D' && n && n<=length-offset){
      if(!store.append(body,n))return Storage;
      crc=update(crc,body,n);offset+=n;
      return Ok;
    }
    if(op=='F' && !n && length && offset==length){
      if(owner.write && expected!=crc)return Damaged;
      auto status=store.finish(crc);
      put(out,crc);used=4;
      length=offset=0;
      return status;
    }
    if(op=='E' && !n && !length)return store.complete();
    return Invalid;
  }
  unsigned process(const uint8_t *packet,unsigned size,bool cable,uint32_t epoch,uint32_t now,uint8_t *out){
    if(!packet || size<header || size>(cable?usb:bluetooth) || packet[0]!='~')return 0;
    const char op=char(packet[1]);
    const uint32_t id=get(packet+2),seq=get(packet+6);
    memcpy(out,packet,header);
    auto error=[&](Code code){out[header]=code;return prefix;};
    if(!id || (!cable && !epoch))return error(Invalid);
    if(op=='V' && !seq && size==header){
      if(active())return error(Busy);
      out[header]=Ok;
      return prefix+store.upgrade.version(out+prefix);
    }
    const bool upgrade=op=='U' && !seq && size==header+proofBytes;
    const bool opening=upgrade || ((op=='G' || op=='P') && !seq && size==header+1 && !(packet[header]&~(files|credentials)));
    if(owner.id && id==owner.id && owner.cable==cable && owner.epoch==epoch){
      if(seq==sequence && previousSize==size && !memcmp(previous,packet,size)){
        last=now;memcpy(out,answer,answerSize);return answerSize;
      }
      if(finished || seq!=sequence+1 || !seq)return error(Expired);
    }else{
      if(active())return error(Busy);
      if(!opening)return error(Expired);
      clear();
      owner={op=='P',cable,uint8_t(upgrade?0:packet[header]),id,epoch,now};
      const Code start=store.open(owner);
      if(start!=Ok){clear();return error(start);}
      if(upgrade){
        auto code=store.upgrade.offer(packet+header,owner);
        if(code!=Ok){clear();return error(code);}
        length=get(packet+header+12);
      }
      pending=true;
    }
    unsigned used=0;
    Code status=opening?Wait:step(op,packet+header,size-header,out+prefix,used,now);
    out[header]=status;
    if(op=='X' || op=='E' || (op=='?' && owner.staged && status==Ok) ||
       (status!=Ok && status!=Wait && status!=End && status!=Same)){
      store.close();pending=approved=false;finished=true;
    }
    sequence=seq;last=now;
    wipe(answer,answerSize);wipe(previous,previousSize);
    answerSize=prefix+used;previousSize=size;
    memcpy(answer,out,answerSize);memcpy(previous,packet,size);
    return answerSize;
  }
};
}
