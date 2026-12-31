#pragma once
#include "src/openclaw_link.h"
#include "src/watch_audio.h"
#include "node_voice.h"
#include "speech_picker.h"
#include "src/phone.h"
#include "src/approval.h"
#include "src/reminders.h"
#include "spirit.h"
#include "answer_view.h"
#include "chat_view.h"
#include "wifi_request.h"

static Layer assistant;
static NodeScreen::VoicePicker assistantModes;
static NodeScreen::SpeechPicker speechPicker;
static bool pressing, ptMode, assistantSettings, assistantWifi,pressBoot,bootLatched;
enum class BootVoice:uint8_t { Off, Tap, Hold };
static BootVoice bootVoice=BootVoice::Off;
static uint32_t voiceDeadline;
static WifiRequest voiceWifi;
enum class VoiceRoute:uint8_t { None, Mobile, Bridge, Node };
static VoiceRoute voiceRoute;
static bool assistant_node(const Mica::Node::Status &n) {
  return voiceRoute==VoiceRoute::Node || (n.paired && n.active && !n.pocket && !n.profiles.viaPhone() &&
       !assistantWifi && !WatchClaw::active() && !voiceWifi.active() && !assistantSettings);
}
static bool assistant_mobile() {
  if(pressing)return voiceRoute==VoiceRoute::Mobile;
  const auto phone=Phone::snapshot();
  if(assistantWifi || voiceWifi.active() || assistantSettings || phone.mode!=Phone::Connected)return false;
  if(Mica::Node::status().profiles.viaPhone())return true;
  // Keep the route until the end of the utterance. A Wi-Fi network alone
  // cannot replace Pocket if no standalone voice bridge has been paired.
  return phone.streaming || phone.speaking || phone.answering ||
         !Mica::Connections::preferWifi() || !(WatchClaw::paired() || assistant_node(Mica::Node::status()));
}
static float signalLevel;
static bool claw_active() {
  return WatchClaw::active() || Phone::snapshot().streaming || Mica::Node::status().thinking;
}
static void claw_stop() {
  Mica::Node::cancelVoice();
  voiceRoute=VoiceRoute::None;
  voiceWifi.cancel();
  assistantModes.close();
  speechPicker.close();
  assistantSettings=assistantWifi=false;
  answerView.close();
  chatView.close();
  callView.close();
  Mica::answer.clear();
  WatchClaw::stop();
  Phone::cancel();
  pressing=pressBoot=bootLatched=false;
  bootVoice=BootVoice::Off;
}
static void claw_build() { WatchClaw::begin(); }
static void claw_enter() {
  MDiag::record(MDiag::AssistantOpen);
  answerView.close();
  chatView.enter();
  callView.close();
  Mica::answer.clear();
  WatchClaw::enter();
  ptMode=Mica::options().pushToTalk();
  assistantModes.close();
  speechPicker.close();
  assistantSettings=assistantWifi=false;
  voiceWifi.cancel();
  WatchClaw::setPushMode(ptMode);
  signalLevel=0;
  pressing=false;
}
static const char *claw_status(WatchClaw::State state) {
  using namespace WatchClaw;
  switch (state) {
    case Setup: return tr({"Connect an assistant", "Configura la IA", "Configura la IA", "Configura l’IA"});
    case Idle: return tr({"Ready to talk", "Todo listo", "A punt per parlar", "Pronto a parlare"});
    case JoiningWiFi: return tr({"Joining Wi-Fi", "Conectando al Wi-Fi", "Connectant al Wi-Fi", "Connessione Wi-Fi"});
    case Securing: return tr({"Verifying connection", "Verificando conexión", "Verificant la connexió", "Verifica connessione"});
    case Linking: return tr({"Opening the call", "Abriendo la llamada", "Obrint la trucada", "Avvio chiamata"});
    case Listening: return tr({"Listening", "Escuchando", "Escoltant", "In ascolto"});
    case Thinking: return tr({"Thinking", "Pensando", "Pensant", "Sto pensando"});
    case Speaking: return tr({"Speaking", "Hablando", "Parlant", "Sto parlando"});
    case Ending: return tr({"Ending the call", "Terminando la llamada", "Acabant la trucada", "Fine chiamata"});
    case WiFiError: return tr({"Wi-Fi unavailable", "Wi-Fi no disponible", "Wi-Fi no disponible", "Wi-Fi non disponibile"});
    case TLSError: return tr({"Bridge unreachable", "Puente inaccesible", "Pont inaccessible", "Ponte irraggiungibile"});
    case Pairing: return tr({"Approve the bridge", "Autoriza el puente", "Autoritza el pont", "Autorizza il ponte"});
    case BridgeAuth: return tr({"Set up the bridge again", "Vuelve a configurar el puente", "Torna a configurar el pont", "Riconfigura il ponte"});
    case Busy: return tr({"Bridge busy", "Puente ocupado", "Pont ocupat", "Ponte occupato"});
    case GatewayError: return tr({"Connection lost", "Conexión perdida", "Connexió perduda", "Connessione persa"});
    case TalkError: return tr({"No response", "Sin respuesta", "Sense resposta", "Nessuna risposta"});
    case ClockError: return tr({"Check the time","Comprueba la hora","Comprova l’hora","Verifica l’ora"});
    case RateLimited: return tr({"Too many requests","Demasiadas consultas","Massa consultes","Troppe richieste"});
    case NoTranscript: return tr({"No transcript","Sin transcripción","Sense transcripció","Trascrizione assente"});
    case TurnTimeout: return tr({"Reply timed out","Se agotó el tiempo","Temps d’espera esgotat","Tempo scaduto"});
    case AudioError: return tr({"Audio unavailable", "Audio no disponible", "Àudio no disponible", "Audio non disponibile"});
  }
  return "";
}

static const char *claw_hint(WatchClaw::State state) {
  using namespace WatchClaw;
  switch (state) {
    case Setup: return tr({"Web panel or Bluetooth", "Panel web o Bluetooth", "Panell web o Bluetooth", "Pannello web o Bluetooth"});
    case Idle: return tr({"Live voice conversation", "Conversación de voz en directo", "Conversa de veu en directe", "Conversazione dal vivo"});
    case Speaking: return tr({"Microphone paused", "Micrófono en pausa", "Micròfon en pausa", "Microfono in pausa"});
    case WiFiError: return tr({"Check the 2.4 GHz network", "Comprueba la red de 2,4 GHz", "Comprova la xarxa de 2,4 GHz", "Controlla la rete a 2,4 GHz"});
    case TLSError: return tr({"Check the address and certificate", "Revisa la dirección y el certificado", "Revisa l’adreça i el certificat", "Verifica indirizzo e certificato"});
    case Pairing: return tr({"Accept it in OpenClaw", "Acéptalo en OpenClaw", "Accepta’l a l’OpenClaw", "Approva in OpenClaw"});
    case BridgeAuth: return tr({"Use USB to pair it again", "Conéctalo por USB", "Connecta’l per USB", "Ricollega via USB"});
    case Busy: return tr({"Another call is active", "Hay otra llamada activa", "Hi ha una altra trucada activa", "C’è una chiamata attiva"});
    case GatewayError: return tr({"Check the gateway and the bridge", "Revisa el gateway y el puente", "Revisa la passarel·la i el pont", "Controlla gateway e ponte"});
    case TalkError: return tr({"Check the model and permissions", "Revisa el modelo y los permisos", "Revisa el model i els permisos", "Verifica il modello e i permessi"});
    case ClockError: return tr({"Set date and time to verify TLS","Ajusta fecha y hora para TLS","Ajusta la data i l’hora per al TLS","Imposta data e ora per TLS"});
    case RateLimited: return tr({"Wait before asking again","Espera antes de preguntar","Espera abans de tornar-hi","Attendi e riprova"});
    case NoTranscript: return tr({"Choose Voice or check OpenClaw","Elige Voz o revisa OpenClaw","Tria Veu o revisa OpenClaw","Scegli Voce o verifica OpenClaw"});
    case TurnTimeout: return tr({"Check actions before repeating","Revisa la acción antes de repetir","Comprova l’acció abans de repetir","Verifica prima di ripetere"});
    case AudioError: return tr({"Check the recorder and speaker", "Revisa la grabadora y el altavoz", "Revisa la gravadora i l’altaveu", "Verifica registratore e audio"});
    default: return "";
  }
}

static bool assistantShown;
static uint32_t assistantPressedAt;
static uint32_t assistant_limit(bool pocketOrNode){return pocketOrNode?15000u:22000u;}
static uint32_t assistant_remaining(uint32_t now,uint32_t since,uint32_t limit){
  const uint32_t elapsed=now-since;
  return elapsed<limit?limit-elapsed:0;
}
static bool assistant_retry(const Phone::Snapshot &p){
  return p.captureFailed && !p.streaming && p.mode==Phone::Connected && p.voiceGate<=Phone::VoiceGate::Ready;
}
// An explicit microphone tap can stay open until Send. Holding the same
// control always ends with the original release, even if the UI changed.
static bool tapMic,cancelTouch;
static void assistant_hold(bool down) {
  if(down)MDiag::record(MDiag::Press);
  if (down && (recorder_busy() || voiceWifi.active() || assistantSettings || answerView.active() || Mica::approval.view().token)){
    MDiag::record(MDiag::Rejected,recorder_busy()?1:voiceWifi.active()?2:assistantSettings?3:answerView.active()?4:5);
    return;
  }
  if (down==pressing)return;
  // Route the release to the same recorder even if Bluetooth changes mid-press.
  if(down) {
    tapMic=cancelTouch=false;
    if(assistant_mobile()){
      const auto phone=Phone::snapshot();
      if(!phone.streaming && phone.voiceGate>Phone::VoiceGate::Ready){
        MDiag::record(MDiag::VoiceGate,int(phone.voiceGate));return;
      }
      voiceRoute=VoiceRoute::Mobile;
    }
    else if(WatchClaw::active())voiceRoute=VoiceRoute::Bridge;
    else if(assistant_node(Mica::Node::status()) && Mica::Node::talk(true,!ui.textOnly()))voiceRoute=VoiceRoute::Node;
    else {MDiag::record(MDiag::Rejected,6);return;}
    MDiag::record(MDiag::Route,int(voiceRoute));
    chatView.close();
    callView.hide();
  }
  if (down && ptMode && WatchClaw::active()) {
    const auto state=WatchClaw::snapshot().state;
    if (state==WatchClaw::Thinking || state==WatchClaw::Speaking) WatchClaw::interrupt();
  }
  if (!down) tapMic=pressBoot=bootLatched=false;
  pressing=down;
  if (down) assistantPressedAt=millis();
  else MDiag::record(MDiag::ReleaseMs,int(millis()-assistantPressedAt));
  if (voiceRoute==VoiceRoute::Mobile)Phone::talk(down);
  else if (voiceRoute==VoiceRoute::Bridge)WatchClaw::push(down);
  else if (!down && voiceRoute==VoiceRoute::Node)Mica::Node::talk(false,!ui.textOnly());
  if(!down)voiceRoute=VoiceRoute::None;
}
static void assistant_leave() {
  assistantShown=false;
  pressBoot=false;
  claw_stop();
}
static uint32_t presentedOffer, previewToken, previewStamp;
static time_t wakePreview;
static bool schedule_offer(const Mica::Offer &o) {
  if (dp_locked || Mica::locked) return false;
  const auto now=time(nullptr);
  if (o.kind=='C') return Mica::setDaily(Mica::options().alarm,false);
  if (o.kind=='A') return Mica::validTime(now) && Mica::setDaily(o.minutes,true);
  if (o.kind=='K') {
    // Refuse to silently change date if the target passed while the
    // confirmation was on screen, or the clock or time zone changed.
    if(!wakePreview || previewToken!=o.token || previewStamp!=o.at ||
       Mica::nextAlarm(now,o.minutes)!=wakePreview)return false;
    return Mica::reminders.at(now,wakePreview,tr({"Alarm","Alarma","Alarma","Sveglia"}),true);
  }
  return o.kind=='B' && Mica::reminders.add(now,o.minutes,o.text);
}
static bool offer_update() {
  const auto o=Mica::approval.view();
  if (!o.token) return false;
  if (pressing) assistant_hold(false);
  if (presentedOffer!=o.token || Mica::locked) return true;
  const bool confirm=tapped(CX,323,236,61);
  if ((confirm || tapped(CX,390,220,53)) && Mica::approval.choose(o.token,confirm,millis(),schedule_offer) && confirm && o.kind=='T') {
    chronoWatch.left=chronoWatch.timer=0;
    chronoWatch.minutes=o.minutes;
    chronoWatch.countdown(uptime_ms());
  }
  return true;
}
static void offer_layout(Layer &l,const Mica::Offer &o) {
  const bool wake=o.kind=='K',daily=o.kind=='A',disable=o.kind=='C';
  if(wake && (previewToken!=o.token || previewStamp!=o.at)){
    previewToken=o.token;previewStamp=o.at;
    wakePreview=Mica::nextAlarm(time(nullptr),o.minutes);
  }
  const auto title=wake?tr({"Alarm","Alarma","Alarma","Sveglia"}):
    daily?tr({"Every day","Cada día","Cada dia","Ogni giorno"}):
    disable?tr({"Daily alarm","Alarma diaria","Alarma diària","Sveglia giornaliera"}):
    o.kind=='S'?tr({"Shopping list","Lista de la compra","Llista de la compra","Lista della spesa"}):
    o.kind=='R'?tr({"No alarm","Sin alarma","Sense alarma","Senza sveglia"}):
    o.kind=='B'?tr({"Reminder","Recordatorio","Recordatori","Promemoria"}):
    o.kind=='D'?tr({"Diary","Diario","Diari","Diario"}):
    o.kind=='M'?tr({"Memory","Memoria","Memòria","Memoria"}):
    o.kind=='E'?tr({"New event","Nueva cita","Cita nova","Nuovo evento"}):
    (chronoWatch.timer || chronoWatch.left)?tr({"Replace timer?","¿Cambiar tiempo?","Canvio el temps?","Cambia timer?"}):
    tr({"Timer","Temporizador","Temporitzador","Timer"});
  if (o.kind=='B') {
    char duration[22];
    snprintf(duration,sizeof(duration),"+ %u min",o.minutes);
    l.label(t20,title,CX,47,DIM);
    l.label(t_title,duration,CX,96,tint(),1,315);
  } else {
    l.label(t20,o.mobile?"Mica Pocket":"Mica · Wi-Fi",CX,51,DIM);
    l.label(t_title,title,CX,99,tint(),1,336);
  }
  if(wake || daily || disable) {
    char text[38];
    const unsigned minutes=disable?ui.alarm:o.minutes;
    snprintf(text,sizeof(text),"%02u:%02u",minutes/60,minutes%60);
    l.label(n48,text,CX,187,TEXT,1.32f,335);
    const char *description=Mica::zoneLabels[ui.zone];
    if(wake && wakePreview){
      tm local{};localtime_r(&wakePreview,&local);
      snprintf(text,sizeof(text),"%02d/%02d  ·  %s",local.tm_mday,local.tm_mon+1,Mica::zoneLabels[ui.zone]);
      description=text;
    } else if(!disable && (!Mica::validTime(time(nullptr)) || (wake&&!wakePreview))) {
      description=tr({"Check the time","Revisa la hora","Revisa l’hora","Verifica l’ora"});
    } else if(disable && !ui.daily)description=tr({"Already off","Ya desactivada","Ja està desactivada","Già disattivata"});
    else if(daily && ui.daily && ui.alarm!=o.minutes) {
      snprintf(text,sizeof(text),tr({"Replaces %02u:%02u","Sustituye a %02u:%02u","Substitueix les %02u:%02u","Sostituisce le %02u:%02u"}),ui.alarm/60,ui.alarm%60);
      description=text;
    }
    l.label(t24,description,CX,253,DIM,1,350);
  } else if (o.kind=='T') {
    char text[20];
    snprintf(text,sizeof(text),"%u min",o.minutes);
    l.label(t_title,text,CX,210,TEXT,1.52f,335);
  } else {
    l.fullText(o.text,204,TEXT);
  }
  l.button(CX,323,236,61,disable?tr({"Disable","Desactivar","Desactiva","Disattiva"}):o.kind=='T'?tr({"Start","Iniciar","Inicia","Avvia"}):
    o.kind=='E'?tr({"Prepare","Preparar","Prepara","Prepara"}):tr({"Save","Guardar","Desa","Salva"}),tint());
  l.button(CX,390,208,51,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  presentedOffer=o.token;
}
static void assistant_preference(uint8_t speech) {
  auto value=Mica::options();
  value.speech=speech;
  Mica::change(value);
  ptMode=value.pushToTalk();
  WatchClaw::setPushMode(ptMode);
}
namespace NodeScreen {
  static void show();
}
static void assistant_preferences(Layer &l) {
  const bool mobile=Phone::snapshot().mode==Phone::Connected;
  speechPicker.shortcut(l);
  auto choice=[&](int x,int y,bool on,const char *label) {
    l.button(x,y,148,55,label,on?tint():CARD_HI,on?0x10201C:TEXT);
  };
  const auto node=Mica::Node::status();
  if(node.active && node.paired && !node.profiles.viaPhone() && node.voiceMode==Mica::Node::VoiceMode::Note){
    l.label(t24,tr({"Voice note · text only","Nota de voz · solo texto","Nota de veu · només text","Nota vocale · solo testo"}),CX,95,TEXT,1,326);
  }else{
    choice(153,95,!ui.textOnly(),tr({"Voice","Voz","Veu","Voce"}));
    choice(313,95,ui.textOnly(),tr({"Text","Texto","Text","Testo"}));
  }
  const bool last=Mica::Conversation::lastOnly;
  choice(153,257,!last,tr({"Full chat","Chat continuo","Xat continu","Chat intera"}));
  choice(313,257,last,tr({"Latest turn","Último turno","Últim torn","Ultimo turno"}));
  if(node.active && node.paired && node.profiles.viaPhone()) {
    l.label(t24,node.profiles.label(node.profiles.current),CX,154,AgentArt::color(node.profiles.current),1,338);
    l.label(t20,tr({"Requires Mica Pocket","Necesita Mica Pocket","Cal Mica Pocket","Serve Mica Pocket"}),CX,193,TEXT,1,345);
    char name[68];
    snprintf(name,sizeof(name),"OpenClaw · %s",node.profiles.first);
    l.button(CX,322,282,55,name,0x1B3933,tint());
  }else if(node.active && node.paired) {
    l.label(t20,tr({"OpenClaw voice mode","Modo de voz de OpenClaw","Mode de veu d’OpenClaw","Modalità voce OpenClaw"}),CX,145,DIM);
    l.button(CX,192,278,55,NodeScreen::voiceLabel(node.voiceMode),0x1B3933,tint());
    l.button(CX,322,278,55,"Mica Pont · Wi-Fi",0x1B3933,tint());
  }else{
    l.label(t20,tr({"Wi-Fi microphone","Micrófono Wi-Fi","Micròfon Wi-Fi","Microfono Wi-Fi"}),CX,145,DIM);
    choice(153,192,!ptMode,tr({"Hands-free","Manos libres","Mans lliures","Mani libere"}));
    choice(313,192,ptMode,tr({"Hold to talk","Pulsa y habla","Prem i parla","Tieni premuto"}));
    const auto route=mobile?tr({"Switch to Wi-Fi","Pasar a Wi-Fi","Canvia a Wi-Fi","Passa al Wi-Fi"}):
        tr({"Wi-Fi without phone","Wi-Fi sin móvil","Wi-Fi sense mòbil","Wi-Fi senza telefono"});
    l.button(CX,322,278,55,route,0x1B3933,tint());
  }
  l.button(CX,386,195,53,tr({"Done","Listo","Fet","Fatto"}),CARD_HI,TEXT);
}
static void claw_update(float dt) {
  using namespace WatchClaw;
  using Mica::Node::Voice;
  assistantShown=true;
  if(halo_finger.pressed && MDiag::log.enabled){
    const auto &hit=halo_finger;
    MDiag::record(MDiag::TouchZone,hit.owner?1:assistantSettings?2:answerView.active()?3:
      Mica::approval.view().token?4:voiceWifi.active()?5:
      (fabsf(hit.x-CX)<137 && hit.y>=81 && hit.y<=219)?0:6);
  }
  if (offer_update()) {if (answerView.active())answerView.close();return;}
  if (answerView.active()) {answerView.update();return;}
  const auto s=snapshot();
  const auto p=Phone::snapshot();
  const auto n=Mica::Node::status();
  if(!active())callView.close();
  if(active() && s.started && millis()-s.started>1800000u){stop();return;}
  if (voiceWifi.active()) {
    if (voiceWifi.update(paired())) {
      assistantWifi=true;
      start(Mica::Speech::selected().code());
      voiceWifi.cancel();
    }
    return;
  }
  if (assistantWifi && !active() && s.state==Idle) assistantWifi=false;
  if (assistantSettings) {
    if(speechPicker.visible()){speechPicker.update(claw_active());return;}
    if(assistantModes.visible){
      if(!n.active || n.profiles.viaPhone())assistantModes.close();
      else assistantModes.update(n);
      return;
    }
    if(tapped(CX,43,222,44)){speechPicker.open();return;}
    if(!n.active || !n.paired || n.profiles.viaPhone() || n.voiceMode!=Mica::Node::VoiceMode::Note){
      if (tapped(153,95,148,61)) assistant_preference(ui.speech&2);
      if (tapped(313,95,148,61)) assistant_preference(ui.speech|1);
    }
    if(tapped(153,257,148,60) || tapped(313,257,148,60)){
      const bool last=halo_finger.x>CX;
      if(last!=Mica::Conversation::lastOnly){Mica::Conversation::compact(last);chatView.enter();}
      return;
    }
    if(n.active && n.paired && n.profiles.viaPhone()){
      if(tapped(CX,322,282,58) && AgentArt::pick(n.profiles,0)){
        assistantSettings=false;return;
      }
    }else if(n.active && n.paired) {
      if(tapped(CX,192,278,61)){assistantModes.open(n);return;}
    }else{
      if (tapped(153,192,148,61)) assistant_preference(ui.speech&1);
      if (tapped(313,192,148,61)) assistant_preference(ui.speech|2);
    }
    if (!n.profiles.viaPhone() && tapped(CX,322,278,61)) {assistantSettings=false;chatView.close();voiceWifi.review();}
    if (tapped(CX,386,195,56)) {assistantSettings=false;assistantWifi=false;enter();}
    return;
  }
  if (!active() && !p.streaming && !p.speaking && !p.answering && !pressing && !n.thinking){
    if(chatView.reveal())return;
    if(n.profiles.multiple() && (chatView.active()?chatView.profileTap():tapped(379,162,98,72))){
      AgentArt::pick(n.profiles,n.profiles.next());
      return;
    }
    if (!chatView.active() && tapped(86,162,94,66) && chatView.available(n.conversation())){
      chatView.enter();chatView.observe(n.conversation(),true);return;
    }
    if (tapped(CX,45,220,58)) {assistantSettings=true;return;}
  }
  const bool phone=assistant_mobile();
  const bool direct=!phone && assistant_node(n);
  // A failed start must release hands-free mode too. Otherwise its
  // "Starting mic" message can hide the actual error for the whole turn.
  if(pressing && ((phone && (p.captureFailed || p.mode!=Phone::Connected ||
       (!p.streaming && p.voiceGate>Phone::VoiceGate::Ready))) ||
       (direct && !n.thinking && (n.voice==Mica::Node::Voice::MicError ||
        n.voice==Mica::Node::Voice::NeedPhone || n.voice==Mica::Node::Voice::Interrupted)))){
    assistant_hold(false);return;
  }
  const auto &f=halo_finger;
  const bool ready=s.state==Listening || s.state==Thinking || s.state==Speaking;
  if(active() && ready && !pressing && bootVoice==BootVoice::Off){
    callView.live(s.question,Mica::answer);
    if(callView.active()){
      if(tapped(317,47,56,56)){stop();callView.close();return;}
      if(ptMode && callView.microphone()){
        assistant_hold(true);tapMic=pressing;
      }else if(!ptMode && tapped(CX,384,156,56))mute(!s.muted);
      else callView.update();
      return;
    }
  }
  if(!pressing && !active()){
    const unsigned slot=n.conversation();
    const bool waitingPhone=phone && p.streaming && p.answering && !p.chatReply &&
      !p.captureFailed && !Mica::answer.ready() && !p.speaking;
    const bool waitingNode=direct && n.thinking && !n.reply &&
      (n.voice==Voice::Sending || n.voice==Voice::Dictating || n.voice==Voice::Thinking);
    if(waitingPhone || waitingNode){
      const auto step=waitingPhone && *p.status?p.status:
        waitingNode && n.task!=Mica::Node::Task::None?NodeScreen::activity(n.task):
        waitingNode && n.voice==Voice::Dictating?tr({"Transcribing…","Transcribiendo…","Transcrivint…","Trascrizione…"}):
        claw_status(Thinking);
      chatView.wait(slot,"",step);
    }else{
      const bool complete=(phone && p.chatReply) || (direct && n.reply);
      if(chatView.waiting()){
        if(complete)chatView.enter();else chatView.close();
      }
      chatView.observe(slot,complete || (!p.streaming && !n.thinking && !(phone && p.captureFailed)));
    }
  }
  if(chatView.active() && !pressing && bootVoice==BootVoice::Off){
    if(p.streaming || p.speaking || p.answering || n.thinking){
      if(tapped(CX,384,156,56)){
        if(n.thinking)Mica::Node::cancelVoice();
        if(p.streaming || p.speaking || p.answering)Phone::cancel();
        if(chatView.waiting())chatView.enter();
      }else chatView.update();
    }else if(chatView.microphone()){
      if(!recorder_busy()){
        if((phone && p.voiceGate<=Phone::VoiceGate::Ready) || (direct && n.chat)){
          assistant_hold(true);
          tapMic=pressing;
        }else chatView.close();
      }
    }else chatView.update();
    return;
  }
  if (bootVoice!=BootVoice::Off) {
    MDiag::record(MDiag::Gesture,int(bootVoice));
    const auto request=bootVoice;
    bootVoice=BootVoice::Off;
    if (Mica::due(halo_ms(),voiceDeadline) || (request==BootVoice::Hold && digitalRead(0))){
      MDiag::record(MDiag::Rejected,10);return;
    }
    if (phone || (direct && n.chat) || (ptMode && ready)) {
      assistant_hold(true);
      pressBoot=pressing;
      bootLatched=pressing && request==BootVoice::Tap;
    } else if (!direct && !active() && !n.profiles.viaPhone() && paired()) {
      // Wi-Fi consumes more power. Opening its review must never arm a
      // microphone for an unrelated later press.
      MDiag::record(MDiag::Rejected,2);voiceWifi.review();
    }else MDiag::record(MDiag::Rejected,direct?11:12);
    return;
  }
  if(pressing && bootLatched){
    const bool warming=(phone && (!p.listeningAt || p.noMicSignal)) ||
        (direct && (n.voice!=Mica::Node::Voice::Recording || n.noMicSignal));
    // A finger that went down on Cancel must never send a question if
    // the microphone becomes ready between touch-down and release.
    if(f.pressed)cancelTouch=warming;
    if(warming || cancelTouch){
      if(tapped(CX,386,252,69) || tapped(CX,155,248,156)){
        claw_stop();chatView.enter();return;
      }
    }else if(tapped(326,386,70,69)){
      claw_stop();chatView.enter();return;
    }else if(tapped(193,386,181,70) || tapped(CX,155,248,156)){
      assistant_hold(false);return;
    }
  }
  if(pressing && !pressBoot && f.released && f.tap && halo_ms()-f.t0<260){
    if(tapMic){tapMic=false;pressBoot=bootLatched=true;return;}
    if(f.owner==&homeMicrophone){
      // A deliberately slow tap on the name still means “open the chat”.
      // Cancel any warm-up capture before it can become a submitted turn.
      claw_stop();chatView.enter();return;
    }
  }
  if (f.pressed && !f.owner && !bootLatched && fabsf(f.x-CX)<137 && f.y>=81 && f.y<=219 &&
      !(n.profiles.multiple() && f.x>=330)) {
    if (phone || (direct && n.chat) || (ptMode && ready)) {
      assistant_hold(true);
    } else if (ready && !phone) {
      MDiag::record(MDiag::Gesture,3);
      if (s.state==Speaking || s.state==Thinking) interrupt();
      else mute(!s.muted);
    }else MDiag::record(MDiag::Rejected,direct?11:12);
  }
  if (pressing && ((!pressBoot && (!f.down || (f.owner && f.owner!=&homeMicrophone))) ||
      millis()-assistantPressedAt>=assistant_limit(phone || direct))) assistant_hold(false);
  if (!phone && !direct && !active() && !n.profiles.viaPhone() && tapped(CX,251,312,48)) {
    assistant_preference(ui.speech^2);
  }
  // The text assembler and audio run on other tasks. Never offer the
  // fallback reader between the last text packet and the next UI frame.
  const bool readable=!pressing && !p.streaming && !n.thinking && (direct ? n.reply : Mica::answer.ready());
  if(!pressing && phone && assistant_retry(p)){
    // Only a new touch can retry. A release from the failed gesture might
    // have landed on this button as the old controls disappeared.
    if(f.pressed && !f.owner && fabsf(f.x-169)<75 && fabsf(f.y-382)<32){
      assistant_hold(true);tapMic=pressing;return;
    }
    if(tapped(310,382,122,64)){Phone::cancel();halo_nav_back();}
    return;
  }
  if (readable && tapped(166,382,129,65)) {
    if(direct) {
      auto *text=static_cast<char *>(ps_malloc(1400));
      if(text){
        if(Mica::Node::answer(text,1400))answerView.open(text);
        memset(text,0,1400);free(text);
      }
    }else answerView.open();
    return;
  }
  if (readable ? tapped(302,382,130,65) : tapped(CX,386,222,70)) {
    if (direct){
      if(n.thinking){Mica::Node::cancelVoice();Mica::Node::action(Mica::Node::Action::Abort);}
      else if(!n.chat)NodeScreen::show();
      else halo_nav_back();
    }
    else if (phone) { Phone::cancel(); halo_nav_back(); }
    else if (active()) stop();
    else if (n.profiles.viaPhone())halo_nav_back();
    else if (s.state==Setup) halo_nav_back();
    else if(Mica::Connections::associated && paired() && p.mode!=Phone::Connected)
      voiceWifi.request();
    else voiceWifi.review();
  }
  signalLevel += (fminf(1,sqrtf((direct ? n.level : phone ? p.level : s.level)/8500.f))-signalLevel)*fminf(dt*15,1);
}
static void claw_layout(const HaloView &v) {
  using namespace WatchClaw;
  using Mica::Node::Voice;
  const auto s=snapshot();
  const auto phone=Phone::snapshot();
  const bool mobile=assistant_mobile();
  const auto n=Mica::Node::status();
  const bool direct=!mobile && assistant_node(n);
  const bool needPhone=!mobile && n.profiles.viaPhone() && !active();
  const bool blocked=mobile && !phone.streaming && !phone.speaking && !phone.answering && phone.voiceGate>Phone::VoiceGate::Ready;
  const bool flat=pressing && (mobile?phone.noMicSignal:direct && n.noMicSignal);
  const bool failed=mobile && phone.captureFailed;
  const bool error=needPhone || blocked || failed || flat || (direct ? (!n.chat || (n.voice>=Voice::MicError && n.voice<=Voice::TalkError && n.voice!=Voice::TextReply)) : !mobile && s.state>=WiFiError);
  const bool online=s.state==Listening || s.state==Thinking || s.state==Speaking;
  const bool hold=mobile || direct || (ptMode && online);
  const bool muted=online && s.muted;
  const bool busy=direct ? n.thinking : active();
  const bool voiceOut=direct ? n.voice==Voice::Playing : mobile ? phone.speaking : s.state==Speaking;
  const bool voiceIn=direct ? n.voice==Voice::Recording : mobile ? phone.listeningAt!=0 : pressing || (online && !muted && !hold);
  const bool waiting=direct ? busy && !voiceIn && !voiceOut : mobile ? phone.answering && !voiceOut : busy && (!online || s.state==Thinking);
  const auto expression=(voiceOut || waiting) && (mobile || s.assistant) ?
    Mica::inflection(mobile ? phone.status : s.excerpt) : Mica::Tone::Calm;
  const uint32_t color=expression==Mica::Tone::Gentle ? 0xADC8FF : expression==Mica::Tone::Question ? 0xB6CEFF :
    expression==Mica::Tone::Joyful ? 0xFF9EAD : expression==Mica::Tone::Excited ? 0xFFDF76 : 0xFFB36C;
  const uint32_t accent=error ? 0xFFA8A4 : waiting ? 0xCDB2FF : voiceOut ? color : AgentArt::color(n.profiles.current);
  auto &l=assistant;
  if (!l.begin(v)) return;
  presentedOffer=0;
  auto o=Mica::approval.view();
  if (o.token) {offer_layout(l,o);l.finish();return;}
  if (answerView.active()) {answerView.layout(l);l.finish();return;}
  if (voiceWifi.active()) {voiceWifi.layout(l,paired());l.finish();return;}
  if (assistantSettings) {
    if(speechPicker.visible())speechPicker.layout(l);
    else if(assistantModes.visible)assistantModes.layout(l,n);
    else assistant_preferences(l);
    l.finish();return;
  }
  if(callView.active() && online && !pressing){
    const auto title=ptMode?"Mica Pont":s.muted?tr({"Mic muted","Micrófono apagado","Micro apagat","Micro spento"}):
      tr({"Mic on","Micrófono activo","Micro actiu","Micro attivo"});
    callView.layout(l,title,ptMode || s.muted?tint():0xFFB676,false,
      ptMode?ChatView::Action::Push:s.muted?ChatView::Action::Unmute:ChatView::Action::Mute);
    l.finish();return;
  }
  if(chatView.active() && !pressing){
    const bool speaking=phone.streaming || phone.speaking || phone.answering || n.thinking;
    chatView.layout(l,AgentArt::name(n.profiles),AgentArt::color(n.profiles.current),n.profiles.multiple(),
      chatView.waiting()?ChatView::Action::Cancel:speaking?ChatView::Action::Stop:ChatView::Action::Talk);
    l.finish();return;
  }
  char header[38];
  snprintf(header,sizeof(header),"%s · %s",mobile?(phone.local?"Pocket Wi-Fi":"Bluetooth"):"Wi-Fi",
    (ui.textOnly() || ((mobile || direct) && n.active && !n.profiles.viaPhone() && n.voiceMode==Mica::Node::VoiceMode::Note))?
      tr({"Text","Texto","Text","Testo"}):tr({"Voice","Voz","Veu","Voce"}));
  if(needPhone)strcpy(header,"Pocket");
  if (!busy && !phone.streaming && !phone.speaking && !phone.answering && !pressing){
    l.pill(CX,46,218,46,CARD_HI);
    l.label(t24,header,216,46,TEXT,.95f,161);
    l.label(ic24,"\uf013",317,46,TEXT,.85f);
  }else l.label(t24,header,CX,42,0xC7CCCC,.91f,202);
  const auto ms=halo_ms()/33*33;
  const float tick=(ms%1800)/1800.f*2*HALO_PI;
  if (hold && (pressing || (mobile && voiceIn))) {
    // The automatic release is measured from the press, including warm-up.
    // Display that same deadline even when the audio driver starts later.
    const uint32_t duration=assistant_limit(mobile || direct);
    const auto since=pressing?assistantPressedAt:phone.listeningAt;
    const uint32_t remaining=assistant_remaining(millis(),since,duration);
    const float left=float(remaining)/duration;
    l.arc(CX,CX,224,6,0,2*HALO_PI,0x263936);
    l.arc(CX,CX,224,6,0,left*2*HALO_PI,left<.2f?0xFFAB91:accent);
    if(voiceIn && (mobile || direct)){
      const auto ink=remaining<=3000?0xFFAB91:accent;
      char time[10];
      snprintf(time,sizeof(time),"0:%02u",unsigned((remaining+999)/1000));
      l.pill(87,162,86,75,0x172423,1,23);
      for(int i=0;i<5;i++){
        const float h=halo_clamp01((signalLevel-i*.075f)*4);
        l.pill(87+(i-2)*11,149,6,5+h*17,h>0?accent:0x5E7571);
      }
      l.label(t24,time,87,178,ink,.88f,79);
    }
  }
  l.arc(CX,155,90,3,0,2*HALO_PI,0x212B2A);
  if (waiting) l.arc(CX,155,90,5,tick,tick+2,accent);
  else for (int i=0;i<2;i++) {
    float a=HALO_PI*(.5f+i);
    float h=.45f+signalLevel;
    l.arc(CX,155,90,5,a-h,a+h,accent);
  }
  const auto mood = error ? Mica::Oops : waiting ? Mica::Thinking : voiceOut ?
      Mica::Speaking : voiceIn || pressing ? Mica::Listening : Mica::Idle;
  AgentArt::paint(l,n.profiles.current,CX,155,.63f,mood,accent,ms,signalLevel,0,expression);
  if(!busy && !pressing && !phone.streaming && !phone.speaking && !phone.answering &&
      chatView.available(n.conversation())){
    l.button(86,162,87,56,tr({"Chat","Chat","Xat","Chat"}),CARD_HI,TEXT);
  }
  if(n.profiles.custom()){
    const bool pick=n.profiles.multiple() && !busy && !pressing && !phone.streaming;
    const auto ink=AgentArt::color(n.profiles.current);
    l.pill(379,162,98,pick?61:39,0x1C292C);
    l.label(t20,n.profiles.label(n.profiles.current),pick?369:379,162,ink,.92f,pick?62:80);
    if(pick)l.label(ic24,"\uf054",414,162,ink,.63f);
  }
  const char *state=claw_status(s.state);
  const char *preparing=tr({"Starting mic","Preparando micro","Preparant el micro","Avvio microfono"});
  if (mobile && pressing && !voiceIn && !phone.status[0] && !waiting)state=preparing;
  else if (mobile && voiceOut) state=claw_status(Speaking);
  else if (mobile && waiting) state=claw_status(Thinking);
  else if (mobile || (hold && s.state==Listening))
    state=voiceIn || (!mobile && pressing) ? tr({"Listening","Escuchando","Escoltant", "In ascolto"}):tr({"Hold Mica to talk","Mantén pulsada Mica","Mantén premuda la Mica", "Tieni premuta Mica"});
  else if (muted) state=tr({"Microphone muted","Micrófono silenciado","Micròfon silenciat", "Microfono disattivato"});
  else if (!busy && s.state==Idle)
    state=ptMode?tr({"Push to talk","Pulsar para hablar","Prem per parlar", "Premi per parlare"}):tr({"Live conversation","Conversación en directo","Conversa en directe", "Conversazione dal vivo"});
  if (!mobile && s.state==Thinking) {
    if(s.task=='A')state=tr({"Asking OpenClaw","Consultando a OpenClaw","Consultant OpenClaw","Chiedo a OpenClaw"});
    if(s.task=='T')state=tr({"Using a tool","Usando una herramienta","Fent servir una eina","Uso uno strumento"});
    if(s.task=='S')state=tr({"Transcribing","Transcribiendo","Transcrivint","Trascrizione"});
  }
  const char *hint=claw_hint(s.state);
  const char *optionsHint=tr({"Tap the gear for chat and voice","Chat y voz en el engranaje","Tria xat i veu a l’engranatge","Chat e voce nell’ingranaggio"});
  if (mobile) hint=phone.status[0] || phone.streaming ? phone.status:optionsHint;
  else if (online && s.excerpt[0]) hint=s.excerpt;
  else if (online && !hold) hint=tr({"Tap Mica to mute or interrupt","Toca para silenciar o interrumpir","Toca per silenciar o interrompre", "Tocca per silenziare o interrompere"});
  else if (!busy && s.state==Idle) hint=optionsHint;
  if(direct) {
    state=tr({"Hold Mica to talk","Mantén pulsada Mica","Mantén premuda la Mica","Tieni premuta Mica"});
    hint="OpenClaw · Wi-Fi";
    if(!n.chat){
      state=tr({"Check connection","Revisa la conexión","Revisa la connexió","Verifica la connessione"});
      hint=tr({"OpenClaw node settings","Ajustes del nodo OpenClaw","Ajustos del node OpenClaw","Impostazioni nodo OpenClaw"});
    }else switch(n.voice){
      case Voice::Opening:state=preparing;break;
      case Voice::Recording:
        state=tr({"Listening","Escuchando","Escoltant","In ascolto"});
        hint=tr({"Release to send to OpenClaw","Suelta para enviar a OpenClaw","Deixa anar per enviar a OpenClaw","Rilascia per inviare a OpenClaw"});break;
      case Voice::Dictating:state=tr({"Transcribing","Transcribiendo","Transcrivint","Trascrizione"});break;
      case Voice::Sending:
        state=tr({"Sending audio","Enviando audio","Enviant àudio","Invio audio"});
        hint=NodeScreen::voiceLabel(n.voiceMode);break;
      case Voice::Thinking:
        state=claw_status(Thinking);
        if(n.voiceMode==Mica::Node::VoiceMode::Note)
          hint=tr({"Note sent · waiting for text","Nota enviada · esperando texto","Nota enviada · esperant text","Nota inviata · attendo testo"});
        break;
      case Voice::Synthesizing:state=tr({"Preparing voice","Preparando la voz","Preparant la veu","Preparazione voce"});break;
      case Voice::Playing:state=claw_status(Speaking);break;
      case Voice::MicError:state=claw_status(AudioError);hint=watch_mic_hint(n.micIssue);break;
      case Voice::NoSpeech:hint=tr({"Speak a little longer","Habla un poco más","Parla una mica més","Parla un po’ più a lungo"});break;
      case Voice::NoTranscript:
        state=claw_status(NoTranscript);
        hint=tr({"Check speech recognition on VPS","Revisa la transcripción del VPS","Revisa la transcripció del VPS","Verifica la trascrizione sul VPS"});break;
      case Voice::TextReply:
        hint=tr({"Text reply","Respuesta escrita","Resposta escrita","Risposta scritta"});break;
      case Voice::Interrupted:state=claw_status(GatewayError);hint=claw_hint(TurnTimeout);break;
      case Voice::NeedPhone:
        state=tr({"Connect Pocket","Conecta Pocket","Connecta Pocket","Collega Pocket"});
        hint=tr({"Or choose Voice note","O elige Nota de voz","O tria Nota de veu","O scegli Nota vocale"});break;
      case Voice::NoteError:
        state=tr({"No text reply","Sin respuesta escrita","Sense resposta escrita","Nessun testo"});
        hint=tr({"Check voice notes on VPS","Revisa las notas de voz del VPS","Revisa les notes de veu del VPS","Verifica le note vocali sul VPS"});break;
      case Voice::TalkError:
        state=tr({"Check Realtime","Revisa Realtime","Revisa Realtime","Verifica Realtime"});
        hint=tr({"Try Voice note","Prueba Nota de voz","Prova Nota de veu","Prova Nota vocale"});break;
      default:if(n.thinking)state=claw_status(Thinking);break;
    }
  }
  if(direct && n.thinking && n.task!=Mica::Node::Task::None)hint=NodeScreen::activity(n.task);
  if(n.active && n.chat && !n.profiles.viaPhone() && n.voiceMode!=Mica::Node::VoiceMode::Legacy &&
     !busy && !pressing && ((mobile && !phone.status[0]) || (direct && n.voice==Voice::Idle)))
    hint=NodeScreen::voiceLabel(n.voiceMode);
  if(blocked){
    using Gate=Phone::VoiceGate;
    hint=tr({"Pocket · Assistant and voice","Pocket · Asistente y voz","Pocket · Assistent i veu","Pocket · Assistente e voce"});
    switch(phone.voiceGate){
      case Gate::Node:state=tr({"Check OpenClaw","Revisa OpenClaw","Revisa OpenClaw","Verifica OpenClaw"});break;
      case Gate::Recover:state=tr({"Restore chat in Pocket","Recupera el chat en Pocket","Recupera el xat a Pocket","Recupera la chat in Pocket"});break;
      case Gate::Chat:
        state=tr({"Approve chat on VPS","Aprueba el chat en el VPS","Aprova el xat al VPS","Approva la chat sul VPS"});
        hint=tr({"Node linked. See Pocket.","Nodo vinculado. Mira Pocket.","Node vinculat. Mira Pocket.","Nodo collegato. Vedi Pocket."});break;
      case Gate::Dictation:
        state=tr({"Set up dictation","Configura el dictado","Configura el dictat","Configura dettatura"});
        if(n.active && n.chat)
          hint=tr({"Tap title · try Voice note","Toca el título · Nota de voz","Toca el títol · Nota de veu","Tocca il titolo · Nota vocale"});
        break;
      case Gate::Permission:state=tr({"Enable watch voice","Autoriza la voz del reloj","Autoritza la veu del rellotge","Autorizza voce orologio"});break;
      case Gate::Microphone:state=tr({"Allow phone mic","Autoriza el micro del móvil","Permet el micro del mòbil","Consenti il microfono"});break;
      case Gate::OpenPocket:
        state=tr({"Open Mica Pocket","Abre Mica Pocket","Obre Mica Pocket","Apri Mica Pocket"});
        hint=tr({"This mode needs the app open","Este modo necesita la app abierta","Aquest mode necessita l’app oberta","Questo modo richiede l’app aperta"});
        break;
      default:break;
    }
  }
  if(needPhone){
    state=tr({"Connect Pocket","Conecta Pocket","Connecta Pocket","Collega Pocket"});
    hint=tr({"Or tap the name to change agent","O toca el nombre para cambiar de agente",
             "O toca el nom per canviar d’agent","O tocca il nome per cambiare agente"});
  }
  if(failed && !blocked){
    state=tr({"Couldn’t record","No se pudo grabar","No s’ha pogut gravar","Registrazione fallita"});
    hint=phone.status;
  }
  if(flat)state=tr({"No mic signal","Micro sin señal","Micro sense senyal","Microfono senza segnale"});
  if(pressing && !voiceIn && !waiting && (mobile || direct) && !error)state=preparing;
  l.label(t24,state,CX,268,accent,1,397);
  if(flat)hint=tr({"Check the recorder if it persists","Si sigue así, prueba la grabadora","Si continua, prova la gravadora","Se continua, prova il registratore"});
  else if(pressBoot && pressing && !voiceIn && !error && (mobile || direct))
    hint=tr({"Wait before speaking","Espera antes de hablar","Espera abans de parlar","Attendi prima di parlare"});
  else if (pressBoot && pressing && !error) hint=bootLatched ?
      tr({"Tap Send when done","Toca Enviar cuando termines","Toca Envia quan acabis","Tocca Invia quando hai finito"}) :
      tr({"Release BOOT to send","Suelta BOOT para enviar","Deixa anar BOOT per enviar","Rilascia BOOT per inviare"});
  else if(pressing && (mobile || direct) && !error){
    if(!voiceIn)hint=tr({"Keep holding…","Sigue pulsando…","Mantén premut…","Tieni premuto…"});
    else if(!mobile || !phone.status[0])hint=tr({"Speak now","Habla ahora","Parla ara","Parla ora"});
  }
  l.lines(hint,307,2,330,TEXT,t20);
  const char *action=direct && busy ? tr({"Stop","Parar","Atura","Ferma"}):
        direct && !n.chat ? tr({"Settings","Ajustes","Ajustos","Impostazioni"}):
        direct || mobile || needPhone || s.state==Setup ? tr({"Back","Atrás","Torna", "Indietro"}):
        busy ? tr({"End call","Colgar","Penja", "Riaggancia"}) : error ? tr({"Try again","Reintentar","Torna-hi", "Riprova"}):
        tr({"Start call","Iniciar llamada","Truca", "Chiama"});
  if(pressing && bootLatched && (mobile || direct) && (!voiceIn || flat)){
    l.button(CX,384,239,56,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  } else if(pressing && bootLatched){
    l.button(193,384,174,56,tr({"Send","Enviar","Envia","Invia"}),accent);
    l.pill(326,384,62,56,0x522B34);
    l.label(t24,"X",326,384,0xFFB4AB);
  } else if(pressing && (mobile || direct)){
    if(voiceIn && !flat){
      l.pill(CX,384,273,56,0x1B292B);
      l.label(t24,tr({"Release to send","Suelta para enviar","Deixa anar per enviar","Rilascia per inviare"}),CX,384,accent,.92f,251);
    }else{
      for(int i=-2;i<=2;++i)l.disc(CX+i*20,384,4+2*sinf(tick*2+i),accent);
    }
  } else if(!pressing && mobile && assistant_retry(phone)){
    l.pill(169,382,147,55,AgentArt::color(n.profiles.current));
    l.label(ic24,"\uf130",128,382,0x10201C,.91f);
    l.label(t24,tr({"Talk","Habla","Parla","Parla"}),185,382,0x10201C,.94f,95);
    l.button(310,382,115,55,action,CARD_HI,TEXT);
  } else if (!pressing && !phone.streaming && !n.thinking && (direct ? n.reply : Mica::answer.ready())) {
    l.button(166,382,129,55,tr({"Read","Leer","Llegeix","Leggi"}),CARD_HI,TEXT);
    l.button(302,382,130,55,action,busy ? 0x4C2528:accent,busy ? 0xFFBDB9:0x10201C);
  } else l.button(CX,389,216,58,action,busy ? 0x4C2528:accent,busy ? 0xFFBDB9:0x10201C);
  l.finish();
}
static void claw_draw() { assistant.draw(); }
static const HaloScreen OPENCLAW = {claw_enter,claw_update,claw_layout,claw_draw,false,HALO_HOME_UP,assistant_leave};
