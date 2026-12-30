#pragma once
#include "spirit.h"
#include "dust.h"
#include "src/phone.h"
#include "agent_art.h"
static void talk_from_face();
static void voice_shortcut(bool hold);
static int homeMicrophone;
#define FACE_DATE_Y 96
#define FACE_TIME_Y 221
static constexpr LocalText WEEKDAY[] = {
    {"SUN", "DOM", "DG", "DOM"}, {"MON", "LUN", "DL", "LUN"}, {"TUE", "MAR", "DT", "MAR"}, {"WED", "MIÉ", "DC", "MER"},
    {"THU", "JUE", "DJ", "GIO"}, {"FRI", "VIE", "DV", "VEN"}, {"SAT", "SÁB", "DS", "SAB"},
};
static constexpr LocalText MONTH[] = {
    {"JAN", "ENE", "GEN", "GEN"}, {"FEB", "FEB", "FEB", "FEB"}, {"MAR", "MAR", "MAR", "MAR"}, {"APR", "ABR", "ABR", "APR"},
    {"MAY", "MAY", "MAI", "MAG"}, {"JUN", "JUN", "JUN", "GIU"}, {"JUL", "JUL", "JUL", "LUG"}, {"AUG", "AGO", "AGO", "AGO"},
    {"SEP", "SEP", "SET", "SET"}, {"OCT", "OCT", "OCT", "OTT"}, {"NOV", "NOV", "NOV", "NOV"}, {"DEC", "DIC", "DES", "DIC"},
};

struct ClockArt { HaloRoll time, date; };
static ClockArt *clockArt;
static bool fc_check = true, fc_still;
static int fc_min=-1, fc_hour=-1, fc_yday=-1;
static Layer homeLayer;
static char dateText[32], faceTime[12]="--:--";
static int faceSeconds;
static float faceGaze;
static uint32_t lastSavedTraits;
static int faceGesture;
static bool morningWake;
static HaloView extraView;
static int extraFace=-1;
static uint32_t facePulse;
static uint32_t noticeJump, lastNotice, noticeShownAt;
static Mica::Card notice;
static uint16_t dotDigits[5];

#include "design.h"
#include "home_pages.h"
#include "charge.h"

static void face_build() {
  halo_roll_init(clockArt->time,f_time,"0123456789",1,-1);
  halo_roll_init(clockArt->date,f_date,"HOT0123");
  halo_roll_set(clockArt->time,faceTime,false);
  sprite.traits=Mica::traits();
  sprite.traits.seed|=1;
}
static void face_still(bool on) { fc_still=on; fc_check=true; }
static void face_tick(float dt) {
  static WatchLanguage lastLanguage=WatchLanguage::Count;
  static uint32_t checked;
  static bool wasTalking=false;
  const uint32_t ms=halo_ms();
  const bool language=lastLanguage!=watch_language();
  if (ms-checked>=180 || fc_check || language) {
    checked=ms;
    lastLanguage=watch_language();
    if (halo_clock_valid()) {
      time_t now=time(nullptr);
      tm t{};
      localtime_r(&now,&t);
      faceSeconds=t.tm_sec;
      Design::day=t.tm_mday;Design::month=t.tm_mon+1;Design::year=t.tm_year+1900;Design::weekday=t.tm_wday;
      if (t.tm_min!=fc_min || t.tm_hour!=fc_hour || language || fc_check) {
        snprintf(faceTime,sizeof(faceTime),"%02d:%02d",watch_hour(t.tm_hour),t.tm_min);
        halo_roll_set(clockArt->time,faceTime,fc_min>=0 && !fc_still && !language);
        fc_min=t.tm_min; fc_hour=t.tm_hour;
      }
      if (fc_yday!=t.tm_yday || language || fc_check) {
        snprintf(dateText,sizeof(dateText),"%s, %d %s",tr(WEEKDAY[t.tm_wday]),t.tm_mday,tr(MONTH[t.tm_mon]));
        halo_roll_set(clockArt->date,dateText,fc_yday>=0 && !fc_still && !language);
        fc_yday=t.tm_yday;
        sprite.traits.nextDay(t.tm_year*366+t.tm_yday);
      }
    }
    fc_check=false;
  }
  if (morningWake) {
    morningWake=false;
    if (halo_nav_on_face() && !ui.dnd && !Mica::locked && sprite.traits.morning(fc_hour)) {
      Mica::publishTraits(sprite.traits);
      launch_from_face(ENTRY_TODAY);
    }
  }
  const bool talking=Mica::radio==Mica::Radio::Voice;
  if (talking && !wasTalking && sprite.traits.talks<1000) ++sprite.traits.talks;
  wasTalking=talking;
  if (ms-lastSavedTraits>1800000) {
    lastSavedTraits=ms;
    Mica::publishTraits(sprite.traits);
  }
  halo_roll_update(clockArt->time,dt);
  halo_roll_update(clockArt->date,dt);
}
static bool setup_needed() {
  return ui.face==0 && !halo_clock_valid() && !Mica::network().ssid[0] &&
         (Mica::radio==Mica::Radio::Off ||
          (Mica::radio==Mica::Radio::Phone && Phone::snapshot().mode==Phone::Advertising));
}
namespace Panels { static void openNotice(uint32_t serial,bool fromFace); }
static void face_update(float dt) {
  const auto &f=halo_finger;
  static bool stroked;
  if (f.pressed) stroked=false;
  if (setup_needed()) {
    HomePages::pressArmed=false;
    if (tapped(130,294,147,63)) launch_from_face(ENTRY_WEB);
    else if (!Mica::locked && tapped(310,294,200,63)){
      if(Mica::radio==Mica::Radio::Off)Phone::enable(true);
      launch_from_face(ENTRY_PHONE);
    }
    else if (tapped(CX,372,238,65)) launch_from_face(ENTRY_ALARM);
    sprite.tick(halo_ms(),-1,halo_battery().percent,halo_motion_count(),tapped(CX,171,210,164),false);
    return;
  }
  // Hold anywhere on the pill to speak until release. A tap on the icon
  // toggles hands-free recording, a tap on the name opens the chat quietly.
  const bool micVisible=!HomePages::widget && !notice.serial && !Mica::locked &&
      !Mica::HomeOrder::installed(ui.face) && !(ui.face==1 && weather_hour(Mica::weather())>=0);
  if(micVisible &&
     f.down && !f.dragging && !f.owner && fabsf(f.x0-CX)<=118 && fabsf(f.y0-375)<=32 &&
     halo_ms()-f.t0>=(fabsf(f.x0-153)<=38?115u:155u) && halo_finger_claim(&homeMicrophone)){
    HomePages::pressArmed=false;
    talk_from_face();
    return;
  }
  if(HomePages::hold())return;
  if(!notice.serial && HomePages::order.size()>1 && !Design::visible &&
     tapped(CX,434,224,40) && HomePages::open())return;
  if(swipe_page(&faceGesture,0,2,true)){
    HomePages::page(f.x>f.x0?-1:1);
    return;
  }
  if(HomePages::widget){HomePages::widgetTap();return;}
  if(ui.face==0 && !notice.serial && f.tap && !f.owner && AgentArt::choose(Mica::Node::status().profiles))return;
  const bool near=ui.face==0 && fabsf(f.x0-CX)<110 && fabsf(f.y0-235)<84;
  if (near && f.down && halo_ms()-f.t0>=400 && fabsf(f.x-f.x0)<66 && fabsf(f.y-f.y0)<65) {
    if (halo_finger_claim(&HomePages::touch) && !stroked) {
      sprite.tick(halo_ms(),fc_hour,halo_battery().percent,halo_motion_count(),true,false);
      stroked=true;
    }
  }
  bool pat=ui.face==0 && tapped(CX,235,240,172);
  const auto b=halo_battery();
  if(ui.face<4)sprite.tick(halo_ms(),fc_hour,b.percent,halo_motion_count(),pat,Mica::radio==Mica::Radio::Phone);
  faceGaze+=((f.down ? (f.x-CX)/233.f : 0)-faceGaze)*fminf(dt*12,1);
  if (ui.face==0 && stroked && f.down) sprite.react(Mica::Joy,halo_ms(),1000);
  if (!f.tap || f.owner) return;
  if (notice.serial && tapped(CX,361,325,91)) {
    const auto current=Mica::card(0,false);
    if (notice.serial!=current.serial || !Mica::due(f.t0,noticeShownAt+350)) return;
    if (notice.call) {
      if (current.call==notice.call) Phone::decline(current.call);
    } else if(current.android){
      Panels::openNotice(current.serial,true);
    } else {
      noticeJump=notice.serial;
      launch_from_face(ENTRY_TODAY);
    }
    notice={};
    halo_damage_all();
    return;
  }
  if (Mica::HomeOrder::installed(ui.face) && Design::visible){Design::tap(int(f.x),int(f.y));return;}
  if (f.y>327 && f.y<425 && fabsf(f.x-CX)<147) {
    if (ui.face==1 && weather_hour(Mica::weather())>=0) launch_from_face(ENTRY_WEATHER);
    else if(micVisible && tapped(153,375,76,64))voice_shortcut(false);
    else launch_from_face(ENTRY_OPENCLAW);
  } else if (f.y<142) launch_from_face(halo_clock_valid()?ENTRY_TODAY:ENTRY_WEB);
  else if (ui.face!=0) launch_from_face(ENTRY_OPENCLAW);
}

static void matrix_digits() {
  static constexpr uint16_t digits[]={0x7B6F,0x2492,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,0x7BEF,0x7BCF};
  for (int i=0;i<5;i++) dotDigits[i]=i==2 ? 0x0410 :
    faceTime[i]=='-' ? 0x01C0 : digits[faceTime[i]-'0'];
}
static void face_layout(const HaloView &v) {
  auto &l=homeLayer;
  if (!l.begin(v)) return;
  const auto color=tint();
  const auto b=halo_battery();
  Charge::layout(v,b);
  const auto ms=halo_ms();
  const bool valid=fc_hour>=0;
  static int lastFace=-1, lastSecond=-1;
  static uint32_t lastPulse;
  if (lastFace!=ui.face) { halo_damage_all(); lastFace=ui.face; }
  extraFace=ui.face;
  extraView=v;
  if(HomePages::widget && !setup_needed()){
    extraFace=-1;
    Design::visible=false;
    if(v.a>.001f){
      HomePages::widgetLayout(l);
      HomePages::ornaments(l,false);
    }
    l.finish();
    return;
  }
  const bool custom=Design::layout(v);
  const auto profiles=ui.face==0?Mica::Node::status().profiles:Mica::Agents::Profiles{};
  if (ui.face==2 || ui.face==3) {
    facePulse=ms/80;
    if (v.a<1 || v.s!=1 || lastSecond!=faceSeconds || (ui.face==3 && lastPulse!=facePulse && faceSeconds<2)) {
      halo_damage_f(48,77,418,358);
      lastSecond=faceSeconds;
      lastPulse=facePulse;
    }
  }
  if (!custom && b.ok && b.present && b.percent>=0) {
    l.arc(CX,CX,224,6,-.61f,.61f,0x263031);
    l.arc(CX,CX,224,6,-.61f,-.61f+1.22f*b.percent/100.f,b.percent<15 ? 0xFFA8A4 : color);
  }
  if (setup_needed()) {
    l.label(t_title,tr({"Hello!","¡Hola!","Hola!","Ciao!"}),CX,62,TEXT,1,220);
    draw_spirit(l,CX,168,.83f,sprite.mood,color,ms/33*33,0,faceGaze);
    l.button(130,294,147,61,"Wi-Fi · QR",CARD_HI,color);
    l.button(310,294,200,61,"Bluetooth · PIN",color);
    l.button(CX,372,235,58,tr({"Date and time","Fecha y hora","Data i hora","Data e ora"}),CARD_HI,TEXT);
    l.finish();
    return;
  }
  if (custom) {
    // System notices and the Casa hint are drawn above the scene.
  } else if (ui.face>=8) {
    HomePages::builtIn(l,false);
  } else if (ui.face>=4) {
    l.label(t24,dateText,CX,128,DIM);
    l.label(n48,faceTime,CX,215,TEXT,1.67f,348);
  } else if (ui.face==1) {
    if (valid) halo_roll_layout(clockArt->date,CX,FACE_DATE_Y,0xC2C3CB,1,&halo_black,v);
    else l.label(t_title,tr({"Set time","Ajusta la hora","Ajusta l’hora", "Imposta l’ora"}),CX,FACE_DATE_Y,color);
    halo_roll_layout(clockArt->time,CX,FACE_TIME_Y,TEXT,1,&halo_black,v);
  } else {
    const char *top=valid ? dateText : tr({"Tap to set up","Toca para configurar","Toca per configurar", "Tocca per configurare"});
    l.label(t24,top,CX,50,valid ? 0xC9D1D1 : color,.96f,244);
    if (ui.face==0) {
      l.label(n48,faceTime,CX,108,TEXT,1.52f,268);
      AgentArt::paint(l,profiles.current,CX,240,profiles.multiple()?.93f:1.02f,sprite.mood,color,
        ms/(ui.economy?100:33)*(ui.economy?100:33),0,faceGaze);
      if(!notice.serial)AgentArt::shortcuts(l,profiles);
    }
    if (ui.face==2) {
      l.arc(CX,211,118,2,0,HALO_PI*2,0x2A3334);
      for (int i=0;i<60;i++) {
        const float a=i*HALO_PI/30;
        l.disc(CX+sinf(a)*128,211-cosf(a)*128,i%5?1.5f:4,i%5?0x424B4D:color);
      }
      if (!valid) l.label(n48,"--:--",CX,211,TEXT);
      else l.label(t20,ui.name,CX,158,0xB4C0BF,.88f,108);
    }
    if (ui.face==3) {
      matrix_digits();
      minuteDust.update(dotDigits,ms,valid && !ui.economy && !fc_still && faceSeconds<3 && v.a==1 && v.s==1 && !v.x && !v.y);
      if (valid) for(int i=0;i<8;i++) {
        const float a=faceSeconds*HALO_PI/30.f-i*.031f;
        l.disc(CX+sinf(a)*210,CX-cosf(a)*210,4.8f-.42f*i,i==0?TEXT:color,1-.112f*i);
      }
      l.label(t24,ui.name,CX,105,color,.92f,240);
      l.label(t20,ui.dnd?tr({"Quiet","Silencio","Silenci", "Silenzio"}):"micaOS",CX,307,DIM);
    }
  }
  const auto forecast=Mica::weather();
  const int weatherIndex=weather_hour(forecast);
  if (notice.serial && !Mica::locked && !ui.dnd) {
    const auto red=notice.call!=0;
    l.pill(CX,360,318,90,red?0x402328:0x192926,1,37);
    l.label(t24,notice.title,CX,341,TEXT,1,274);
    if (red) l.label(t20,notice.action[0]?notice.action:tr({"Decline call","Rechazar llamada","Rebutja la trucada","Rifiuta chiamata"}),
                     CX,380,0xFFABA0,1,240);
    else if(notice.lead) {
      const time_t start=notice.utc;
      tm local{};localtime_r(&start,&local);
      char label[32];
      snprintf(label,sizeof(label),"Agenda · %02d:%02d",local.tm_hour,local.tm_min);
      l.label(t20,label,CX,380,color,1,252);
    } else l.lines(notice.body,380,1,250,color,t20);
  } else if (ui.face==1 && weatherIndex>=0) {
    char temp[16];
    snprintf(temp,sizeof(temp),"%d°",forecast.temperature[weatherIndex]);
    l.pill(CX,362,202,79,0x252A2A);
    l.image(186,362,*skyIcons[forecast.icon[weatherIndex]],.78f);
    l.label(n48,temp,272,362,TEXT,.95f,97);
  } else if(!custom) {
    const char *cta=tr({"Talk","Hablar","Parla", "Parla"});
    auto micColor=AgentArt::color(profiles.current);
    l.pill(CX,375,236,ui.face==9?54:64,micColor);
    l.disc(153,375,26,0x162E2B);
    l.label(ic24,"\uf130",153,375,micColor);
    l.pill(192,375,2,31,0x193E35,.33f);
    const char *caption = ui.face==0 ? AgentArt::name(profiles) : cta;
    l.label(t24,caption,263,375,0x0C221F,1.07f,123);
  }
  if (Mica::cardCount(false) && !ui.dnd) l.disc(352,101,6,0xFFB36C);
  if(!ui.home.custom() && Studio::homeSlot(true)>=0) {
    // At the right edge, a small stepped roof hints at the pinned card.
    for(int i=-2;i<=2;i++)l.pill(418+4*i,225+4*abs(i),5,5,0xADC8FF,1,0);
    l.pill(418,238,14,9,0xADC8FF,1,0);
    l.pill(418,240,4,5,0,1,0);
  }
  HomePages::ornaments(l,custom);
  l.finish();
}

static void draw_extras(bool ambient=false) {
  const auto &v=extraView;
  if (v.a<.004f) return;
  if (extraFace==2 && fc_hour>=0) {
    auto hand=[&](float a,float length,float width,uint32_t color) {
      const float sx=sinf(a), sy=-cosf(a), x=halo_view_x(v,CX), y=halo_view_y(v,211);
      // Rasterise the hand as a capsule in the current DMA band.
      const float r=width*.5f*v.s, len=length*v.s;
      const float x2=x+sx*len,y2=y+sy*len;
      if (!halo_hits(fminf(x,x2)-r,fminf(y,y2)-r,fmaxf(x,x2)+r,fmaxf(y,y2)+r)) return;
      const int y0=max(hb.y,(int)floorf(fminf(y,y2)-r)),y1=min(hb.y+hb.rows-1,(int)ceilf(fmaxf(y,y2)+r));
      const int x0=max(hb.x0,(int)floorf(fminf(x,x2)-r)),x1=min(hb.x1,(int)ceilf(fmaxf(x,x2)+r));
      const uint16_t c=halo_565(halo_dim(color,int(256*v.a)));
      for (int j=y0;j<=y1;j++) {
        int begin=x1+1,end=x0-1;
        for (int i=x0;i<=x1;i++) {
          const float u=i-x,w=j-y,t=constrain(u*sx+w*sy,0.f,len);
          if ((u-t*sx)*(u-t*sx)+(w-t*sy)*(w-t*sy)<=r*r) { begin=min(begin,i); end=i; }
        }
        if (end>=begin) halo_span(halo_row(j),begin,end,c);
      }
    };
    hand((fc_hour%12+fc_min/60.f)*HALO_PI/6,63,ambient ? 10 : 15,ambient ? 0xABA9A6 : TEXT);
    hand(fc_min*HALO_PI/30,90,ambient ? 6 : 10,ambient ? 0x729688 : tint());
    if (!ambient) hand(faceSeconds*HALO_PI/30,110,3,0xFF896C);
    halo_circle(halo_view_x(v,CX),halo_view_y(v,211),(ambient ? 5 : 8)*v.s,ambient ? 0x729688 : 0xFF896C,v.a);
  } else if (extraFace==3) {
    if (!ambient && minuteDust.draw()) return;
    for (int j=0;j<5;j++) {
      const float y=halo_view_y(v,216+(j-2)*24);
      if (y+25<hb.y || y-25>hb.y+hb.rows) continue;
      for (int i=0;i<5;i++) for (int k=0;k<3;k++) {
        const float x=halo_view_x(v,CX+(i-2)*80+(k-1)*21);
        const auto lit=dotDigits[i] & (1u<<(14-j*3-k));
        if (ambient) {
          if (lit) halo_circle(x,y,6.5f*v.s,i>2?0x729688:0xABA9A6,v.a);
          continue;
        }
        const int phase=(j*31+i*17+k*5)%9;
        const float amp=faceSeconds<2 && lit ? sinf(phase+facePulse*.4f)*.9f : 0;
        halo_circle(x,y,(lit?8.7f+amp:3.4f)*v.s,lit ? (i>2?tint():TEXT) : 0x303636,v.a);
      }
    }
  }
}
static void face_draw() {
  Design::draw();
  homeLayer.draw();
  if (extraFace==1) {
    if (fc_hour>=0) halo_roll_draw(clockArt->date);
    halo_roll_draw(clockArt->time);
  }
  draw_extras();
  Charge::layer.draw();
}
