#pragma once
#include "src/reminders.h"

// The same local queue is used by Bluetooth and Wi-Fi commands. The list
// stays accessible when both radios are off and when the clock is unset.
namespace ReminderView {
static int selected=0, confirm=-1, active=-1;
static bool failed=false;
static uint32_t confirmDeadline;
static void reset() { selected=0;confirm=-1;failed=false; }
static void update() {
  auto &list=Mica::reminders;
  const int count=list.count();
  if (!count) {reset();return;}
  if (selected>=count) reset();
  if (confirm>=0 && Mica::due(halo_ms(),confirmDeadline))confirm=-1;
  if (count>1 && (tapped(89,138,69,65) || tapped(377,138,69,65))) {
    selected=(selected+(halo_finger.x<CX?-1:1)+count)%count;
    confirm=-1;
    failed=false;
  }
  if (tapped(CX,343,210,61)) {
    const auto index=list.find(selected);
    if (confirm>=0 && confirm==index) {
      failed=!list.erase(index);
      if (selected>0 && unsigned(selected)>=list.count()) --selected;
      confirm=-1;
    } else {
      confirm=index;
      confirmDeadline=halo_ms()+3500;
    }
  }
}
static void layout(Layer &l) {
  const auto &list=Mica::reminders;
  const auto count=list.count();
  if (!count || unsigned(selected)>=count) reset();
  const auto r=list.read(list.find(selected));
  const auto accent=tint();
  l.label(t24,tr({"Reminders","Recordatorios","Recordatoris","Promemoria"}),CX,58,accent);
  if (!count) {
    l.label(ic24,"\uf0f3",CX,143,DIM,1.8f);
    l.label(t24,tr({"No reminders","Sin recordatorios","Cap recordatori","Nessun promemoria"}),CX,206,TEXT);
    l.lines(tr({"Ask me to remind you in five minutes.","Dime «Recuérdame en cinco minutos…».",
             "Digues «Recorda’m d’aquí a cinc minuts…».","Prova «Ricordami tra cinque minuti…»."}),263,3,308,DIM,t20);
  } else {
    char text[40];
    time_t when=r.utc;
    tm local{};
    localtime_r(&when,&local);
    snprintf(text,sizeof(text),"%02d:%02d",local.tm_hour,local.tm_min);
    l.label(n48,text,CX,133,TEXT);
    if(count>1){
      l.button(89,138,64,59,"<",CARD_HI,accent);
      l.button(377,138,64,59,">",CARD_HI,accent);
    }
    snprintf(text,sizeof(text),"%02u/%02u  ·  %u/%u",local.tm_mday,local.tm_mon+1,selected+1,count);
    l.label(t20,text,CX,91,DIM);
    l.fullText(r.label,224,TEXT);
    if (failed) l.label(t20,tr({"Save failed","Error al guardar","Error en desar","Errore salvataggio"}),CX,295,0xFFA8A4);
    else if(r.past()) l.label(t20,tr({"Past","Pasado","Vençut","Scaduto"}),CX,295,0xFFBD8D);
    const bool check=confirm>=0;
    l.button(CX,343,210,57,check?tr({"Delete?","¿Eliminar?","L’esborro?","Eliminare?"}):
             tr({"Delete","Eliminar","Esborra","Elimina"}),check?0xFFABA0:CARD_HI,check?0x281816:TEXT);
  }
  l.dots(5,4,408,accent);
}
static void bell(Layer &l) {
  const auto r=Mica::reminders.read(active);
  l.label(ic24,"\uf0f3",CX,62,tint(),1.35f+.1f*sinf(halo_ms()*.008f));
  l.label(t24,r.alarm()?tr({"Alarm","Alarma","Alarma","Sveglia"}):tr({"Reminder","Recordatorio","Recordatori","Promemoria"}),CX,109,tint());
  if (!dp_locked && !Mica::locked) {
    if(r.alarm())l.label(n48,faceTime,CX,196,TEXT,1.18f);
    else l.fullText(r.label,197,TEXT);
    l.button(CX,284,154,53,"+ 5 min",CARD_HI,TEXT);
  } else {
    l.label(t24,tr({"Unlock to read","Desbloquea para leer","Desbloqueja per llegir","Sblocca per leggere"}),CX,207,TEXT);
    l.label(t24,faceTime,CX,275,DIM);
  }
}
}
