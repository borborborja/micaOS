#pragma once
#include "src/panel_radio.h"
#include "wifi_request.h"

// Scan results and credentials exist only while this editor owns the screen.
// The frame task publishes one request at a time. NVS writes run in loop().
namespace WifiScreen {
namespace Net=Mica::Wireless;
namespace Nearby=Mica::PanelRadio;
using HomePages::back;
using HomePages::cancel;
using HomePages::add;
static constexpr LocalText title={"Wi-Fi","Wi-Fi","Wi-Fi","Wi-Fi"};
static constexpr LocalText known={"Known networks","Redes conocidas","Xarxes conegudes","Reti conosciute"};
static constexpr LocalText scan={"Find networks","Buscar redes","Cerca xarxes","Cerca reti"};
static constexpr LocalText test={"Test now","Probar ahora","Prova ara","Prova ora"};
static constexpr LocalText forget={"Forget","Olvidar","Oblida","Dimentica"};
static constexpr LocalText first={"Make preferred","Hacer preferida","Fes-la preferida","Rendi preferita"};
static constexpr LocalText key={"Password","Contraseña","Contrasenya","Password"};
static constexpr LocalText manual={"Other network","Otra red","Una altra xarxa","Altra rete"};
static constexpr LocalText open={"Open network","Red abierta","Xarxa oberta","Rete aperta"};
static constexpr LocalText portal={"Web panel","Panel web","Panell web","Pannello web"};
static constexpr uint32_t base=0x202929,light=0xC5D3D7,warn=0xFFABA0;
enum Page : uint8_t { Closed, Overview, Saved, Entry, Delete, Confirm, Searching, Found, Name, Secret,
                      Unsecured, Writing, Result, Trouble, ChooseSecurity, Trust };
static const char *trustName(unsigned value){
  if(value==Net::Home)return tr({"Home","Casa","Casa","Casa"});
  if(value==Net::Trusted)return tr({"Trusted","De confianza","De confiança","Affidabile"});
  return tr({"Internet only","Solo internet","Només internet","Solo internet"});
}
static Page page=Closed;
static Net::View view;
static Mica::Wifi draft;
static Layer display;
static WifiRequest request;
static bool scanning,afterSave;
static int pick,sheet,keyboard,drag;
static const char *reason;
static uint8_t message[Net::maximum];
static std::atomic<int> receipt; // 0 empty, >0 bytes ready, -1 accepted, -2 failed
static void poll(){
  const int bytes=receipt.load();
  if(bytes<=0)return;
  Net::View applied;
  const auto error=Net::update(message,size_t(bytes),applied,true);
  Net::wipe(message,sizeof(message));
  receipt=error?-2:-1;
}
static void resetInput(){
  Net::wipe(&draft,sizeof(draft));
  keyboard=0;reason=nullptr;
}
static void leave(){
  resetInput();request.cancel();Nearby::clearScan();
  view={};page=Closed;
}
static void enter(){
  leave();
  view=Net::read();page=Overview;pick=sheet=0;
}
static void fail(const char *text){
  resetInput();request.cancel();page=Trouble;reason=text;
}
static void busy(){
  fail(tr({"Busy. Try again.","Ocupado. Vuelve a probar.","Ocupat. Torna-ho a provar.","Occupato. Riprova."}));
}
static void save(int preferred=-1,int remove=-1,bool toggle=false,bool insert=false,bool labels=false){
  if(receipt.load()>0 || Mica::locked || Mica::closing || Studio::busy()){busy();return;}
  int order[Net::limit+1];
  unsigned n=0;
  if(insert)order[n++]=-1;
  else if(preferred>=0)order[n++]=preferred;
  for(unsigned i=0;i<view.count;i++)if(int(i)!=preferred && int(i)!=remove)order[n++]=int(i);
  if(n>Net::limit){
    fail(tr({"Five networks saved. Forget one first.","Ya hay cinco redes. Olvida una primero.",
             "Ja hi ha cinc xarxes. Oblida’n una primer.","Ci sono cinque reti. Dimenticane una."}));return;
  }
  const bool enabled=toggle?!view.enabled:insert || preferred>=0 || view.enabled;
  const auto len=Net::encode(message,view,order,n,enabled,insert?&draft:nullptr,labels);
  resetInput();
  if(!len){Net::wipe(message,sizeof(message));busy();return;}
  page=Writing;afterSave=insert || preferred>=0;
  receipt=int(len);
#ifndef ARDUINO_ARCH_ESP32
  poll();
#endif
}
static void beginRadio(bool search){
  scanning=search;
  if(Mica::radio==Mica::Radio::Phone)request.review();
  else request.request();
  page=Confirm;
}
static int pages(){
  const int count=page==Saved?int(view.count):Nearby::scanCount();
  return count<1?1:(count+2)/3;
}
static const char *problem(){
  return tr({"The list changed. Reopen it.","La lista ha cambiado. Ábrela de nuevo.",
             "La llista ha canviat. Torna-la a obrir.","Elenco cambiato. Riaprilo."});
}
static void choose(int index){
  if(page==Saved){pick=index;page=Entry;return;}
  const auto ap=Nearby::row(index);
  if(!ap.ssid[0])return;
  resetInput();
  pick=view.find(ap.ssid);
  if(pick>=0){
    if(view.names[pick].secured!=ap.password){
      fail(tr({"Security has changed.","Ha cambiado la seguridad.","La seguretat ha canviat.","Sicurezza cambiata."}));return;
    }
    page=Entry;return;
  }
  strcpy(draft.ssid,ap.ssid);page=ap.password?Secret:Unsecured;
}
static constexpr const char *keys[]={
  "abcdefghijklmnopqrstuvwxyz.-_ ",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-_ ",
  "1234567890!@#$%&*()-+=.,:;/?_ ",
  "'\"[]{}<>\\|^~" "\x60" "+-*/=#@!$%&:;?._ "
};
static_assert(sizeof("abcdefghijklmnopqrstuvwxyz.-_ ")==31);
static int col(int n){return 88+58*(n%6);}
static int row(int n){return 135+52*(n/6);}
static void input(){
  if(tapped(155,57,98,51)){resetInput();enter();return;}
  const bool password=page==Secret;
  char *text=password?draft.password:draft.ssid;
  const int n=int(strlen(text));
  if(tapped(145,397,76,54)){
    keyboard=(keyboard+1)%4;reason=nullptr;
  }else if(tapped(CX,397,76,54)){
    if(n)text[n-1]=0;
    reason=nullptr;
  }else if(tapped(321,397,76,54)){
    if(password){
      if(!n || !Net::keyValid(text)){
        reason=tr({"8-63 characters","8-63 caracteres","8-63 caràcters","8-63 caratteri"});return;
      }
      save(-1,view.find(draft.ssid),false,true);
    }else if(n){
      pick=view.find(draft.ssid);
      if(pick>=0){page=Entry;resetInput();}
      else {page=ChooseSecurity;keyboard=0;reason=nullptr;}
    }
  }else for(int i=0;i<30;i++)if(tapped(col(i),row(i),58,52)){
    if(n<(password?64:32)){
      text[n]=keys[keyboard][i];text[n+1]=0;reason=nullptr;
    }
    return;
  }
}
static void update(float){
  if(Mica::locked || dp_locked || Mica::closing){leave();return;}
  if(page==Closed)enter();
  if(page!=Writing && page!=Trouble && view.revision!=Net::read().revision){
    fail(problem());return;
  }
  if(page==Secret || page==Name){input();return;}
  if(page==Writing){
    if(receipt.load()>0)return;
    const bool success=receipt.exchange(0)==-1;
    if(!success){fail(problem());return;}
    enter();
    if(afterSave)beginRadio(false);
    return;
  }
  if(page==Trouble){if(tapped(CX,336,236,64))enter();return;}
  if(page==Confirm){
    if(request.step==WifiRequest::Review && tapped(CX,312,258,64))request.request();
    if(request.step==WifiRequest::Waiting && Mica::radio==Mica::Radio::Off){
      const bool started=scanning?Nearby::startScan():Nearby::probe();
      request.cancel();
      if(!started){busy();return;}
      page=scanning?Searching:Result;sheet=0;
    }else if(request.step==WifiRequest::Busy ||
             (request.step==WifiRequest::Waiting && Mica::due(millis(),request.until)))busy();
    else if(tapped(CX,388,225,60))enter();
    return;
  }
  if(page==Searching){
    if(Nearby::scanCount()==-2)busy();
    else if(Nearby::scanCount()>=0)page=Found;
    if(tapped(CX,385,214,56))enter();
    return;
  }
  if(page==Saved || page==Found){
    const int count=page==Saved?view.count:Nearby::scanCount(),total=pages();
    if(total>1){
      sheet=swipe_page(&drag,sheet,total);
      if(tapped(110,79,66,61))sheet=(sheet+total-1)%total;
      if(tapped(356,79,66,61))sheet=(sheet+1)%total;
    }
    for(int i=0;i<3 && i+sheet*3<count;i++)if(tapped(CX,149+67*i,334,62)){choose(i+sheet*3);return;}
    if(tapped(CX,354,246,52)){
      if(page==Saved)beginRadio(true);
      else{resetInput();page=Name;}
    }else if(tapped(CX,410,158,50))enter();
    return;
  }
  if(page==Entry){
    if(view.names[pick].secured && tapped(CX,116,270,48))page=Trust;
    else if(tapped(CX,181,292,57))save(pick);
    else if(tapped(CX,249,292,57)){
      resetInput();strcpy(draft.ssid,view.names[pick].ssid);
      page=Secret;
    }else if(tapped(CX,317,269,58))page=Delete;
    else if(tapped(CX,389,163,58)){sheet=pick/3;page=Saved;}
    return;
  }
  if(page==Trust){
    for(int i=0;i<3;i++)if(tapped(CX,145+65*i,306,55)){
      view.names[pick].trust=uint8_t(2-i);
      save(-1,-1,false,false,true);
      return;
    }
    if(tapped(CX,395,179,51))page=Entry;
    return;
  }
  if(page==Delete || page==Unsecured){
    if(tapped(151,332,147,65))enter();
    else if(tapped(315,332,147,65)){
      if(page==Delete)save(-1,pick);
      else save(-1,view.find(draft.ssid),false,true);
    }
    return;
  }
  if(page==ChooseSecurity){
    if(tapped(CX,194,292,61))page=Secret;
    else if(tapped(CX,271,292,61))page=Unsecured;
    else if(tapped(CX,358,203,62))enter();
    return;
  }
  if(page==Result){if(tapped(CX,362,202,60))enter();return;}
  if(page!=Overview)return;
  if(tapped(CX,164,293,51))save(-1,-1,true);
  else if(tapped(CX,224,320,54)){sheet=0;page=Saved;}
  else if(tapped(CX,287,320,54))beginRadio(true);
  else if(tapped(CX,350,278,54)){
    if(view.count && view.enabled)beginRadio(false);
    else if(view.count)save(-1,-1,true);
    else {resetInput();page=Name;}
  }else if(tapped(CX,407,187,49))shortcut(ENTRY_WEB);
}
static void keyLayout(Layer &l){
  const bool password=page==Secret;
  const char *text=password?draft.password:draft.ssid;
  const int n=int(strlen(text));
  l.pill(155,57,91,40,base);
  l.label(t20,tr(cancel),155,57,light,.93f,81);
  char info[58];
  snprintf(info,sizeof(info),"%s %d",password?tr(key):tr({"Name","Nombre","Nom","Nome"}),n);
  l.label(t20,info,279,57,light,.91f,137);
  char mask[15]{};memset(mask,'*',min(14,n));
  l.label(t24,reason?reason:password?(n?mask:draft.ssid):n?text:"SSID",CX,94,reason?warn:tint(),.95f,300);
  for(int i=0;i<30;i++){
    const bool held=halo_finger.down && !halo_finger.owner && fabsf(halo_finger.x-col(i))<29 && fabsf(halo_finger.y-row(i))<26;
    char glyph[]={keys[keyboard][i],0};
    l.pill(col(i),row(i),53,47,held?tint():base,1,14);
    if(*glyph==' '){
      l.pill(col(i),row(i)+5,25,2,held?0:TEXT);
      for(int side:{-1,1})l.pill(col(i)+12*side,row(i)+2,2,8,held?0:TEXT);
    }else l.label(t24,glyph,col(i),row(i),held?0:TEXT,1,46);
  }
  static const char *modes[]={"ABC","123","#+=","abc"};
  l.button(145,397,76,51,modes[keyboard],CARD_HI,light);
  l.pill(CX,397,76,51,CARD_HI);l.label(t20,tr({"Del","Borra","Esborra","Canc"}),CX,397,light,.92f,65);
  l.button(321,397,76,51,"OK",n?tint():0x556465);
}
static const char *status(const Net::View &v){
  if(v.state==Net::Link::Connected)return tr({"Connected","Conectada","Connectada","Connessa"});
  if(v.state==Net::Link::Trying)return tr({"Connecting…","Conectando…","Connectant…","Connessione…"});
  if(!v.count)return tr({"No saved network","Sin red guardada","Cap xarxa desada","Nessuna rete salvata"});
  if(!v.enabled)return tr({"Paused","En pausa","En pausa","In pausa"});
  if(Mica::radio==Mica::Radio::Phone && Phone::snapshot().local)return "Wi-Fi · Pocket";
  if(Mica::radio==Mica::Radio::Phone)return Phone::snapshot().mode==Phone::Connected?
    tr({"Using Bluetooth","Por Bluetooth","Per Bluetooth","Via Bluetooth"}):
    tr({"Bluetooth on","Bluetooth activo","Bluetooth actiu","Bluetooth attivo"});
  if(v.state==Net::Link::Failed)return tr({"Could not join","Sin conexión","Sense connexió","Connessione fallita"});
  return tr({"On demand","Cuando haga falta","Quan calgui","Su richiesta"});
}
static void layout(const HaloView &v){
  auto &l=display;
  if(!l.begin(v))return;
  if(Mica::locked || dp_locked || page==Closed){l.finish();return;}
  const auto current=Net::read();
  const auto color=tint();
  if(page==Name || page==Secret)keyLayout(l);
  else if(page==Overview){
    l.label(t_title,"Wi-Fi",CX,49,TEXT);
    l.label(t20,status(current),CX,91,current.state==Net::Link::Failed?warn:color,1,297);
    const auto index=current.last?current.last-1:0;
    char line[97];
    if(current.count){
      const char *label=current.last?tr({"Last","Última","Última","Ultima"}):tr({"First","Primera","Primera","Prima"});
      snprintf(line,sizeof(line),"%s · %s",label,current.names[index].ssid);
    }else strcpy(line,"2,4 GHz");
    l.label(t20,line,CX,118,DIM,.96f,312);
    l.pill(CX,164,293,49,base);
    l.label(t20,tr({"Use Wi-Fi","Usar Wi-Fi","Usa el Wi-Fi","Usa Wi-Fi"}),CX-37,164,light,1,168);
    l.pill(CX+96,164,55,29,current.enabled?color:0x5D6768);
    l.disc(CX+(current.enabled?109:83),164,11,current.enabled?0x11211C:TEXT);
    snprintf(line,sizeof(line),"%s · %u",tr(known),unsigned(view.count));
    l.button(CX,224,320,54,line,base,TEXT);
    l.button(CX,287,320,54,tr(scan),color);
    l.button(CX,350,278,54,!view.count?tr(manual):view.enabled?tr(test):
      tr({"Resume Wi-Fi","Reanudar Wi-Fi","Reprèn la Wi-Fi","Riattiva Wi-Fi"}),base,light);
    l.label(t20,tr(portal),CX,407,color,1,162);
  }else if(page==Confirm){
    l.label(t_title,"Bluetooth",CX,86,TEXT);
    l.label(t24,scanning?tr(scan):tr(test),CX,141,color);
    l.lines(tr({"Mica will pause Bluetooth and use more battery.",
                "Mica pausará el Bluetooth y usará más batería.",
                "La Mica aturarà el Bluetooth i gastarà més bateria.",
                "Mica sospenderà il Bluetooth e userà più batteria."}),188,3,342,light);
    if(request.step==WifiRequest::Waiting)l.label(t24,tr({"Wait…","Espera…","Espera…","Attendi…"}),CX,312,DIM);
    else l.button(CX,312,258,64,tr({"Continue","Continuar","Continua","Continua"}),color);
    l.label(t24,tr(cancel),CX,388,TEXT);
  }else if(page==Saved || page==Found){
    const bool knownList=page==Saved;
    const int count=knownList?view.count:Nearby::scanCount();
    l.label(t24,knownList?tr(known):tr(scan),CX,74,color,1,181);
    if(pages()>1){
      for(int s:{-1,1}){
        l.disc(CX+123*s,79,25,base);
        l.label(ic24,s<0?"\uf053":"\uf054",CX+123*s,79,color,.73f);
      }
    }
    if(!count)l.label(t24,knownList?tr({"No networks yet","Sin redes guardadas","Cap xarxa desada","Nessuna rete"}):
      tr({"Nothing found","Ninguna red","Cap xarxa a prop","Nessuna rete vicina"}),CX,217,DIM,1,350);
    for(int i=0;i<3 && i+sheet*3<count;i++){
      const int slot=i+sheet*3,y=149+67*i;
      const auto ap=knownList?Nearby::List::Row{}:Nearby::row(slot);
      const auto *name=knownList?view.names[slot].ssid:ap.ssid;
      const bool secured=knownList?view.names[slot].secured:ap.password;
      l.pill(CX,y,334,61,base,1,20);
      char number[16];snprintf(number,sizeof(number),"%d",slot+1);
      if(knownList)l.label(t24,number,103,y,slot?DIM:color);
      else for(int j=0;j<3;j++){
        const int h=7+j*7;
        l.pill(92+j*8,y+10-h/2,5,h,ap.signal>=-88+j*15?color:0x4B5B5B);
      }
      const char *detail=!knownList && view.find(name)>=0?tr({"Saved","Guardada","Desada","Salvata"}):
        knownList && view.names[slot].trust?trustName(view.names[slot].trust):
        knownList && !slot?tr({"Preferred","Preferida","Preferida","Preferita"}):
        secured?tr({"Protected","Protegida","Protegida","Protetta"}):tr(open);
      l.label(t24,name,CX+8,y-10,TEXT,.91f,230);
      l.label(t20,detail,CX+8,y+14,knownList && !slot?color:DIM,.81f,225);
      l.label(ic24,"\uf054",365,y,DIM,.6f);
    }
    if(pages()>1)l.dots(pages(),sheet,322,color);
    l.button(CX,354,246,49,knownList?tr(add):tr(manual),color);
    l.label(t20,tr(back),CX,410,light);
  }else if(page==Trust){
    l.label(t24,view.names[pick].ssid,CX,54,TEXT,1,259);
    l.label(t20,tr({"Local access","Acceso local","Accés local","Accesso locale"}),CX,93,color);
    for(int i=0;i<3;i++){
      const auto active=view.names[pick].trust==2-i;
      l.button(CX,145+65*i,306,55,trustName(2-i),active?color:base,active?0x10201C:TEXT);
    }
    l.lines(tr({"Only Home and Trusted allow Pocket on Wi-Fi.",
                "Solo Casa y De confianza permiten Pocket por Wi-Fi.",
                "Només Casa i De confiança permeten Pocket per Wi-Fi.",
                "Solo Casa e Affidabile consentono Pocket via Wi-Fi."}),325,2,312,DIM,t20);
    l.button(CX,395,179,51,tr(back),base,TEXT);
  }else if(page==Entry){
    l.label(t24,view.names[pick].ssid,CX,62,TEXT,1,275);
    if(view.names[pick].secured){
      l.pill(CX,116,270,48,base);
      l.label(t20,trustName(view.names[pick].trust),CX-9,116,color,1,211);
      l.label(ic24,"\uf054",339,116,color,.67f);
    }else l.label(t20,tr(open),CX,119,DIM);
    l.button(CX,181,292,57,pick?tr(first):tr(test),color);
    l.button(CX,249,292,57,tr({"New password","Nueva contraseña","Clau nova","Nuova password"}),base,TEXT);
    l.button(CX,317,269,58,tr(forget),base,warn);
    l.label(t24,tr(back),CX,389,light);
  }else if(page==ChooseSecurity){
    l.label(t24,draft.ssid,CX,116,TEXT,1,322);
    l.button(CX,194,292,61,tr(key),color);
    l.button(CX,271,292,61,tr(open),base,light);
    l.label(t24,tr(cancel),CX,358,light);
  }else if(page==Delete || page==Unsecured){
    const bool deleting=page==Delete;
    l.label(t24,deleting?tr(forget):tr(open),CX,90,warn);
    l.label(t24,deleting?view.names[pick].ssid:draft.ssid,CX,146,TEXT,1,357);
    l.lines(deleting?tr({"Its password will be deleted.","Se borrará la contraseña.",
      "S’esborrarà la contrasenya.","La password sarà eliminata."}):
      tr({"No encryption. Only save trusted networks.","Sin cifrado. Guarda solo redes de confianza.",
      "Sense xifrat. Desa només xarxes de confiança.","Non cifrata. Salva solo reti fidate."}),203,3,333,light);
    l.button(151,332,147,65,tr(cancel),base,TEXT);
    l.button(315,332,147,65,deleting?tr(forget):tr(HomePages::save),warn);
  }else if(page==Result || page==Trouble){
    const bool error=page==Trouble;
    const bool testing=Mica::radio==Mica::Radio::Test;
    l.label(t_title,"Wi-Fi",CX,103,error?warn:color);
    if(!error && current.last)l.label(t24,current.names[current.last-1].ssid,CX,165,TEXT,1,336);
    l.lines(error?reason:testing?tr({"Testing…","Probando…","Provant…","Verifica…"}):web_result(),214,3,342,light);
    l.button(CX,error?336:362,202,60,tr(back),base,TEXT);
  }else {
    l.label(t_title,"Wi-Fi",CX,132,color);
    l.label(t24,page==Writing?tr({"Saving…","Guardando…","Desant…","Salvataggio…"}):
      tr({"Searching…","Buscando…","Cercant…","Ricerca…"}),CX,226,TEXT);
    if(page!=Writing)l.label(t24,tr(cancel),CX,385,DIM);
  }
  l.finish();
}
static void draw(){display.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};
}
