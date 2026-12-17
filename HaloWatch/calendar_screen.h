#pragma once
#include "layer.h"
#include "src/calendar_data.h"

// No network access while paging. Cache only the day numbers, not a second
// copy of event titles or places. A tap belongs to one committed revision.
namespace CalendarScreen {
using namespace Mica::Diary;
enum Mode : uint8_t { Month,Week,Day,List,Detail };
static constexpr LocalText views[]={
  {"Month","Mes","Mes","Mese"},{"Week","Sem.","Setm.","Sett."},
  {"Day","Día","Dia","Giorno"},{"List","Lista","Llista","Lista"}
};
static constexpr uint32_t mint=0x8BEBCC,ink=0x102723,panel=0x192526,
  colors[]={0x8BEBCC,0xCDB2FF,0xFFB36C,0xA8C7FA,0xFF99AC,0xFDD663,0x9FE592,0xEFABFF};
struct Mark {uint16_t from,to;uint8_t flags;};
struct Index {
  Mark dates[limit]{};
  uint8_t rows[limit]{},count=0;
};
static Layer view;
static Index *cache;
static Info data;
static int today,selected,offset,focus,sourceZone,firstDay,lastDay;
static bool shown;
static Mode mode,parent;
static uint32_t pressed;
static int clamp(int date){return date<least?least:date>most?most:date;}
static int perPage(){return mode==Week?2:3;}
static bool covered(int d){return data.from && d>=firstDay && d<=lastDay;}
static int col(int x){return 3+(x-int(CX)+(x<int(CX)?-24:24))/49;}
static float X(int c){return CX+49*(c-3);}
static uint32_t accent(int flags){return colors[(flags>>1)&7];}
static const char *weekdayName(int d){return tr(WEEKDAY[(weekday(d)+1)%7]);}
static uint32_t dots(int day){
  for(unsigned i=0;i<data.count;++i){
    const auto &m=cache->dates[i];
    if(m.from<=day && m.to>=day)return accent(m.flags);
  }
  return 0;
}
static void filter(){
  offset=0;
  if(!cache)return;
  cache->count=0;
  for(unsigned i=0;i<data.count;++i){
    const auto &m=cache->dates[i];
    if(m.to>=selected && (mode==List || m.from<=selected))cache->rows[cache->count++]=uint8_t(i);
  }
}
static void sync(){
  const auto status=info();
  const auto now=time(nullptr);
  const int current=Mica::validTime(now)?clamp(localDay(now)):0;
  const bool changed=current!=today;
  if(changed){
    if(!selected || selected==today)selected=current;
    today=current;
  }
  if(!cache || !today)return;
  if(status.revision==data.revision && sourceZone==ui.zone && !changed)return;
  if(mode==Detail)mode=parent;
  sourceZone=ui.zone;
  data=status;
  firstDay=data.from?localDay(data.from):0;
  lastDay=data.to?localDay(data.to-1):0;
  for(unsigned i=0;i<data.count;++i){
    const auto e=read(i,data.revision);
    if(!e.start || e.end<=e.start){data={};break;}
    cache->dates[i]={uint16_t(localDay(e.start)),uint16_t(localDay(e.end-1)),e.flags};
  }
  filter();
}
static void enter(){
  if(!cache){
    auto *mem=ps_malloc(sizeof(Index));
    if(mem)cache=new(mem) Index{};
  }
  mode=Month;data={};pressed=selected=today=offset=0;
  sourceZone=-1;shown=true;sync();
}
static void leave(){shown=false;data={};selected=today=0;pressed=0;}
static void page(int direction){
  const int n=perPage();
  if(!cache || !cache->count)return;
  const int last=(cache->count-1)/n*n;
  offset=direction>0?(offset>=last?0:offset+n):(offset?offset-n:last);
}
static void shift(int direction){
  if(mode==Detail){
    if(cache->count)focus=(focus+cache->count+direction)%cache->count;
    return;
  }
  if(mode==List){page(direction);return;}
  selected=clamp(mode==Month?Date(selected).shift(direction):selected+(mode==Week?7:1)*direction);
  filter();
}
static void update(float){
  if(dp_locked || Mica::locked || !cache)return;
  const auto &f=halo_finger;
  sync();
  if(f.pressed)pressed=data.revision;
  if(!today)return;
  if(f.drag_start && !f.owner && (f.horiz?f.x0>60:f.y0>140 && f.y0<374))halo_finger_claim(&view);
  if(f.released && f.owner==&view){
    const auto dx=f.x-f.x0,dy=f.y-f.y0;
    if(fabsf(dx)>fabsf(dy) && fabsf(dx)>38)shift(dx<0?1:-1);
    else if(fabsf(dy)>36 && mode!=Month && mode!=Detail)page(dy<0?1:-1);
    return;
  }
  if(!f.tap || f.owner || pressed!=data.revision)return;
  if(tapped(108,69,66,61)){shift(-1);return;}
  if(tapped(358,69,66,61)){shift(1);return;}
  if(mode==Detail){
    if(tapped(CX,384,215,76) || tapped(CX,68,166,63)){
      mode=parent;offset=focus/perPage()*perPage();
    }
    return;
  }
  if(tapped(CX,67,180,60)){selected=today;filter();return;}
  for(int i=0;i<4;i++)if(tapped(CX+(i-1.5f)*87,123,87,48)){
    mode=Mode(i);filter();return;
  }
  if(tapped(CX,405,247,60)){
    if(mode!=Month && cache->count>perPage())page(1);
    else {selected=today;mode=Day;filter();}
    return;
  }
  if(mode==Month){
    const int c=col(int(f.x)),r=int(f.y-178)/33;
    if(c<0 || c>6 || f.y<178 || r>5)return;
    const auto first=Date(selected).first();
    const int day=first-weekday(first)+r*7+c;
    if(day<first || Date(day).month!=Date(first).month)return;
    selected=day;mode=Day;filter();return;
  }
  if(mode==Week && tapped(CX,192,344,77)){
    const int c=col(int(f.x));
    if(c>=0 && c<7){
      const int day=clamp(selected-weekday(selected)+c);
      if(selected==day)mode=Day;
      selected=day;filter();
    }
    return;
  }
  for(int i=0;i<perPage() && i+offset<cache->count;++i){
    const int y=mode==Week?266+70*i:188+70*i;
    if(tapped(CX,y,344,65)){parent=mode;mode=Detail;focus=offset+i;return;}
  }
}
static void arrows(){
  for(int side:{-1,1}){
    view.disc(CX+125*side,69,24,panel);
    view.label(ic24,side<0?"\uf053":"\uf054",CX+125*side,69,mint,.87f);
  }
}
static void tabs(){
  view.pill(CX,123,350,46,0x151F20);
  for(unsigned i=0;i<4;i++){
    const auto x=CX+(float(i)-1.5f)*87;
    if(mode==i)view.pill(x,123,85,44,mint);
    view.label(t20,tr(views[i]),x,123,mode==i?ink:0xCBD3D4,1,71);
  }
}
static void numberCell(int d,int x,int y,bool compact){
  char num[5];
  snprintf(num,sizeof(num),"%d",Date(d).day);
  const bool active=d==selected;
  const auto dot=dots(d);
  if(active)view.pill(x,y+3,compact?36:43,compact?32:44,mint,1,15);
  else if(d==today)view.pill(x,y+3,36,32,0x254A41,1,15);
  const uint32_t fg=active?ink:d==today?mint:!covered(d)&&!dot&&data.from?0x899595:
                    weekday(d)>4?0xCDB2FF:TEXT;
  view.label(compact?t20:t24,num,x,y,fg,1,36);
  if(dot)view.disc(x,y+(compact?13:18),compact?2.8f:3.4f,active?ink:dot);
}
static void month(const Date &date){
  const int first=date.first(),days=daysIn(date.year,date.month);
  for(int i=0;i<7;++i)view.label(t20,tr(WEEKDAY[(i+1)%7]),X(i),166,i>=5?0xCDB2FF:DIM,.87f,40);
  for(int n=0;n<days;++n){
    const int i=weekday(first)+n;
    numberCell(first+n,int(X(i%7)),194+33*(i/7),true);
  }
}
static void week(){
  const int start=selected-weekday(selected);
  for(int i=0;i<7;++i){
    view.label(t20,weekdayName(start+i),X(i),166,i>=5?0xCDB2FF:DIM,.86f,40);
    numberCell(start+i,int(X(i)),201,false);
  }
}
static void timing(const Event &e,char *out,size_t cap,bool withDate){
  const time_t start=e.start,end=e.end;
  tm a{},b{};localtime_r(&start,&a);localtime_r(&end,&b);
  const bool span=localDay(start)!=localDay(end-1);
  char when[44];
  if(e.whole()){
    snprintf(when,sizeof(when),"%s",tr({"All day","Todo el día","Tot el dia","Tutto il giorno"}));
  }else if(span)snprintf(when,sizeof(when),"%02d:%02d – %02d/%02d %02d:%02d",a.tm_hour,a.tm_min,b.tm_mday,b.tm_mon+1,b.tm_hour,b.tm_min);
  else snprintf(when,sizeof(when),"%02d:%02d – %02d:%02d",a.tm_hour,a.tm_min,b.tm_hour,b.tm_min);
  if(withDate && span && e.whole()){
    const auto last=end-1;localtime_r(&last,&b);
    snprintf(out,cap,"%02d/%02d – %02d/%02d · %s",a.tm_mday,a.tm_mon+1,b.tm_mday,b.tm_mon+1,when);
  }else if(withDate)snprintf(out,cap,"%02d/%02d · %s",a.tm_mday,a.tm_mon+1,when);
  else snprintf(out,cap,"%s",when);
}
static const char *status(){
  if(!data.from && !data.count)return tr({"Sync with Pocket","Sincroniza con Pocket","Sincronitza amb Pocket","Sincronizza Pocket"});
  if(!data.from)return tr({"24 hours only","Solo 24 horas","Només 24 hores","Solo 24 ore"});
  if(!covered(selected))return tr({"Outside synced dates","Fuera del periodo","Fora del període","Fuori periodo"});
  if(data.partial)return tr({"Partial calendar","Calendario parcial","Calendari parcial","Calendario parziale"});
  return nullptr;
}
static void list(){
  if(!cache->count){
    const int y=mode==Week?289:241;
    const auto *hint=status();
    view.label(t24,hint?hint:tr({"No events","Sin citas","Cap cita","Nessun evento"}),CX,y,TEXT,1,341);
    view.label(t20,tr({"Swipe to browse","Desliza para cambiar","Llisca per avançar","Scorri per cambiare"}),CX,y+39,DIM,.96f,301);
    return;
  }
  for(int i=0;i<perPage() && offset+i<cache->count;i++){
    const int y=mode==Week?266+70*i:188+70*i;
    const auto e=read(cache->rows[offset+i],data.revision);
    if(!e.start)continue;
    char line[86];
    timing(e,line,sizeof(line),mode==List);
    const auto color=accent(e.flags);
    view.pill(CX,y,341,64,panel,1,21);
    view.pill(81,y,6,32,color);
    view.label(t20,line,CX,y-14,color,.92f,277);
    char title[162];const auto tail=Layer::wrap(e.title,264,t24,title);
    if(*tail)strcat(title,"…");
    view.label(t24,title,CX,y+12,TEXT,.96f,277);
  }
}
static void detail(){
  const auto e=read(cache->rows[focus],data.revision);
  if(!e.start)return;
  if(cache->count>1)arrows();
  char line[86];
  snprintf(line,sizeof(line),"%d / %d",focus+1,int(cache->count));
  view.label(t24,line,CX,68,DIM);
  timing(e,line,sizeof(line),true);
  view.label(t24,line,CX,127,accent(e.flags),1,347);
  view.lines(e.title,187,3,378,TEXT);
  view.lines(e.place,291,2,312,0xC7D3D0,t20);
  view.button(CX,384,194,61,tr({"Back","Volver","Torna","Indietro"}),mint);
}
static void layout(const HaloView &v){
  if(!view.begin(v))return;
  if(!shown || dp_locked || Mica::locked || v.a<=.001f){view.finish();return;}
  if(!today || !cache){
    view.label(t_title,tr(CALENDAR_TITLE),CX,164,mint,1,342);
    view.label(t24,!cache?tr({"Low memory","Poca memoria","Poca memòria","Memoria insufficiente"}):
      tr({"Set the date and time","Ajusta la fecha y hora","Ajusta la data i l’hora","Imposta data e ora"}),CX,247,TEXT,1,350);
  }else if(mode==Detail)detail();
  else{
    char line[68];
    const Date date(selected);
    if(mode==Month || mode==Week)snprintf(line,sizeof(line),"%s %d",tr(MONTH[date.month-1]),date.year);
    else snprintf(line,sizeof(line),"%s %d %s",weekdayName(selected),date.day,tr(MONTH[date.month-1]));
    arrows();
    view.label(t_title,line,CX,67,TEXT,.96f,185);
    tabs();
    if(mode==Month)month(date);
    else {if(mode==Week)week();list();}
    if(mode!=Month && cache->count>perPage()){
      const int n=perPage();
      snprintf(line,sizeof(line),"%d / %d  ·  %s",1+offset/n,(int(cache->count)+n-1)/n,
        tr({"More","Más","Més","Altri"}));
    }else{
      const auto hint=status();
      const auto *label=tr({"Today","Hoy","Avui","Oggi"});
      snprintf(line,sizeof(line),"%s",mode==Month && hint?hint:label);
    }
    view.pill(CX,405,238,47,0x1B3430);
    view.label(t20,line,CX,405,mint,1,211);
  }
  view.finish();
}
static void draw(){view.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_UP,leave};
}
