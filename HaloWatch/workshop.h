#pragma once
#include "src/node.h"
#include "layer.h"
#include "src/studio.h"
#include "src/portable.h"
#include "src/online_update.h"
#include <mica_lamp.h>

namespace Workshop {
static Layer app,confirmation;
static Studio::Screen current;
static unsigned slot;
static bool active,overlay,focus,tasks;
static uint32_t opened;
static Design::Surface *surface;
static const Scene::Program *program;
static Scene::Session session;
static bool graphicReady,lightRunning;
// The fallback is a bounded, read-only MICA2 program stored in flash.
// Its two registers live in the watch preferences. An installed copy
// always uses Studio's ordinary per-slot state and permissions.
static Scene::Program *resident;
static bool builtIn(){return slot==Mini::slots;}
// Only system-owned text follows the interface language. A user-edited
// workshop program, even with the same id, always keeps its own strings.
static void translateLight(Scene::Node &node) {
  static constexpr LocalText labels[]={
    {"White","Blanca","Blanca","Bianca"},
    {"Warm","Cálida","Càlida","Calda"},
    {"Red","Roja","Vermella","Rossa"},
    {"Off","Apaga","Apaga","Spegni"},
    {"Flashlight off","Linterna apagada","Llanterna apagada","Torcia spenta"},
    {"Turn on","Enciende","Encén","Accendi"},
    {"Exit","Salir","Surt","Esci"}
  };
  for(const auto &label:labels)if(!strcmp(node.text,label.ca)){
    strlcpy(node.text,tr(label),sizeof(node.text));
    break;
  }
}
static bool openLamp(){
  if(!resident){
    auto *raw=ps_malloc(sizeof(Scene::Program));
    if(!raw)return false;
    resident=new(raw) Scene::Program{};
    if(!resident->load(bundledLamp,sizeof(bundledLamp),Studio::checksum(bundledLamp,sizeof(bundledLamp)))){
      free(resident);resident=nullptr;return false;
    }
  }
  program=resident;
  session={};session.state=program->initial;
  session.state.reg[0]=ui.lightTone;session.state.reg[1]=ui.lightLevel;
  session.entered=millis();
  return true;
}
static void closeApp(){
  if(tasks)TaskApp::leave();
  focus=tasks=false;
  if(active && !builtIn())Studio::close();
  active=false;program=nullptr;lightRunning=false;
}
// Waking the display or dismissing an alarm must not relight the beam.
// Only the exact bundled program has this known pause screen.
static void pauseLight(){
  if(!lightRunning || session.state.page==2)return;
  session.state.page=2;
  session.entered=millis();
  halo_damage_all();
}

static void icon(Layer &out,const uint8_t (&pixels)[8],float y,float size,uint32_t color) {
  for(int j=0;j<8;++j) {
    for(int x=0;x<8;) {
      const auto from=x;
      while(x<8 && (pixels[j]&(128u>>x)))++x;
      if(x==from){++x;continue;}
      out.pill(CX+((x+from)*.5f-4)*size,y+(j-3.5f)*size,(x-from)*size,size,color,1,0);
    }
  }
}
static float buttonY(unsigned i) {
  return current.count==1 ? 334 : (current.count==2?297.f:264.f)+65*i;
}
static float buttonW(unsigned i) {return current.count==3 && i==2?224:276;}
static void enter() {
  opened=millis();
  current={};
  program=nullptr;
  if(builtIn())active=openLamp();
  else {
    active=Studio::open(slot);
    if(active){
      focus=Studio::findApp(Mini::focusId)==int(slot);
      tasks=Studio::findApp(Mini::tasksId)==int(slot);
      if(focus)Focus::enter();
      else if(tasks)TaskApp::enter();
      else program=Studio::graphic(session);
    }
  }
  graphicReady=false;
  lightRunning=program && (builtIn() || (program->info.bytes==sizeof(bundledLamp) &&
               !memcmp(program->end-sizeof(bundledLamp),bundledLamp,sizeof(bundledLamp))));
  if(program){
    if(!Design::reserve(surface)){
      closeApp();
    }else{
      surface->ready=false;
      strlcpy(current.title,program->info.title,sizeof(current.title));
    }
  }else if(active && !focus && !tasks)Studio::show(current);
  halo_damage_all();
}
static void leave(){graphicReady=false;closeApp();}
static void update(float) {
  if(!active)return;
  if(focus)return Focus::update();
  if(tasks)return TaskApp::update();
  if(program){
    const auto &f=halo_finger;
    const bool tap=f.tap && !f.owner;
    const auto &page=program->pages[session.state.page];
    if(!tap && (!page.timeout || session.elapsed(millis())<page.timeout))return;
    Scene::Route result;
    const auto data=Design::inputs(*program,false,&session);
    if(builtIn()){
      const auto now=millis();
      if(session.tick(*program,now) || !tap || !session.tap(*program,data,int(f.x),int(f.y),now,result))return;
      if(ui.lightTone!=session.state.reg[0] || ui.lightLevel!=session.state.reg[1]){
        ui.lightTone=session.state.reg[0];ui.lightLevel=session.state.reg[1];Mica::change(ui);
      }
    }else if(!Studio::action(session,data,tap?int(f.x):-1,tap?int(f.y):-1,result))return;
    if(result.effect==Scene::Exit)halo_nav_back();
    return;
  }
  int pressed=-1;
  for(unsigned i=0;i<current.count;i++) {
    if(tapped(CX,buttonY(i),buttonW(i),56))pressed=int(i);
  }
  if(pressed>=0)opened=millis();
  if(!Studio::show(current,pressed)){active=false;Studio::close();return;}
  if(current.timed && millis()-opened<120000)pw_active_us=esp_timer_get_time();
}
static void layout(const HaloView &v) {
  auto &l=app;
  if(!l.begin(v))return;
  if(!active) {
    l.label(t24,tr({"App unavailable","App no disponible","App no disponible","App non disponibile"}),CX,215,TEXT);
    l.label(t20,tr({"Go back","Vuelve atrás","Torna enrere","Torna indietro"}),CX,257,DIM);
    l.finish();
    return;
  }
  if(focus || tasks){
    if(focus)Focus::layout(l,current);
    else TaskApp::layout(l,current);
    l.finish();return;
  }
  if(program){
    const auto index=session.state.page;
    const auto &page=program->pages[index];
    const auto data=Design::inputs(*program,false,&session,page.mask);
    const auto revision=builtIn()?uint32_t(watch_language()):Studio::revision();
    graphicReady=surface->layout(*program,index,session.state,data,v,tint(),revision,
                                 builtIn()?translateLight:nullptr);
    if(!graphicReady)l.label(t24,tr({"Layout error","Error de diseño","Error de disseny","Errore grafico"}),CX,223,TEXT);
    l.finish();
    return;
  }
  const auto color=Mica::accents[current.color];
  icon(l,current.icon,54,6,color);
  l.label(t24,current.title,CX,104,color,1,306);
  l.label(t_title,current.value,CX,153,TEXT,1.52f,368);
  l.label(t20,current.detail,CX,199,0xC6D0D0,1.06f,350);
  if(current.progress>=0) {
    l.pill(CX,223,174,6,0x2B3337);
    float w=current.progress*174;
    if(w>0)l.pill(CX-87+w*.5f,223,w,6,color);
  }
  for(unsigned i=0;i<current.count;i++)
    l.button(CX,buttonY(i),buttonW(i),56,current.button[i],i?CARD_HI:color,i?TEXT:0x10201C);
  if(current.storageError)l.label(t20,tr({"Unsaved","Sin guardar","Sense desar","Non salvata"}),CX,436,0xFFABA0,.87f,155);
  l.finish();
}
static void draw(){if(graphicReady)surface->draw();app.draw();}
static const HaloScreen MINI={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};

static bool portableReview(){
  using namespace Mica::Portable;
  static uint32_t firstFrame;
  static Request shown;
  Request offer;bool approved=false;
  if(!prompt(offer,approved)){
    if(shown.id){shown={};halo_damage_all();}
    return false;
  }
  if(pw_mode!=PW_ACTIVE)pw_wake(HALO_WAKE_TIMER);
  pw_active_us=esp_timer_get_time();
  if(!shown.samePrompt(offer)){
    firstFrame=halo_ms();shown=offer;
    m_armed=-1;eb_armed=false;open_req=cmd_open=shortcutTarget=-1;
    halo_damage_all();
  }
  const bool ready=halo_ms()-firstFrame>=450;
  if(ready && Mica::due(halo_finger.t0,firstFrame+450)){
    if(approved && tapped(CX,338,216,64)){cancel(offer);halo_finger.tap=false;}
    if(!approved){
      const bool yes=tapped(315,338,155,64);
      if(yes || tapped(149,338,155,64)){decide(offer,yes);halo_finger.tap=false;}
    }
  }
  auto &l=confirmation;
  if(!l.begin({}))return true;
  overlay=true;
  const bool keys=offer.flags&credentials;
  const uint32_t color=keys || offer.write?0xFFBB82:0x91E6D0;
  if(!approved)l.arc(CX,CX,226,5,0,HALO_PI*2.f*(1.f-min(reviewMs,uint32_t(millis()-offer.stamp))/float(reviewMs)),color,.84f);
  l.label(t24,offer.panel()?"Wi-Fi":offer.cable?"USB":"Bluetooth",CX,58,color,1,289);
  if(offer.revision){
    char name[32],version[54],digest[40];
    Mica::Online::format(offer.revision,name,sizeof(name));
    if(offer.beta)snprintf(version,sizeof(version),"%s · beta %lu",name,(unsigned long)offer.beta);
    else snprintf(version,sizeof(version),"micaOS %s",name);
    snprintf(digest,sizeof(digest),"SHA-256 · %08lx",(unsigned long)offer.digest);
    l.label(t_title,offer.staged?tr({"Verified","Verificada","Verificada","Verificata"}):
      tr({"OTA update","Actualizar OTA","Actualització OTA","Aggiorna OTA"}),CX,110,TEXT,1,367);
    l.label(t24,version,CX,156,TEXT,1,386);
    l.label(t20,digest,CX,193,DIM,1,377);
  }else{
    l.label(t_title,offer.write?tr({"Restore","Restaurar","Restaura","Ripristina"}):
      tr({"Backup","Copia","Còpia","Copia"}),CX,110,TEXT,1,367);
    l.label(t24,(offer.flags&files)?tr({"Settings and files","Ajustes y archivos","Ajustos i fitxers","Impostazioni e file"}):
      tr({"Settings only","Solo ajustes","Només ajustos","Solo impostazioni"}),CX,156,TEXT,1,376);
    l.label(t20,keys?tr({"Includes passwords","Incluye contraseñas","Inclou contrasenyes","Include password"}):
      tr({"No passwords","Sin contraseñas","Sense contrasenyes","Senza password"}),CX,193,keys?color:DIM,1,377);
  }
  if(approved){
    char progress[26];snprintf(progress,sizeof(progress),"OTA · %u %%",unsigned(offer.percent));
    l.label(t24,offer.revision?progress:tr({"In progress…","En curso…","En curs…","In corso…"}),CX,248,color,1,350);
    l.button(CX,338,216,64,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  }else{
    char digits[8];snprintf(digits,sizeof(digits),"%04u",unsigned(offer.id%10000));
    l.label(t20,tr({"Check code in Pocket","Comprueba el código","Comprova el codi a Pocket","Verifica in Pocket"}),CX,232,DIM,1,365);
    l.label(t_title,digits,CX,271,color,1,260);
    l.button(149,338,155,64,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
    l.button(315,338,155,64,offer.staged?tr({"Restart","Reiniciar","Reinicia","Riavvia"}):
      offer.write?tr({"Restore","Restaurar","Restaura","Ripristina"}):
      tr({"Allow","Permitir","Permet","Consenti"}),ready?color:0x46534F);
  }
  l.finish();
  return true;
}
static bool prompt(const Studio::Ticket &offer,uint32_t firstFrame);
// An install is valid only after a new press on this exact prompt. Never
// accept the release of a finger that was already touching the old screen.
static bool review() {
  static uint32_t shown,firstFrame;
  Studio::Ticket offer;
  if(!Studio::pending(offer)) {
    if(shown){shown=0;halo_damage_all();}
    return false;
  }
  if(pw_mode!=PW_ACTIVE)pw_wake(HALO_WAKE_TIMER);
  pw_active_us=esp_timer_get_time();
  if(shown!=offer.token) {
    firstFrame=halo_ms();shown=offer.token;
    m_armed=-1;eb_armed=false;open_req=cmd_open=shortcutTarget=-1;
    halo_damage_all();
  }
  return prompt(offer,firstFrame);
}
static bool prompt(const Studio::Ticket &offer,uint32_t firstFrame) {
  using Studio::Kind;
  const bool config=offer.kind==Kind::Home,profile=offer.kind==Kind::Profile;
  const bool backup=offer.kind==Kind::Backup,repository=offer.kind==Kind::Repository;
  const bool reclaim=backup && (offer.controls&VoiceBackup::reclaim);
  const bool layout=offer.kind==Kind::Layout;
  const bool readList=offer.kind==Kind::TaskRead,saveList=offer.kind==Kind::TaskEdit;
  const bool names=offer.kind==Kind::NetworkNames,wireless=offer.kind==Kind::NetworkEdit;
  const bool home=!strcmp(offer.id,Mini::homeId);
  const bool remove=offer.kind==Kind::Remove || offer.kind==Kind::Restore;
  const bool pet=offer.kind==Kind::Adopt || offer.kind==Kind::Restore;
  const char *verb=(names || readList) ? tr({"Allow","Permitir","Permet","Consenti"}):
      (config || repository || profile || layout || wireless || saveList || backup) ? tr({"Save","Guardar","Desa","Salva"}) :
      offer.kind==Kind::Select ? tr({"Activate","Activar","Activa","Attiva"}) :
      offer.kind==Kind::Adopt ? tr({"Adopt","Adoptar","Adopta","Adotta"}) :
      offer.kind==Kind::Upgrade ? tr({"Update","Actualizar","Actualitza","Aggiorna"}) :
      offer.kind==Kind::Restore ? tr({"Restore","Restaurar","Restaura","Ripristina"}) :
      remove ? tr({"Delete","Eliminar","Esborra","Elimina"}) :
      tr({"Install","Instalar","Instal·la","Installa"});
  const bool ready=halo_ms()-firstFrame>=450;
  if(ready && Mica::due(halo_finger.t0,firstFrame+450)) {
    const bool yes=tapped(315,338,155,64);
    if(yes || tapped(149,338,155,64)) {
      Studio::decide(offer.token,yes);
      halo_finger.tap=false;
    }
  }
  auto &l=confirmation;
  if(!l.begin({}))return false;
  overlay=true;
  const uint32_t color=(remove || reclaim || (config && !offer.tls))?0xFFABA0:Mica::accents[offer.color];
  const uint32_t remaining=45000u-min(45000u,unsigned(millis()-offer.stamp));
  l.arc(CX,CX,226,5,0,HALO_PI*2.f*(remaining/45000.f),color,.84f);
  if(repository){
    char code[12];snprintf(code,sizeof(code),"%08lx",(unsigned long)offer.crc);
    l.label(t24,tr({"Add repository","Añadir repositorio","Afegeix repositori","Aggiungi archivio"}),CX,58,color,1,289);
    l.label(t_title,offer.title,CX,112,TEXT,.95f,364);
    l.lines(offer.host,175,3,378,TEXT,t20);
    l.label(t20,tr({"Check code","Revisa el código","Revisa el codi","Verifica il codice"}),CX,241,DIM,1,330);
    l.label(t24,code,CX,273,color,1.08f,310);
  }else if(backup){
    char text[96];
    const bool web=offer.parts&VoiceBackup::dav;
    l.label(t24,tr(BackupScreen::title),CX,49,color,1,242);
    l.label(t24,!offer.parts?tr({"Turn off?","¿Desactivar?","Desactives?","Disattivare?"}):
      offer.parts==VoiceBackup::all?"Android + WebDAV":web?"WebDAV":"Android",CX,90,TEXT,1,303);
    if(web){
      if(halo_text_width(t20,offer.host)>390){
        // Keep the entire approved authority legible, including its suffix
        // and any non-default port. Host validation allows ASCII only.
        const unsigned split=(strlen(offer.host)+1)/2;
        memcpy(text,offer.host,split);text[split]=0;
        l.label(t20,text,CX,115,color,.91f,350);
        l.label(t20,offer.host+split,CX,135,color,.91f,364);
      }else l.label(t20,offer.host,CX,128,color,.94f,362);
    }
    if(offer.parts){
      if(offer.controls&VoiceBackup::existing)
        snprintf(text,sizeof(text),tr({"New + %u stored","Nuevas y %u guardadas","Noves i %u de desades","Nuove e %u salvate"}),unsigned(offer.entities));
      else snprintf(text,sizeof(text),"%s",tr({"New recordings only","Solo grabaciones nuevas","Només gravacions noves","Solo nuove registrazioni"}));
      l.label(t20,text,CX,164,TEXT,1,368);
      l.label(t20,reclaim?tr({"Delete after checking","Borrar tras verificar","Esborra en verificar","Elimina dopo verifica"}):
        tr({"Keep originals","Conserva originales","Conserva els originals","Conserva originali"}),CX,199,reclaim?color:DIM,1,376);
      const bool usb=offer.controls&VoiceBackup::charging;
      const auto hint=(offer.controls&VoiceBackup::whileLocked)?
        tr({"Also when locked","También con bloqueo","També amb bloqueig","Anche con blocco"}):
        tr({"Only when unlocked","Solo sin bloqueo","Només sense bloqueig","Solo senza blocco"});
      snprintf(text,sizeof(text),"%s%s%s",web?"Wi-Fi · ":"",usb?"USB · ":"",hint);
      l.label(t20,text,CX,232,DIM,.92f,368);
    }else{
      l.lines(tr({"Keep all recordings. Forget destinations.","Conserva las notas. Olvida los destinos.",
        "Conserva les notes. Oblida les destinacions.","Conserva le note. Rimuovi le destinazioni."}),159,3,342,DIM);
    }
    snprintf(text,sizeof(text),"%08lx",(unsigned long)offer.crc);
    l.label(t24,text,CX,271,color,1.08f,305);
  } else if(readList || saveList){
    char text[96];
    l.label(t24,tr(HomePages::tile('T').title),CX,59,color);
    l.label(t24,readList?tr({"Share your list?","¿Compartir la lista?","Comparteixes la llista?","Condividi l’elenco?"}):
      tr({"Replace your list?","¿Sustituir la lista?","Substitueixes la llista?","Sostituisci l’elenco?"}),CX,112,TEXT,1,365);
    snprintf(text,sizeof(text),"%s %u",tr({"Tasks","Tareas","Tasques","Attività"}),unsigned(offer.entities));
    l.label(t24,text,CX,158,color);
    if(saveList){
      snprintf(text,sizeof(text),"%s %u",tr({"Remove","Quitar","Treu","Rimuovi"}),unsigned(offer.controls));
      l.label(t20,text,CX,193,offer.controls?0xFFABA0:DIM);
    }
    snprintf(text,sizeof(text),"%08lx",(unsigned long)offer.crc);
    l.label(t20,tr({"Check code","Revisa el código","Revisa el codi","Verifica il codice"}),CX,228,DIM,1,320);
    l.label(t24,text,CX,267,color,1.1f,305);
  } else if(names || wireless) {
    char text[96];
    l.label(t24,"Wi-Fi",CX,59,color);
    if(names) {
      l.label(t24,tr({"Share network names?","¿Compartes los nombres?","Comparteixes els noms?","Condividi i nomi?"}),CX,117,TEXT,1,365);
      l.lines(tr({"Passwords stay here.","Las claves quedan aquí.","Les claus es queden aquí.","Le password restano qui."}),169,2,340,DIM);
    }else{
      snprintf(text,sizeof(text),"%s %u · %s %u",tr({"Known","Conocidas","Conegudes","Note"}),unsigned(offer.entities),
        tr({"Remove","Quitar","Treu","Rimuovi"}),unsigned(offer.controls));
      l.label(t24,text,CX,108,TEXT,1,350);
      if(offer.entities)l.label(t24,offer.host,CX,151,color,1,365);
      if(offer.trustedNetworks)snprintf(text,sizeof(text),tr({"Pocket · %u trusted","Pocket · %u de confianza","Pocket · %u de confiança","Pocket · %u affidabili"}),unsigned(offer.trustedNetworks));
      l.label(t20,offer.trustedNetworks?text:offer.parts?tr({"Automatic","Automática","Automàtica","Automatica"}):
        tr({"Wi-Fi paused","Wi-Fi en pausa","Wi-Fi en pausa","Wi-Fi in pausa"}),CX,190,DIM);
    }
    snprintf(text,sizeof(text),"%08lx",(unsigned long)offer.crc);
    l.label(t20,tr({"Check code","Revisa el código","Revisa el codi","Verifica il codice"}),CX,228,DIM,1,320);
    l.label(t24,text,CX,267,color,1.1f,305);
  } else if(layout) {
    char code[12],summary[84];
    Mica::HomeOrder order;
    memcpy(order.pages,offer.title,sizeof(order.pages));
    snprintf(code,sizeof(code),"%08lx",(unsigned long)offer.crc);
    snprintf(summary,sizeof(summary),"%s %d · %s %d",tr(HomePages::faces),order.clocks(),
      tr(HomePages::widgets),order.size()-order.clocks());
    l.label(t24,tr(HomePages::title),CX,58,color,1,279);
    l.label(t24,summary,CX,116,TEXT,1,363);
    l.label(t20,tr({"Active face","Esfera activa","Esfera activa","Quadrante attivo"}),CX,162,DIM,1,366);
    l.label(t24,HomePages::name(char('0'+offer.slot)),CX,196,TEXT,1,370);
    l.label(t20,tr({"Check code","Revisa el código","Revisa el codi","Verifica il codice"}),CX,240,DIM,1,320);
    l.label(t24,code,CX,271,color,1.1f,305);
  } else if(profile) {
    char code[32],server[32];
    snprintf(code,sizeof(code),"%08lx",(unsigned long)offer.crc);
    l.label(t20,"Mica Web · Bluetooth",CX,53,color,1,285);
    const bool wifi=offer.parts&Studio::Network,ai=offer.parts&Studio::Assistant;
    const auto *prefs=tr({"Settings and alarm","Ajustes y alarma","Ajustos i alarma","Impostazioni e sveglia"});
    l.label(t24,offer.parts&Studio::Preferences?prefs:tr({"Connection","Conexión","Connexió","Connessione"}),CX,110,TEXT,1,350);
    l.label(t24,wifi&&ai?"Wi-Fi + IA":wifi?"Wi-Fi":ai?"IA":"micaOS",CX,153,color,1,354);
    if(ai){
      snprintf(server,sizeof(server),"%.15s:%u",offer.host,unsigned(offer.port));
      l.label(t20,server,CX,192,TEXT,1,366);
    }
    l.label(t20,tr({"Check code","Revisa el código","Revisa el codi","Verifica il codice"}),CX,226,DIM,1,320);
    l.label(t24,code,CX,266,TEXT,1.2f,305);
  } else if(config) {
    char heading[68],details[86],confirm[26];
    snprintf(heading,sizeof(heading),"Casa · %s · %u",offer.tls?"HTTPS":"HTTP",unsigned(offer.port));
    l.label(t20,heading,CX,49,color,1,248);
    l.fullText(offer.host,132,TEXT);
    snprintf(details,sizeof(details),"%u %s · %u %s",unsigned(offer.entities),
      tr({"entities","entidades","entitats","entità"}),unsigned(offer.controls),
      tr({"controls","controles","controls","controlli"}));
    l.label(t20,details,CX,213,DIM,1,354);
    snprintf(confirm,sizeof(confirm),"%08lx",(unsigned long)offer.crc);
    l.label(t24,confirm,CX,249,TEXT,1.1f,305);
    if(!offer.tls)l.label(t20,tr({"Unencrypted key","Clave sin cifrar","Clau sense xifrar","Chiave non cifrata"}),CX,282,color,1,320);
  } else {
  l.label(t20,offer.face ? tr({"Watch face","Esfera","Esfera","Quadrante"}) : offer.graphic ? "MICA2" : pet?tr({"Companion","Mascota","Mascota","Mascotte"}):offer.local?"micaOS":"Mica Pocket",CX,43,color,.95f,215);
  if(pet && offer.bytes)l.companion(CX,112,2.4f,Mica::Spark,Mica::Tone::Calm,halo_ms()-firstFrame,-1,!remove,Studio::petNumber(offer.slot));
  else if(offer.bytes)icon(l,offer.icon,108,9,color);
  else l.label(t_title,"!",CX,113,color,1.7f);
  l.label(t_title,offer.title,CX,181,TEXT,1,354);
  char detail[92];
  if(!offer.bytes)strcpy(detail,tr({"Damaged file","Archivo dañado","Fitxer malmès","File danneggiato"}));
  else if(pet)snprintf(detail,sizeof(detail),"%u B · %08lx",unsigned(offer.bytes),(unsigned long)offer.crc);
  else snprintf(detail,sizeof(detail),"%s · v%u · %u B · %08lx",offer.id,unsigned(offer.revision),
                unsigned(offer.bytes),(unsigned long)offer.crc);
  l.label(t20,detail,CX,224,DIM,.97f,369);
  char destination[96]{};
  if(pet){
    const unsigned i=Studio::petNumber(offer.slot);
    const auto profiles=Mica::Node::status().profiles;
    const char *label=remove?tr({"Reset profile","Restaurar perfil","Restaura perfil","Ripristina profilo"}):
      tr({"Pet for profile","Mascota del perfil","Mascota del perfil","Mascotte profilo"});
    snprintf(destination,sizeof(destination),"%s %u%s%s",label,i+1,profiles.enabled(i)?" · ":"",
      profiles.enabled(i)?profiles.label(i):"");
  }
  const char *note=pet ? destination :
      remove && home ? tr({"Deletes key and widget","Borra clave y widget","Esborra clau i giny","Rimuove chiave e widget"}) :
      home ? tr({"Wi-Fi · Set up in Workshop","Wi-Fi · Configura en el Taller","Wi-Fi · Configura al Taller","Wi-Fi · Configura nel Lab"}) :
      remove ? tr({"Also deletes its data","También elimina sus datos","També esborra les dades","Elimina anche i dati"}) :
      Mini::native(offer.id) ? tr({"App and optional widget","App y widget opcional","App i giny opcional","App e widget facoltativo"}) :
      offer.seconds ? tr({"Seconds · More power","Segundos · Más consumo","Segons · Més consum","Secondi · Più consumo"}) :
      offer.face ? tr({"Local watch face","Esfera local","Esfera local","Quadrante locale"}) :
      offer.kind==Kind::Upgrade ? tr({"Resets this app","Reinicia esta app","Reinicia aquesta app","Reimposta questa app"}) :
      tr({"Local app · No permissions","App local · Sin permisos","App local · Sense permisos","App locale · Nessun permesso"});
  l.label(t24,note,CX,267,color,.95f,385);
  }
  l.button(149,338,155,64,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  l.button(315,338,155,64,verb,ready?color:0x46534F);
  l.finish();
  return true;
}
}
