#pragma once
// The WASM guest cannot create a radio. Only the watch's visible state and
// settings are shared with the simulator's embedded copy of the real panel.
namespace Demo {
Mica::PortalInfo hotspot;
uint32_t traffic,sequence;
int review=0;
char city[33]{};
int32_t fields[25]{};
char targets[3][13]{};
Mica::HomeOrder home;
Studio::Catalog available;
}
namespace Mica {
PortalInfo portal(){return Demo::hotspot;}
void portalOpen(){
  auto &p=Demo::hotspot;
  p={};
#ifdef MICA_WEB
  p.phase=PortalInfo::Failed;return; // Browser settings have their own editor.
#endif
  if (radio!=Radio::Off || locked) {p.phase=PortalInfo::Failed;return;}
  radio=Radio::Portal;
  p.phase=PortalInfo::Ready;
  strlcpy(p.ssid,"micaOS-DEMO",sizeof(p.ssid));
  strlcpy(p.pass,"wifi-de-mostra",sizeof(p.pass));
  snprintf(p.pin,sizeof(p.pin),"%06u",unsigned((hostms*29+340617+Demo::sequence++*17)%1000000));
  Demo::traffic=millis();Demo::review=0;
}
void portalClose(){
  bool saved=Demo::hotspot.saved;
  Demo::hotspot={};
  Demo::hotspot.saved=saved;
  if (radio==Radio::Portal)radio=Radio::Off;
}
void portalConfirm(bool ok){
  if (Demo::hotspot.phase==PortalInfo::Review) {
    Demo::hotspot.phase=PortalInfo::Ready;
    Demo::review=ok?2:1;
    Demo::traffic=millis();
  }
}
}
API(portalStage) int portalStage(){
  if(!webShown || dp_locked)return 0;
  if(webSwitch!=WebSwitch::Idle)return 1;
  if(Demo::hotspot.phase==Mica::PortalInfo::Review)return 4;
  if(Demo::hotspot.phase==Mica::PortalInfo::Ready)return webPage?3:2;
  return 5;
}
API(panelButton) void panelButton(){
  if(portalStage()==1 && webSwitch==WebSwitch::Ask)web_switch_confirm();
  else if(portalStage()==5)web_enter();
}
API(portalControl) int portalControl(int command){
  auto &p=Demo::hotspot;
  if(command==0)return Demo::review;
  if(command==1 || command==5){Mica::portalClose();p.pinLimit=command==5;return 0;}
  if(p.phase!=Mica::PortalInfo::Ready)return 0;
  Demo::traffic=millis();
  if(command==2)webPage=1;
  if(command==3){
    p.phase=Mica::PortalInfo::Review;
    strlcpy(p.digest,"ca71f302b48e06d1",sizeof(p.digest));Demo::review=0;
  }
  return 1;
}
API(pin) const char *pin(){return Demo::hotspot.pin;}
API(buildNumber) const char *buildNumber(){return Mica::version;}
API(clips) const VoiceClip *clips(){return Demo::library;}
API(clipCount) unsigned clipCount(){return Demo::n;}
API(removeClip) bool removeClip(int id){
  if (Mica::radio!=Mica::Radio::Portal)return false;
  for(unsigned i=0;i<Demo::n;i++)if(Demo::library[i].id==uint32_t(id)){
    rec_selected=i;
    const bool removed=recordings_delete(id);
    rec_selected=0;
    return removed;
  }
  return false;
}
namespace Demo { uint8_t wireless[Mica::Wireless::maximum]; }
API(netBuffer) uint8_t *netBuffer(){return Demo::wireless;}
API(netApply) bool netApply(unsigned length){
  Mica::Wireless::View state;
  const bool ok=Mica::radio==Mica::Radio::Portal && !Mica::locked &&
    !Mica::Wireless::update(Demo::wireless,length,state,true);
  Mica::Wireless::wipe(Demo::wireless,sizeof(Demo::wireless));
  return ok;
}
API(cityName) char *cityName(){return Demo::city;}
API(keyApp) char *keyApp(unsigned i){return i<3 ? Demo::targets[i] : nullptr;}
API(slotId) const char *slotId(unsigned i){
  if (!i)Studio::catalog(Demo::available);
  return i<Mini::slots ? Demo::available.apps[i].id : "";
}
API(slotTitle) const char *slotTitle(unsigned i){
  if (i<Mini::slots)return Demo::available.apps[i].title;
  if (Studio::isFace(i))return Demo::available.faces[i-Studio::firstFace].title;
  return "";
}
API(homeOrder) char *homeOrder(){return Demo::home.pages;}
API(getSettings) int32_t *getSettings(){
  const auto o=Mica::options();
  const int32_t fields[]={o.pixel,o.color,o.face,int(watch_language()),o.zone,o.idle,o.dark,o.shortcut,
                         o.volume,o.alarm,o.daily,o.aod,o.economy,o.dnd,o.useWeather,o.latE4,o.lonE4,Mica::brightness.load(),o.speech,o.triple,o.hold,o.swipes,o.lightTone,o.lightLevel,Mica::Wake::shared.sound()};
  static_assert(sizeof(fields)==sizeof(Demo::fields));
  memcpy(Demo::fields,fields,sizeof(fields));
  memcpy(Demo::targets,o.targets,sizeof(o.targets));
  Demo::home=o.home.custom()?Studio::visible(o.home,Studio::homeSlot(true)>=0):o.home;
  strlcpy(Demo::nickname,o.name,sizeof(Demo::nickname));
  strlcpy(Demo::city,o.city,sizeof(Demo::city));
  return Demo::fields;
}
static bool applyGuestSettings(uint32_t local){
  const auto *v=Demo::fields;
  auto o=Mica::options();
  for(unsigned i=0;i<25;i++)if(i!=15 && i!=16 && (v[i]<0 || v[i]>(i==9?1439:255)))return false;
  o.triple=v[19];o.hold=v[20];o.swipes=v[21];o.lightTone=v[22];o.lightLevel=v[23];
  memcpy(o.targets,Demo::targets,sizeof(o.targets));
  o.pixel=v[0];o.color=v[1];o.face=v[2];o.zone=v[4];o.idle=v[5];o.dark=v[6];o.shortcut=v[7];
  o.volume=v[8];o.alarm=v[9];o.daily=v[10];o.aod=v[11];o.economy=v[12];o.dnd=v[13];
  o.useWeather=v[14];o.latE4=v[15];o.lonE4=v[16];o.speech=v[18];
  strlcpy(o.name,Demo::nickname,sizeof(o.name));strlcpy(o.city,Demo::city,sizeof(o.city));
  o.home=Demo::home;
  if(!o.home.valid())return false;
  // Portable designs bring the Casa manifest without its private configuration.
  // Its widget must stay hidden until this particular guest has entities.
  if(o.home.find('H')>=0 && !Studio::widgetAvailable('H'))o.home.remove('H');
  const auto available=Studio::faceMask();
  for(char c:o.home.pages){
    if(!c)break;
    if(!Studio::widgetAvailable(c))return false;
    if(Mica::HomeOrder::clock(c) && !(available&(1u<<(c-'0'))))return false;
  }
  if(!Studio::useFace(o,o.face))return false;
  if(!o.valid() || v[3]<0 || v[3]>3 || v[17]<0 || v[17]>8)return false;
  if(v[24]>3 || (v[24]!=Mica::Wake::shared.sound() && !Mica::Wake::shared.tune(v[24])))return false;
  Mica::brightness=v[17];
  Demo::hotspot.saved=true;Mica::sync=Mica::Sync::Ready;
  Mica::change(o);
  watch_set_language(WatchLanguage(v[3]));
  hostTime=local;fc_check=true;
  halo_damage_all();
  return true;
}
API(applySettings) bool applySettings(uint32_t local){
#ifdef MICA_WEB
  if(dp_locked || !Mica::validTime(local))return false;
#else
  if(Mica::radio!=Mica::Radio::Portal || !Mica::validTime(local))return false;
#endif
  return applyGuestSettings(local);
}
#ifndef MICA_WEB
// Only the offline loader calls this on a fresh in-memory board.
// The hotspot retains its own session checks above.
API(demoRestore) bool demoRestore(uint32_t local){
  return !dp_locked && Mica::validTime(local) && Mica::radio!=Mica::Radio::Portal && applyGuestSettings(local);
}
#endif
static void panelTick(){
  if (Mica::radio!=Mica::Radio::Portal)return;
  const bool review=Demo::hotspot.phase==Mica::PortalInfo::Review;
  if(millis()-Demo::traffic>=(review?90000u:300000u))Mica::portalClose();
}
