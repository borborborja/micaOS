#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include "text_wire.h"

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
    if (used+length>limit || !cleanText(data,length))return invalid();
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
  // The live Wi-Fi bridge hands each complete text to the screen once.
  // A new U or Z cannot replace the buffer between copying and clearing.
  bool take(char (&destination)[limit+1]) {
    std::lock_guard<std::mutex> hold(mutex);
    if(!complete)return false;
    memcpy(destination,buffer.value,used+1);
    used=0;complete=false;
    memset(buffer.value,0,sizeof(buffer.value));
    return true;
  }
};
inline Answer answer;
}
