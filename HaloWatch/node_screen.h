#pragma once
#include "node_voice.h"
#include "answer_view.h"
#include "chat_view.h"
#include "agent_art.h"

namespace NodeScreen {
using Mica::Node::Phase;
using Mica::Node::Action;
using Mica::Node::Status;
using Mica::Node::action;
using Mica::Node::VoiceMode;
static constexpr LocalText title={"OpenClaw node","Nodo OpenClaw","Node OpenClaw","Nodo OpenClaw"};
static constexpr LocalText cancel={"Cancel","Cancelar","Cancel·la","Annulla"};
static constexpr LocalText forget={"Unlink","Desvincula","Desvincula","Scollega"};
static constexpr LocalText write={"Write","Escribe","Escriu","Scrivi"};
static constexpr uint32_t warn=0xFFABA0;
static Layer panel;
static AnswerView reader;
static ChatView written;
static bool overlay;
static int keyboard;
static bool typing,removing,awaiting;
static VoicePicker voicePicker;
static char *draft,*result;
static constexpr unsigned limit=192;
static void leave(){
  if(draft)memset(draft,0,limit+1);
  if(result)memset(result,0,1400);
  reader.close();written.close();
  keyboard=0;typing=removing=awaiting=false;
  voicePicker.close();
}
static void enter(){
  if(!draft)draft=static_cast<char *>(ps_malloc(limit+1));
  if(!result)result=static_cast<char *>(ps_malloc(1400));
  leave();
}
static bool hasChat(const Status &s){
  return s.paired && s.active && !s.profiles.viaPhone() && written.available(s.conversation());
}
static void openChat(const Status &s){
  written.enter();
  if(hasChat(s))written.observe(s.conversation(),true);
  if(!written.active() && s.reply && result && Mica::Node::answer(result,1400)){
    reader.open(result);
    memset(result,0,1400);
  }
}
static const char *status(const Status &s){
  if(s.thinking && s.task!=Mica::Node::Task::None)return activity(s.task);
  if(s.thinking)return tr({"Waiting for OpenClaw…","Esperando a OpenClaw…","Esperant OpenClaw…","In attesa di OpenClaw…"});
  switch(s.phase){
    case Phase::Empty:return tr({"Start in Mica Pocket","Empieza en Mica Pocket","Comença a Mica Pocket","Inizia in Mica Pocket"});
    case Phase::Paused:return tr({"Paused","En pausa","En pausa","In pausa"});
    case Phase::Connecting:return tr({"Connecting…","Conectando…","Connectant…","Connessione…"});
    case Phase::Approval:return tr({"Approve on the VPS","Aprueba en el VPS","Aprova al VPS","Approva sul VPS"});
    case Phase::Online:return !s.pocket?"Wi-Fi · OpenClaw":
      Phone::snapshot().local?"Wi-Fi · Pocket":"Bluetooth · Pocket";
    case Phase::NodeOnly:return tr({"Node without chat","Nodo sin chat","Node sense xat","Nodo senza chat"});
    case Phase::Clock:return tr({"Sync time first","Sincroniza la hora","Sincronitza l’hora","Sincronizza l’ora"});
    case Phase::Certificate:return tr({"Check TLS and network","Revisa TLS y la red","Revisa TLS i la xarxa","Verifica TLS e rete"});
    case Phase::Refused:return tr({"Review access on VPS","Revisa el acceso al VPS","Revisa l’accés al VPS","Verifica accesso VPS"});
    case Phase::Storage:return tr({"Storage error","Error de memoria","Error de memòria","Errore memoria"});
    case Phase::Interrupted:return tr({"Interrupted · check VPS","Interrumpido · revisa el VPS","Interromput · revisa el VPS","Interrotto · verifica VPS"});
    case Phase::Expired:return tr({"New QR required","Genera otro QR","Genera un altre QR","Genera un nuovo QR"});
    case Phase::Fault:return tr({"Restart the watch","Reinicia el reloj","Reinicia el rellotge","Riavvia l’orologio"});
    default:return tr({"Waiting for a connection","Esperando conexión","Esperant connexió","In attesa di rete"});
  }
}
static void type(){
  if(tapped(155,57,98,51)){typing=false;return;}
  size_t n=strlen(draft);
  if(tapped(145,397,76,54))keyboard=(keyboard+1)%4;
  else if(tapped(CX,397,76,54)){
    while(n && (uint8_t(draft[--n])&0xc0)==0x80){}
    draft[n]=0;
  }else if(tapped(321,397,76,54)){
    while(n && draft[n-1]==' ')draft[--n]=0;
    if(n && Mica::Node::ask(draft)){
      typing=false;awaiting=true;
      written.wait(Mica::Node::status().conversation(),draft,activity(Mica::Node::Task::Wait));
    }else if(n)key_message(tr({"Check connection","Revisa la conexión","Revisa la connexió","Verifica la connessione"}));
  }else for(int i=0;i<30;i++)if(tapped(TaskApp::col(i),TaskApp::row(i),58,52)){
    char glyph[5];TaskApp::key(keyboard,i,glyph);
    if(*glyph==' ' && (!n || draft[n-1]==' '))return;
    if(n+strlen(glyph)<=limit)strcpy(draft+n,glyph);
    if(keyboard==1)keyboard=0;
    break;
  }
}
static void update(float){
  if(dp_locked || Mica::locked || Mica::closing){
    leave();
    return;
  }
  const auto s=Mica::Node::status();
  // The global confirmation owns all taps, even if a request arrived
  // between the overlay check and this settings screen's update.
  if(s.review)return;
  if(reader.active()){reader.update();return;}
  if(typing){type();return;}
  if(voicePicker.visible){voicePicker.update(s);return;}
  if(removing){
    if(tapped(148,334,150,60))removing=false;
    else if(tapped(318,334,150,60)){removing=false;action(Action::Forget);}
    return;
  }
  if(awaiting){
    if(!s.thinking || tapped(CX,384,156,56)){
      awaiting=false;written.close();
      memset(draft,0,limit+1);
      if(s.thinking)action(Action::Abort);
      else if(s.reply)openChat(s);
    }else{
      written.wait(s.conversation(),draft,status(s));
      written.update();
    }
    return;
  }
  if(written.active()){
    if(!hasChat(s) || tapped(317,47,56,56)){written.close();return;}
    written.observe(s.conversation(),true);
    if(!written.active() || written.reveal())return;
    if(tapped(CX,384,156,56)){
      if(s.chat && !s.thinking && draft){keyboard=0;typing=true;}
      else key_message(tr({"Check connection","Revisa la conexión","Revisa la connexió","Verifica la connessione"}));
    }else written.update();
    return;
  }
  if(!s.paired){
    if(tapped(CX,318,236,63))halo_nav_open(MOBILE);
    return;
  }
  if(tapped(CX,184,315,55)){
    if(s.thinking){action(Action::Abort);awaiting=false;}
    else if(s.chat && draft){keyboard=0;typing=true;}
    else action(s.active?Action::Retry:Action::Resume);
  }else if(tapped(148,250,148,54)){
    if(s.reply || hasChat(s))openChat(s);else halo_nav_open(ConnectionScreen::screen);
  }else if(tapped(318,250,148,54))action(s.active?Action::Pause:Action::Resume);
  else if(tapped(CX,315,310,54))voicePicker.open(s);
  else if(tapped(CX,380,215,52))removing=true;
}
static void confirmation(Layer &l,const Status &s,bool ready){
  const bool pair=s.review!=0;
  l.label(t_title,pair?tr(title):tr(forget),CX,55,pair?TEXT:warn,1,245);
  l.label(t20,pair?tr({"Verify server in Pocket","Comprueba el servidor en Pocket","Comprova el servidor a Pocket","Verifica il server in Pocket"}):
      tr({"Remove local keys?","¿Borrar las claves locales?","Esborro les claus locals?","Eliminare le chiavi locali?"}),CX,98,DIM,1,330);
  size_t n=strlen(s.host);
  int parts=(int(n)+22)/23;
  for(int i=0;i<parts;i++){
    char line[24];snprintf(line,sizeof(line),"%.23s",s.host+i*23);
    l.label(t24,line,CX,182+25*i-12*(parts-1),TEXT,1,351);
  }
  l.label(t20,pair?"Bluetooth  »  Wi-Fi":
    tr({"Revoke on the VPS too","Revoca también en el VPS","Revoca també al VPS","Revoca anche sul VPS"}),CX,272,pair?tint():warn,1,337);
  l.button(148,334,150,60,tr(cancel),CARD_HI,ready?TEXT:DIM);
  l.button(318,334,150,60,pair?tr({"Pair","Vincula","Vincula","Associa"}):tr(forget),ready?(pair?tint():warn):CARD_HI,ready?0x10201C:DIM);
}
// Appears on the current unlocked screen, without changing its navigation.
// Only a fresh touch that started on this exact, visible offer can accept it.
static bool review(){
  static uint32_t shown,first,lastFrame;
  if(!Mica::Node::reviewing() || dp_locked || Mica::locked || Mica::closing){
    if(shown){shown=0;halo_damage_all();}
    return false;
  }
  const auto s=Mica::Node::status();
  if(!s.review || !panel.begin({}))return false;
  if(pw_mode!=PW_ACTIVE)pw_wake(HALO_WAKE_TIMER);
  pw_active_us=esp_timer_get_time();
  const uint32_t frame=Mica::frames.load();
  if(s.review!=shown || frame-lastFrame!=1){
    shown=s.review;first=halo_ms();
    m_armed=-1;eb_armed=false;open_req=cmd_open=shortcutTarget=-1;
    halo_damage_all();
  }
  lastFrame=frame;
  const bool ready=halo_ms()-first>=450;
  if(ready && Mica::due(halo_finger.t0,first+450)){
    if(tapped(148,334,150,60))action(Action::Cancel,s.review);
    else if(tapped(318,334,150,60))action(Action::Allow,s.review);
  }
  halo_finger.tap=false;
  overlay=true;
  panel.disc(CX,CX,234,0x081816);
  confirmation(panel,s,ready);
  panel.finish();
  return true;
}
static void layout(const HaloView &v){
  auto &l=panel;
  if(!l.begin(v))return;
  if(dp_locked || Mica::locked){l.finish();return;}
  const auto s=Mica::Node::status();
  if(s.review || removing)confirmation(l,s,!s.review);
  else if(voicePicker.visible && s.paired)voicePicker.layout(l,s);
  else if(reader.active())reader.layout(l);
  else if(typing)TaskApp::drawKeyboard(l,draft,keyboard,limit,tr(write));
  else if(written.active())written.layout(l,AgentArt::name(s.profiles),AgentArt::color(s.profiles.current),false,
    awaiting?ChatView::Action::Cancel:ChatView::Action::Write);
  else{
    l.label(t_title,tr(title),CX,49,TEXT,1,245);
    l.label(t24,status(s),CX,s.paired?91:110,s.phase==Phase::Online?tint():TEXT,1,332);
    if(!s.paired){
      l.label(t24,"Pocket",CX,180,tint());
      l.label(t20,tr({"Settings · Assistant","Ajustes · Asistente","Ajustos · Assistent","Impostazioni · Assistente"}),CX,217,TEXT,1,333);
      l.label(t20,"OpenClaw · QR",CX,249,DIM);
      l.button(CX,318,236,63,"Bluetooth",CARD_HI,tint());
    }else{
      char line[120];
      snprintf(line,sizeof(line),"%s  ·  %s",s.host,s.fingerprint);
      l.label(t20,line,CX,130,DIM,1,360);
      auto resume=tr({"Resume","Reanuda","Reprèn","Riprendi"});
      l.button(CX,184,315,55,s.thinking?tr(cancel):s.chat?tr(write):s.active?
        tr({"Reconnect","Reconecta","Torna a connectar","Riconnetti"}):resume,tint());
      l.button(148,250,148,54,s.reply || hasChat(s)?tr({"Chat","Chat","Xat","Chat"}):tr(ConnectionScreen::title),CARD_HI,TEXT);
      l.button(318,250,148,54,s.active?tr({"Pause","Pausa","Pausa","Pausa"}):resume,CARD_HI,TEXT);
      snprintf(line,sizeof(line),"%s · %s",tr({"Voice","Voz","Veu","Voce"}),voiceLabel(s.voiceMode));
      l.button(CX,315,310,54,line,0x1B3933,tint());
      l.button(CX,380,215,52,tr(forget),CARD_HI,warn);
    }
  }
  l.finish();
}
static void draw(){panel.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};
static void show(){halo_nav_open(screen);}
} // namespace NodeScreen
