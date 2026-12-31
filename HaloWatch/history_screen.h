#pragma once
#include "src/conversation.h"
#include "src/node.h"

namespace HistoryScreen {
using namespace Mica::Conversation;
static constexpr LocalText title={"Chat history","Historial del chat","Historial del xat","Cronologia chat"};
static constexpr LocalText wipe={"Clear all","Borrar todo","Esborra-ho tot","Cancella tutto"};
static Layer page;
static int removing=-1;
static void enter(){removing=-1;}
static void update(float){
  if(saving || Mica::locked)return;
  const auto slot=Mica::Node::status().conversation();
  if(removing>=0){
    if(tapped(CX,361,204,62)){removing=-1;return;}
    if(tapped(CX,276,268,62)){
      if(removing==int(destinations)||removing==int(slot)){
        journal.clear(unsigned(removing));
        Mica::answer.clear();
        Mica::Node::dismissReply();
        chatView.enter();
      }
      removing=-1;
    }
  }else if(tapped(CX,152,328,62)){
    choose(retention==Retention::Permanent?Retention::Temporary:Retention::Permanent);
  }else if(tapped(CX,219,332,58)){
    compact(!lastOnly);chatView.enter();
  }else if(tapped(CX,284,316,61))removing=int(slot);
  else if(tapped(CX,362,239,58))removing=int(destinations);
}
static void layout(const HaloView &v){
  auto &l=page;
  if(!l.begin(v))return;
  const auto p=Mica::Node::status().profiles;
  const bool keep=retention==Retention::Permanent;
  const char *name=p.custom()?p.label(p.current):ui.name;
  l.label(t24,tr(title),CX,58,TEXT,1,266);
  if(removing>=0){
    l.label(t24,removing==int(destinations)?tr(wipe):name,CX,128,0xFFB4AB,1,279);
    l.lines(tr({"Only on this watch. Your server and Pocket keep their chats.",
                "Solo en el reloj. El servidor y Pocket conservan sus chats.",
                "Només al rellotge. El servidor i Pocket conserven els xats.",
                "Solo qui. Il server e Pocket conservano le chat."}),181,3,342,TEXT,t20);
    l.button(CX,276,264,58,tr({"Clear on watch","Borrar del reloj","Esborra de la Mica","Cancella qui"}),0x512930,0xFFB4AB);
    l.button(CX,361,203,54,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  }else{
    if(viewError||storageError||!journal.available())l.label(t20,
      tr({"Could not save","Error al guardar","Error en desar","Errore salvataggio"}),CX,96,0xFFB4AB);
    else l.label(t20,tr({"8 turns · text only","8 turnos · solo texto","8 torns · només text","8 turni · solo testo"}),CX,96,DIM);
    const auto text=saving?tr({"Saving…","Guardando…","Desant…","Salvataggio…"}):keep?
      tr({"Keep after restart","Conservar al reiniciar","Conserva en reiniciar","Salva al riavvio"}):
      tr({"Until restart","Hasta reiniciar","Fins a reiniciar","Fino al riavvio"});
    l.button(CX,152,325,57,text,keep?tint():CARD_HI,keep?0x10201C:TEXT);
    l.button(CX,219,325,54,lastOnly?
      tr({"View · Latest turn","Vista · Último turno","Vista · Últim torn","Vista · Ultimo turno"}):
      tr({"View · Full chat","Vista · Chat continuo","Vista · Xat continu","Vista · Chat intera"}),CARD_HI,tint());
    char clear[88];
    snprintf(clear,sizeof(clear),"%s · %s",tr({"Clear","Borrar","Esborra","Cancella"}),name);
    l.button(CX,284,310,55,clear,CARD_HI,TEXT);
    l.button(CX,362,239,52,tr(wipe),0x48262D,0xFFB4AB);
  }
  l.finish();
}
static void draw(){page.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH};
}
