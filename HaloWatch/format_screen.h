#pragma once
#include "src/factory_reset.h"

static void begin_shutdown();
namespace FormatScreen {
namespace Factory=Mica::Factory;
static constexpr LocalText title={"Format watch","Formatear","Formata","Formatta"};
static constexpr uint32_t danger=0xFFB4AB;
static Layer panel;
enum Step { Intro, Auth, Hold };
static Step step;
static uint32_t armedAt,holdAt;
static bool holding,authenticated;
static std::atomic<bool> requested,failed;
static bool usb,recovery;
static std::atomic<unsigned> percent;
static std::atomic<bool> working,done;

static bool powered(){
  const auto b=halo_battery();
  return b.ok && (b.usb || (b.present && b.percent>=35));
}
static bool busy(){
  const auto radio=Mica::radio.load();
  const auto link=Phone::snapshot();
  const auto phase=Mica::Online::view().phase;
  const auto portal=Mica::portal().phase;
  return Mica::otaPending || Mica::closing || Mica::Connections::working || recorder_busy() || claw_active() || pl_playing ||
    ringing || VoiceBackup::running() || link.transferring || link.streaming || link.speaking ||
    Studio::busy() || (portal!=Mica::PortalInfo::Closed && portal!=Mica::PortalInfo::Failed) ||
    (radio!=Mica::Radio::Off && radio!=Mica::Radio::Phone) ||
    phase==Mica::Online::Phase::Staged || phase==Mica::Online::Phase::Restarting;
}
static void clear(){
  if(step==Auth)Privacy::reset();
  step=Intro;holding=authenticated=false;armedAt=holdAt=0;
}
static void enter(){clear();failed=false;}
static void arm(){
  step=Hold;armedAt=millis();holding=false;
}
static void update(float dt){
  if(dp_locked || Mica::locked || Mica::closing || pw_mode!=PW_ACTIVE){clear();return;}
  if(step==Auth){
    if(Privacy::mode==Privacy::ApproveReset){Privacy::updatePad(dt);return;}
    const bool ok=Privacy::resetApproved;
    clear();
    if(ok){authenticated=true;arm();}
    return;
  }
  if(tapped(CX,371,216,58)){clear();halo_nav_back();return;}
  auto &gate=Mica::Screen::gate;
  if(!powered() || busy() || gate.damaged() || Privacy::waiting){clear();return;}
  if(step==Intro){
    if(tapped(CX,290,288,66)){
      failed=false;
      if(gate.enabled()){
        Privacy::reset();
        Privacy::mode=Privacy::ApproveReset;step=Auth;
      }else arm();
    }
    return;
  }
  if(millis()-armedAt>20000 || (gate.enabled() && !authenticated)){clear();return;}
  const auto &f=halo_finger;
  const bool inside=fabsf(f.x-CX)<140 && fabsf(f.y-290)<34;
  if(f.pressed && inside && !f.owner && halo_finger_claim(&holdAt)){
    holding=true;holdAt=millis();
  }
  if(!inside || !f.down || f.owner!=&holdAt)holding=false;
  if(holding && millis()-holdAt>=3000){
    clear();
    requested=true;
    begin_shutdown();
    if(!Mica::closing){requested=false;failed=true;}
  }
}
static void layout(const HaloView &v){
  if(step==Auth){Privacy::layout(v);return;}
  auto &l=panel;
  if(!l.begin(v))return;
  l.label(t_title,step==Hold?tr({"Erase all?","¿Borrar todo?","Esborro tot?","Cancello tutto?"}):
          tr(title),CX,63,danger,1,290);
  const bool power=powered(),occupied=busy();
  const bool ready=power && !occupied && !Mica::Screen::gate.damaged() && !Privacy::waiting;
  const char *info=failed?tr({"Incomplete. Restart and check.","Incompleto. Reinicia y comprueba.","Incomplet. Reinicia i comprova-ho.","Incompleto. Riavvia e verifica."}):
    !power?tr({"Connect USB or charge to 35%.","Conecta el USB o carga al 35 %.","Connecta l’USB o carrega fins al 35 %.","Collega USB o carica al 35%."}):
    !ready?tr({"Finish any recordings, transfers or updates first.","Finaliza las grabaciones, transferencias o actualizaciones.","Acaba les gravacions, transferències o actualitzacions.","Termina le registrazioni, i trasferimenti o gli aggiornamenti."}):
    step==Hold?tr({"Only this watch. Cannot be undone. Keep it powered on.",
                   "Solo este reloj. Es irreversible. Déjalo encendido hasta que termine.",
                   "Només aquest rellotge. És irreversible. Deixa’l encès fins al final.",
                   "Solo questo orologio. Operazione irreversibile. Tienilo acceso."}):
    tr({"Erases notes, music, settings, lock and pairings. Keeps micaOS.",
        "Borra notas, música, ajustes, bloqueo y vínculos. Conserva micaOS.",
        "Esborra les notes, la música, els ajustos, el bloqueig i els enllaços. Conserva micaOS.",
        "Elimina note, musica, impostazioni, blocco e abbinamenti. Conserva micaOS."});
  l.lines(info,118,5,350,TEXT,t20);
  const char *action=step==Hold?tr({"Hold for 3 s","Mantén 3 s","Mantén 3 s","Tieni premuto 3 s"}):
    Mica::Screen::gate.enabled()?tr({"Verify identity","Verificar identidad","Verifica la identitat","Verifica identità"}):
    tr({"Continue","Continuar","Continua","Continua"});
  l.button(CX,290,288,66,action,ready?(step==Hold?danger:0x432329):CARD_HI,
      ready?(step==Hold?0x321013:danger):DIM);
  if(holding){
    const float w=260*halo_clamp01(float(millis()-holdAt)/3000);
    l.pill(CX,335,260,8,CARD_HI);
    if(w>8)l.pill(CX-130+w/2,335,w,8,danger);
  }
  l.button(CX,371,216,56,tr(UpdateScreen::stop),CARD_HI,TEXT);
  l.finish();
}
static void draw(){if(step==Auth)Privacy::draw();else panel.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,clear};

// Separate boot with only the display task. The normal application, recording
// volume, preferences, network workers and restored bonds stay unopened.
static void progressFrame(float){
  if(!panel.begin({}))return;
  const bool error=failed.load(),complete=done.load();
  const char *caption=error?tr({"Incomplete","Incompleto","Incomplet","Incompleto"}):
    complete?tr({"Watch reset","Reloj formateado","Rellotge formatat","Orologio formattato"}):
    usb?tr({"Checking system","Verificando sistema","Verificant el sistema","Verifica sistema"}):
    tr({"Formatting","Formateando","Formatant","Formattazione"});
  panel.label(t_title,caption,CX,130,error?danger:0x8BEBCC,1,366);
  const auto value=percent.load();
  if(!usb && !error && !complete && working){
    char n[12];snprintf(n,sizeof(n),"%u%%",value);
    panel.label(t24,n,CX,209,TEXT);
    panel.pill(CX,248,298,12,CARD_HI);
    const auto w=298*value/100;
    if(w>12)panel.pill(CX-149+w*.5f,248,w,12,0x8BEBCC);
  }
  const char *message=error?tr({"Connect USB and restart.","Conecta el USB y reinicia.","Connecta l’USB i reinicia.","Collega USB e riavvia."}):
    complete?tr({"Restarting…","Reiniciando…","Reiniciant…","Riavvio…"}):
    !powered()?tr({"Connect USB","Conecta el USB","Connecta l’USB","Collega USB"}):
    tr({"Keep the watch on.","No apagues el reloj.","No apaguis el rellotge.","Non spegnere l’orologio."});
  panel.lines(message,working && !error && !complete?301:223,3,344,TEXT,t24);
  panel.finish();
}
static void progressDraw(){panel.draw();}
static bool startup(){
  uint8_t language=0;
  const auto boot=Factory::inspect(language);
  if(boot==Factory::Boot::Verify){
    usb=true;Mica::closing=true; // suppress input and automatic radio starts during validation
  }
  if(boot!=Factory::Boot::Resume)return false;
  recovery=true;
  watch_set_language(WatchLanguage(language));
  HaloConfig cfg;
  cfg.name="micaOS";cfg.buffers=2;cfg.brightness=100;
  if(!halo_begin(progressFrame,progressDraw,cfg))failed=true;
  return true;
}
static bool commit(){
  if(powered() && Factory::commit(uint8_t(watch_language()))){
    Factory::restart();
    return true;
  }
  failed=true;
  return false;
}
static void poll(){
  if(failed){delay(20);return;}
  if(usb){
    // Let the regular OTA health checks confirm the image or roll back.
    // The phone never erases a partition and validation comes before consent
    // is persisted in the media sector.
    if(!Mica::otaPending && powered())commit();
    return;
  }
  if(!powered()){delay(20);return;}
  working=true;
  if(!Factory::erase([](unsigned n){percent=n;})){failed=true;return;}
  done=true;
  delay(2200);
  Factory::restart();
}
}
