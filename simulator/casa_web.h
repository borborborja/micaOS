#pragma once
// Included inside Casa. The firmware owns the user consent, selected tile,
// on/off decision and video lifetime. JS supplies the network and JPEG decoder.
namespace Web {
inline View view;
inline Report status;
inline uint32_t seq,since;
inline bool open,desired;
inline Video::Feed *stream;
inline Video::Framer jpeg;
inline bool current(uint32_t id){return open && id==seq && !Mica::locked && !Mica::closing;}
inline void finish(Issue problem=Issue::Ok) {
  if(open)Mica::radio=Mica::Radio::Off;
  open=false;status.stage=Stage::Done;status.issue=problem;
  if(stream){
    stream->drop();stream=nullptr;
    wipe(jpeg.jpeg,sizeof(jpeg.jpeg));jpeg.reset();
  }
}
}
inline bool running(){return Web::open;}
inline void cancel(){Web::finish();}
inline bool start(Video::Feed *video=nullptr) {
  using namespace Web;
  Profile p;
  if(open || Mica::radio!=Mica::Radio::Off || !Studio::readHome(p))return false;
  if(video){
    if(video->tile>=p.view.count || !p.view.tiles[video->tile].camera() || video->ended())return false;
    video->retain();stream=video;
  }
  Mica::radio=Mica::Radio::Home;
  open=true;view=p.view;status=emptyReport;
  status.stage=video?Stage::Video:Stage::Loading;since=millis();++seq;
  return true;
}
inline bool change(unsigned which,bool target) {
  using namespace Web;
  if(!current(seq) || !changeable(view,status,which) || status.values[which].power==int(target))return false;
  status.stage=Stage::Acting;status.changed=int8_t(which);since=millis();
  desired=target;++seq;
  return true;
}
inline void snapshot(Report &out) {
  using namespace Web;
  if(open && (!current(seq) || (stream && stream->ended())))finish();
  if(open && !stream && millis()-since>=(status.stage==Stage::Ready?windowMs:29000u))
    finish(status.stage==Stage::Ready?Issue::Ok:status.stage==Stage::Acting?Issue::Unconfirmed:Issue::Connect);
  out=status;
}
