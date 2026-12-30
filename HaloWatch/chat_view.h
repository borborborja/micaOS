#pragma once
#include "src/conversation.h"
#include "src/node.h"
#include "layer.h"

// A frozen, scrollable reading copy. Reflow only when a new pair arrives or
// the user changes profiles. The frame task never waits on the filesystem.
class ChatView {
  using Thread=Mica::Conversation::Thread;
  static constexpr int top=88,bottom=342,height=bottom-top,width=272,pitch=27;
  static constexpr unsigned maxLines=240;
  struct Block {
    uint16_t at[maxLines];
    unsigned rows;
    int y,h;
  };
  struct Book {
    Thread source;
    Block blocks[2*Mica::Conversation::depth];
    int length;
  };
  Book *book=nullptr;
  uint32_t version=0;
  unsigned profile=0;
  float scroll=0,start=0;
  bool shown=false,initial=true;
  const char *content(unsigned i) const {
    const auto &p=book->source.turns[i/2];
    return i%2?p.reply:*p.question?p.question:tr({"Voice note","Nota de voz","Nota de veu","Nota vocale"});
  }
  int extent()const{return max(0,book->length-height);}
  void move(float pos){scroll=fminf(float(extent()),fmaxf(0.f,pos));}
  unsigned current() const {
    unsigned i=0;
    while(i+1<book->source.count && book->blocks[2*i+2].y<=scroll+height/2)++i;
    return i;
  }
  void jump(unsigned i){
    const auto &q=book->blocks[2*i],&a=book->blocks[2*i+1];
    // For a short answer both bubbles are visible. A long reply opens at
    // the question; scrolling upward reveals the rest, including its end.
    move(q.y-fmaxf(0,(height-a.h-q.h-10)*.5f));
  }
  bool load(){
    if(!book){
      void *ptr=ps_malloc(sizeof(Book));
      if(!ptr)return false;
      book=new(ptr) Book{};
    }
    if(!Mica::Conversation::journal.snapshot(profile,book->source,version))return false;
    book->length=0;
    for(unsigned i=0;i<2u*book->source.count;++i){
      auto &b=book->blocks[i];b.rows=0;
      const auto *text=content(i),*p=text;
      char line[162];
      while(*p && b.rows<maxLines){
        b.at[b.rows++]=uint16_t(p-text);
        p=Layer::wrap(p,width,t24,line);
      }
      b.y=book->length;
      b.h=38+int(b.rows)*pitch;
      book->length+=b.h+(i%2?18:10);
    }
    book->length-=18;
    jump(book->source.count-1);
    return true;
  }
public:
  bool available(unsigned slot) const {
    uint32_t stamp;
    return Mica::Conversation::journal.count(slot,stamp)!=0;
  }
  bool active()const{return shown;}
  int position()const{return int(scroll);}
  void close(){
    shown=false;
    if(book){memset(book,0,sizeof(*book));free(book);book=nullptr;}
  }
  void enter(){close();initial=true;}
  void observe(unsigned slot,bool open){
    uint32_t now;
    const auto count=Mica::Conversation::journal.count(slot,now);
    if(slot!=profile || initial || version!=now){
      if(!open)return;
      close();initial=false;profile=slot;version=now;
      if(count)shown=load();
    }
  }
  bool microphone() const {
    const auto &f=halo_finger;
    return f.pressed && !f.owner && fabsf(f.x-CX)<78 && fabsf(f.y-386)<33;
  }
  void update(){
    auto &f=halo_finger;
    if(f.pressed)start=scroll;
    if(f.drag_start && !f.horiz && f.y0>=top && f.y0<=bottom)halo_finger_claim(this);
    if(f.owner==this&&(f.down||f.released))move(start+f.y0-f.y);
    if(f.tap&&!f.owner){
      const auto i=current();
      if(tapped(119,385,61,60)&&i)jump(i-1);
      if(tapped(347,385,61,60)&&i+1<book->source.count)jump(i+1);
    }
  }
  void layout(Layer &l,const char *name,uint32_t accent,bool multiple){
    const auto index=current();
    char count[24];
    snprintf(count,sizeof(count),"%u / %u",index+1,unsigned(book->source.count));
    l.pill(204,47,160,50,0x1C292C);
    l.label(t24,name,multiple?192:204,47,accent,.95f,multiple?112:142);
    if(multiple)l.label(ic24,"\uf054",262,47,accent,.67f);
    l.pill(317,47,50,50,CARD_HI);
    l.label(ic24,"\uf013",317,47,TEXT,.85f);
    const int base=top-int(scroll)+(book->length<height?(height-book->length)/2:0);
    for(unsigned i=0;i<2u*book->source.count;++i){
      const auto &b=book->blocks[i];
      const int y=base+b.y,begin=max(top,y),end=min(bottom,y+b.h);
      // Avoid fragments containing only a name or an empty edge.
      if(end-y<54 || end-begin<24)continue;
      const bool mine=!(i%2);
      const float x=CX+(mine?17:-17);
      l.pill(x,(begin+end)*.5f,306,end-begin,mine?0x193C35:0x20262E,1,16);
      if(y>=top && y+27<=bottom)
        l.label(t20,mine?tr({"You","Tú","Tu","Tu"}):name,x,y+17,mine?0x96EFD6:accent,.87f,width);
      const char *text=content(i);
      for(unsigned row=0;row<b.rows;++row){
        const int center=y+42+int(row)*pitch;
        if(center-12<top)continue;
        if(center+12>bottom)break;
        char line[162];Layer::wrap(text+b.at[row],width,t24,line);
        l.label(t24,line,x,center,TEXT,.96f,width);
      }
    }
    if(extent()>0){
      const float pos=scroll/extent();
      l.pill(430,218,4,126,0x344144);
      l.pill(430,168+pos*100,4,26,accent);
    }
    if(index)l.button(119,383,51,48,"<",CARD_HI,TEXT);
    if(index+1<book->source.count)l.button(347,383,51,48,">",CARD_HI,TEXT);
    l.pill(CX,384,156,56,accent);
    l.label(ic24,"\uf130",187,384,0x10201C,.91f);
    l.label(t24,tr({"Talk","Habla","Parla","Parla"}),253,384,0x10201C,.94f,95);
    l.label(t20,count,CX,433,DIM,.9f);
  }
};
static ChatView chatView;
