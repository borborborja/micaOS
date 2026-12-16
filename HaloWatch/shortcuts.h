#pragma once
// These labels and values are shared by the watch picker and dispatch.
namespace ButtonSettings {
using namespace Mica::Buttons;
static constexpr int entries[]={
  ENTRY_OPENCLAW,ENTRY_RECORDER,ENTRY_TODAY,ENTRY_ALARM,ENTRY_OPENCLAW,
  ENTRY_WEATHER,ENTRY_MUSIC,ENTRY_ORBIT,ENTRY_PHONE,ENTRY_WEB,ENTRY_SETTINGS
};
static constexpr LocalText title={"BOOT button","Botón BOOT","Botó BOOT","Pulsante BOOT"};
static constexpr LocalText labels[]={
  {"Double click","Doble clic","Doble clic","Doppio clic"},
  {"Triple click","Triple clic","Triple clic","Triplo clic"},
  {"Hold 0.95 s","Mantén 0,95 s","Mantén 0,95 s","Tieni 0,95 s"}
};
static Layer buttons;
static const char *label(unsigned index) {
  const auto code=ui.action(index);
  switch(code) {
    case Voice:return tr({"Voice command","Orden de voz","Ordre de veu","Comando vocale"});
    case Menu:return tr(GALLERY_TITLE);
    case Face:return tr({"Next face","Otra esfera","Esfera següent","Quadrante seguente"});
    case Quiet:return tr({"Do not disturb","No molestar","No molestis","Non disturbare"});
    case Economy:return tr({"Battery saver","Ahorro","Estalvi","Risparmio"});
    case App:
      for(const auto &a:menuArt->catalog.apps)if(a.bytes && !strcmp(a.id,ui.targets[index]))return a.title;
      return tr({"App missing","Falta la app","Falta l’app","App mancante"});
    case None:return tr({"No action","Sin acción","Cap acció","Nessuna azione"});
    default:return tr(ENTRIES[entries[code]].title);
  }
}
static void step(unsigned index,int direction) {
  int current=ui.action(index);
  const auto &apps=menuArt->catalog.apps;
  if (current==App) {
    current=direction<0 ? App : None;
    for(unsigned i=0;i<Mini::slots;++i)if(apps[i].bytes && !strcmp(apps[i].id,ui.targets[index]))current=App+i;
  }
  constexpr int total=App+Mini::slots;
  do { current=(current+total+direction)%total; } while(current>=App && !apps[current-App].bytes);
  ui.action(index)=current>=App ? uint8_t(App) : uint8_t(current);
  auto &id=ui.targets[index];
  if(current>=App)memcpy(id,apps[current-App].id,sizeof(id));
  else memset(id,0,sizeof(id));
  Mica::change(ui);
}
static void enter(){if(menuArt->version!=Studio::revision())menu_refresh();}
static void update(float) {
  if(menuArt->version!=Studio::revision()){enter();return;}
  for(unsigned i=0;i<3;i++) if(tapped(CX,136+98*i,344,87)) {
    step(i,halo_finger.x<CX?-1:1);
    break;
  }
}
static void layout(const HaloView &v) {
  auto &l=buttons;
  if(!l.begin(v))return;
  l.label(t_title,tr(title),CX,58,TEXT,1,262);
  for(unsigned i=0;i<3;i++){
    const auto y=136+98*i;
    l.pill(CX,y,344,88,0x182122,1,27);
    l.label(t20,tr(labels[i]),CX,y-17,tint(),1,216);
    l.label(t24,label(i),CX,y+13,TEXT,1,230);
    l.label(t_title,"-",CX-140,y,tint());
    l.label(t_title,"+",CX+140,y,tint());
  }
  l.label(t20,tr({"Saved automatically","Guardado automático","Es desa sol","Salvataggio automatico"}),CX,407,DIM,1,251);
  l.finish();
}
static void draw(){buttons.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_UP};
}
