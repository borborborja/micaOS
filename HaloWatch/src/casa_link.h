#pragma once
#include "studio.h"
#include "device.h"
#include "casa_video.h"
#include "casa_demo.h"
#include <Arduino.h>

namespace Casa {
enum class Issue : uint8_t {
  Ok, Wifi, Clock, Network, Connect, Certificate, Access, Missing, Unavailable,
  Redirect, Limit, Format, Server, Memory, Stale, Unconfirmed, Cancelled, NoPicture, BadVideo
};
enum class Stage : uint8_t { Off, Joining, Loading, Ready, Acting, Done, Video };
struct Value {
  char text[38]{},unit[14]{};
  int8_t power=-1;
  Issue issue=Issue::Unavailable;
  uint32_t at=0;
};
struct Report {
  Stage stage=Stage::Off;
  Issue issue=Issue::Ok;
  uint8_t done=0;
  int8_t changed=-1;
  Value values[limit]{};
};
inline constexpr Report emptyReport{};
constexpr unsigned windowMs=16000;
inline bool changeable(const View &view,const Report &report,unsigned which) {
  return which<view.count && report.stage==Stage::Ready && view.tiles[which].control &&
    report.values[which].issue==Issue::Ok && report.values[which].power>=0;
}
#ifdef ARDUINO_ARCH_ESP32
bool start(Video::Feed *video=nullptr);
bool change(unsigned which,bool desired);
void snapshot(Report &out);
void cancel();
bool running();
#elif defined(MICA_WEB)
#include "casa_web.h"
#else
// The WASM simulator only sees disposable demo entities. It has no network
// transport and cannot send a request to a home or carry out a real action.
namespace Demo {
inline View view;
inline Report status;
inline uint32_t since;
inline int power[limit]={0,1,1,0,1,0};
inline bool open;
inline Video::Feed *stream;
inline uint32_t drawn;
}
inline bool running(){return Demo::open;}
inline void cancel(){
  if(running())Mica::radio=Mica::Radio::Off;
  Demo::open=false;Demo::status=emptyReport;
  if(Demo::stream){Demo::stream->drop();Demo::stream=nullptr;}
}
inline bool start(Video::Feed *video=nullptr) {
  Profile p;
  if(running() || Mica::radio!=Mica::Radio::Off || !Studio::readHome(p))return false;
  if(video){
    if(video->tile>=p.view.count || !p.view.tiles[video->tile].camera() || video->ended())return false;
    video->retain();Demo::stream=video;Demo::drawn=0;
  }
  Mica::radio=Mica::Radio::Home;
  Demo::open=true;Demo::view=p.view;Demo::status=emptyReport;
  Demo::status.stage=Stage::Joining;Demo::since=millis();
  return true;
}
inline bool change(unsigned which,bool desired) {
  using namespace Demo;
  if(!open || Mica::locked || Mica::closing || !changeable(view,status,which) || power[which]==int(desired))return false;
  status.stage=Stage::Acting;status.changed=int8_t(which);since=millis();
  power[which]=int(desired);
  return true;
}
inline void snapshot(Report &out) {
  using namespace Demo;
  auto elapsed=millis()-since;
  if(open && (Mica::locked || Mica::closing))cancel();
  if(open && stream) {
    if(stream->ended()){cancel();status.stage=Stage::Done;}
    else if(elapsed>=350){
      status.stage=Stage::Video;
      const bool still=view.tiles[stream->tile].still;
      if(!drawn || millis()-drawn>=(still?Video::stillInterval:125)) {
        garden(*stream,still,elapsed);
        drawn=millis();
      }
    }
    out=status;
    return;
  }
  if(status.stage==Stage::Joining && elapsed>=300)status.stage=Stage::Loading;
  if((status.stage==Stage::Loading || status.stage==Stage::Acting) && elapsed>=750) {
    for(unsigned i=0;i<view.count;i++) {
      if(view.tiles[i].camera())continue;
      auto &v=status.values[i];v.issue=Issue::Ok;v.at=millis();
      if(!strncmp(view.tiles[i].entity,"sensor.",7)){strcpy(v.text,"21.7");strcpy(v.unit,"°C");}
      else {v.power=int8_t(power[i]);strcpy(v.text,v.power?"on":"off");}
    }
    status.stage=Stage::Ready;status.done=view.count;since=millis();
  } else if(status.stage==Stage::Ready && elapsed>=windowMs) {
    open=false;Mica::radio=Mica::Radio::Off;status.stage=Stage::Done;
  }
  out=status;
}
#endif
} // namespace Casa
