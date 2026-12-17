#pragma once
#include "model.h"
#include <stddef.h>
#include <stdio.h>

// A miniapp is data, never native code. No jumps inside actions, external
// calls, background tasks or access to the clock, microphone or user data.
namespace Mini {
// A native screen is only reachable by installing the exact manifest.
// A user-authored package cannot take over its ID, capabilities or state.
inline constexpr char homeId[]="casa";
inline constexpr char homeManifest[]=R"mica(MICA1|casa|1|2|Casa|Home Assistant · Wi-Fi
S|183c7eff66666e7e|Home Assistant|Configura al Taller|-|0
B|Casa|a=0
)mica";
inline constexpr unsigned homeBytes=sizeof(homeManifest)-1;
inline constexpr char focusId[]="pomodoro";
inline constexpr char focusManifest[]=R"mica(MICA1|pomodoro|1|3|Pomodoro|Concentració i pauses
S|085a3c7effff7e3c|25:00|4 rondes|-|0
B|Comença|a=0
)mica";
inline constexpr unsigned focusBytes=sizeof(focusManifest)-1;
inline constexpr char tasksId[]="tasques";
inline constexpr char tasksManifest[]=R"mica(MICA1|tasques|1|2|Tasques|Llista i CalDAV
S|3c42a59991a55a3c|Tasques|Nova tasca|-|0
B|Afegeix|a=0
)mica";
inline constexpr unsigned tasksBytes=sizeof(tasksManifest)-1;
inline bool native(const char *id){
  return !strcmp(id,homeId) || !strcmp(id,focusId) || !strcmp(id,tasksId);
}
constexpr unsigned slots=8, pages=8, buttons=3, actions=12, maxBytes=2048;
constexpr uint16_t hideable=0x19f; // assistant, recorder, today, clocks, weather, orbit, music
constexpr uint16_t maxValue=9999;
struct Info {
  char id[13]{}, title[23]{}, subtitle[31]{};
  uint8_t tint=0;
  bool graphic=false, seconds=false;
  uint16_t revision=0,bytes=0;
  uint32_t crc=0;
  uint8_t icon[8]{};
};
struct State {
  uint16_t reg[8]{}; // MICA1 and the original MW1 file use the first three.
  uint8_t page=0;
};
struct Op {
  uint16_t arg;
  char code;
  uint8_t reg;
};
struct Button {
  const char *label;
  Op steps[actions];
  uint8_t count;
};
struct Page {
  uint8_t icon[8];
  const char *value,*detail;
  uint16_t meterMax,seconds;
  uint8_t meter,next,count;
  Button row[buttons];
};
inline int digit(char c) {
  if(c>='0' && c<='9')return c-'0';
  if(c>='a' && c<='f')return c-'a'+10;
  if(c>='A' && c<='F')return c-'A'+10;
  return -1;
}
inline bool number(const char *p,unsigned limit,unsigned &value) {
  if(!*p)return false;
  value=0;
  for(;*p;++p) {
    if(*p<'0' || *p>'9')return false;
    value=value*10u+unsigned(*p-'0');
    if(value>limit)return false;
  }
  return true;
}
inline bool reg(char c){return c>='a' && c<='c';}
inline bool text(const char *p,size_t max,bool tokens=false) {
  const size_t n=strlen(p);
  if(n>max || !Mica::watchText(p,n))return false;
  for(;*p;++p) {
    if(*p=='}')return false;
    if(*p!='{')continue;
    if(!tokens || !(reg(p[1]) || p[1]=='s') || p[2]!='}')return false;
    p+=2;
  }
  return true;
}
inline bool command(const char *p,Op &op) {
  unsigned n;
  if(*p==':') {
    if(!number(p+1,pages,n) || !n)return false;
    op={uint16_t(n-1),':',0};
    return true;
  }
  if(!reg(*p) || !p[1] || !strchr("=+-*/%?<>",p[1]))return false;
  if(reg(p[2]) && !p[3]) {
    if(p[1]=='?')return false;
    n=maxValue+1+unsigned(p[2]-'a');
  } else if(!number(p+2,maxValue,n) || (!n && strchr("/%?",p[1])))return false;
  op={uint16_t(n),p[1],uint8_t(*p-'a')};
  return true;
}
// Pointers in Page refer to this object's own copy, allocated only for
// installed apps. The transfer bytes are retained separately for recovery.
struct Program {
  Info info{};
  Page page[pages]{};
  uint8_t count=0;
  char source[maxBytes+1]{};
  Program()=default;
  Program(const Program &)=delete;
  Program &operator=(const Program &)=delete;
  bool load(const void *raw,size_t size,uint32_t crc) {
    if(!raw || !size || size>maxBytes || memchr(raw,0,size))return false;
    info={};
    count=0;
    memcpy(source,raw,size);
    source[size]=0;
    info.bytes=uint16_t(size);info.crc=crc;
    unsigned required=0;
    for(char *line=source;line;) {
      char *next=strchr(line,'\n');
      if(next) {
        *next++=0;
        if(!*next)next=nullptr;
      }
      size_t len=strlen(line);
      if(len && line[len-1]=='\r')line[--len]=0;
      if(!len || strchr(line,'\r'))return false;
      char *fields[8]={line};
      int f=1;
      for(char *p=line;*p;++p) {
        if(*p!='|')continue;
        if(f>=8)return false;
        *p=0;fields[f++]=p+1;
      }
      unsigned a,b;
      if(line==source) {
        if(f!=6 || strcmp(line,"MICA1") || !*fields[1] || strlen(fields[1])>12 ||
           fields[1][0]<'a' || fields[1][0]>'z' ||
           strspn(fields[1],"abcdefghijklmnopqrstuvwxyz0123456789_")!=strlen(fields[1]) ||
           !number(fields[2],65535,a) || !a || !number(fields[3],4,b) ||
           !text(fields[4],22) || !text(fields[5],30))return false;
        if((!strcmp(fields[1],homeId) && (size!=homeBytes || memcmp(raw,homeManifest,size))) ||
           (!strcmp(fields[1],focusId) && (size!=focusBytes || memcmp(raw,focusManifest,size))) ||
           (!strcmp(fields[1],tasksId) && (size!=tasksBytes || memcmp(raw,tasksManifest,size))))return false;
        strcpy(info.id,fields[1]);strcpy(info.title,fields[4]);strcpy(info.subtitle,fields[5]);
        info.revision=uint16_t(a);info.tint=uint8_t(b);
      } else if(!strcmp(line,"S")) {
        if((f!=6 && f!=8) || count>=pages || (count && !page[count-1].count) ||
           strlen(fields[1])!=16 || !text(fields[2],24,true) || !text(fields[3],32,true) ||
           strlen(fields[4])!=1 || !number(fields[5],maxValue,a) ||
           !(a?reg(*fields[4]):*fields[4]=='-'))return false;
        auto &panel=page[count++];
        panel={};
        bool ink=false;
        for(int i=0;i<8;i++) {
          const int hi=digit(fields[1][2*i]),lo=digit(fields[1][2*i+1]);
          if(hi<0 || lo<0)return false;
          panel.icon[i]=uint8_t((hi<<4)|lo);
          if(panel.icon[i])ink=true;
        }
        if(!ink)return false;
        if(count==1)memcpy(info.icon,panel.icon,8);
        panel.value=fields[2];panel.detail=fields[3];
        panel.meterMax=uint16_t(a);
        if(a)panel.meter=uint8_t(*fields[4]-'a');
        if(f==8) {
          if(!number(fields[6],3600,a) || !a || !number(fields[7],pages,b) || !b)return false;
          panel.seconds=uint16_t(a);panel.next=uint8_t(b-1);
          if(b>required)required=b;
        }
      } else if(!strcmp(line,"B")) {
        if(f!=3 || !count || page[count-1].count>=buttons || !text(fields[1],18))return false;
        auto &panel=page[count-1];
        auto &btn=panel.row[panel.count++];
        btn.label=fields[1];
        for(char *p=fields[2];p;) {
          char *after=strchr(p,' ');
          if(after)*after++=0;
          if(btn.count>=actions)return false;
          auto &op=btn.steps[btn.count++];
          if(!command(p,op))return false;
          if(op.code==':') {
            if(after)return false;
            if(op.arg>=required)required=op.arg+1;
          }
          p=after;
        }
      } else return false;
      line=next;
    }
    return count && page[count-1].count && required<=count;
  }
  bool valid(const State &value) const {
    return value.page<count && value.reg[0]<=maxValue && value.reg[1]<=maxValue && value.reg[2]<=maxValue;
  }
  bool press(State &state,unsigned index,uint32_t &seed) const {
    if(!valid(state) || index>=page[state.page].count)return false;
    const auto &button=page[state.page].row[index];
    for(unsigned i=0;i<button.count;i++) {
      const auto &step=button.steps[i];
      if(step.code==':') {state.page=uint8_t(step.arg);break;}
      uint16_t &out=state.reg[step.reg];
      const unsigned x=out,y=step.arg>maxValue?state.reg[step.arg-maxValue-1]:step.arg;
      unsigned v=x;
      switch(step.code) {
        case '=':v=y;break;
        case '+':v=x+y;break;
        case '-':v=x>=y?x-y:0;break;
        case '*':v=x*y;break;
        case '/':v=y?x/y:0;break;
        case '%':v=y?x%y:0;break;
        case '<':v=x<y?x:y;break;
        case '>':v=x>y?x:y;break;
        case '?':
          if(!seed)seed=0x9e3779b9;
          seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
          v=1+seed%y;
          break;
        default:return false;
      }
      out=uint16_t(v>maxValue?maxValue:v);
    }
    return true;
  }
};
struct Session {
  State state{};
  uint32_t entered=0,seed=0;
  unsigned left(const Page &p,uint32_t now) const {
    const auto elapsed=(now-entered)/1000;
    return elapsed>=p.seconds?0:p.seconds-elapsed;
  }
  bool tick(const Program &app,uint32_t now) {
    const auto &p=app.page[state.page];
    if(!p.seconds || left(p,now))return false;
    state.page=p.next;
    entered=now;
    return true;
  }
  void format(char (&out)[48],const char *text,unsigned remaining) const {
    unsigned used=0;
    while(*text && used<sizeof(out)-1) {
      if(*text!='{'){out[used++]=*text++;continue;}
      const unsigned n=text[1]=='s'?remaining:unsigned(state.reg[text[1]-'a']);
      const int width=snprintf(out+used,sizeof(out)-used,"%u",n);
      if(width<0 || width>=int(sizeof(out)-used))break;
      used+=unsigned(width);
      text+=3;
    }
    out[used]=0;
  }
};
}
