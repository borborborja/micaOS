#pragma once
#include "src/speech_languages.h"

namespace NodeScreen {
struct SpeechPicker {
  enum Screen { Closed, Pair, Primary, Secondary } screen=Closed;
  Mica::Speech::Languages draft;
  bool failed=false;
  bool visible() const {return screen!=Closed;}
  void close(){screen=Closed;}
  void open(){draft=Mica::Speech::selected();screen=Pair;failed=false;}
  void update(bool busy){
    if(dp_locked || Mica::locked || Mica::closing){close();return;}
    if(screen==Pair){
      if(tapped(CX,128,298,54))screen=Primary;
      else if(tapped(CX,218,298,54))screen=Secondary;
      else if(draft.secondary && tapped(CX,290,276,54))draft.swap();
      else if(tapped(155,363,146,56))close();
      else if(tapped(311,363,146,56)){
        failed=busy || Mica::otaPending || !Mica::Speech::save(draft);
        if(!failed)close();
      }
      return;
    }
    if(tapped(CX,400,206,48)){screen=Pair;return;}
    for(uint8_t n=1;n<=(screen==Primary?4:5);n++){
      if(!tapped(CX,96+60*(n-1),266,52))continue;
      if(screen==Primary){
        if(n==draft.secondary)draft.swap();
        else draft.primary=n;
      }else if(n!=draft.primary)draft.secondary=n==5?0:n;
      else return;
      screen=Pair;failed=false;return;
    }
  }
  void shortcut(Layer &l) const {
    const auto langs=Mica::Speech::selected();
    char text[48];
    snprintf(text,sizeof(text),"%s · %s%s%s",tr({"Voice","Idiomas","Idiomes","Lingue"}),
      langs.code(),langs.secondary?" + ":"",langs.code(langs.secondary));
    l.button(CX,43,222,44,text,0x1B3933,tint());
  }
  void layout(Layer &l) const {
    const auto primary=tr({"Primary","Principal","Principal","Principale"});
    const auto secondary=tr({"Second language","Segundo idioma","Segon idioma","Seconda lingua"});
    const auto none=tr({"None","Ninguno","Cap","Nessuna"});
    if(screen==Pair){
      l.label(t24,tr({"Voice languages","Idiomas de voz","Idiomes de veu","Lingue vocali"}),CX,46,TEXT,1,242);
      l.label(t20,primary,CX,83,DIM);
      l.button(CX,128,298,54,draft.name(draft.primary),0x1B3933,tint());
      l.label(t20,secondary,CX,174,DIM);
      l.button(CX,218,298,54,draft.secondary?draft.name(draft.secondary):none,CARD_HI,TEXT);
      if(draft.secondary)l.button(CX,290,276,54,tr({"Swap order","Cambiar orden","Canvia l’ordre","Inverti ordine"}),CARD_HI,TEXT);
      else l.label(t20,tr({"One language only","Un solo idioma","Un sol idioma","Una sola lingua"}),CX,290,DIM);
      l.button(155,363,146,56,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
      l.button(311,363,146,56,tr({"Save","Guardar","Desa","Salva"}),tint());
      if(failed)l.label(t20,tr({"Try again","Vuelve a probar","Torna-ho a provar","Riprova"}),CX,416,0xFFB36C);
      return;
    }
    const bool first=screen==Primary;
    l.label(t24,first?primary:secondary,CX,46,TEXT,1,245);
    for(uint8_t n=1;n<=(first?4:5);n++){
      const bool disabled=!first && n==draft.primary;
      const bool active=(first?draft.primary:draft.secondary)==(n==5?0:n);
      l.button(CX,96+60*(n-1),266,52,n==5?none:draft.name(n),
        active?tint():CARD_HI,disabled?DIM:active?0x10201C:TEXT);
    }
    l.button(CX,400,206,48,tr({"Back","Volver","Torna","Indietro"}),CARD_HI,TEXT);
  }
};
}
