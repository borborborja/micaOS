#pragma once
#include "src/screen_code.h"
#include "src/screen_sleep.h"

namespace Privacy {
using namespace Mica::Screen;
static Layer keypad;
enum Mode { Intro, Create, Repeat, Disable, Unlock, ApproveReset, Delay };
enum Feedback { Normal, Mismatch, Denied, Failure, Saved, Short };
static Mode mode=Intro;
static Feedback feedback=Normal;
static Digits entered, first;
static unsigned size;
static Kind method=Pin;
static Trace stroke;
static constexpr int gridX(int n){return CX+((n-1)%3-1)*99;}
static constexpr int gridY(int n){return 143+(n-1)/3*93;}
static bool waiting, overlay, resetApproved, discard;
static void blank() {
  wipe(first,sizeof(first));
  wipe(entered,sizeof(entered));
  size=0;
  stroke.clear();
}
static void reset() {
  blank();
  resetApproved=false;
  if(waiting)discard=true;
  method=gate.kind();
  mode=Intro;
  feedback=Normal;
  if(dp_locked){halo_touch_on(false);dp_lock.target=1;}
}
static void prompt() {
  reset();
  if(gate.damaged())return;
  mode=Unlock;
  // Use the user's normal brightness for the pad, keeping the lock set.
  dp_lock.target=0;
  halo_touch_on(true);
  halo_damage_all();
}
static void finish() {
  if(!waiting)return;
  Result result;
  if(!gate.collect(result))return;
  waiting=false;
  if(discard){discard=false;return;}
  if(mode==Intro)return;
  if (result==Mica::Screen::OK) {
    const bool success=mode==Unlock;
    const bool resetOk=mode==ApproveReset;
    if(mode==Disable || mode==Repeat)lockMinutes=0;
    reset();
    resetApproved=resetOk;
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
  waiting=gate.submit(action,entered,method);
  blank();
  if(waiting)requestVerification();
  if(!waiting){feedback=Failure;if(mode==Repeat)mode=Create;}
}
static void drawPattern(){
  if(tapped(CX,403,139,52)){reset();return;}
  if(gate.remaining())return;
  const auto &f=halo_finger;
  if(f.pressed)stroke.clear();
  if((f.down || f.released) && (!f.owner || f.owner==&stroke)){
    for(int node=1;node<=9;node++){
      const float dx=f.x-gridX(node),dy=f.y-gridY(node);
      if(dx*dx+dy*dy<=32*32 && halo_finger_claim(&stroke)){
        feedback=Normal;
        stroke.append(node);
        break;
      }
    }
  }
  if(f.released && stroke.count){
    const bool ready=stroke.encode(entered);
    stroke.clear();
    if(ready)submit();
    else feedback=Short;
  }
}
static const char *delayName(uint8_t minutes){
  switch(minutes){
    case 5:return "5 min";
    case 10:return "10 min";
    case 15:return "15 min";
    case 20:return "20 min";
    case 30:return "30 min";
    default:return tr({"Immediately","Inmediato","Al moment","Subito"});
  }
}
static constexpr LocalText afterSleep={"Lock after standby","Bloquear tras el reposo","Bloqueja en repòs","Blocca dopo il riposo"};
static void updatePad(float) {
  if(waiting)return;
  if(mode==Delay){
    if(dp_locked || !gate.enabled() || gate.damaged() || tapped(CX,384,190,57)){reset();return;}
    for(unsigned i=0;i<sizeof(delays);i++)if(tapped(149+(i%2)*168,148+(i/2)*75,155,64)){
      lockMinutes=delays[i];
      reset();
      return;
    }
    return;
  }
  if(mode==Intro){
    if(dp_locked || gate.damaged())return;
    if(gate.enabled() && tapped(CX,211,336,91)){
      mode=Delay;
    }else if(!gate.enabled() && tapped(CX,258,245,65)){
      reset();
      method=Pattern;
      mode=Create;
    }else if(tapped(CX,339,244,64)) {
      reset();
      mode=gate.enabled()?Disable:Create;
    }
    return;
  }
  if(method==Pattern){drawPattern();return;}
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
  if(mode==Delay){
    l.label(t_title,tr({"Auto-lock","Autobloqueo","Bloqueig automàtic","Blocco automatico"}),CX,58,TEXT,1,266);
    l.label(t20,tr({"After automatic standby","Tras el reposo automático","Des del repòs automàtic","Dopo il riposo automatico"}),CX,97,DIM,1,330);
    for(unsigned i=0;i<sizeof(delays);i++){
      const bool active=lockMinutes==delays[i];
      l.button(149+(i%2)*168,148+(i/2)*75,155,63,delayName(delays[i]),
               active?accent:CARD_HI,active?0x10201C:TEXT);
    }
    l.button(CX,384,190,56,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
    l.finish();
    return;
  }
  if (mode==Intro) {
    if(dp_locked) {
      l.label(ic18,"\uf023",CX,116,accent,1.9f);
      l.label(n48,faceTime,CX,204,TEXT,1.22f,330);
      l.label(t24,gate.damaged()?tr({"Storage error","Error de memoria","Error de memòria","Errore memoria"}):
         tr({"Press BOOT to unlock","Pulsa BOOT para abrir","Prem BOOT per obrir","Premi BOOT per aprire"}),CX,294,DIM,1,377);
    } else {
      l.label(t_title,tr({"Screen lock","Bloqueo","Bloqueig","Blocco schermo"}),CX,72,TEXT,1,297);
      if(gate.enabled()){
        const bool pattern=gate.kind()==Pattern;
        l.label(t24,pattern?tr({"Pattern on","Patrón activo","Patró actiu","Sequenza attiva"}):
            tr({"PIN on","PIN activo","PIN actiu","PIN attivo"}),CX,124,accent);
        l.pill(CX,211,336,91,CARD_HI,1,28);
        l.label(t20,tr(afterSleep),CX-7,193,TEXT,1,278);
        l.label(t24,delayName(lockMinutes),CX-7,229,accent,1,260);
        l.label(ic24,"\uf054",CX+133,211,accent,.8f);
        l.label(t20,delaySaveFailed?tr({"Could not save","Error al guardar","Error en desar","Errore salvataggio"}):
                tr({"Manual lock is instant","Bloqueo manual inmediato","Bloqueig manual immediat","Blocco manuale immediato"}),
                CX,284,delaySaveFailed?0xFFB4AB:DIM,1,349);
        l.button(CX,339,244,60,pattern?tr({"Remove pattern","Quitar patrón","Treu el patró","Togli sequenza"}):
            tr({"Remove PIN","Quitar PIN","Treu el PIN","Rimuovi PIN"}),0xFFB4AB);
      }else{
        l.lines(tr({"If you forget your PIN or pattern, you must erase local data.",
            "Si olvidas el PIN o el patrón, tendrás que borrar los datos locales.",
            "Si oblides el PIN o el patró, caldrà esborrar les dades locals.",
            "Se dimentichi PIN o sequenza, dovrai cancellare i dati locali."}),127,4,345,DIM,t20);
        l.button(CX,258,244,61,tr({"Draw pattern","Crear patrón","Crea un patró","Crea sequenza"}),accent);
        l.button(CX,339,244,61,tr({"6-digit PIN","PIN de 6 cifras","PIN de 6 xifres","PIN a 6 cifre"}),CARD_HI,TEXT);
      }
    }
    l.finish();
    return;
  }
  if(mode==Unlock)Charge::badge(l,halo_battery(),CX,22);
  const auto delay=gate.remaining();
  char seconds[30];
  snprintf(seconds,sizeof(seconds),"%u s",delay);
  if(method==Pattern){
    if(waiting){
      // Hide the stroke instantly. Animate only three small marks while
      // verification runs, without repainting a grid or a watch face.
      l.label(t24,tr({"Checking…","Comprobando…","Comprovant…","Verifica…"}),CX,204,TEXT);
      for(int i=0;i<3;i++)l.disc(CX+(i-1)*25,251,6,halo_ms()/125%3==unsigned(i)?accent:CARD_HI);
      l.finish();
      return;
    }
    const auto title=delay?seconds:feedback==Mismatch?tr({"Try again","No coincide","No coincideix","Riprova"}):
      feedback==Denied?tr({"Wrong pattern","Patrón incorrecto","Patró incorrecte","Sequenza errata"}):
      feedback==Failure?tr({"Save failed","Error al guardar","Error en desar","Errore salvataggio"}):
      mode==Repeat?tr({"Repeat pattern","Repite el patrón","Repeteix el patró","Ripeti la sequenza"}):
      mode==Create?tr({"New pattern","Nuevo patrón","Patró nou","Nuova sequenza"}):
      mode==Disable || mode==ApproveReset?tr({"Current pattern","Patrón actual","Patró actual","Sequenza attuale"}):
      tr({"Unlock","Desbloquear","Desbloqueja","Sblocca"});
    l.label(t24,title,CX,49,delay||feedback!=Normal?0xFFB4AB:TEXT,1,240);
    l.label(t20,tr({"Join at least 4 dots","Une al menos 4 puntos","Uneix almenys 4 punts","Unisci almeno 4 punti"}),
            CX,86,feedback==Short?0xFFB4AB:DIM,1,300);
    // Keep a bounded trail only while the finger is on the glass.
    for(int i=1;i<stroke.count;i++){
      const int a=stroke.nodes[i-1],b=stroke.nodes[i];
      for(int k=1;k<8;k++)l.disc(gridX(a)+(gridX(b)-gridX(a))*k/8.f,
          gridY(a)+(gridY(b)-gridY(a))*k/8.f,3.8f,accent,.78f);
    }
    for(int n=1;n<=9;n++){
      const bool on=stroke.contains(n);
      l.disc(gridX(n),gridY(n),on?27:23,on?accent:CARD_HI,on?.32f:1.f);
      l.disc(gridX(n),gridY(n),on?11:7,on?accent:delay?DIM:TEXT);
    }
    l.button(CX,403,139,50,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
    l.finish();
    return;
  }
  const auto title=waiting?tr({"Checking…","Comprobando…","Comprovant…","Verifica…"}):
      delay?seconds:feedback==Mismatch?tr({"Try again","Repite","Torna-hi","Riprova"}):
      feedback==Denied?tr({"Wrong PIN","PIN incorrecto","PIN incorrecte","PIN errato"}):
      feedback==Failure?tr({"Save failed","Error al guardar","Error en desar","Errore salvataggio"}):
      mode==Repeat?tr({"Repeat PIN","Repite el PIN","Repeteix el PIN","Ripeti il PIN"}):
      mode==Create?tr({"New PIN","Nuevo PIN","PIN nou","Nuovo PIN"}):
      mode==Disable || mode==ApproveReset?tr({"Current PIN","PIN actual","PIN actual","PIN attuale"}):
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
