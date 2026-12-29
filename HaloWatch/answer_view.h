#pragma once
#include "src/answer.h"
#include "layer.h"

// Reading does not keep the microphone open. Use one immutable snapshot so
// newly arriving captions or an updated answer cannot shift a page mid-gesture.
class AnswerView {
  struct Book {
    Mica::Answer::Text text;
    uint16_t start[64];
  };
  Book *book=nullptr;
  static constexpr int rows=7,width=350;
  bool shown=false,bridge=false;
  int selected=0,total=0,perPage=rows,lineCount=0;
public:
  bool active() const {return shown;}
  int page() const {return selected;}
  void close(){
    if (shown && bridge)WatchClaw::reading(false);
    if(book)memset(book->text.value,0,sizeof(book->text.value));
    selected=total=0;
    shown=false;
  }
  void open(const char *local=nullptr){
    if(!book) {
      void *ptr=ps_malloc(sizeof(Book));
      if(!ptr)return;
      book=new (ptr) Book{};
    }
    if(local){
      if(strlen(local)>=sizeof(book->text.value))return;
      strcpy(book->text.value,local);
    }else if(!Mica::answer.copy(book->text))return;
    char line[162];
    const char *p=book->text.value;
    selected=total=lineCount=0;
    while (*p){p=Layer::wrap(p,width,t24,line);++lineCount;}
    if (!lineCount)return;
    const int pages=(lineCount+rows-1)/rows;
    perPage=(lineCount+pages-1)/pages;
    p=book->text.value;
    while (*p && total<64) {
      book->start[total++]=p-book->text.value;
      for(int row=0;row<perPage && *p;row++)p=Layer::wrap(p,width,t24,line);
    }
    if(!total)return;
    bridge=!local;
    if(bridge)WatchClaw::reading(true);
    shown=true;
  }
  void update(){
    selected=swipe_page(this,selected,total);
    if(tapped(CX,368,129,62))close();
    else if(tapped(126,368,65,66) && selected>0)--selected;
    else if(tapped(340,368,65,66) && selected+1<total)++selected;
  }
  void layout(Layer &l){
    draw_spirit(l,CX,66,.31f,Mica::Reading,tint(),halo_ms());
    char label[55];
    snprintf(label,sizeof(label),"%s  %d / %d",tr({"Reply","Respuesta","Resposta","Risposta"}),selected+1,total);
    l.label(t20,label,CX,116,tint());
    const char *p=book->text.value+book->start[selected];
    char line[162];
    const int count=min(perPage,lineCount-selected*perPage);
    for(int row=0;row<count && *p;row++){
      p=Layer::wrap(p,width,t24,line);
      const int pitch=count>=7 ? 28:31;
      l.label(t24,line,CX,234+row*pitch-(count-1)*pitch*.5f,TEXT,1,width);
    }
    if(selected>0)l.button(126,368,63,54,"<",CARD_HI,TEXT);
    if(selected+1<total)l.button(340,368,63,54,">",CARD_HI,TEXT);
    l.button(CX,368,128,54,tr({"Back","Volver","Torna","Torna"}),tint());
  }
};
static AnswerView answerView;
