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
Diary::Store calendarStore;
Diary::Info Diary::info(){return locked?Info{}:calendarStore.info(Demo::events);}
Diary::Event Diary::read(unsigned i,uint32_t revision){
  if(locked || revision!=calendarStore.revision)return {};
  auto *b=calendarStore.book;
  if(b && b->span.from)return i<b->span.count?b->events[i]:Event{};
  return i<Demo::events?diaryCard(Demo::diary[i]):Event{};
}
Card inbox[cardCapacity];
Card &alert=inbox[0];
static unsigned alerts;
void pushCard(const Card &card,bool agenda){
  if(agenda || locked || options().dnd)return;
  if(alerts<cardCapacity)++alerts;
  memmove(inbox+1,inbox,(alerts-1)*sizeof(Card));
  alert=card;alert.received=millis();
  alert.serial=++Demo::alertSerial;
}
bool dismissAlert(uint32_t serial){return removeAlert(inbox,alerts,serial,millis());}
void withdrawCall(uint32_t nonce){
  if(nonce)for(unsigned i=0;i<alerts;i++)if(inbox[i].call==nonce){
    inbox[i].call=0;dismissAlert(inbox[i].serial);return;
  }
}
void clearCards(bool agenda) {
  if(!agenda){while(alerts)inbox[--alerts]={};return;}
  Demo::events=0;
  calendarStore.publish(nullptr);
  alerts=AgendaAlert::trim(inbox,alerts,nullptr,0,0);
  Demo::agenda.discard();
  for(auto &c:Demo::diary)c={};
}
bool replaceAgenda(const Card *list,unsigned n,Diary::Book **batch){
  if(locked || n>cardCapacity)return false;
  calendarStore.publish(batch);
  AgendaAlert::replace(Demo::diary,Demo::events,list,n);
  alerts=AgendaAlert::trim(inbox,alerts,list,n,uint32_t(hostTime));
  return true;
}
Card card(unsigned index,bool agenda){
  if(!agenda)return index<alerts?inbox[index]:Card{};
  return index<Demo::events?Demo::diary[index]:Card{};
}
unsigned cardCount(bool agenda){return agenda?Demo::events:alerts;}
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
  if(frame[0]=='C')return agenda.control(frame+1,hostTime);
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
        fc_check=true;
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
    Mica::Card c{};
    c.utc=uint32_t(hostTime);c.call=call?alertSerial+1:0;
    strlcpy(c.title,value?(call?"Pol":"Júlia"):(call?"Telèfon":"Missatges"),sizeof(c.title));
    strlcpy(c.body,call?"Trucada entrant":value?"Ens trobem al parc a les sis?":"Notificació nova",sizeof(c.body));
    Mica::pushCard(c,false);
    jump=-1;shortcutTarget=-1;
    halo_nav_to_face(true);
    if(!halo_nav_at_home() && !halo_nav_on_face())halo_nav_back();
    nextPage=20;
    return true;
  }
  return false;
}
#ifndef MICA_WEB
// Only the offline demo can act as a simulated phone. Never export the
// reply, even to the surrounding page. Exercise the real CRC/packet reader.
static void simulatedNotification(){
  namespace WA=Mica::WristAlerts;
  auto &channel=WA::channel;
  channel.session(!dp_locked && Phone::sample.mode==Phone::Connected?1:0);
  WA::Packet item;
  if(!channel.take(item))return;
  const uint32_t token=WA::get(item.bytes+2);
  const auto op=item.bytes[1];
  WA::wipe(item.bytes,item.n);
  if(op=='P'){
    const auto &picture=img_wsun;
    const auto *pixels=reinterpret_cast<const uint8_t *>(picture.px);
    const unsigned size=2*picture.w*picture.h;
    uint8_t packet[WA::wireBytes]={':','I'};
    WA::put(packet+2,token);packet[6]=picture.w;packet[7]=picture.h;
    WA::put(packet+8,Mica::Portable::update(0,pixels,size));
    if(!channel.receive(packet,12,1))return;
    packet[1]='i';
    for(unsigned offset=0;offset<size;){
      const auto n=min(size-offset,WA::wireBytes-8);
      packet[6]=uint8_t(offset);packet[7]=uint8_t(offset>>8);
      memcpy(packet+8,pixels+offset,n);
      if(!channel.receive(packet,8+n,1))break;
      offset+=n;
    }
  }else if(op=='D'||op=='R'){
    uint8_t ack[]={':','A',0,0,0,0,op,WA::Ok};
    WA::put(ack+2,token);channel.receive(ack,sizeof(ack),1);
  }
}
#endif
static void pocketTick(){
  using namespace Demo;
#ifndef MICA_WEB
  simulatedNotification();
#endif
  if(Phone::sample.mode==Phone::Advertising && Mica::due(millis(),expires))Phone::enable(false);
  // The QR panel is still leaving when its Bluetooth shortcut starts pairing.
  if(webShown && (webSwitch!=WebSwitch::Idle || Phone::sample.mode!=Phone::Advertising))pocket=false;
  Mica::AgendaAlert::advance(Mica::calendarStore,diary,events,hostTime);
  if(agenda.token && !agenda.valid(agenda.token))agenda.discard();
  Mica::alerts=Mica::AgendaAlert::trim(Mica::inbox,Mica::alerts,diary,events,uint32_t(hostTime));
  auto message=Mica::alert;
  if(!dp_locked && !ui.dnd && Mica::radio==Mica::Radio::Phone && halo_nav_on_face() &&
     Mica::AgendaAlert::mayInterrupt(message,millis()) && Mica::AgendaAlert::next(message,diary,events,hostTime)){
    Mica::pushCard(message,false);
  }
  for(auto &c:Mica::inbox)if(c.call && millis()-c.received>=60000)c.call=0;
  if(jump>=0 && todayShown && shortcutTarget<0) {todayPage=jump;jump=-1;}
}
