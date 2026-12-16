#pragma once
#include "../HaloWatch/src/agenda_wire.h"

namespace Demo {
Mica::AgendaBatch agenda;
Mica::Card diary[Mica::cardCapacity];
unsigned events;
uint32_t declined,expires;
bool pocket;
unsigned sessions;
char frame[180];
int jump=-1;
}
namespace Mica {
void clearCards(bool agenda) {
  if(!agenda){alert={};return;}
  Demo::events=0;
  if(alert.lead)alert={};
  Demo::agenda.discard();
  for(auto &c:Demo::diary)c={};
}
bool replaceAgenda(const Card *list,unsigned n){
  if(locked || n>cardCapacity)return false;
  AgendaAlert::replace(Demo::diary,Demo::events,list,n);
  if(alert.lead && !AgendaAlert::contains(alert,list,n))alert={};
  return true;
}
Card card(unsigned index,bool agenda){
  if(!agenda)return index==0?alert:Card{};
  return index<Demo::events?Demo::diary[index]:Card{};
}
unsigned cardCount(bool agenda){return agenda?Demo::events:alert.serial?1:0;}
}
API(now) uint32_t now(){return uint32_t(hostTime);}
API(pocketState) uint32_t pocketState(){
  return (Demo::pocket?1:0)|(unsigned(Phone::sample.mode)<<1)|(unsigned(dp_locked)<<5)|
         (unsigned(ui.dnd)<<6)|(Demo::events<<7)|(unsigned(Mica::alert.call!=0)<<11)|
         ((Demo::declined&0xffff)<<12)|(unsigned(Phone::sample.access)<<28);
}
API(pairing) unsigned pairing(){return Phone::sample.mode==Phone::Advertising?Phone::sample.pin:0;}
API(frameAddress) char *frameAddress(){return Demo::frame;}
static void beginPairing(){
  using namespace Demo;
  Phone::cancel();
  Mica::Wake::shared.disconnect();
  Phone::sample={};
  Mica::clearCards(false);Mica::clearCards(true);
  Mica::radio=Mica::Radio::Phone;
  Phone::sample.mode=Phone::Advertising;
  Phone::sample.pin=100000+(millis()*83+Demo::sessions++*17)%900000;
  expires=millis()+180000;
}
API(sendFrame) bool sendFrame(){
  using namespace Demo;
  if(Phone::sample.mode!=Phone::Connected || strlen(frame)>172)return false;
  if(frame[0]=='U')return Mica::Wake::shared.input(frame+1,strlen(frame+1));
  if(dp_locked && strcmp(frame,"C"))return false;
  if(frame[0]=='C')return agenda.control(frame+1);
  if(frame[0]=='E' && frame[1]=='+'){
    if(agenda.append(frame+2))return true;
    agenda.discard();
  }
  return false;
}
API(wakeAnswer) unsigned wakeAnswer(){
  if(!Demo::pocket || Phone::sample.mode!=Phone::Connected)return 0;
  bool urgent=false;char data[Mica::Wake::replySize];
  if(!Mica::Wake::shared.response(data,millis(),urgent))return 0;
  strlcpy(Demo::frame,data,sizeof(Demo::frame));
  return unsigned(strlen(Demo::frame));
}
API(wakeActive) unsigned wakeActive(){return Mica::Wake::shared.firing();}
API(pocketAction) bool pocketAction(int command,int value){
  using namespace Demo;
  if(command==0){pocket=false;jump=-1;return true;}
  if(dp_locked || webShown || !pocket)return false;
  if(command==1){
    if(Phone::sample.mode!=Phone::Advertising || value!=int(Phone::sample.pin))return false;
    Phone::sample={};Phone::sample.mode=Phone::Connected;
    return true;
  }
  if(command==2){Phone::enable(false);shortcut(ENTRY_PHONE);return true;}
  if(command==3){beginPairing();shortcut(ENTRY_PHONE);return true;}
  if(Phone::sample.mode!=Phone::Connected)return false;
  if(command==8) {
    if(ringing || value<hostTime || value>hostTime+172800)return false;
    hostTime=value;fc_check=true;pw_wake(HALO_WAKE_TIMER);return true;
  }
  if(command==9){shortcut(ENTRY_ALARM);return true;}
  if(command==4){
    jump=events>0?1:0;
    shortcut(ENTRY_TODAY);return true;
  }
  if(command==7){
    if(ui.dnd || Mica::alert.call)return false;
    for(unsigned i=0;i<events;++i){
      auto &c=diary[i];
      if(c.lead && !c.announced && c.utc>hostTime) {
        hostTime=max(time_t(hostTime),time_t(c.utc)-c.lead*60);
        Mica::alert={};fc_check=true;
        jump=-1;shortcutTarget=-1;
        halo_nav_to_face(true);
        if(!halo_nav_at_home() && !halo_nav_on_face())halo_nav_back();
        nextPage=20;return true;
      }
    }
    return false;
  }
  if(command==5 || command==6){
    if(ui.dnd)return false;
    const bool call=command==6;
    auto &c=Mica::alert;
    c={};c.utc=uint32_t(hostTime);c.serial=++alertSerial;
    c.received=millis();c.call=call?c.serial:0;
    strlcpy(c.title,value?(call?"Pol":"Júlia"):(call?"Telèfon":"Missatges"),sizeof(c.title));
    strlcpy(c.body,call?"Trucada entrant":value?"Ens trobem al parc a les sis?":"Avís nou",sizeof(c.body));
    jump=-1;shortcutTarget=-1;
    halo_nav_to_face(true);
    if(!halo_nav_at_home() && !halo_nav_on_face())halo_nav_back();
    nextPage=20;
    return true;
  }
  return false;
}
static void pocketTick(){
  using namespace Demo;
  if(Phone::sample.mode==Phone::Advertising && Mica::due(millis(),expires))Phone::enable(false);
  if(webShown)pocket=false;
  events=Mica::pruneAgenda(diary,events,hostTime);
  auto &message=Mica::alert;
  if(message.lead && message.utc<=hostTime)message={};
  if(!dp_locked && !ui.dnd && Mica::radio==Mica::Radio::Phone && halo_nav_on_face() &&
     Mica::AgendaAlert::mayInterrupt(message,millis()) && Mica::AgendaAlert::next(message,diary,events,hostTime)){
    message.serial=++alertSerial;message.received=millis();
  }
  if(Mica::alert.call && millis()-Mica::alert.received>=60000)Mica::alert.call=0;
  if(jump>=0 && todayShown && shortcutTarget<0) {todayPage=jump;jump=-1;}
}
