#pragma once
// Shared by the actual face, the settings panel and the native editor.
// The current widget is transient. A sleep, lock or reboot shows the clock.
namespace HomePages {
using Order=Mica::HomeOrder;
static constexpr LocalText title={"Edit home","Editar inicio","Edita l’inici","Modifica Home"};
static constexpr LocalText faces={"Faces","Esferas","Esferes","Quadranti"};
static constexpr LocalText widgets={"Widgets","Widgets","Ginys","Widget"};
static constexpr LocalText labels[]={
  {"Mica","Mica","Mica","Mica"},{"Halo","Halo","Halo","Halo"},
  {"Analogue","Agujas","Agulles","Lancette"},{"Matrix","Matriz","Matriu","Matrice"},
  {"Breeze","Brisa","Brisa","Brezza"},{"Rings","Anillos","Anells","Anelli"}
};
struct Tile {
  char code;
  LocalText title;
  const char *glyph;
  uint32_t color;
};
static constexpr Tile tiles[]={
  {'D',{"Today","Hoy","Avui","Oggi"},"",0xCDB2FF},
  {'W',{"Weather","Tiempo","Temps","Meteo"},"\uf185",0xFFD785},
  {'A',{"Notifications","Notificaciones","Notificacions","Notifiche"},"\uf0f3",0xADC8FF},
  {'L',{"Voice notes","Notas de voz","Notes de veu","Note vocali"},"",0xFFABA0},
  {'R',{"Clocks","Relojes","Rellotges","Orologi"},"",0xFFCB87},
  {'B',{"Battery","Batería","Bateria","Batteria"},"\uf240",0x86E8BD},
  {'V',{"Assistant","Asistente","Assistent","Assistente"},"\uf130",0x8BEBCC},
  {'H',{"Home","Casa","Casa","Casa"},"",0xA8C7FA},
  {'P',{"Pomodoro","Pomodoro","Pomodoro","Pomodoro"},"",0xFFA694},
  {'T',{"Tasks","Tareas","Tasques","Attività"},"",0x9FE5D4}
};
static const Tile &tile(char code){
  for(const auto &item:tiles)if(code==item.code)return item;
  return tiles[0];
}
static const char *name(char code){
  if(!Order::clock(code))return tr(tile(code).title);
  const unsigned n=unsigned(code-'0');
  if(!Order::installed(n))return tr(labels[n<4?n:n-4]);
  static Mini::Info info;
  return Studio::faceInfo(n,info)?info.title:tr(labels[0]);
}
static Order order;
static bool ready;
static char widget;
static uint32_t changedAt;
static bool pressArmed;
static int touch;
static char current(){return widget?widget:char('0'+ui.face);}
static void clockOnly(){
  pressArmed=false;
  if(widget){widget=0;halo_damage_all();}
}
static void refresh(){
  static uint32_t generation=~0u;
  static Order last;
  static unsigned dial=UINT32_MAX;
  const auto revision=Studio::revision();
  if(revision!=generation || strcmp(last.pages,ui.home.pages) || !order.custom()){
    generation=revision;
    last=ui.home;
    const auto mask=Studio::faceMask(&ready);
    // The UI can render before the loop task mounts LittleFS. A temporary
    // read failure must never overwrite the selected dial or its neighbours.
    if(!ready)order=last.custom()?last:last.visible(mask|(1u<<ui.face),false);
    else order=Studio::visible(last,last.custom() && Studio::homeSlot(true)>=0);
    if(widget && order.find(widget)<0)clockOnly();
  }
  if(ready && order.find(char('0'+ui.face))<0){
    // Studio commits actual uninstalls. A damaged or temporarily missing
    // record only needs a safe display fallback, never a write from layout.
    ui.face=order.firstClock();
  }
  if(dial!=ui.face){
    dial=ui.face;
    clockOnly();
  }
}
static void select(char code){
  widget=Order::clock(code)?0:code;
  if(!widget && code!=char('0'+ui.face)){
    ui.face=uint8_t(code-'0');
    Mica::change(ui);
  }
  changedAt=halo_ms();
  halo_damage_all();
}
static void page(int direction){
  if(direction>0 && !ui.home.custom()){
    const int slot=Studio::homeSlot(true);
    if(slot>=0){launch_from_face(FIRST_MINI+slot);return;}
  }
  select(order.adjacent(current(),direction));
}
static void dots(Layer &out,const Order &items,int at,float y,uint32_t color){
  const int count=items.size();
  if(count<2)return;
  if(count<=9){out.dots(count,at,y,color);return;}
  const float spacing=204.f/(count-1);
  for(int i=0;i<count;++i)
    out.pill(CX+spacing*(i-.5f*(count-1)),y,i==at?12:6,i==at?8:6,i==at?color:0x555D60);
}
static bool open();
static void fromOptions();
static void widgetLayout(Layer &out);
static void widgetTap();
static bool canEdit();
static bool hold(){
  const auto &f=halo_finger;
  if(f.pressed)pressArmed=!f.owner && canEdit() && !notice.serial;
  if(!f.down || f.dragging || (f.owner && f.owner!=&touch) || notice.serial)pressArmed=false;
  if(!pressArmed || halo_ms()-f.t0<820)return false;
  pressArmed=false;
  return halo_finger_claim(&touch) && open();
}
static void ornaments(Layer &out,bool custom){
  if(!custom || (ui.home.custom() && halo_ms()-changedAt<1600))
    dots(out,order,order.find(current()),432,tint());
  if(!pressArmed || !halo_finger.down)return;
  const auto age=halo_ms()-halo_finger.t0;
  if(age<260)return;
  const float angle=-HALO_PI*.5f;
  out.arc(CX,CX,227,6,angle,angle+HALO_PI*2*halo_clamp01((age-260)/560.f),tint());
}
// Two quiet, optional clocks. The hands, arcs and numerals only change on
// minute ticks. The ambient renderer uses the same layout with less ink.
static void builtIn(Layer &out,bool dim){
  const uint32_t ink=dim?0xABA9A6:TEXT,accent=dim?0x729688:tint();
  if(ui.face==8){
    const char hours[]={faceTime[0],faceTime[1],0};
    out.label(n48,hours,CX,154,ink,dim?1.98f:2.48f,247);
    out.label(n48,faceTime+3,CX,266,accent,dim?1.98f:2.48f,247);
    if(!dim){
      out.pill(112,155,9,65,accent);
      out.pill(354,266,9,65,ink);
    }
    out.label(t20,dateText,CX,dim?357:60,dim?0x72787B:0xCFD8D6,1,234);
  }else{
    constexpr float start=-HALO_PI*.5f;
    const auto ring=[&](float radius,float value,uint32_t color){
      const float end=start+2*HALO_PI*value;
      if(!dim)out.arc(CX,191,radius,11,0,HALO_PI*2,0x243030);
      out.arc(CX,191,radius,dim?3:11,start,end,color);
      out.disc(CX+cosf(end)*radius,191+sinf(end)*radius,dim?4:8,color);
    };
    if(fc_hour>=0){
      ring(138,((fc_hour%12)*60+fc_min)/720.f,accent);
      ring(118,fc_min/60.f,dim?0x878585:0xFFB88F);
    }
    out.label(n48,faceTime,CX,177,ink,1.22f,204);
    out.label(t20,dateText,CX,232,dim?0x808689:0xD4DBDE,1,190);
  }
}
}
