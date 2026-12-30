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
  auto p=Mica::Node::status().profiles;
  if(removing>=0){
    if(tapped(CX,361,204,62)){removing=-1;return;}
    if(tapped(CX,276,268,62)){
      if(removing==int(Mica::Agents::slots)||removing==p.current){
        journal.clear(unsigned(removing));
        Mica::answer.clear();
        Mica::Node::dismissReply();
        chatView.enter();
      }
      removing=-1;
    }
  }else if(tapped(CX,152,328,62)){
    choose(retention==Retention::Permanent?Retention::Temporary:Retention::Permanent);
  }else if(tapped(CX,284,316,61))removing=p.current;
  else if(tapped(CX,362,239,58))removing=Mica::Agents::slots;
}
static void layout(const HaloView &v){
  auto &l=page;
  if(!l.begin(v))return;
  const auto p=Mica::Node::status().profiles;
  const bool keep=retention==Retention::Permanent;
  const char *name=p.custom()?p.label(p.current):ui.name;
  l.label(t24,tr(title),CX,58,TEXT,1,266);
  if(removing>=0){
    l.label(t24,removing==int(Mica::Agents::slots)?tr(wipe):name,CX,128,0xFFB4AB,1,279);
    l.lines(tr({"Only on this watch. Your server and Pocket keep their chats.",
                "Solo en el reloj. El servidor y Pocket conservan sus chats.",
                "Només al rellotge. El servidor i Pocket conserven els xats.",
                "Solo qui. Il server e Pocket conservano le chat."}),181,3,342,TEXT,t20);
    l.button(CX,276,264,58,tr({"Clear on watch","Borrar del reloj","Esborra de la Mica","Cancella qui"}),0x512930,0xFFB4AB);
    l.button(CX,361,203,54,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  }else{
    l.label(t20,tr({"8 turns per profile","8 turnos por perfil","8 torns per perfil","8 turni per profilo"}),CX,98,DIM);
    const auto text=saving?tr({"Saving…","Guardando…","Desant…","Salvataggio…"}):keep?
      tr({"Keep after restart","Conservar al reiniciar","Conserva en reiniciar","Salva al riavvio"}):
      tr({"Until restart","Hasta reiniciar","Fins a reiniciar","Fino al riavvio"});
    l.button(CX,152,325,57,text,keep?tint():CARD_HI,keep?0x10201C:TEXT);
    if(storageError||!journal.available())l.lines(tr({"Could not save. Check space.","Error al guardar. Revisa el espacio.","Error en desar. Revisa l’espai.","Errore. Controlla lo spazio."}),208,2,339,0xFFB4AB,t20);
    else l.lines(keep?tr({"Only text. Tap to stop saving it on the watch.","Solo texto. Toca para dejar de guardarlo en el reloj.",
                         "Només text. Toca per deixar de desar-lo al rellotge.","Solo testo. Tocca per disattivare il salvataggio."}):
      tr({"Tap to keep text on this watch. No audio.","Toca para guardar texto en el reloj. Sin audio.",
          "Toca per desar el text al rellotge. Sense àudio.","Tocca per salvare il testo qui. Niente audio."}),207,2,355,DIM,t20);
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
