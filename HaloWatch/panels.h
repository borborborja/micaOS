#pragma once
// The quick panel and inbox share one overlay. Opening a shortcut always
// goes through the normal navigation, consent and power paths.
namespace Panels {
enum Page : uint8_t { Closed, Quick, Keys, Inbox, Detail };
enum Icon : uint8_t { Light, Quiet, Economy, Apps, Bindings, Settings };
static constexpr LocalText title={"Quick settings","Atajos","Dreceres","Comandi"};
static constexpr LocalText alerts={"Notifications","Avisos","Avisos","Notifiche"};
static constexpr LocalText keyTitle={"BOOT shortcuts","Atajos BOOT","Dreceres BOOT","Comandi BOOT"};
static constexpr LocalText labels[]={
  ButtonSettings::lightTitle,{"Quiet","Silencio","Silenci","Silenzio"},
  {"Saver","Ahorro","Estalvi","Risparmio"},GALLERY_TITLE,{"Shortcuts","Atajos","Dreceres","Comandi"},UI_SETTINGS
};
static constexpr uint32_t colors[]={0xFFE18F,0xCDB2FF,0x85EBC2,0xADC8FF,0xFFAF99,0xCBD9DF};
struct Art {
  HaloList list;
  uint32_t rows[Mica::cardCapacity]{};
};
static Art *art;
static Layer layer;
static Page page=Closed,requested=Quick;
static unsigned count,part,parts;
static uint32_t topSerial,selected,pressed,shownCall,pressedCall;
static bool live;
static int handle,track;
// Use the same antialiased glyphs, coloured discs and dark ink as Settings.
// The light and app drawer have no matching glyph in the resident font.
static void shortcutIcon(Icon icon,float x,float y,bool active) {
  constexpr uint32_t ink=0x1B1B1F;
  const auto fill=active?ink:colors[icon],pen=active?colors[icon]:ink;
  layer.disc(x,y,22,fill);
  switch(icon) {
    case Light:
      layer.pill(x,y-10,23,4,pen);
      layer.pill(x,y-3,21,6,pen,1,3);
      layer.pill(x,y+3,12,19,pen,1,3);
      layer.disc(x,y+3,2,fill);
      break;
    case Apps:
      for(int j=0;j<4;++j)
        layer.pill(x+(j&1?6:-6),y+(j&2?6:-6),9,9,pen,1,3);
      break;
    case Quiet:    layer.label(ic32,"\uf186",x,y,pen,.75f);break;
    case Economy:  layer.label(ic24,"\uf240",x,y,pen);break;
    case Bindings: layer.label(ic24,"\uf0e7",x,y,pen);break;
    case Settings: layer.label(ic24,"\uf013",x,y,pen);break;
  }
}
static void resetList(){
  count=min(Mica::cardCount(false),Mica::cardCapacity);
  topSerial=Mica::card(0,false).serial;
  float heights[1+Mica::cardCapacity];
  heights[0]=112;
  for(unsigned i=0;i<count;++i)heights[i+1]=108;
  halo_list_init(art->list,heights,count+1,36,342,true);
  pressed=0;
}
static void show(Page next){
  page=next;selected=pressed=shownCall=pressedCall=0;part=0;parts=1;
  if(next==Inbox)resetList();
  if(next==Keys)ButtonSettings::enter();
  halo_damage_all();
}
static void enter(){live=true;show(requested);}
static void leave(){live=false;show(Closed);}
static void status(){
  char line[48];
  const int percent=halo_battery().percent;
  if(percent>=0)snprintf(line,sizeof(line),"%s · %d%%",faceTime,percent);
  else strlcpy(line,faceTime,sizeof(line));
  layer.label(t20,line,CX,40,0xBECDCD,1,186);
}
static void quickLayout(){
  status();
  char text[48];
  const unsigned n=Mica::cardCount(false);
  snprintf(text,sizeof(text),"%s · %u",tr(alerts),n);
  const uint32_t on=tint(),fg=n?0x10201C:TEXT;
  layer.pill(195,97,210,60,n?on:0x202929);
  layer.label(ic24,"\uf0f3",122,97,n?fg:on);
  layer.label(t24,text,216,97,fg,1,143);
  layer.disc(344,97,30,0x381F26);
  layer.arc(344,99,13,4,.65f,HALO_PI*2-.65f,0xFFB4AB);
  layer.pill(344,88,4,15,0xFFB4AB);
  for(unsigned i=0;i<6;i++){
    const int x=105+128*(i%3),y=i<3?187:286;
    const bool active=(i==Quiet && ui.dnd) || (i==Economy && ui.economy);
    const bool held=halo_finger.down && !halo_finger.dragging && !halo_finger.owner &&
                    fabsf(halo_finger.x-x)<60 && fabsf(halo_finger.y-y)<45;
    layer.pill(x,y,118,89,active?colors[i]:held?0x344044:0x1C2529,1,30);
    shortcutIcon(Icon(i),x,y-13,active);
    layer.label(t20,tr(labels[i]),x,y+24,active?0x141C1E:TEXT,1,104);
  }
  layer.pill(CX,382,272,66,0x1C2529);
  layer.label(ic24,"\uf068",130,382,dp_value==0?DIM:TEXT);
  layer.label(ic24,"\uf067",336,382,dp_value==DP_STEPS?DIM:TEXT);
  layer.pill(CX,382,136,9,0x485355);
  const int width=dp_value*16;
  if(width)layer.pill(169+width*.5f,382,width,10,on);
  layer.disc(169+width,382,16,on);
  layer.label(ic24,"\uf185",169+width,382,0x10201C,.76f);
  layer.pill(CX,434,62,5,0x576769);
}
static void quickUpdate(){
  const auto &f=halo_finger;
  if(f.drag_start && f.horiz && fabsf(f.y0-382)<=35 && fabsf(f.x0-CX)<120)halo_finger_claim(&track);
  if(f.owner==&track){
    if(f.down)dp_set(int(lroundf((f.x-169)/16.f)));
    return;
  }
  if(tapped(344,97,64,64)){PowerMenu::requested=true;return;}
  if(tapped(195,97,214,66)){show(Inbox);return;}
  if(tapped(CX,382,280,72)){
    if(f.x<156 || f.x>310)dp_set(dp_value+(f.x<CX?-1:1));
    else dp_set(int(lroundf((f.x-169)/16.f)));
    return;
  }
  for(unsigned i=0;i<6;i++){
    if(!tapped(105+128*(i%3),i<3?187:286,124,94))continue;
    switch(i){
      case Light:
        shortcut(app_target(ButtonSettings::lampId));
        strlcpy(shortcutApp,ButtonSettings::lampId,sizeof(shortcutApp));
        break;
      case Quiet:ui.dnd=!ui.dnd;Mica::change(ui);break;
      case Economy:ui.economy=!ui.economy;Mica::change(ui);break;
      case Apps:shortcut(showApps);break;
      case Bindings:show(Keys);break;
      case Settings:shortcut(ENTRY_SETTINGS);break;
    }
    return;
  }
}
static void keysLayout(){
  layer.label(t_title,tr(keyTitle),CX,58,TEXT,1,260);
  for(unsigned i=0;i<3;i++){
    const float y=134+i*84;
    layer.pill(CX,y,322,76,0x1D262B,1,28);
    layer.label(t20,tr(ButtonSettings::labels[i]),CX,y-15,tint(),.94f,255);
    layer.label(t24,ButtonSettings::label(i),CX,y+13,TEXT,1,280);
  }
  layer.button(CX,392,214,58,tr({"Back","Volver","Torna","Indietro"}),tint());
}
static void keysUpdate(){
  if(menuArt->version!=Studio::revision()){ButtonSettings::enter();return;}
  if(tapped(CX,392,235,66)){show(Quick);return;}
  for(unsigned i=0;i<3;i++)if(tapped(CX,134+i*84,325,81)){
    if(ui.action(i)==Mica::Buttons::None)return;
    // A screen tap has no physical key-up, even on the long press row.
    run_key(i,false);
    return;
  }
}
static Mica::Card bySerial(uint32_t serial) {
  const auto n=Mica::cardCount(false);
  for(unsigned i=0;serial && i<n;++i){
    const auto c=Mica::card(i,false);
    if(c.serial==serial)return c;
  }
  return {};
}
static void inboxUpdate(float dt){
  auto &list=art->list;
  const auto &f=halo_finger;
  if(count!=Mica::cardCount(false) || topSerial!=Mica::card(0,false).serial){
    // A row may have moved during a press. Drop the press as well as
    // the old row mapping, and wait for an in-flight scroll to finish.
    pressed=0;
    if(!f.down)resetList();
    return;
  }
  halo_list_update(list,dt);
  if(f.pressed){
    const int row=halo_list_hit(list,f.y0);
    pressed=row>0 && unsigned(row)<=count && fabsf(f.x0-CX)<188*list.fx[row].s?art->rows[row-1]:0;
  }
  if(!f.tap || f.owner)return;
  if(tapped(CX,list.fx[0].top+76,244,64)){show(Quick);return;}
  if(!count && tapped(CX,348,230,66)){shortcut(ENTRY_PHONE);return;}
  const int row=halo_list_hit(list,f.y);
  if(!pressed || row<1 || unsigned(row)>count || pressed!=art->rows[row-1] ||
     pressed!=Mica::card(row-1,false).serial)return;
  const uint32_t serial=pressed;
  show(Detail);selected=serial;
}
static void timeText(const Mica::Card &note,char (&text)[24],bool full){
  text[0]=0;
  if(!Mica::validTime(note.utc))return;
  time_t t=note.utc;
  tm local{};localtime_r(&t,&local);
  strftime(text,sizeof(text),full?"%d/%m · %H:%M":"%H:%M",&local);
}
static void inboxLayout(const HaloView &v){
  auto &list=art->list;
  if(list.moving && v.a>0)halo_subpixel=true;
  const float y=list.fx[0].top;
  char header[54];
  snprintf(header,sizeof(header),"%s · %u",tr(alerts),count);
  layer.label(t_title,header,CX,y+14,TEXT,1,248);
  layer.button(CX,y+76,232,55,tr(title),0x1C3031,tint());
  if(!count){
    layer.disc(CX,211,32,tint());
    layer.label(ic24,"\uf0f3",CX,211,0x1B1B1F,1.15f);
    layer.label(t24,ui.dnd?tr({"Do not disturb","No molestar","No molestis","Non disturbare"}):
       tr({"No notifications","No hay avisos","Cap avís","Nessuna notifica"}),CX,272,TEXT,1,350);
    layer.button(CX,348,220,60,"Bluetooth",0x1C2529,0xADC8FF);
    return;
  }
  for(unsigned i=0;i<count;++i) {
    art->rows[i]=0;
    if(!halo_list_item_visible(list,int(i+1)))continue;
    const auto c=Mica::card(i,false);
    if(!c.serial)continue;
    art->rows[i]=c.serial;
    const auto &fx=list.fx[i+1];
    const float s=fx.s,w=374*s,mid=fx.top+54*s,a=fx.a_c;
    layer.pill(CX,mid,w,108*s,c.call?0x37242B:0x1C2529,fx.a_bg,32*s);
    const auto ink=c.call?0xFFABA0:c.lead?0xCFB3FF:tint();
    layer.disc(CX-155*s,mid-20*s,6*s,ink,a);
    layer.label(t24,c.title,CX-35*s,mid-20*s,TEXT,s,208*s,a);
    char time[24];timeText(c,time,false);
    layer.label(t20,time,CX+123*s,mid-20*s,ink,s,73*s,a);
    char line[162]={};
    const auto *end=Layer::wrap(c.body,306,t20,line);
    if(*end)strcat(line,"…");
    layer.label(t20,line,CX,mid+21*s,0xB9C9CB,s,312*s,a);
  }
  if(count>2){
    const float length=1.2f*halo_list_visible(list);
    const float edge=HALO_PI*.5f-.6f;
    const float start=edge+(1.2f-length)*halo_list_progress(list);
    layer.arc(CX,CX,224,5,edge,edge+1.2f,0x253537);
    layer.arc(CX,CX,224,5,start,start+length,tint());
  }
}
static void detailUpdate(){
  const auto c=bySerial(selected);
  if(!c.serial){show(Inbox);return;}
  const auto &f=halo_finger;
  if(f.pressed){pressed=selected;pressedCall=shownCall;}
  if(pressed!=selected)return;
  if(tapped(155,364,132,68)){show(Inbox);return;}
  if(tapped(311,364,154,68)){
    if(pressedCall!=c.call || shownCall!=c.call)return;
    if(c.call)Phone::decline(c.call);
    else Mica::dismissAlert(selected);
    show(Inbox);
    return;
  }
  if(tapped(CX,241,338,169) && parts>1)part=(part+1)%parts;
}
static void detailLayout(){
  const auto c=bySerial(selected);
  if(!c.serial)return;
  shownCall=c.call;
  char time[24];timeText(c,time,true);
  layer.label(t20,time,CX,56,tint(),1,233);
  layer.label(t_title,c.title,CX,118,TEXT,1,345);
  // Four lines per page. Long alerts stay readable without invoking the
  // call action. The index applies to the selected serial, never its row.
  char line[162]={};
  const char *body=c.body;
  unsigned row=0;
  while(*body){
    const auto *next=Layer::wrap(body,336,t24,line);
    if(next==body)break;
    if(row/4==part)layer.label(t24,line,CX,175+31*(row%4),0xD5DDDE,1,342);
    ++row;body=next;
  }
  parts=max(1u,(row+3)/4);
  if(parts>1){
    char label[35];
    snprintf(label,sizeof(label),"%u / %u   >",part+1,parts);
    layer.label(t20,label,CX,310,tint());
  }
  layer.button(155,364,130,62,tr({"Back","Volver","Torna","Indietro"}),0x1C2529,TEXT);
  const char *action=c.call?tr({"Decline","Rechazar","Rebutja","Rifiuta"}):
     tr({"Dismiss","Quitar","Treu","Rimuovi"});
  layer.button(311,364,150,62,action,0x442729,0xFFB7B0);
}
static void update(float dt){
  const auto &f=halo_finger;
  if(dp_locked || pw_mode!=PW_ACTIVE || ringing)return;
  if(page==Quick)quickUpdate();
  else if(page==Keys)keysUpdate();
  else if(page==Inbox)inboxUpdate(dt);
  else if(page==Detail)detailUpdate();
  if(f.drag_start && !f.owner && (f.horiz || page!=Inbox))halo_finger_claim(&handle);
  if(!f.released || f.owner!=&handle)return;
  if(!f.horiz && fabsf(f.y-f.y0)>65){halo_nav_back();return;}
  if(!f.horiz || fabsf(f.x-f.x0)<52)return;
  if(page==Detail){
    if(f.x<f.x0 && parts>1)part=(part+1)%parts;
    else if(f.x>f.x0 && part)--part;
    else show(Inbox);
  }else if(page==Quick){
    if(f.x<f.x0)show(Keys);
    else halo_nav_back();
  }else show(Quick);
}
static void layout(const HaloView &v){
  if(!layer.begin(v))return;
  if(v.a>0 && !dp_locked){
    switch(page){
      case Quick:quickLayout();break;
      case Keys:keysLayout();break;
      case Inbox:inboxLayout(v);break;
      case Detail:detailLayout();break;
      default:break;
    }
  }
  layer.finish();
}
static void draw(){layer.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};
static void open(Page which,bool down,bool drag){
  if(dp_locked || pw_mode!=PW_ACTIVE || ringing || !halo_nav_on_face() || shortcutTarget>=0 ||
     Privacy::waiting || Mica::approval.view().token || Mica::Wake::shared.pending() ||
     Mica::otaPending || Studio::busy())return;
  requested=which;
  halo_nav_face_panel(screen,down,drag);
}
static void pull(){
  const auto &f=halo_finger;
  if(!f.drag_start || f.horiz || f.owner || !halo_nav_on_face())return;
  if(f.y>f.y0)open(ui.swipes==Mica::AlertsApps?Inbox:Quick,true,true);
  else if(ui.swipes==Mica::QuickAlerts)open(Inbox,false,true);
}
} // namespace Panels
