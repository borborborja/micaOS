#pragma once
// Retained MICA2 scenes. Only the UI task evaluates expressions or visits
// Studio. Both render cores consume the same immutable snapshot per frame.
namespace Design {
static int day,month,year,weekday;
static Scene::Data inputs(const Scene::Program &p,bool dim,const Scene::Session *session=nullptr,
                          uint32_t mask=~0u) {
  using namespace Scene;
  Data data;
  auto *d=data.value;
  const bool valid=fc_hour>=0 && month>0 && halo_clock_valid();
  d[Valid]=valid;
  d[Economy]=ui.economy;d[Ambient]=dim;
  d[Live]=p.info.seconds && !dim && !ui.economy;
  d[Dnd]=ui.dnd;d[Alarm]=ui.daily;
  d[Language]=int(watch_language());
  if(valid) {
    d[Hour]=watch_hour(fc_hour);d[Hour24]=fc_hour;d[Minute]=fc_min;
    d[Second]=d[Live]?faceSeconds:0;
    d[Day]=day;d[Month]=month;d[Year]=year;d[Weekday]=weekday;
    data.names[0]=faceTime;data.names[1]=dateText;
    data.names[2]=tr(WEEKDAY[weekday]);data.names[3]=tr(MONTH[month-1]);
    data.names[4]=fc_hour<12?"AM":"PM";
  }
  if(mask&((1u<<Battery)|(1u<<Charging)|(1u<<Usb))){
    const auto b=halo_battery();
    d[Battery]=b.ok && b.present ? b.percent : -1;
    d[Charging]=b.ok && b.charging;d[Usb]=b.ok && b.usb;
  }
  if(mask&((1u<<Weather)|(1u<<Temperature)|(1u<<Condition))){
    const auto forecast=Mica::weather();
    const int i=weather_hour(forecast);
    if(i>=0 && i<4 && forecast.icon[i]<4) {
      d[Weather]=1;d[Temperature]=forecast.temperature[i];d[Condition]=forecast.icon[i];
    }
  }
  if(mask&(1u<<Linked))d[Linked]=Phone::snapshot().mode==Phone::Connected;
  if(session){
    session->clock(p,data,millis());
    if(!d[Live]){
      d[Elapsed]=d[Elapsed]/60*60;
      d[Left]=(d[Left]+59)/60*60;
    }
  }
  return data;
}
inline float coordinate(float n){return Scene::limit(n,-466,932);}
inline float size(float n){return Scene::limit(n,0,932);}
inline float angleRad(float n){return fmodf(n,360.f)*(HALO_PI/180.f);}
struct Stroke {
  float x,y,x2,y2,dx,dy,len,r;
  void set(const HaloView &v,float x0,float y0,float x1,float y1,float width){
    x=halo_view_x(v,x0);y=halo_view_y(v,y0);
    x2=halo_view_x(v,x1);y2=halo_view_y(v,y1);r=width*v.s*.5f;
    dx=x2-x;dy=y2-y;
    len=sqrtf(dx*dx+dy*dy);
    if(len>.01f){dx/=len;dy/=len;}
  }
  // At most one span per row. Intersect the strip with the end planes,
  // then merge the two circular caps. Never walk the enclosing rectangle.
  void draw(uint32_t color,float alpha)const {
    // A row ends at right+1. Keep its fractional coverage when the display
    // cores split the band exactly on the stroke edge.
    if(r<=0 || !halo_hits(fminf(x,x2)-r-1,fminf(y,y2)-r-1,fmaxf(x,x2)+r+1,fmaxf(y,y2)+r+1))return;
    if(len<=.01f){halo_circle(x,y,r,color,alpha);return;}
    const int first=max(hb.y,int(ceilf(fminf(y,y2)-r)));
    const int last=min(hb.y+hb.rows-1,int(floorf(fmaxf(y,y2)+r)));
    for(int row=first;row<=last;row++){
      const float q=row-y;
      float left=10000,right=-10000;
      if(fabsf(dy)<.00001f) {
        if(fabsf(q)<=r){left=fminf(x,x2);right=fmaxf(x,x2);}
      }else if(fabsf(dx)<.00001f) {
        if(q*dy>=0 && q*dy<=len){left=x-r;right=x+r;}
      }else{
        const float u=x+q*dx/dy,w=fabsf(r/dy),a=x-q*dy/dx,b=a+len/dx;
        left=fmaxf(u-w,fminf(a,b));right=fminf(u+w,fmaxf(a,b));
        if(right<left){left=10000;right=-10000;}
      }
      auto cap=[&](float cx,float cy){
        const float d=cy-row;
        if(fabsf(d)>r)return;
        const float w=sqrtf(fmaxf(0,r*r-d*d));
        left=fminf(left,cx-w);right=fmaxf(right,cx+w);
      };
      cap(x,y);cap(x2,y2);
      if(right>=left)halo_rrect(left,float(row),right+1,float(row+1),0,color,alpha);
    }
  }
};

struct Draw {
  HaloItem it;
  Scene::Node node;
  uint8_t from=0,count=0;
  static float glyphWidth(char ch){
    return ch==':' || ch=='.'?1.f:3.f;
  }
  static float units(const char *text){
    float width=0;
    for(const char *p=text;*p;++p)width+=glyphWidth(*p)+1;
    return fmaxf(1,width-1);
  }
  void digits()const {
    const auto &n=node;
    const auto &i=it;
    const float h=i.h*i.scale,u=h/5,y=i.y-h*.5f;
    if(u<.25f)return;
    float x=i.x-i.w*i.scale*.5f;
    constexpr uint16_t bits[]={0x7B6F,0x2492,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,0x7BEF,0x7BCF};
    constexpr uint8_t seven[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    for(const char *p=n.text;*p;++p){
      const char c=*p;
      const bool number=c>='0' && c<='9';
      if(c==':' || c=='.'){
        const auto dot=[&](float v) {
          if(n.option==3)halo_rrect(x,y+v*u,x+u,y+(v+1)*u,0,i.color,i.alpha);
          else halo_circle(x+.5f*u,y+(v+.5f)*u,.39f*u,i.color,i.alpha);
        };
        if(c==':'){dot(1);dot(3);}else dot(4);
      }else if(n.option==5){
        const uint8_t mask=number ? seven[c-'0'] : c=='-'?0x40:0;
        auto bar=[&](int bit,float a,float b,float w,float height){
          if(mask&(1<<bit))halo_rrect(x+a*u,y+b*u,x+(a+w)*u,y+(b+height)*u,.18f*u,i.color,i.alpha);
        };
        bar(0,.35f,0,2.3f,.44f);bar(1,2.56f,.38f,.44f,1.94f);
        bar(2,2.56f,2.68f,.44f,1.94f);bar(3,.35f,4.56f,2.3f,.44f);
        bar(4,0,2.68f,.44f,1.94f);bar(5,0,.38f,.44f,1.94f);bar(6,.35f,2.28f,2.3f,.44f);
      }else{
        const uint16_t mask=number ? bits[c-'0'] : c=='-'?0x01C0:0;
        for(int j=0;j<5;j++)for(int k=0;k<3;k++)if(mask&(1<<(14-3*j-k))){
          const float a=x+k*u,b=y+j*u;
          if(n.option==4)halo_circle(a+.5f*u,b+.5f*u,.42f*u,i.color,i.alpha);
          else halo_rrect(roundf(a),roundf(b),roundf(a+u),roundf(b+u),0,i.color,i.alpha);
        }
      }
      x+=(glyphWidth(c)+1)*u;
    }
  }
  void draw(const Stroke *lines)const{
    if(!it.shown || !halo_hits(it.b[0],it.b[1],it.b[2],it.b[3]))return;
    if(count)for(unsigned j=0;j<count;++j)lines[from+j].draw(it.color,it.alpha);
    else if(node.kind==Scene::Text && node.option>=3) digits();
    else halo_item_draw(it);
  }
};
struct Picture {
  HaloImage image{};
  uint16_t ink[16]{};
  void set(int w,int h,const uint8_t *pixels,const uint32_t *palette,uint32_t stamp){
    for(int i=0;i<16;++i)ink[i]=halo_565(palette[i]);
    image={int16_t(w),int16_t(h),ink,nullptr,nullptr,pixels,stamp};
  }
};
struct Surface {
  HaloBackdrop *background=nullptr;
  Draw art[Scene::layers];
  Stroke lines[120+Scene::layers];
  Picture images[Scene::maxImages],companion;
  Pet::Pose pet;
  Scene::Data previous;
  Mini::State saved;
  HaloView last;
  uint32_t accent=0,stamp=0,revision=0;
  unsigned count=0,lineCount=0,page=0,evaluations=0;
  bool ready=false,hasPet=false;
  void loadPet() {
    if(hasPet)return;
    hasPet=true;
    if(Studio::pose(pet,Mica::Idle,Mica::Tone::Calm,0,-1)){
      if(auto *p=pet.detail.get())companion.image={p->width,p->height,p->rgb,p->alpha,p->bounds,nullptr,pet.key};
      else companion.set(Pet::width,Pet::height,pet.pixels,pet.color,pet.key);
    }else {
      // Static fallback, same nominal footprint as an installed companion.
      constexpr uint16_t space[]={0x0000,0x0420,0x0240,0x1ff8,0x3ffc,0x7ffe,0x6666,0x6666,
                                  0x7ffe,0x7e7e,0x7bde,0x3ffc,0x1ff8,0x1998,0x0000,0x0000};
      memset(pet.pixels,0,sizeof(pet.pixels));
      pet.color[1]=accent;
      for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(space[y]&(0x8000u>>x))
        for(int j=0;j<2;j++)pet.pixels[(2*y+j+3)*(Pet::width/2)+x+1]=0x11;
      companion.set(Pet::width,Pet::height,pet.pixels,pet.color,accent);
    }
  }
  void prepare(Draw &d,const Scene::Program &p,const Scene::Data &data,const HaloView &v,bool dim) {
    using namespace Scene;
    auto &i=d.it;
    const auto &n=d.node;
    const auto *a=n.arg;
    // Keep only the previous damage information in the retained item.
    HaloItem next;
    memcpy(next.b,i.b,sizeof(i.b));next.hash=i.hash;next.shown=i.shown;
    i=next;
    d.count=0;
    i.x=coordinate(n.x);i.y=coordinate(n.y);
    i.color=n.color==0x1000000 ? accent:n.color;
    if(dim)i.color=halo_dim(i.color,106);
    i.alpha=n.visible?halo_clamp01(n.opacity*.01f):0;
    if(!i.alpha){halo_view_commit(i,v);return;}
    const float maxStroke=dim ? 8.f:64.f;
    switch(n.kind) {
      case Rect:case Bar:{
        i.kind=HI_RRECT;
        i.w=size(a[0]);i.h=size(a[1]);
        if(n.kind==Bar){
          const float ratio=a[3]>0 ? halo_clamp01(a[2]/a[3]):0;
          i.x-=i.w*(1-ratio)*.5f;i.w*=ratio;
        }
        i.r=limit(a[n.kind==Bar?4:2],0,.5f*fminf(i.w,i.h));
        if(!i.w || !i.h)i.alpha=0;
        break;
      }
      case Circle:i.kind=HI_CIRCLE;i.r=limit(a[0],0,466);if(!i.r)i.alpha=0;break;
      case Arc:
        i.kind=HI_ARC;i.r=limit(a[0],0,466);i.w=limit(a[1],0,fminf(2*i.r,maxStroke));
        i.a0=angleRad(a[2]);if(i.a0<0)i.a0+=HALO_PI*2;
        i.a1=i.a0+limit(a[3],0,360)*(HALO_PI/180.f);
        if(i.a1<=i.a0 || !i.w)i.alpha=0;
        break;
      case Line:case Hand:case Ticks:{
        const float width=limit(a[2],0,maxStroke);
        if(!width){i.alpha=0;break;}
        const float x=i.x,y=i.y;
        float x0=5000,x1=-5000,y0=5000,y1=-5000;
        d.from=uint8_t(lineCount);
        auto add=[&](float ax,float ay,float bx,float by){
          x0=fminf(x0,fminf(ax,bx));x1=fmaxf(x1,fmaxf(ax,bx));
          y0=fminf(y0,fminf(ay,by));y1=fmaxf(y1,fmaxf(ay,by));
          lines[lineCount++].set(v,ax,ay,bx,by,width);++d.count;
        };
        if(n.kind==Line)add(x,y,coordinate(a[0]),coordinate(a[1]));
        else {
          const bool ticks=n.kind==Ticks;
          const float start=angleRad(a[ticks?3:1]);
          const float r=limit(a[0],0,466),tail=ticks?r-limit(a[1],0,r):-limit(a[3],0,466);
          const unsigned total=ticks ? n.option:1;
          const float sweep=limit(a[4],0,360);
          const float step=sweep*(HALO_PI/180.f)/float(total>1 && sweep<360?total-1:total);
          for(unsigned j=0;j<total;++j){
            const float dx=sinf(start+j*step),dy=-cosf(start+j*step);
            add(x+tail*dx,y+tail*dy,x+r*dx,y+r*dy);
          }
        }
        i.kind=HI_RRECT;i.x=(x0+x1)*.5f;i.y=(y0+y1)*.5f;
        i.w=x1-x0+width+4;i.h=y1-y0+width+4;
        // A mirrored line can have the same box. Include its geometry.
        uint32_t h=2166136261u;
        auto mix=[&](float f){uint32_t bits;memcpy(&bits,&f,4);h=(h^bits)*16777619u;};
        mix(x);mix(y);for(float value:n.arg)mix(value);
        i.color2=h^d.count;
        break;
      }
      case Text:{
        const float height=limit(a[0],0,dim?82:220),width=limit(a[1],0,466);
        if(!*n.text || !height || !width){i.alpha=0;break;}
        if(n.option>=3) {
          const float units=Draw::units(n.text);
          i.h=fminf(height,width*5/units);
          i.kind=HI_RRECT;i.w=i.h*units*.2f;
          i.x+=(1-int(n.align))*i.w*.5f;
          i.color2=n.option;i.text=n.text;
        }else{
          const auto &font=n.option==2?n48:n.option==1?t_title:t24;
          const auto sc=fminf(height/font.size,width/fmaxf(1,halo_text_width(font,n.text)));
          if(sc<.03f){i.alpha=0;break;}
          text_mid(i,font,n.text,halo_text_mid(font,n.text),i.x,i.y,sc,i.color,i.alpha,nullptr);
          i.align=n.align;
        }
        break;
      }
      case Scene::Image:case Forecast:case Companion:{
        i.kind=HI_IMAGE;i.scale=limit(a[0],0,32);
        if(i.scale<.05f){i.alpha=0;break;}
        if(n.kind==Scene::Image){
          const auto &b=p.images[n.option];
          auto &pic=images[n.option];
          pic.set(b.w,b.h,b.pixels,b.color,p.info.crc);
          i.image=&pic.image;
        }else if(n.kind==Forecast){
          if(!data.value[Weather]){i.alpha=0;break;}
          i.image=skyIcons[unsigned(data.value[Condition])%4];
        }else{
          loadPet();i.image=&companion.image;
          i.scale*=float(Pet::width)/i.image->w;
        }
        i.scale=fminf(i.scale,932.f/max(i.image->w,i.image->h));
        break;
      }
    }
    halo_view_commit(i,v);
  }
  bool layout(const Scene::Program &p,unsigned index,const Mini::State &state,const Scene::Data &data,
              const HaloView &v,uint32_t color,uint32_t version,
              void (*translate)(Scene::Node &)=nullptr) {
    if(index>=p.pageCount)return false;
    const auto &screen=p.pages[index];
    const bool dim=p.face && index;
    bool changed=!ready || page!=index || stamp!=p.info.crc || revision!=version ||
                 accent!=color || memcmp(saved.reg,state.reg,sizeof(state.reg));
    if(!changed)for(unsigned bit=0;bit<Scene::Inputs;bit++)
      if((screen.mask&(1u<<bit)) && previous.value[bit]!=data.value[bit]){changed=true;break;}
    if(!changed && last.x==v.x && last.y==v.y && last.a==v.a && last.s==v.s && last.over==v.over)return true;
    if(changed){
      ready=false;
      Scene::Context ctx{p,data,state,dim};
      Scene::Reader src{screen.start,p.end};
      for(unsigned j=0;j<screen.count;j++){
        art[j].node={};
        if(!ctx.layer(src,art[j].node))return false;
        if(translate && art[j].node.kind==Scene::Text)translate(art[j].node);
      }
      hasPet=false;
      ++evaluations;
      page=index;stamp=p.info.crc;revision=version;accent=color;
      saved=state;previous=data;
      ready=true;
    }
    last=v;lineCount=0;
    for(unsigned j=0;j<screen.count;++j)prepare(art[j],p,data,v,dim);
    for(unsigned j=screen.count;j<count;++j){art[j].it.alpha=0;halo_item_commit(art[j].it);}
    count=screen.count;
    if(background){
      // Only a watch face is first on a black screen. An overlay or an
      // application can have other artwork underneath, so keep its order.
      const HaloItem *stack[HaloBackdrop::limit];
      unsigned prefix=0;
      if(p.face&&!dim&&!v.over){
        while(prefix<count && prefix<HaloBackdrop::limit && art[prefix].node.kind==Scene::Image){
          stack[prefix]=&art[prefix].it;
          ++prefix;
        }
      }
      background->prepare(stack,prefix);
    }
    return true;
  }
  void draw()const{
    if(!ready)return;
    const unsigned start=background?background->count:0;
    if(start)background->draw();
    for(unsigned j=start;j<count;++j)art[j].draw(lines);
  }
};

template<typename T> static bool reserve(T *&target) {
  if(target)return true;
  auto *mem=ps_malloc(sizeof(T));
  if(!mem)return false;
  target=new(mem) T{};
  return true;
}
struct Dial {
  uint8_t bytes[Scene::maxBytes];
  Scene::Program program;
  Surface surface;
  HaloBackdrop background;
  unsigned face=0;
  uint32_t version=0;
  bool valid=false;
  bool layout(const HaloView &v,bool dim){
    const auto revision=Studio::revision();
    if(ui.face!=face || version!=revision) {
      Mini::Info info;
      face=ui.face;version=revision;
      valid=Studio::faceInfo(face,info) && Studio::copyFace(face,info,bytes) &&
            program.load(bytes,info.bytes,info.crc) && program.face;
      surface.ready=false;
      halo_damage_all();
    }
    const unsigned index=dim?1:0;
    if(!valid || program.pageCount<=index)return false;
    const auto data=inputs(program,dim,nullptr,program.pages[index].mask);
    surface.background=&background;
    return surface.layout(program,index,program.initial,data,v,tint(),revision);
  }
};
static Dial *dial;
static bool visible;
static bool layout(const HaloView &v,bool dim=false){
  visible=Mica::HomeOrder::installed(ui.face) && reserve(dial) && dial->layout(v,dim);
  return visible;
}
static void tap(int x,int y){
  if(!visible || !dial || dial->face!=ui.face || dial->version!=Studio::revision())return;
  Scene::Session session;
  const auto &p=dial->program;
  Scene::Route route;
  if(!session.tap(p,inputs(p,false),x,y,millis(),route))return;
  int entry=-1;
  switch(route.effect) {
    case Scene::Assistant:entry=ENTRY_OPENCLAW;break;
    case Scene::Today:entry=ENTRY_TODAY;break;
    case Scene::Alarms:entry=ENTRY_ALARM;break;
    case Scene::Sky:entry=ENTRY_WEATHER;break;
    case Scene::Menu:halo_nav_to_face(false);return;
    case Scene::Home:{
      const int slot=Studio::homeSlot();
      if(slot>=0)entry=FIRST_MINI+slot;
      break;
    }
    case Scene::App:entry=app_target(route.id);break;
    default:return;
  }
  if(entry<0){halo_nav_to_face(false);return;}
  launch_from_face(entry);
}
static void draw(){if(visible)dial->surface.draw();}
} // namespace Design
