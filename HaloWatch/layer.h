#pragma once
#include <new>
#include "src/device.h"
#include "src/studio.h"

// Retained Halo items. The frame task owns layout, both cores read the
// resulting immutable snapshot. Reserve storage in PSRAM, never per frame.
class Layer {
  struct Pool {
    HaloItem items[96];
    char chars[1280];
  };
  struct PixelPose {
    Pet::Pose frame;
    uint16_t palette[16]{};
    HaloImage im{Pet::width,Pet::height,palette,nullptr,nullptr,frame.pixels,0};
  };
  PixelPose *poses[Studio::petCount]{};
  Pool *pool = nullptr;
  unsigned n = 0, last = 0, bytes = 0;
  HaloView view;
  HaloItem &next(uint8_t kind, float x, float y, uint32_t color, float a, float scale = 1) {
    auto &it = pool->items[n++];
    it.kind = kind; it.x = x; it.y = y;
    it.scale = scale; it.alpha = a; it.color = color;
    it.on = nullptr; it.on_black = true; it.spacing = 0;
    it.text=nullptr; it.font=nullptr; it.image=nullptr; it.mask=nullptr;
    return it;
  }
public:
  bool begin(const HaloView &v) {
    if (!pool) {
      auto *ptr = ps_malloc(sizeof(Pool));
      if (!ptr) return false;
      pool = new (ptr) Pool{};
    }
    view = v;
    n = bytes = 0;
    return true;
  }
  void finish() {
    for (unsigned i=n;i<last;i++) {
      pool->items[i].alpha = 0;
      halo_item_commit(pool->items[i]);
    }
    last = n;
  }
  void draw() const {
    for (unsigned i=0;i<last;i++) halo_item_draw(pool->items[i]);
  }
  void pill(float x,float y,float w,float h,uint32_t color,float a=1,float radius=-1) {
    if (n>=96) return;
    auto &it=next(HI_RRECT,x,y,color,a);
    it.w=w; it.h=h; it.r=radius<0 ? fminf(w,h)*.5f : radius;
    it.on_black = a>=1;
    halo_view_commit(it,view);
  }
  void disc(float x,float y,float r,uint32_t color,float a=1) {
    if (n>=96) return;
    auto &it=next(HI_CIRCLE,x,y,color,a);
    it.r=r; it.on_black = a>=1;
    halo_view_commit(it,view);
  }
  void arc(float x,float y,float r,float w,float a,float b,uint32_t color,float alpha=1) {
    if (n>=96 || b<=a) return;
    auto &it=next(HI_ARC,x,y,color,alpha);
    it.r=r; it.w=w; it.a0=a; it.a1=b;
    it.on_black=false;
    halo_view_commit(it,view);
  }
  void image(float x,float y,const HaloImage &im,float scale=1,float a=1) {
    if (n>=96) return;
    auto &it=next(HI_IMAGE,x,y,0xffffff,a,scale);
    it.image=&im; it.on_black=false;
    halo_view_commit(it,view);
  }
  bool companion(float x,float y,float scale,Mica::Mood mood,Mica::Tone tone,uint32_t ms,int direction=-1,bool preview=false,unsigned profile=0) {
    if(profile>=Studio::petCount)return false;
    // Images on the same layer keep pointers into their frame until draw.
    // The active portrait and the two shortcuts must never alias.
    auto *&pose=poses[profile];
    if(!pose) {
      auto *ptr=ps_malloc(sizeof(PixelPose));
      if(!ptr)return false;
      pose=new(ptr) PixelPose{};
    }
    if(!Studio::pose(pose->frame,mood,tone,ms,direction,preview,profile))return false;
    if(auto *p=pose->frame.detail.get()){
      pose->im={p->width,p->height,p->rgb,p->alpha,p->bounds,nullptr,pose->frame.key};
      scale*=float(Pet::width)/p->width;
    }else{
      for(unsigned i=0;i<16;++i)pose->palette[i]=halo_565(pose->frame.color[i]);
      pose->im={Pet::width,Pet::height,pose->palette,nullptr,nullptr,pose->frame.pixels,pose->frame.key};
    }
    image(x,y,pose->im,scale);
    return true;
  }
  void label(const HaloFont &font, const char *text, float x,float y,uint32_t color,
             float scale=1,float width=420,float a=1) {
    if (n>=96 || !text || !text[0]) return;
    const auto len = strlen(text)+1;
    if (bytes+len>sizeof(pool->chars)) return;
    auto *s=pool->chars+bytes;
    memcpy(s,text,len);
    bytes+=len;
    const int pixels = halo_text_width(font,s);
    if (!pixels) return;
    scale = fminf(scale,width/pixels);
    auto &it=next(HI_TEXT,x,y,color,a,scale);
    text_mid(it,font,s,halo_text_mid(font,s),x,y,scale,color,a,nullptr);
    halo_view_commit(it,view);
  }
  void button(float x,float y,float w,float h,const char *labelText,uint32_t bg,uint32_t fg=0x10201C) {
    pill(x,y,w,h,bg);
    label(t24,labelText,x,y,fg,1,w-26);
  }
  void dots(int count,int current,float y,uint32_t color) {
    for (int i=0;i<count;i++) {
      const float x=CX+(i-(count-1)*.5f)*22;
      pill(x,y, i==current ? 19 : 8, 8, i==current ? color : 0x484D52);
    }
  }
  static const char *wrap(const char *text,float width,const HaloFont &f,char (&line)[162]) {
    while (*text==' ') ++text;
    const auto *from=text,*word=text;
    int px=0;
    while (*text && *text!='\n' && text-from<150) {
      const auto *start=text;
      auto *glyph=halo_glyph(f,halo_utf8_next(text));
      px += glyph ? glyph->adv : 0;
      if (px>width && start>from) { text=word>from ? word : start; break; }
      if (*start==' ') word=start;
    }
    const size_t len=text-from;
    memcpy(line,from,len);
    line[len]=0;
    if (*text=='\n') ++text;
    return text;
  }
  // Display the full payload for an action (up to 78 UTF-8 bytes), including
  // long words. Prefer whitespace, never add an ellipsis to consent prompts.
  void fullText(const char *text,float center,uint32_t color) {
    unsigned n=strlen(text),rows=(n+19)/20,start=0;
    for (unsigned r=0;r<rows && start<n;r++) {
      unsigned end=min(n,start+(n-start+rows-r-1)/(rows-r));
      if(end<n) {
        for(unsigned j=0;j<=5;j++) {
          if(end+j<n && text[end+j]==' ') {end+=j;break;}
          if(end>start+j && text[end-j]==' ') {end-=j;break;}
        }
        while(end<n && (uint8_t(text[end])&0xc0)==0x80) ++end;
      }
      char part[79]={};
      if(end-start>=sizeof(part))return;
      memcpy(part,text+start,end-start);
      label(t24,part,CX,center+(float(r)-float(rows-1)/2)*31,color,1,374);
      start=end;
      while(text[start]==' ')++start;
    }
  }
  void lines(const char *text,float y,int maxRows,float width,uint32_t color,const HaloFont &f=t24) {
    char line[162];
    for (int row=0; row<maxRows && *text; ++row) {
      text=wrap(text,width,f,line);
      if (row==maxRows-1 && *text) strcat(line,"…");
      label(f,line,CX,y+row*(f.line+2),color,1,width);
    }
  }
};

static bool tapped(float x,float y,float w,float h) {
  const auto &f=halo_finger;
  return f.tap && !f.owner && fabsf(f.x-x)<w/2 && fabsf(f.y-y)<h/2;
}
static int swipe_page(const void *owner,int page,int count,bool onFace=false) {
  const auto &f=halo_finger;
  if (f.drag_start && f.horiz && (onFace || f.x0>60) && !f.owner) halo_finger_claim(owner);
  if (f.released && f.owner==owner && fabsf(f.x-f.x0)>38 && count>0)
    return (page + (f.x>f.x0 ? count-1 : 1))%count;
  return page;
}

static Mica::Options ui;
static Mica::Spirit sprite;
static Mica::Chrono chronoWatch;
static uint32_t tint() { return Mica::accents[ui.color]; }
static int64_t uptime_ms() { return esp_timer_get_time()/1000; }
static int app_target(const char *id);
static void launch_from_face(int entry);
