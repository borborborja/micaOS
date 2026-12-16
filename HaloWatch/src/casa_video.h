#pragma once
#include "casa.h"
#include <Arduino.h>
#include <atomic>
#include <new>

// One bounded JPEG in transit and two opaque RGB565 display planes. The
// radio task can drop a frame, but cannot draw over a plane being scanned.
namespace Casa::Video {
constexpr unsigned duration=45000,stillInterval=3000,maxJPEG=224*1024;
constexpr unsigned maxPixels=480*270;
struct Plane {
  uint16_t pixels[maxPixels];
  uint16_t width,height;
  uint32_t stamp,received;
  bool still;
};
struct Feed {
  const unsigned tile;
  const uint32_t started;
  std::atomic<int> references{1};
  std::atomic<int> queued{-1};
  std::atomic<bool> abort{false};
  std::atomic<bool> fallback{false};
  Plane buffer[2];
  int visible=0;
  bool shown=false;
  unsigned sequence=0;
  explicit Feed(unsigned which):tile(which),started(millis()){}
  static Feed *make(unsigned which) {
    auto *memory=ps_malloc(sizeof(Feed));
    return memory?new(memory) Feed(which):nullptr;
  }
  void retain(){++references;}
  void drop() {
    if(--references)return;
    wipe(buffer,sizeof(buffer));
    this->~Feed();free(this);
  }
  bool ended()const{return abort || millis()-started>=duration;}
  // Producer. The consumer changes 'visible' before releasing 'queued'.
  Plane *write(){
    if(ended() || queued.load(std::memory_order_acquire)>=0)return nullptr;
    return &buffer[1-visible];
  }
  void submit(unsigned w,unsigned h,bool still) {
    if(ended())return;
    const auto index=1-visible;
    auto &next=buffer[index];
    next.width=uint16_t(w);next.height=uint16_t(h);
    next.still=still;next.received=millis();next.stamp=++sequence;
    queued.store(index,std::memory_order_release);
  }
  // Consumer. Called at the beginning of layout, after the previous frame.
  const Plane *pull() {
    if(ended())return nullptr;
    const int next=queued.load(std::memory_order_acquire);
    if(next>=0) {
      visible=next;shown=true;
      queued.store(-1,std::memory_order_release);
    }
    return shown?&buffer[visible]:nullptr;
  }
};

enum class Part : uint8_t { More, Complete, Invalid, Large };
// Framing for multipart and standalone JPEGs. Marker payloads are skipped
// by their declared segment size, including APP1 thumbnails containing
// their own SOI and EOI. Stuffed bytes and restart markers belong to a scan.
struct Framer {
  enum Step : uint8_t { Outside, Prefix, Marker, High, Low, Segment, Scan, Escape, End } step=Outside;
  unsigned count=0,preamble=0,skip=0,offset=0,width=0,height=0,shift=0;
  uint8_t marker=0;
  bool prefix=false;
  uint8_t jpeg[maxJPEG];
  void reset() {
    step=Outside;count=preamble=skip=offset=width=height=shift=0;prefix=false;
  }
  Part feed(uint8_t c) {
    if(step==End)return Part::Invalid;
    if(step==Outside) {
      if(++preamble>4096)return Part::Invalid;
      if(prefix && c==0xd8) {
        jpeg[0]=0xff;jpeg[1]=0xd8;count=2;step=Prefix;
      }
      prefix=c==0xff;return Part::More;
    }
    if(count==maxJPEG)return Part::Large;
    jpeg[count++]=c;
    switch(step) {
      case Prefix:
        if(c!=0xff)return Part::Invalid;
        step=Marker;break;
      case Marker:
        if(c==0xff)break;
        if(c!=0xc0 && c!=0xc4 && c!=0xdb && c!=0xdd && c!=0xda && c!=0xfe && (c<0xe0 || c>0xef))
          return Part::Invalid;
        marker=c;step=High;break;
      case High:skip=unsigned(c)<<8;step=Low;break;
      case Low:
        skip|=c;
        if(skip<2 || (marker==0xc0 && skip!=17) || (marker==0xda && skip!=12))return Part::Invalid;
        skip-=2;offset=count;
        if(skip>maxJPEG-count)return Part::Large;
        step=skip?Segment:Prefix;
        break;
      case Segment:
        if(--skip)break;
        if(marker==0xc0) {
          const auto *p=jpeg+offset;
          if(width || p[0]!=8 || p[5]!=3)return Part::Invalid;
          height=(unsigned(p[1])<<8)|p[2];width=(unsigned(p[3])<<8)|p[4];
          if(width<8 || height<8)return Part::Invalid;
          if(width>1920 || height>1920 || width*height>1920*1080)return Part::Large;
          while(shift<=3) {
            const unsigned round=(1u<<shift)-1;
            const auto w=(width+round)>>shift,h=(height+round)>>shift;
            if(w<=480 && h<=480 && w*h<=maxPixels)break;
            shift++;
          }
          if(shift>3)return Part::Large;
        }
        if(marker==0xda) {
          if(!width || !height || jpeg[offset]!=3)return Part::Invalid;
          step=Scan;
        } else step=Prefix;
        break;
      case Scan:if(c==0xff)step=Escape;break;
      case Escape:
        if(c==0xd9){step=End;return Part::Complete;}
        if(c==0xff)break;
        if(c && (c<0xd0 || c>0xd7))return Part::Invalid;
        step=Scan;break;
      default:return Part::Invalid;
    }
    return Part::More;
  }
};
} // namespace Casa::Video
