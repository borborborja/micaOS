#pragma once
#include "layer.h"
#include "update_screen.h"
#include "format_screen.h"

static Layer systemLayer, stopLayer;
static float shutKnob;
static uint32_t lowSince;
static std::atomic<uint32_t> finishAt;
static std::atomic<bool> stopFailed;
static bool batteryLow() {
  const auto b=halo_battery();
  return b.ok && b.present && !b.usb && !b.charging && b.percent>=0 && b.percent<=5 &&
         b.mv>=2200 && b.mv<4300;
}
static void begin_shutdown() {
  if (Mica::closing || Mica::otaPending || Mica::portal().phase==Mica::PortalInfo::Writing) return;
  stopFailed=false;
  if (pl_playing) pl_set_playing(false);
  if (pw_mode!=PW_ACTIVE) pw_wake(HALO_WAKE_TIMER);
  ringing=false;
  chronoWatch.bell=Mica::Chrono::None;
  if (recorder_busy()) recordings_stop();
  Casa::cancel();
  claw_stop();
  Mica::portalClose();
  Phone::enable(false);
  Nearby::act(Nearby::Close);
  practice=false;
  Mica::publishTraits(sprite.traits);
  finishAt=millis();
  Mica::closing=true;
  halo_damage_all();
}
// Runs in the loop task, after the audio, radio and NVS workers have had a chance to drain.
static void finish_shutdown() {
  static uint32_t sent;
  if (!Mica::closing) { sent=0; return; }
  const uint32_t age=millis()-finishAt;
  if (age<1700) return;
  if(FormatScreen::requested){
    if(!recorder_busy() && !claw_active() && !VoiceBackup::running() &&
        Mica::radio==Mica::Radio::Off && !Studio::busy()){
      if(!Mica::locked && FormatScreen::commit())return;
    }else if(age<14000)return;
    FormatScreen::failed=true;
    FormatScreen::requested=false;
    Mica::closing=false;
    return;
  }
  if (!sent && !recorder_busy() && !claw_active() && Mica::radio==Mica::Radio::Off) {
    if (Studio::flush() && Mica::flush() && halo_power_off()) { sent=millis(); return; }
  } else if (age<14000 && (!sent || millis()-sent<2600)) return;
  // A PMU NACK or a still-running CPU after 2.6 s is not a successful shutdown.
  stopFailed=true;
  Mica::closing=false;
}
static void system_tick() {
  if (!batteryLow()) { if (lowSince) stopFailed=false; lowSince=0; }
  else if (!lowSince) lowSince=millis()|1;
  else if (!stopFailed && Mica::due(millis(),lowSince+6200)) begin_shutdown();
}
static void stop_layout() {
  if (!stopLayer.begin({})) return;
  if(FormatScreen::requested){
    stopLayer.label(t_title,tr(FormatScreen::title),CX,194,0xFFB4AB,1,345);
    stopLayer.lines(tr({"Keep the watch on.","No apagues el reloj.","No apaguis el rellotge.","Non spegnere l’orologio."}),255,2,340,TEXT);
    stopLayer.finish();
    return;
  }
  stopLayer.label(t_title,batteryLow()?tr({"Low battery","Batería baja","Bateria baixa","Batteria scarica"}) :
       tr({"Powering off","Apagando","Apagant","Spegnimento"}),CX,197,0xFFABA0,1,345);
  stopLayer.label(t24,tr({"Saving data…","Guardando datos…","Desant dades…","Salvataggio dati…"}),CX,262,TEXT);
  stopLayer.finish();
}
static void system_enter() { shutKnob=0; }
static void system_update(float dt) {
  if(!dp_locked && !Mica::locked && tapped(CX,176,302,58)){halo_nav_open(UpdateScreen::screen);return;}
  const auto &f=halo_finger;
  if (f.pressed && !f.owner && fabsf(f.y-342)<44 && fabsf(f.x-120)<48) halo_finger_claim(&shutKnob);
  if (f.owner==&shutKnob) {
    if (f.down) shutKnob=halo_clamp01((f.x-120)/226);
    if (f.released && shutKnob>.91f && fabsf(f.y-342)<66) begin_shutdown();
  } else shutKnob*=fmaxf(0,1-dt*19);
}
static void system_layout(const HaloView &v) {
  auto &l=systemLayer;
  if (!l.begin(v)) return;
  char line[80];
  l.label(t24,"micaOS · 1.75C",CX,42,tint(),1,218);
  snprintf(line,sizeof(line),"%s · USB beta 2",Mica::version);
  l.label(t24,line,CX,81,TEXT,1,306);
  Mica::diagnostics(line,sizeof(line));
  l.label(t20,line,CX,116,DIM,1,340);
  l.button(CX,176,302,56,tr(UpdateScreen::title),CARD_HI,tint());
  const auto b=halo_battery();
  if (b.ok && b.present && b.percent>=0) snprintf(line,sizeof(line),"%d%% · %u mV%s",b.percent,b.mv,b.usb?" · USB":"");
  else snprintf(line,sizeof(line),"%s",b.usb?"USB":"-");
  l.label(t24,line,CX,236,TEXT);
  const auto caption=Mica::storageError ? tr({"Storage error","Error de memoria","Error de memòria","Errore memoria"}) :
          Mica::otaPending ? tr({"Checking update","Verificando versión","Verificant versió","Verifica versione"}) :
          stopFailed?tr({"Could not power off","Error al apagar","No s’ha pogut apagar","Spegnimento fallito"}):
          tr({"Slide to power off","Desliza para apagar","Llisca per apagar","Scorri per spegnere"});
  l.label(t20,caption,CX,283,DIM,1,349);
  l.pill(CX,342,304,76,0x381F26);
  for (int i=0;i<3;i++) l.label(ic24,"\uf054",280+i*25,342,0xFFB4AB,.91f,28,.32f+i*.32f);
  l.disc(120+226*shutKnob,342,32,0xFFB4AB);
  l.arc(120+226*shutKnob,344,12,4,.65f,HALO_PI*2-.65f,0x301E24);
  l.pill(120+226*shutKnob,333,4,14,0x301E24);
  l.finish();
}
static void system_draw() { systemLayer.draw(); }
static const HaloScreen SYSTEM_SCREEN={system_enter,system_update,system_layout,system_draw,false,HALO_HOME_BOTH};
