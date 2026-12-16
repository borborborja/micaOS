#pragma once
#include "src/screen_code.h"

namespace Privacy {
using namespace Mica::Screen;
static Layer keypad;
enum Mode { Intro, Create, Repeat, Disable, Unlock };
enum Feedback { Normal, Mismatch, Denied, Failure, Saved };
static Mode mode=Intro;
static Feedback feedback=Normal;
static Digits entered, first;
static unsigned size;
static bool waiting, overlay;
static void blank() {
  wipe(first,sizeof(first));
  wipe(entered,sizeof(entered));
  size=0;
}
static void reset() {
  blank();
  mode=Intro;
  feedback=Normal;
  if(dp_locked)halo_touch_on(false);
}
static void prompt() {
  reset();
  mode=Unlock;
  halo_touch_on(true);
  halo_damage_all();
}
static void finish() {
  if(!waiting)return;
  Result result;
  if(!gate.collect(result))return;
  waiting=false;
  if(mode==Intro)return;
  if (result==Mica::Screen::OK) {
    const bool success=mode==Unlock;
    reset();
    if(success && dp_locked){
      dp_lock_set(false);
      halo_damage_all();
    } else feedback=Saved;
  } else {
    feedback=result==Incorrect || result==Wait ? Denied:Failure;
    if(mode==Repeat) mode=Create;
  }
}
static void submit() {
  if(mode==Create){
    memcpy(first,entered,sizeof(first));
    wipe(entered,sizeof(entered));
    mode=Repeat;
    size=0;
    return;
  }
  if(mode==Repeat && !match(first,entered,sizeof(first))){
    blank();mode=Create;feedback=Mismatch;return;
  }
  const Job action=mode==Repeat?Set:mode==Disable?Remove:Verify;
  waiting=gate.submit(action,entered);
  blank();
  if(!waiting){feedback=Failure;if(mode==Repeat)mode=Create;}
}
static void updatePad(float) {
  if(waiting)return;
  if(mode==Intro){
    if(!dp_locked && tapped(CX,339,232,64)) {
      reset();
      mode=gate.enabled()?Disable:Create;
    }
    return;
  }
  if(!halo_finger.tap || halo_finger.owner)return;
  if(tapped(134,360,76,58)) {reset();return;}
  if(gate.remaining())return;
  if(tapped(332,360,76,58)){
    if(size)entered[--size]=0;
    feedback=Normal;
    return;
  }
  int digit=tapped(CX,360,86,60)?0:-1;
  for(int n=0;n<9;++n)if(tapped(134+99*(n%3),147+71*(n/3),88,62))digit=n+1;
  if(digit>=0 && size<6){
    entered[size++]=uint8_t(digit);
    feedback=Normal;
    if(size==6)submit();
  }
}
static void layout(const HaloView &v) {
  auto &l=keypad;
  if(!l.begin(v))return;
  const auto accent=tint();
  if (mode==Intro) {
    if(dp_locked) {
      l.label(ic18,"\uf023",CX,116,accent,1.9f);
      l.label(n48,faceTime,CX,204,TEXT,1.22f,330);
      l.label(t24,gate.damaged()?tr({"Storage error","Error de memoria","Error de memòria","Errore memoria"}):
         tr({"Hold PWR to unlock","Mantén PWR para abrir","Mantén PWR per obrir","Tieni premuto PWR"}),CX,294,DIM,1,377);
    } else {
      l.label(t_title,tr({"Screen PIN","PIN de pantalla","PIN de pantalla","PIN schermo"}),CX,82,TEXT,1,295);
      const auto status=gate.enabled()?tr({"On","Activado","Actiu","Attivo"}):tr({"Off","Desactivado","Inactiu","Disattivato"});
      l.label(t24,status,CX,141,feedback==Saved?accent:DIM);
      if(gate.enabled()) l.lines(tr({"Locks on sleep. Hold PWR and enter your PIN to unlock.",
          "Se bloquea al dormir. Mantén PWR y marca el PIN.",
          "Es bloqueja en repòs. Mantén PWR i introdueix el PIN.",
          "Si blocca a riposo. Tieni premuto PWR e digita il PIN."}),196,4,339,TEXT,t20);
      else l.lines(tr({"Six digits. If you forget them you must erase local data.",
          "Seis cifras. Si las olvidas, tendrás que borrar los datos.",
          "Sis xifres. Si les oblides, caldrà esborrar les dades locals.",
          "Sei cifre. Se le dimentichi devi cancellare i dati locali."}),196,4,337,TEXT,t20);
      l.button(CX,339,232,60,gate.enabled()?tr({"Remove PIN","Quitar PIN","Treu el PIN","Rimuovi PIN"}):
          tr({"Set PIN","Crear PIN","Crea el PIN","Crea PIN"}),gate.enabled()?0xFFB4AB:accent);
    }
    l.finish();
    return;
  }
  const auto delay=gate.remaining();
  char seconds[30];
  snprintf(seconds,sizeof(seconds),"%u s",delay);
  const auto title=waiting?tr({"Checking…","Comprobando…","Comprovant…","Verifica…"}):
      delay?seconds:feedback==Mismatch?tr({"Try again","Repite","Torna-hi","Riprova"}):
      feedback==Denied?tr({"Wrong PIN","PIN incorrecto","PIN incorrecte","PIN errato"}):
      feedback==Failure?tr({"Save failed","Error al guardar","Error en desar","Errore salvataggio"}):
      mode==Repeat?tr({"Repeat PIN","Repite el PIN","Repeteix el PIN","Ripeti il PIN"}):
      mode==Create?tr({"New PIN","Nuevo PIN","PIN nou","Nuovo PIN"}):
      mode==Disable?tr({"Current PIN","PIN actual","PIN actual","PIN attuale"}):
      tr({"Unlock","Desbloquear","Desbloqueja","Sblocca"});
  l.label(t24,title,CX,51,delay||feedback!=Normal?0xFFB4AB:TEXT,1,247);
  for(unsigned i=0;i<6;i++)l.disc(158+i*30,91,7,i<size?accent:0x454947);
  const auto ink=delay||waiting?DIM:TEXT;
  for(int n=0;n<10;n++){
    char digit[2]={char('0'+n),0};
    l.button(n?134+99*((n-1)%3):CX,n?147+71*((n-1)/3):360,85,60,digit,CARD_HI,ink);
  }
  l.button(134,360,73,55,"x",0x381F26,0xFFB4AB);
  l.button(332,360,73,55,"<",CARD_HI,accent);
  l.finish();
}
static void draw(){keypad.draw();}
static void leave(){if(mode!=Unlock)reset();}
static const HaloScreen SETTINGS={reset,updatePad,layout,draw,false,HALO_HOME_BOTH,leave};
}
