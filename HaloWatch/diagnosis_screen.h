#pragma once
#include "src/diagnosis.h"
#include "src/catalogue.h"
#ifdef MICA_POCKET_CHANNEL
#include <pocket_beta.h>
#endif

// Only the watch can grant access. No log bytes go to the radio until an
// unlocked, authenticated Pocket asks. Turning it off wipes the RAM history.
namespace DiagnosisScreen {
static constexpr LocalText title={"Diagnostics","Diagnóstico","Diagnòstic","Diagnostica"};
static Layer panel;
static uint32_t marked;
static std::atomic<uint32_t> screenBits;
static void screenState(){
  screenBits=uint32_t(pw_mode) | uint32_t(assistantShown)<<8 | uint32_t(assistantWifi)<<9 |
      uint32_t(pressing)<<10 | uint32_t(ptMode)<<11 | uint32_t(voiceRoute)<<12;
}
static void poll(){
  if(!MDiag::log.enabled)return;
  static uint32_t last;
  const uint32_t at=millis();
  if(!MDiag::log.pending && at-last<400)return;
  last=at;
  const auto o=Mica::options();
  const auto p=Phone::snapshot();
  const auto n=Mica::Node::status();
  const auto bridge=WatchClaw::snapshot();
  auto bits=screenBits.load();
  uint8_t s[MDiag::snapshotBytes]={};
#ifdef MICA_POCKET_CHANNEL
  s[0]=uint8_t(Mica::PocketBeta::version);
#endif
  s[1]=uint8_t(watch_language());
  s[2]=uint8_t(Mica::radio.load());s[3]=uint8_t(Mica::sync.load());s[4]=Mica::locked;
  s[5]=Mica::Connections::associated;s[6]=uint8_t(Mica::Connections::order.load());s[7]=p.mode;
  s[8]=p.permanent | p.resuming<<1 | p.saveFailed<<2 | p.streaming<<3 | p.transferring<<4 |
       p.answering<<5 | p.speaking<<6 | (p.listeningAt!=0)<<7;
  s[9]=o.speech;s[10]=o.volume;s[11]=uint8_t(n.phase);s[12]=uint8_t(n.voice);
  s[13]=uint8_t(recordings_state());
  s[14]=n.paired | n.active<<1 | n.pocket<<2 | n.chat<<3 | n.thinking<<4 | n.reply<<5;
  s[15]=WatchClaw::paired() | WatchClaw::active()<<1 | bridge.muted<<2 | bridge.push<<3;
  s[16]=bridge.state;s[17]=uint8_t(Mica::batteryPercent());
  s[18]=Mica::storageError | Mica::otaPending<<1 | MDiag::log.saveFailed<<2;
  s[19]=uint8_t(bits);
  const auto b=halo_battery();
  // Zero in the top three bits identifies reports from older firmware.
  const uint8_t supply=!b.ok?1:b.charging?3:b.full?4:b.usb?(b.present?5:6):2;
  s[20]=o.dnd | o.economy<<1 | o.aod<<2 | Mica::Screen::raiseToWake<<3 |
        Mica::Screen::coverToSleep<<4 | supply<<5;
  s[21]=o.idle;s[22]=Mica::Screen::lockMinutes;s[23]=Mica::brightness;s[24]=o.hold;
  s[25]=uint8_t(bits>>8);
  s[26]=n.chat | n.active<<1 | n.pocket<<2 | WatchClaw::paired()<<3 | p.permanent<<4;
  s[27]=o.shortcut;s[28]=o.triple;s[29]=o.face;
  s[30]=Mica::Screen::gate.enabled();
  s[31]=uint8_t(Mica::Catalogue::view().phase);
  s[32]=Studio::busy() | VoiceBackup::running()<<1 | Mica::wifiPending<<2 | Mica::Connections::working<<3;
  s[33]=halo_clock_valid();
#if defined(ARDUINO_ARCH_ESP32)
  auto heap=ESP.getFreeHeap()/1024,low=ESP.getMinFreeHeap()/1024,ps=ESP.getFreePsram()/1024;
  s[34]=uint8_t(heap);s[35]=uint8_t(heap>>8);s[36]=uint8_t(low);s[37]=uint8_t(low>>8);
  s[38]=uint8_t(ps);s[39]=uint8_t(ps>>8);
#endif
  MDiag::log.update(s);
}
static void enter(){marked=0;}
static void update(float){
  if(dp_locked || Mica::locked || Mica::closing)return;
  if(tapped(CX,176,314,63)){marked=0;MDiag::log.set(!MDiag::log.enabled);return;}
  if(MDiag::log.enabled && tapped(CX,324,252,58)){
    MDiag::record(MDiag::Mark);marked=millis()|1;
  }
}
static void layout(const HaloView &v){
  auto &l=panel;
  if(!l.begin(v))return;
  const bool on=MDiag::log.enabled;
  const auto sync=MDiag::log.lastRead.load();
  char line[52];
  l.label(t_title,tr(title),CX,58,TEXT,1,265);
  snprintf(line,sizeof(line),"%s  ·  %u / %u",on?tr({"On","Activo","Actiu","Attivo"}):
      tr({"Off","Inactivo","Inactiu","Disattivato"}),MDiag::log.size(),MDiag::capacity);
  l.label(t24,line,CX,112,on?tint():DIM,1,322);
  l.button(CX,176,314,62,on?tr({"Stop and erase","Parar y borrar","Atura i esborra","Ferma e cancella"}):
      tr({"Start logging","Activar registro","Activa el registre","Attiva registro"}),on?CARD_HI:tint(),on?0xFFB4AB:0x10201C);
  if(MDiag::log.noMemory || MDiag::log.saveFailed)
    l.label(t20,tr({"Storage error","Error de memoria","Error de memòria","Errore memoria"}),CX,246,0xFFB4AB,1,310);
  else if(on){
    l.label(t20,sync && millis()-sync<24000?tr({"Sent to Pocket","Enviado a Pocket","Enviat a Pocket","Inviato a Pocket"}):
      tr({"Enable in Pocket too","Actívalo también en Pocket","Activa’l també a Pocket","Attivalo anche in Pocket"}),CX,244,TEXT,1,357);
    l.label(t20,tr({"Unlock to sync","Desbloquea para sincronizar","Desbloqueja per sincronitzar","Sblocca per sincronizzare"}),CX,270,DIM,1,350);
  }else{
    l.label(t20,tr({"Events and settings","Eventos y ajustes","Esdeveniments i ajustos","Eventi e impostazioni"}),CX,246,TEXT,1,360);
    l.label(t20,tr({"No audio or messages","Sin audio ni mensajes","Sense àudio ni missatges","Senza audio o messaggi"}),CX,277,DIM,1,360);
    l.label(t20,"Pocket · Bluetooth",CX,341,tint(),1,272);
  }
  if(on){
    const bool recent=marked && millis()-marked<2000;
    l.button(CX,324,252,58,recent?tr({"Marked","Marcado","Marcat","Segnato"}):
       tr({"Mark issue","Marcar fallo","Marca l’error","Segna errore"}),CARD_HI,tint());
    l.label(t20,tr({"In memory only","Solo en memoria","Només en memòria","Solo in memoria"}),CX,384,DIM,1,228);
  }
  l.finish();
}
static void draw(){panel.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH};
} // namespace DiagnosisScreen
