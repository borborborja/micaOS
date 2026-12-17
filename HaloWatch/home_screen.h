#pragma once
#include "home_widgets.h"

// An editor on the watch itself. No writes on browse, swipe, add or delete.
// The normal Back, lock and edge gestures dismiss the draft without applying it.
namespace HomePages {
enum Mode:uint8_t { Closed, Browse, Move, AddFaces, AddWidgets };
static Mode mode=Closed;
static Layer panel;
static Order draft,original,library;
static int cursor,pick,previous,swipe;
static bool originallyPinned;
static uint16_t inventory;
static unsigned controls;
static uint32_t version;
static constexpr LocalText add={"Add","Añadir","Afegeix","Aggiungi"};
static constexpr LocalText move={"Move","Mover","Mou","Sposta"};
static constexpr LocalText cancel={"Cancel","Cancelar","Cancel·la","Annulla"};
static constexpr LocalText done={"Done","Listo","Fet","Fatto"};
static constexpr LocalText back={"Back","Volver","Torna","Indietro"};
static constexpr LocalText save={"Save","Guardar","Desa","Salva"};
static constexpr LocalText widgetLabel={"Widget","Widget","Giny","Widget"};
static constexpr LocalText faceLabel={"Face","Esfera","Esfera","Quadrante"};
static constexpr uint32_t pale=0xC6D3D7,muted=0x859091,base=0x22292C;
static bool adding(){return mode==AddFaces || mode==AddWidgets;}
static bool canEdit(){
  return !dp_locked && !Mica::locked && !Mica::closing && pw_mode==PW_ACTIVE && !ringing &&
      shortcutTarget<0 && !Privacy::waiting && !Mica::approval.view().token &&
      !Mica::Wake::shared.pending() && !Mica::otaPending && !Studio::busy();
}
static char selected(){
  if(mode==Closed)return 0;
  return adding()?library.pages[pick]:draft.pages[cursor];
}
static void enter(){
  refresh();
  version=Studio::revision();
  inventory=Studio::faceMask();
  controls=Studio::homeCount();
  originallyPinned=Studio::homeSlot(true)>=0;
  original=ui.home;
  draft=ready?original.visible(inventory,originallyPinned):order;
  cursor=max(0,draft.find(current()));
  mode=Browse;
  pressArmed=false;
  halo_damage_all();
}
static void leave(){
  mode=Closed;
  library={};
  draft={};
  halo_damage_all();
}
static void choices(Mode target){
  mode=target;
  library={};
  pick=0;
  for(const char c:Order::codes){
    if(!c || Order::clock(c)!=(target==AddFaces) || draft.find(c)>=0)continue;
    if(Order::clock(c) && !(inventory&(1u<<(c-'0'))))continue;
    if(c=='H' && !controls)continue;
    library.append(c);
  }
  halo_damage_all();
}
static void apply(){
  if(!canEdit())return;
  if(!ready && (strpbrk(original.pages,"4567H") || Order::installed(Mica::options().face))){
    key_message(tr({"Workshop unavailable","Taller no disponible","Taller no disponible","Laboratorio non pronto"}));
    return;
  }
  const char focus=draft.pages[cursor];
  const unsigned clock=Order::clock(focus)?unsigned(focus-'0'):
                       draft.find(char('0'+ui.face))>=0?ui.face:draft.firstClock();
  const bool pin=draft.find('H')>=0;
  const auto error=tr({"Could not save","Error al guardar","No s’ha pogut desar","Errore salvataggio"});
  if(pin!=originallyPinned && !Studio::pinHome(pin,true)){key_message(error);return;}
  if(!Mica::setHome(draft,clock)){
    if(pin!=originallyPinned)Studio::pinHome(originallyPinned,true);
    version=Studio::revision();
    key_message(error);
    return;
  }
  ui=Mica::options();
  refresh();
  select(focus);
  halo_nav_to_face(true);
  halo_nav_back();
}
static void step(int d){
  if(adding()){
    const int n=library.size();
    if(n)pick=(pick+n+d)%n;
  }else if(mode==Move){
    if(draft.move(cursor,cursor+d))cursor+=d;
  }else cursor=(cursor+draft.size()+d)%draft.size();
  halo_damage_all();
}
static void update(float){
  if(mode==Closed || !canEdit())return;
  if(version!=Studio::revision() || strcmp(original.pages,ui.home.pages)){
    // A transfer can finish while this overlay is obscured by consent.
    // Never apply an old slot number to the replacement design.
    enter();
    key_message(tr({"Home reloaded","Inicio actualizado","Inici actualitzat","Home aggiornata"}));
    return;
  }
  if(swipe_page(&swipe,0,2)){step(halo_finger.x<halo_finger.x0?1:-1);return;}
  if(!halo_finger.tap || halo_finger.owner)return;
  const int y=adding()?198:158;
  if(tapped(83,y,84,86)){step(-1);return;}
  if(tapped(383,y,84,86)){step(1);return;}
  if(adding()){
    if(tapped(155,102,152,64)){choices(AddFaces);return;}
    if(tapped(311,102,152,64)){choices(AddWidgets);return;}
    if(tapped(155,364,151,68))mode=Browse;
    else if(tapped(311,364,151,68) && library.custom() && draft.insert(selected(),cursor+1)){
      ++cursor;mode=Browse;
    }
  }else if(mode==Move){
    if(tapped(148,292,165,73)){step(-1);return;}
    if(tapped(318,292,165,73)){step(1);return;}
    if(tapped(155,370,151,68)){
      draft.move(cursor,previous);cursor=previous;mode=Browse;
    }else if(tapped(311,370,151,68))mode=Browse;
  }else{
    if(tapped(148,274,161,65) && draft.size()>1){
      previous=cursor;
      mode=Move;
    }else if(tapped(318,274,161,65)){
      if(draft.remove(selected()))cursor=min(cursor,draft.size()-1);
      else key_message(tr({"Keep one face","Deja una esfera","Cal una esfera","Tieni un quadrante"}));
    }else if(tapped(CX,340,296,62)){
      choices(AddWidgets);
      if(!library.custom())choices(AddFaces);
    }else if(tapped(167,404,128,60))halo_nav_back();
    else if(tapped(299,404,128,60))apply();
  }
  halo_damage_all();
}
static void miniClock(Layer &out,char code,float y){
  const auto color=tint();
  if(code=='0'){draw_spirit(out,CX,y,.40f,Mica::Idle,color,0);return;}
  out.disc(CX,y,41,0x151E20);
  if(code=='2'){
    for(int i=0;i<12;i++){
      const auto a=i*HALO_PI/6;
      out.disc(CX+sinf(a)*34,y-cosf(a)*34,i%3?1.7f:2.6f,i%3?pale:color);
    }
    out.pill(CX,y-11,4,26,TEXT);
    out.pill(CX+9,y,20,5,color);
  }else if(code=='3'){
    for(int i=0;i<5;++i){
      out.disc(CX-16,y+(i-2)*9,3.4f,TEXT);
      for(int j=0;j<3;++j)if(i%2==0 || j!=1)out.disc(CX+4+j*9,y+(i-2)*9,3.4f,color);
    }
  }else if(code=='8'){
    out.label(n48,"10",CX,y-15,TEXT,.64f);
    out.label(n48,"08",CX,y+15,color,.64f);
  }else{
    if(code=='9'){
      out.arc(CX,y,37,4,-1.57f,3.7f,color);
      out.arc(CX,y,30,4,-1.57f,.3f,0xFFB88F);
    }else if(code!='1'){
      Mini::Info info;
      if(Studio::faceInfo(unsigned(code-'0'),info))
        out.arc(CX,y,37,4,.2f,5.6f,Mica::accents[info.tint%5]);
    }
    out.label(n48,faceTime,CX,y,TEXT,.52f,code=='1'?78:52);
  }
}
static void arrows(int y,bool prev,bool next){
  auto button=[&](int x,const char *label,bool enabled){
    panel.disc(x,y,34,enabled?base:0x141819);
    panel.label(ic24,label,x,y,enabled?TEXT:0x626B6F,1.14f);
  };
  button(83,"\uf053",prev);button(383,"\uf054",next);
}
static void layout(const HaloView &v){
  auto &l=panel;
  if(!l.begin(v))return;
  if(mode==Closed || v.a<=.001f || Mica::locked || dp_locked){l.finish();return;}
  const auto code=selected();
  const auto color=tint();
  const bool libraryOpen=adding();
  const auto &items=libraryOpen?library:draft;
  const int i=libraryOpen?pick:cursor,n=items.size(),y=libraryOpen?198:158;
  char line[64]{};
  l.label(t_title,tr(libraryOpen?add:mode==Move?move:title),CX,47,TEXT,.92f,216);
  if(libraryOpen){
    const bool showFaces=mode==AddFaces;
    l.button(155,102,147,55,tr(faces),showFaces?color:base,showFaces?0x132620:TEXT);
    l.button(311,102,147,55,tr(widgets),!showFaces?color:base,!showFaces?0x132620:TEXT);
  }else{
    snprintf(line,sizeof(line),"%s  ·  %d / %d",tr(Order::clock(code)?faceLabel:widgetLabel),i+1,n);
    l.label(t20,line,CX,87,color,1,241);
  }
  if(n){
    if(n>1)arrows(y,mode!=Move || i>0,mode!=Move || i+1<n);
    if(Order::clock(code))miniClock(l,code,y);
    else badge(l,code,CX,y,1.15f);
    if(mode==Move){
      if(i)l.label(t20,name(items.pages[i-1]),83,y+59,pale,.95f,102);
      if(i+1<n)l.label(t20,name(items.pages[i+1]),383,y+59,pale,.95f,102);
    }
    l.label(t24,name(code),CX,y+61,TEXT,1.08f,mode==Move?180:345);
  }
  if(libraryOpen){
    if(n){
      snprintf(line,sizeof(line),"%d / %d",i+1,n);
      l.label(t20,line,CX,298,pale,1,150);
    }else{
      l.label(t24,tr({"All added","Ya están todos","Ja hi són tots","Tutti aggiunti"}),CX,199,TEXT,1.1f,318);
      l.lines(tr(mode==AddFaces?LocalText{"Find more in Workshop","Busca más en el Taller","En trobaràs més al Taller","Altri in Laboratorio"}:
                 LocalText{"Edit the order on Home","Cambia el orden en Inicio","Canvia l’ordre a l’inici","Riordina nella Home"}),251,2,312,pale,t20);
    }
    l.button(155,364,146,62,tr(back),base,TEXT);
    l.button(311,364,146,62,tr(add),n?color:base,n?0x132620:muted);
  }else if(mode==Move){
    dots(l,draft,cursor,248,color);
    l.button(148,292,160,63,tr({"Earlier","Antes","Abans","Prima"}),base,i?color:muted);
    l.button(318,292,160,63,tr({"Later","Después","Després","Dopo"}),base,i+1<n?color:muted);
    l.button(155,370,146,62,tr(cancel),base,TEXT);
    l.button(311,370,146,62,tr(done),color);
  }else{
    const bool last=Order::clock(code) && draft.clocks()==1;
    l.button(148,274,156,58,tr(move),base,n>1?TEXT:muted);
    l.button(318,274,156,58,last?tr({"Last face","Última esfera","Última esfera","Ultimo quadrante"}):
        tr({"Remove","Quitar","Treu","Rimuovi"}),last?base:0x382527,last?muted:0xFFB4AB);
    l.button(CX,340,287,57,tr(add),base,color);
    l.label(ic24,"\uf067",CX-100,340,color,.87f);
    l.button(167,404,126,56,tr(cancel),base,TEXT);
    l.button(299,404,126,56,tr(save),color);
  }
  l.finish();
}
static void draw(){panel.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};
static bool open(){
  if(!canEdit() || !halo_nav_on_face() || setup_needed())return false;
  halo_nav_face_open(screen,HALO_FX_FADE,CX,CX,244,76);
  return true;
}
static void fromOptions(){if(canEdit())halo_nav_open(screen);}
}
