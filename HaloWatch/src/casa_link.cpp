#ifdef ARDUINO_ARCH_ESP32
#include "casa_http.h"
#include "casa_camera.h"
#include "casa_radio.h"
#include <mutex>
#include <new>
namespace Casa {
namespace {
std::mutex mutex;
using Guard=std::lock_guard<std::mutex>;
Report report;
std::atomic<bool> stop,active;
int selected=-1;
bool wanted;
uint8_t allowed=0;
uint32_t idleSince;
bool stopping(){return stop || Mica::locked || Mica::closing;}
void publish(const Report &snapshot) {
  Guard lock(mutex);
  report=snapshot;
}
Issue run(Client &client,Report &state) {
  auto issue=Radio::join(client.profile,stopping);
  if(issue!=Issue::Ok)return issue;
  const auto &v=client.profile.view;
  if(client.video) {
    state.stage=Stage::Video;publish(state);
    return Video::session(client,*client.video);
  }
  state.stage=Stage::Loading;publish(state);
  const auto start=millis();
  for(unsigned i=0;i<v.count;i++) {
    if(stopping())return Issue::Cancelled;
    if(millis()-start>=26000)return Issue::Connect;
    auto &result=state.values[i];
    if(!v.tiles[i].camera())result=client.read(i);
    state.done=uint8_t(i+1);publish(state);
    if(Detail::fatal(result.issue))return result.issue;
  }
  // Keep the connection available for a short interaction, then release
  // Wi-Fi even if the user leaves this screen open. No idle polling.
  while(!stopping()) {
    state.stage=Stage::Ready;
    {
      Guard lock(mutex);
      report=state;
      idleSince=millis();
    }
    int next=-1;
    bool desired=false;
    while(!stopping() && next<0) {
      delay(30);
      Guard lock(mutex);
      next=selected;desired=wanted;selected=-1;
      if(next<0 && millis()-idleSince>=windowMs) {
        report.stage=Stage::Done;
        return state.issue;
      }
    }
    if(stopping())break;
    state.stage=Stage::Acting;
    state.changed=int8_t(next);
    state.issue=client.set(unsigned(next),desired,state.values[next]);
    if(Detail::fatal(state.issue))return state.issue;
  }
  return Issue::Cancelled;
}
void release(Client *p){p->~Client();free(p);}
void worker(void *arg) {
  auto *client=static_cast<Client *>(arg);
  Report state;
  state.issue=run(*client,state);
  state.stage=Stage::Done;
  release(client);
  Radio::leave();
  Mica::release();
  {
    Guard lock(mutex);
    report=stopping()?emptyReport:state;
    active=false;
  }
  vTaskDelete(nullptr);
}
}
bool start(Video::Feed *video) {
  if(active || Mica::locked || Mica::closing || !Mica::acquire(Mica::Radio::Home))return false;
  void *memory=ps_malloc(sizeof(Client));
  if(!memory){Mica::release();return false;}
  auto *client=new(memory) Client{};
  if(!Studio::readHome(client->profile)) {
    release(client);Mica::release();return false;
  }
  if(video) {
    const auto &v=client->profile.view;
    if(video->tile>=v.count || !v.tiles[video->tile].camera() || video->ended()){
      release(client);Mica::release();return false;
    }
    video->retain();
    client->video=video;
  }
  client->stop=stopping;
  {
    Guard lock(mutex);
    active=true;stop=false;report=emptyReport;report.stage=Stage::Joining;
    allowed=0;selected=-1;
    for(unsigned i=0;i<client->profile.view.count;i++)if(client->profile.view.tiles[i].control)allowed|=uint8_t(1u<<i);
  }
  if(xTaskCreatePinnedToCore(worker,"Casa",11264,client,2,nullptr,0)==pdPASS)return true;
  release(client);Mica::release();
  Guard lock(mutex);
  active=false;report=emptyReport;report.stage=Stage::Done;report.issue=Issue::Memory;
  return false;
}
bool change(unsigned which,bool desired) {
  Guard lock(mutex);
  if(!active || stopping() || which>=limit || !(allowed&(1u<<which)) ||
     report.stage!=Stage::Ready || selected>=0 || millis()-idleSince>=windowMs)return false;
  const auto &v=report.values[which];
  if(v.issue!=Issue::Ok || v.power<0 || v.power==int(desired))return false;
  selected=int(which);wanted=desired;
  report.stage=Stage::Acting;report.changed=int8_t(which);
  return true;
}
void snapshot(Report &out){Guard lock(mutex);out=report;}
void cancel(){Guard lock(mutex);stop=true;selected=-1;report=emptyReport;}
bool running(){return active;}
} // namespace Casa
#endif
