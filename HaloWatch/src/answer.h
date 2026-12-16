#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace Mica {
// A single volatile answer, transported separately from subtitles and actions.
// '=' is a complete answer. '+' / '-' / '.' are first / more / last BLE
// fragments. A new beginning invalidates any partially received answer.
class Answer {
public:
  static constexpr size_t limit=1840;
  struct Text {char value[limit+1]={};};
private:
  std::mutex mutex;
  Text buffer;
  size_t used=0;
  bool complete=false;
  static bool valid(const uint8_t *p,size_t n) {
    for (size_t i=0;i<n;++i) {
      auto c=p[i];
      if(c>=32 && c<127)continue;
      if(c<0xc2 || c>0xf4) return false;
      unsigned more=c<0xe0?1:c<0xf0?2:3;
      if(more>=n-i) return false;
      if ((c==0xe0 && p[i+1]<0xa0) || (c==0xed && p[i+1]>0x9f)
       || (c==0xf0 && p[i+1]<0x90) || (c==0xf4 && p[i+1]>0x8f)) return false;
      while(more--) if((p[++i]&0xc0)!=0x80) return false;
    }
    return true;
  }
public:
  void clear() {
    std::lock_guard<std::mutex> hold(mutex);
    used=0;complete=false;
    memset(buffer.value,0,sizeof(buffer.value));
  }
  bool part(const uint8_t *data,size_t length) {
    std::lock_guard<std::mutex> hold(mutex);
    auto invalid=[&](){used=0;complete=false;return false;};
    if (length<2 || length>limit+1) return invalid();
    const auto flag=*data++;
    --length;
    if (flag=='=' || flag=='+') {used=0;complete=false;}
    else if (!used || complete || (flag!='-' && flag!='.')) return invalid();
    if (used+length>limit || !valid(data,length))return invalid();
    memcpy(buffer.value+used,data,length);
    used+=length;
    buffer.value[used]=0;
    complete=flag=='=' || flag=='.';
    return true;
  }
  bool ready() {
    std::lock_guard<std::mutex> hold(mutex);
    return complete;
  }
  bool copy(Text &destination) {
    std::lock_guard<std::mutex> hold(mutex);
    if(!complete)return false;
    memcpy(destination.value,buffer.value,used+1);
    return true;
  }
};
inline Answer answer;
}
