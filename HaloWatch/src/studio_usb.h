#pragma once
#include "studio.h"
#include <Arduino.h>

// The USB console accepts 63 characters per line. A browser sends one or
// more numbered lines in a single write. Only the final one is acknowledged.
// This is a separate Studio peer, so a transfer cannot complete another peer's
// transaction. Decisions are made exclusively on the real watch.
namespace Studio::Usb {
enum class Result { More, Received, Invalid };
struct Packet {
  uint8_t bytes[chunkSize+14]{};
  uint32_t last=0;
  unsigned index=0,used=0;
  void reset() {
    Casa::wipe(bytes,sizeof(bytes));
    last=0;index=used=0;
  }
  void expire(bool blocked) {
    if(index && (blocked || millis()-last>=2500))reset();
  }
  static bool content(const uint8_t *frame,unsigned size){
    if(size<10 || frame[0]!='@')return false;
    switch(frame[1]){
      case '+':return size>10 && (frame[10]=='A' || petOp(frame[10]) || frame[10]=='F');
      case '?':case 'D':case 'K':case 'S':case ':':case '=':case '-':case 'X':return true;
      default:return false;
    }
  }
  Result append(unsigned part,bool final,const uint8_t *data,unsigned length,bool contentOnly=false) {
    expire(false);
    if(!part)reset();
    if(part!=index || !length || !data || length>36 || (!final && length!=36) ||
       used+length>sizeof(bytes) || (!final && used+length==sizeof(bytes))) {
      reset();return Result::Invalid;
    }
    memcpy(bytes+used,data,length);
    used+=length;
    last=millis();++index;
    if(!final)return Result::More;
    // Studio checks the nonce, bounds, ordering and complete content CRC.
    const bool ok=(!contentOnly || content(bytes,used)) && input(Link::Usb,bytes,used);
    reset();
    return ok?Result::Received:Result::Invalid;
  }
};
}
