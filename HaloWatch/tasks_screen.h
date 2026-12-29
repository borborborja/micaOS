#pragma once

// Keep just the visible board in PSRAM. Task titles never appear in the
// public catalogue, notification history, ambient face or lock screen.
namespace TaskApp {
using namespace Productivity;
using Focus::back;
using Focus::cancel;
using Focus::save;
static constexpr uint32_t mint=0x9FE5D4,base=0x20292C,light=0xC5D1D4,warn=0xFFABA0;
static constexpr LocalText pending={"Pending","Pendientes","Pendents","Da fare"};
static constexpr LocalText completed={"Done","Hechas","Fetes","Fatte"};
static constexpr LocalText create={"New task","Nueva tarea","Nova tasca","Nuova attività"};
static constexpr LocalText allDone={"All done","Todo hecho","Tot fet","Tutto fatto"};
static constexpr LocalText empty={"No tasks","Sin tareas","Sense tasques","Nessuna attività"};
static constexpr LocalText erase={"Remove","Quitar","Treu","Rimuovi"};
static constexpr LocalText noDate={"No date","Sin fecha","Sense data","Senza data"};
static constexpr LocalText today={"Today","Hoy","Avui","Oggi"};
static constexpr LocalText marked={"Important","Importante","Important","Importante"};
static constexpr LocalText priority={"Priority","Prioridad","Prioritat","Priorità"};
static constexpr LocalText done={"Complete","Completar","Completa","Completa"};
static constexpr LocalText undo={"Reopen","Reabrir","Reobre","Riapri"};
static constexpr LocalText full={"List full · 24","Lista llena · 24","Llista plena · 24","Elenco pieno · 24"};
enum Page {Board,Detail,Title,Date,Remove};
struct Cache {
  List list;
  uint32_t version=0,revision=~0u;
  Page page=Board;
  uint8_t order[limit]{};
  unsigned n=0,sheet=0;
  bool finished=false;
  Task draft;
  char input[titleBytes+1]{};
  int keyboard=0,swipe=0;
  Mica::LocalClock day;
  uint32_t settle=0;
  void sort(){
    n=list.ordered(order,finished);
    sheet=n?min(sheet,(n-1)/3):0;
  }
  bool load(){
    auto previous=version;
    revision=Studio::revision();
    if(!Studio::readTasks(list,version)){revision=~0u;return false;}
    if(previous!=version && page!=Board){
      page=Board;draft={};
      key_message(tr({"List updated","Lista actualizada","Llista actualitzada","Elenco aggiornato"}));
    }
    sort();return true;
  }
  bool commit(){
    if(!Studio::writeTasks(list,version)){
      revision=~0u;load();key_message(tr(Focus::failed));return false;
    }
    page=Board;draft={};settle=millis()+560;
    revision=~0u;
    return load();
  }
};
static Cache *cache;
static bool active;
static Cache *board(){
  if(dp_locked || Mica::locked || Mica::closing)return nullptr;
  if(!cache){
    auto *mem=ps_malloc(sizeof(Cache));
    if(!mem)return nullptr;
    cache=new(mem) Cache{};
  }
  if(cache->revision!=Studio::revision() && !cache->load())return nullptr;
  return cache;
}
static void release(){
  if(cache){
    cache->~Cache();Casa::wipe(cache,sizeof(Cache));free(cache);cache=nullptr;
  }
}
static void protect(){
  if(cache && (dp_locked || Mica::locked || (!active && HomePages::widget!='T')))release();
}
static void enter(){
  active=true;release();board();
}
static void leave(){active=false;release();}
static bool star(const Task &item){return item.priority && item.priority<=4;}
static void dateLabel(char *value,size_t bytes,uint32_t d){
  if(!d)strlcpy(value,tr(noDate),bytes);
  else if(d==dayAt(time(nullptr)))strlcpy(value,tr(today),bytes);
  else snprintf(value,bytes,"%02u/%02u/%04u",unsigned(d%100),unsigned(d/100%100),unsigned(d/10000));
}
static uint32_t dueColor(const Task &t){
  return !t.done && t.due && t.due<dayAt(time(nullptr))?warn:star(t)?mint:light;
}
static void check(Layer &out,float x,float y,float s,uint32_t color){
  for(int i=0;i<8;i++)out.disc(x+s*(-10+i),y+s*(-1+i),2.3f*s,color);
  for(int i=0;i<15;i++)out.disc(x+s*(-3+i),y+s*(6-i),2.3f*s,color);
}
static void meta(const Task &item,char *text,size_t size){
  char date[22];dateLabel(date,sizeof(date),item.due);
  snprintf(text,size,"%s%s%s%s",star(item)?"!  ":"",date,item.linked()?"  ·  ":"",item.linked()?"CalDAV":"");
}
static void toggle(Cache &c,unsigned index){
  if(index>=c.list.count || (c.settle && !Mica::due(millis(),c.settle)))return;
  auto &item=c.list.rows[index];
  item.done=!item.done;
  if(c.commit())halo_damage_all();
}
static void widget(Layer &l){
  auto *c=board();
  if(!c){l.label(t24,tr(Focus::failed),CX,231,warn);return;}
  auto &list=c->list;
  const auto left=list.pending();
  char text[64];
  snprintf(text,sizeof(text),"%u / %u  ·  %s",list.count-left,list.count,tr(completed));
  l.label(t20,text,CX,168,mint);
  l.pill(CX,199,244,7,0x293736);
  const float w=list.count?244.f*(list.count-left)/list.count:0;
  if(w>0)l.pill(CX-122+w*.5f,199,w,7,mint);
  if(left){
    const auto &item=list.rows[c->order[0]];
    l.lines(item.title,244,2,332,TEXT);
    meta(item,text,sizeof(text));l.label(t20,text,CX,313,dueColor(item),1,330);
    l.button(154,371,132,59,tr(HomePages::tile('T').title),base,TEXT);
    l.button(309,371,157,59,tr(done),mint);
  }else{
    l.label(t_title,list.count?tr(allDone):tr(empty),CX,258,TEXT,1,345);
    l.button(CX,365,226,62,tr({"Open list","Abrir lista","Obre la llista","Apri elenco"}),mint);
  }
}
static bool widgetTap(){
  auto *c=board();
  if(!c || !c->n || !tapped(309,371,165,65))return false;
  toggle(*c,c->order[0]);
  return true;
}
static void keyboard(Cache &c){
  c.keyboard=0;strcpy(c.input,c.draft.title);c.page=Title;
}
static void start(Cache &c){
  if(c.list.count>=limit){key_message(tr(full));return;}
  c.draft={};
  do{
#ifdef ARDUINO_ARCH_ESP32
    const uint32_t a=esp_random(),b=esp_random();
#else
    static uint32_t serial;
    const uint32_t a=uint32_t(time(nullptr)),b=(++serial*2654435761u)^millis()^c.version;
#endif
    snprintf(c.draft.id,sizeof(c.draft.id),"%08lx%08lx",(unsigned long)a,(unsigned long)b);
  }while(!strcmp(c.draft.id,zero) || c.list.find(c.draft.id)>=0);
  keyboard(c);
}
static constexpr const char *keys[]={
  "abcdefghijklmnopqrstuvwxyz.-' ",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-' ",
  "1234567890!@#$%&*()-+=.,:;/?_ ",
  "àáèéìíïòóùúüçñÀÁÈÉÌÍÏÒÓÙÚÜÇÑ· "
};
static constexpr const char *modes[]={"ABC","123","àéç","abc"};
static int col(int i){return 88+58*(i%6);}
static int row(int i){return 135+52*(i/6);}
static void key(int layout,int i,char (&out)[5]){
  const char *p=keys[layout];
  for(;i>0 && *p;--i)halo_utf8_next(p);
  const char *start=p;
  if(*p)halo_utf8_next(p);
  memcpy(out,start,p-start);out[p-start]=0;
}
static void input(Cache &c){
  auto &s=c.input;
  auto n=strlen(s);
  if(tapped(155,57,98,51)){c.page=*c.draft.title?Detail:Board;return;}
  if(tapped(145,397,76,54))c.keyboard=(c.keyboard+1)%4;
  else if(tapped(CX,397,76,54)){
    while(n && (uint8_t(s[--n])&0xc0)==0x80){}
    s[n]=0;
  }else if(tapped(321,397,76,54)){
    while(n && s[n-1]==' ')s[--n]=0;
    if(!Mica::watchText(s,n))return;
    strcpy(c.draft.title,s);c.page=Detail;
  }else for(int i=0;i<30;++i)if(tapped(col(i),row(i),58,52)){
    char glyph[5];key(c.keyboard,i,glyph);
    if(*glyph==' ' && (!n || s[n-1]==' '))return;
    if(n+strlen(glyph)<=titleBytes)strcpy(s+n,glyph);
    else key_message(tr({"80 bytes maximum","Máximo 80 bytes","Màxim de 80 bytes","Massimo 80 byte"}));
    if(c.keyboard==1)c.keyboard=0;
    return;
  }
}
static void drawKeyboard(Layer &l,const char *input,int layout,unsigned limit,const char *placeholder){
  l.pill(155,57,91,40,base);
  l.label(t20,tr(cancel),155,57,light,.93f,81);
  char info[45];snprintf(info,sizeof(info),"%u / %u",unsigned(strlen(input)),limit);
  l.label(t20,info,279,57,light,.91f,137);
  auto p=input;
  while(*p && halo_text_width(t24,p)>302)halo_utf8_next(p);
  l.label(t24,*p?p:placeholder,CX,94,*p?mint:DIM,.95f,306);
  for(int i=0;i<30;i++){
    const bool held=halo_finger.down && !halo_finger.owner && fabsf(halo_finger.x-col(i))<29 && fabsf(halo_finger.y-row(i))<26;
    char glyph[5];key(layout,i,glyph);
    l.pill(col(i),row(i),53,47,held?mint:base,1,14);
    if(*glyph==' '){
      l.pill(col(i),row(i)+5,25,2,held?0:TEXT);
      for(int side:{-1,1})l.pill(col(i)+12*side,row(i)+2,2,8,held?0:TEXT);
    }else l.label(t24,glyph,col(i),row(i),held?0:TEXT,1,46);
  }
  l.button(145,397,76,51,modes[layout],CARD_HI,light);
  l.pill(CX,397,76,51,CARD_HI);l.label(t20,tr({"Del","Borra","Esborra","Canc"}),CX,397,light,.92f,65);
  l.button(321,397,76,51,"OK",*input?mint:0x556465);
}
static void typeLayout(Layer &l,const Cache &c){
  drawKeyboard(l,c.input,c.keyboard,titleBytes,tr(create));
}
static int cy(unsigned i){return 161+i*75;}
static unsigned pages(const Cache &c){return max(1u,(c.n+2)/3);}
static void update(){
  auto *ptr=board();if(!ptr)return;
  auto &c=*ptr;
  if(c.page==Board)c.sheet=swipe_page(&c.swipe,int(c.sheet),int(pages(c)));
  if(!halo_finger.tap || halo_finger.owner)return;
  auto &item=c.draft;
  const int at=c.list.find(item.id);
  if(c.page==Board){
    if(tapped(151,95,160,52) || tapped(315,95,160,52)){
      c.finished=halo_finger.x>CX;c.sheet=0;c.sort();
    }else if(tapped(CX,388,159,61))start(c);
    else if(tapped(112,388,66,61))c.sheet=(c.sheet+pages(c)-1)%pages(c);
    else if(tapped(354,388,66,61))c.sheet=(c.sheet+1)%pages(c);
    else for(unsigned i=0;i<3 && c.sheet*3+i<c.n;++i){
      unsigned index=c.order[c.sheet*3+i];
      if(tapped(89,cy(i),71,73))toggle(c,index);
      else if(tapped(265,cy(i),282,73)){item=c.list.rows[index];c.page=Detail;}
      else continue;
      break;
    }
  }else if(c.page==Title)input(c);
  else if(c.page==Detail){
    if(tapped(CX,111,340,128))keyboard(c);
    else if(tapped(147,204,161,62)){
      c.day.load(time(nullptr),ui.zone);
      if(item.due){c.day.year=item.due/10000;c.day.month=item.due/100%100;c.day.day=item.due%100;}
      c.page=Date;
    }else if(tapped(319,204,161,62))item.priority=star(item)?0:1;
    else if(tapped(147,275,161,63))item.done=!item.done;
    else if(at>=0 && tapped(319,275,161,63))c.page=Remove;
    else if(tapped(155,357,146,63))c.page=Board;
    else if(tapped(311,357,146,63)){
      if(at<0 && c.list.count>=limit)return;
      if(at>=0)c.list.rows[at]=item;
      else c.list.rows[c.list.count++]=item;
      c.finished=item.done;c.sheet=0;c.commit();
    }
  }else if(c.page==Date){
    for(int i=0;i<3;++i){
      const int y=110+63*i;
      const int step=tapped(111,y,71,59)?-1:tapped(355,y,71,59)?1:0;
      if(step)c.day.adjust(Mica::LocalClock::Day+i,step);
    }
    if(tapped(CX,300,231,56)){item.due=0;c.page=Detail;}
    else if(tapped(155,369,146,63))c.page=Detail;
    else if(tapped(311,369,146,63)){
      item.due=c.day.year*10000+c.day.month*100+c.day.day;c.page=Detail;
    }
  }else if(c.page==Remove){
    if(tapped(155,340,148,65))c.page=Detail;
    else if(tapped(311,340,148,65) && at>=0 && c.list.remove(unsigned(at)))c.commit();
  }
  halo_damage_all();
}
static void layout(Layer &l,Studio::Screen &current){
  auto *ptr=board();
  if(!ptr){l.label(t24,tr(Focus::failed),CX,CX,warn);return;}
  auto &c=*ptr;
  strlcpy(current.title,tr(HomePages::tile('T').title),sizeof(current.title));
  snprintf(current.value,sizeof(current.value),"%u / %u",c.list.count-c.list.pending(),c.list.count);
  const auto &item=c.draft;
  char line[99]{};
  if(c.page==Title){typeLayout(l,c);return;}
  if(c.page==Board){
    snprintf(line,sizeof(line),"%s  ·  %u / %u",current.title,c.sheet+1,pages(c));
    l.label(t24,line,CX,43,TEXT,1,242);
    const auto left=c.list.pending();
    snprintf(line,sizeof(line),"%s %u",tr(pending),left);
    l.button(151,95,156,50,line,c.finished?base:mint,c.finished?light:0x10201C);
    snprintf(line,sizeof(line),"%s %u",tr(completed),c.list.count-left);
    l.button(315,95,156,50,line,c.finished?mint:base,c.finished?0x10201C:light);
    if(!c.n){
      l.disc(CX,207,36,base);
      check(l,CX,207,1.56f,mint);
      l.label(t24,!c.finished && c.list.count?tr(allDone):tr(empty),CX,282,TEXT,1.1f,305);
    }
    for(unsigned i=0;i<3 && c.sheet*3+i<c.n;++i){
      auto &r=c.list.rows[c.order[c.sheet*3+i]];
      const int y=cy(i);
      l.pill(CX,y,356,68,base,1,23);
      l.disc(89,y,20,r.done?mint:0x9EAEAF);
      if(r.done)check(l,89,y,1,0x10201C);
      else l.disc(89,y,17,base);
      // Do not shrink an 80-byte title into an unreadable single line.
      char title[162];const auto tail=Layer::wrap(r.title,236,t24,title);
      if(*tail)strcat(title,"…");
      l.label(t24,title,254,y-12,r.done?light:TEXT,1,265);
      meta(r,line,sizeof(line));l.label(t20,line,254,y+15,dueColor(r),.93f,263);
    }
    if(pages(c)>1){
      l.button(112,388,62,54,"<",CARD_HI,light);
      l.button(354,388,62,54,">",CARD_HI,light);
    }
    l.button(CX,388,156,56,tr(create),c.list.count<limit?mint:light);
  }else if(c.page==Detail){
    l.label(t20,tr({"Tap to edit","Toca para editar","Toca per editar","Tocca per modificare"}),CX,41,mint,.96f,228);
    l.fullText(item.title,111,TEXT);
    dateLabel(line,sizeof(line),item.due);
    l.button(147,204,157,59,line,base,dueColor(item));
    l.button(319,204,157,59,star(item)?tr(marked):tr(priority),base,star(item)?mint:light);
    l.button(147,275,157,59,item.done?tr(undo):tr(done),base,mint);
    if(c.list.find(item.id)>=0)l.button(319,275,157,59,tr(erase),base,warn);
    else l.label(t20,tr({"Local","Local","Local","Locale"}),319,275,DIM);
    l.button(155,357,142,58,tr(cancel),CARD_HI,TEXT);
    l.button(311,357,142,58,tr(save),mint);
  }else if(c.page==Date){
    l.label(t24,tr({"Due date","Vencimiento","Venciment","Scadenza"}),CX,48,mint);
    const LocalText fields[]={{"Day","Día","Dia","Giorno"},{"Month","Mes","Mes","Mese"},{"Year","Año","Any","Anno"}};
    for(int i=0;i<3;++i){
      const int y=110+63*i;
      snprintf(line,sizeof(line),"%s  %02d",tr(fields[i]),i==0?c.day.day:i==1?c.day.month:c.day.year);
      l.label(t24,line,CX,y,TEXT,1,172);
      for(int d:{-1,1})l.button(CX+122*d,y,67,54,d<0?"−":"+",base,mint);
    }
    l.button(CX,300,231,53,tr(noDate),base,light);
    l.button(155,369,142,58,tr(back),CARD_HI,TEXT);
    l.button(311,369,142,58,"OK",mint);
  }else{
    l.label(t24,tr({"Remove from Mica?","¿Quitar de Mica?","Ho treus de la Mica?","Rimuovi da Mica?"}),CX,79,warn,1.08f,310);
    l.fullText(item.title,170,TEXT);
    if(item.linked())l.lines(tr({"Stays on CalDAV","Se conserva en CalDAV","Es conserva a CalDAV","Resta su CalDAV"}),263,2,321,light);
    l.button(155,340,143,61,tr(cancel),base,TEXT);
    l.button(311,340,143,61,tr(erase),warn);
  }
}
}
