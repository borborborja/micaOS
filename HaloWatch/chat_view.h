#pragma once
#include "src/conversation.h"
#include "src/node.h"
#include "layer.h"

// A scrollable reading copy. Pending text is a local preview only and never
// goes to the journal. The frame task never waits on the filesystem.
class ChatView {
  using Thread=Mica::Conversation::Thread;
  static constexpr int top=88,bottom=342,height=bottom-top,width=272,pitch=27;
  static constexpr unsigned maxLines=240;
  struct Block {
    uint16_t at[maxLines];
    unsigned rows;
    int y,h,w;
  };
  struct Book {
    Thread source;
    Block blocks[2*Mica::Conversation::depth];
    int length;
    unsigned first;
  };
  Book *book=nullptr;
  uint32_t version=0;
  unsigned profile=0;
  float scroll=0,start=0;
  float speed=0;
  uint32_t last=0;
  bool shown=false,initial=true,compact=false,pending=false;
  const char *content(unsigned i) const {
    const auto &p=book->source.turns[i/2];
    return i%2?p.reply:*p.question?p.question:tr({"Voice note","Nota de voz","Nota de veu","Nota vocale"});
  }
  int extent()const{return max(0,book->length-height);}
  void move(float pos){scroll=fminf(float(extent()),fmaxf(0.f,pos));}
  bool allocate(){
    if(!book){
      void *ptr=ps_malloc(sizeof(Book));
      if(!ptr)return false;
      book=new(ptr) Book{};
    }
    return true;
  }
  bool reflow(){
    if(!book->source.count)return false;
    book->length=0;
    book->first=compact?2u*(book->source.count-1):0;
    for(unsigned i=book->first;i<2u*book->source.count;++i){
      auto &b=book->blocks[i];b.rows=0;b.w=48;
      const auto *text=content(i),*p=text;
      char line[162];
      while(*p && b.rows<maxLines){
        b.at[b.rows++]=uint16_t(p-text);
        p=Layer::wrap(p,width,t24,line);
        b.w=max(b.w,int(halo_text_width(t24,line))+32);
      }
      b.y=book->length;
      b.h=19+int(b.rows)*pitch;
      book->length+=b.h+9;
    }
    book->length-=9;
    // Keep preceding messages visible above short replies. A long reply
    // opens at its beginning, with as much of the question as fits.
    const auto &q=book->blocks[2*book->source.count-2];
    const auto &a=book->blocks[2*book->source.count-1];
    move(q.h+a.h+9<=height?extent():max(q.y,a.y-77));
    return true;
  }
public:
  enum class Action { Talk, Write, Stop, Cancel, Push, Mute, Unmute };
  bool available(unsigned slot) const {
    uint32_t stamp;
    return Mica::Conversation::journal.count(slot,stamp)!=0;
  }
  bool active()const{return shown;}
  bool waiting()const{return pending;}
  bool earlier()const{return shown && compact && !pending && book->source.count>1;}
  bool profileTap()const{return earlier()?tapped(235,47,100,58):tapped(204,47,162,58);}
  bool reveal(){
    if(!earlier() || !tapped(148,47,70,56))return false;
    Mica::Conversation::compact(false);
    compact=false;speed=0;
    reflow();
    return true;
  }
  int position()const{return int(scroll);}
  void close(){
    shown=pending=false;speed=0;last=0;
    if(book){memset(book,0,sizeof(*book));free(book);book=nullptr;}
  }
  void enter(){close();initial=true;}
  // A live bridge has no node profile. Keep its captions only for this
  // call, even when retention is enabled for Pocket and OpenClaw.
  void live(const char *question,Mica::Answer &reply){
    if(!reply.ready() || !allocate())return;
    auto *turn=static_cast<Mica::Conversation::Turn *>(ps_malloc(sizeof(Mica::Conversation::Turn)));
    if(!turn)return;
    new(turn) Mica::Conversation::Turn{};
    if(reply.take(turn->reply)){
      if(!turn->copy(turn->question,sizeof(turn->question),question))turn->question[0]=0;
      book->source.push(*turn);
      compact=Mica::Conversation::lastOnly;
      speed=0;shown=reflow();
    }
    memset(turn,0,sizeof(*turn));free(turn);
  }
  void hide(){shown=false;speed=0;}
  void wait(unsigned slot,const char *question,const char *message){
    if(!pending || slot!=profile){
      close();
      if(!allocate())return;
      initial=false;profile=slot;compact=Mica::Conversation::lastOnly;
      auto &src=book->source;
      Mica::Conversation::journal.snapshot(slot,src,version);
      auto &turn=src.append();
      if(!turn.set(question,message)){close();return;}
      pending=true;
    }else{
      auto &turn=book->source.turns[book->source.count-1];
      if(!strcmp(turn.reply,message))return;
      if(!turn.set(question,message)){close();return;}
    }
    const int before=extent();
    const float prior=scroll;
    shown=reflow();
    if(prior<before-1)move(prior);
  }
  void observe(unsigned slot,bool open){
    uint32_t now;
    const auto count=Mica::Conversation::journal.count(slot,now);
    if(slot!=profile || initial || version!=now || compact!=Mica::Conversation::lastOnly){
      if(!open)return;
      close();initial=false;profile=slot;version=now;compact=Mica::Conversation::lastOnly;
      if(count && allocate() && Mica::Conversation::journal.snapshot(profile,book->source,version))
        shown=reflow();
    }
  }
  bool microphone() const {
    const auto &f=halo_finger;
    return f.pressed && !f.owner && fabsf(f.x-CX)<78 && fabsf(f.y-386)<33;
  }
  void update(){
    if(!shown)return;
    auto &f=halo_finger;
    const uint32_t now=halo_ms();
    const float dt=float(min(uint32_t(50),now-last));last=now;
    if(f.pressed){start=scroll;speed=0;}
    if(f.drag_start && !f.horiz && f.y0>=top && f.y0<=bottom)halo_finger_claim(this);
    if(f.owner==this&&(f.down||f.released)){
      const float before=scroll;
      move(start+f.y0-f.y);
      if(dt>0)speed=fmaxf(-1.35f,fminf(1.35f,.48f*speed+.52f*(scroll-before)/dt));
    }else if(!f.down && fabsf(speed)>.035f){
      move(scroll+speed*dt);speed*=expf(-dt/152.f);
    }
    if(f.tap&&!f.owner){
      if(tapped(119,385,61,60))move(0);
      if(tapped(347,385,61,60))move(extent());
    }
  }
  static void arrow(Layer &l,int x,int direction){
    l.pill(x,383,50,48,CARD_HI);
    l.pill(x,383,3,20,TEXT);
    for(int i=1;i<=7;++i){
      l.disc(x-i,383+direction*(10-i),1.6f,TEXT);
      l.disc(x+i,383+direction*(10-i),1.6f,TEXT);
    }
  }
  void layout(Layer &l,const char *name,uint32_t accent,bool multiple,Action action=Action::Talk){
    if(action==Action::Push || action==Action::Mute || action==Action::Unmute){
      l.label(t20,name,204,49,accent,1,160);
      l.pill(317,47,50,50,0x522B34);
      l.label(t24,"X",317,47,0xFFB4AB);
    }else if(action==Action::Stop || action==Action::Cancel){
      l.label(t24,name,CX,49,accent,.95f,225);
    }else{
      const bool more=earlier();
      if(more){
        l.pill(148,47,66,50,accent);
        l.label(t20,tr({"Chat","Chat","Xat","Chat"}),148,47,0x10201C,1,55);
      }
      const int center=more?235:204;
      l.pill(center,47,more?98:160,50,0x1C292C);
      l.label(t24,name,center-(multiple?(more?10:12):0),47,accent,.95f,more?(multiple?64:82):(multiple?112:142));
      if(multiple)l.label(ic24,"\uf054",more?268:262,47,accent,.67f);
      l.pill(317,47,50,50,CARD_HI);
      l.label(ic24,action==Action::Talk?"\uf013":"\uf053",317,47,TEXT,.85f);
    }
    const int base=top-int(scroll)+max(0,height-book->length);
    for(unsigned i=book->first;i<2u*book->source.count;++i){
      const auto &b=book->blocks[i];
      const int y=base+b.y,begin=max(top,y),end=min(bottom,y+b.h);
      if(end-begin<24)continue;
      const bool mine=!(i%2);
      const bool progress=pending && i+1==2u*book->source.count;
      const int left=mine?407-b.w:59;
      l.pill(left+b.w*.5f,(begin+end)*.5f,b.w,end-begin,mine?0x194439:0x232E35,1,16);
      const char *text=content(i);
      for(unsigned row=0;row<b.rows;++row){
        const int center=y+23+int(row)*pitch;
        if(center-12<top)continue;
        if(center+12>bottom)break;
        char line[162];Layer::wrap(text+b.at[row],width,t24,line);
        l.label(t24,line,left+16+halo_text_width(t24,line)*.48f,center,mine?0xC5FFF0:progress?accent:TEXT,.96f,width);
      }
    }
    if(extent()>0){
      const float pos=scroll/extent();
      l.pill(430,218,4,126,0x344144);
      l.pill(430,168+pos*100,4,26,accent);
    }
    if(scroll>1)arrow(l,119,-1);
    if(extent()-scroll>1)arrow(l,347,1);
    if(action==Action::Stop || action==Action::Cancel){
      const char *label=action==Action::Stop?tr({"Stop audio","Parar voz","Atura la veu","Ferma voce"}):
        tr({"Cancel","Cancelar","Cancel·la","Annulla"});
      l.button(CX,384,156,56,label,0x522B34,0xFFB4AB);
    }else if(action==Action::Mute || action==Action::Unmute){
      const auto label=action==Action::Mute?tr({"Mute mic","Silenciar","Silencia","Silenzia"}):
        tr({"Unmute","Activar micro","Activa el micro","Attiva mic."});
      l.button(CX,384,156,56,label,accent);
    }else if(action==Action::Write)
      l.button(CX,384,156,56,tr({"Write","Escribe","Escriu","Scrivi"}),accent);
    else{
      l.pill(CX,384,156,56,accent);
      l.label(ic24,"\uf130",187,384,0x10201C,.91f);
      l.label(t24,tr({"Talk","Habla","Parla","Parla"}),253,384,0x10201C,.94f,95);
    }
  }
};
static ChatView chatView,callView;
