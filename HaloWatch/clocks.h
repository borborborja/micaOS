#pragma once
#include "layer.h"
#include "src/watch_audio.h"
#include "reminder_view.h"

static int clockPage;
static Layer clocks, bellLayer;
static std::atomic<bool> ringing, audible;
static void bell_dismiss(bool snooze=false) {
  if (chronoWatch.bell==Mica::Chrono::Timed && !dp_locked && !Mica::locked) {
    if (snooze) {
      if (!Mica::reminders.snooze(ReminderView::active,time(nullptr))) return;
    } else Mica::reminders.erase(ReminderView::active);
  }
  chronoWatch.bell=Mica::Chrono::None;
  ReminderView::active=-1;
  audible=ringing=false;
  halo_damage_all();
}

static int alarm_fill(int16_t *out, int samples) {
  static int phase;
  for (int i=0;i<samples;i++) {
    const int t=phase%7200;
    const float volume=phase<14400 && t<4500 ? fminf(1, fminf(t,4500-t)/300.f) : 0;
    out[i]=int16_t(8700*volume*sinf(t*(phase<7200?.20944f:.26389f)));
    phase=(phase+1)%32000;
  }
  return samples;
}
static void alarm_audio_poll() {
  static bool claimed;
  static uint32_t tried;
  if (ringing && audible && !claimed && millis()-tried>400) {
    claimed=watch_audio_claim(alarm_fill);
    tried=millis();
  } else if (claimed && (!ringing || !audible)) {
    watch_audio_release(alarm_fill);
    claimed=false;
  }
}

static void clocks_tick() {
  const auto now=uptime_ms();
  const time_t stamp=time(nullptr);
  tm t{};
  if (Mica::validTime(stamp)) localtime_r(&stamp,&t);
  chronoWatch.tick(now,ui,Mica::validTime(stamp) ? &t : nullptr);
  if (chronoWatch.bell==Mica::Chrono::None) {
    ReminderView::active=Mica::reminders.take(stamp);
    if (ReminderView::active>=0) {
      ReminderView::reset();
      chronoWatch.bell=Mica::Chrono::Timed;
      chronoWatch.rang=now;
    }
  }
  // A full-screen alert must not obscure a live assistant microphone.
  if (!ringing && chronoWatch.bell!=Mica::Chrono::None && assistantShown) claw_stop();
  ringing=chronoWatch.bell!=Mica::Chrono::None;
  audible=ringing && !rec_capturing(recordings_state()) && (chronoWatch.bell!=Mica::Chrono::Timed || !ui.dnd || Mica::reminders.read(ReminderView::active).alarm());
}
static Mica::LocalClock wall;
static int selectedTime;
static bool wallError;
static uint32_t wallSaved, wallStep;
static void load_wall() {
  wall.load(time(nullptr),ui.zone);
  selectedTime=0;
  wallSaved=wallStep=0;
  wallError=false;
}
static void clocks_enter() {
  clockPage=!halo_clock_valid()?3:chronoWatch.timer || chronoWatch.left ? 1 : 0;
  load_wall();
}
static void edit_wall() {
  const auto &f=halo_finger;
  const auto ms=halo_ms();
  if (f.pressed) wallStep=ms+420;
  if (f.down && !f.owner && !f.dragging && Mica::due(ms,wallStep) && fabsf(f.y-142)<40 &&
      fabsf(fabsf(f.x-CX)-147)<40) {
    wall.adjust(selectedTime,f.x<CX?-1:1);
    wallStep=ms+135;
    wallSaved=0;
    wallError=false;
  }
  if (!f.tap || f.owner) return;
  wallError=false;
  wallSaved=0;
  if (tapped(86,142,76,80)) wall.adjust(selectedTime,-1);
  else if (tapped(380,142,76,80)) wall.adjust(selectedTime,1);
  else if (tapped(CX,142,198,80)) selectedTime=f.x<CX?0:1;
  else if (tapped(CX,221,286,63)) selectedTime=f.x<178?2:f.x<266?3:4;
  else if (tapped(CX,285,258,58)) selectedTime=5;
  else if (tapped(CX,353,209,59)) {
    if (Mica::setLocalClock(wall)) {
      fc_check=true;
      wallSaved=ms+1600;
    } else wallError=true;
  }
}
static void wall_layout(Layer &l) {
  const auto color=tint();
  l.label(t24,tr({"Date and time","Fecha y hora","Data i hora","Data e ora"}),CX,62,TEXT);
  l.button(86,142,65,66,"-",CARD_HI,color);
  l.button(380,142,65,66,"+",CARD_HI,color);
  const int values[]={wall.hour,wall.minute,wall.day,wall.month,wall.year};
  const int x[]={181,285,139,220,309};
  for (int i=0;i<5;i++) {
    const auto y=i<2?142:221;
    char field[12];
    snprintf(field,sizeof(field),"%02d",values[i]);
    if (i==selectedTime) l.pill(x[i],y,i<2?83:i==4?93:64,i<2?73:51,0x243633,1,16);
    if (i<2) l.label(n48,field,x[i],y,i==selectedTime?color:TEXT,1.08f,72);
    else l.label(t24,field,x[i],y,i==selectedTime?color:TEXT,1.12f,85);
  }
  l.label(n48,":",CX,142,DIM);
  for (int x:{179,261}) l.label(t24,"/",x,221,DIM);
  if (selectedTime==5) l.pill(CX,285,230,46,0x243633);
  l.label(t24,Mica::zoneLabels[wall.zone],CX,285,selectedTime==5?color:DIM);
  auto action=wallError?tr({"Check time","Revisa la hora","Revisa l’hora","Verifica l’ora"}):
    wallSaved && !Mica::due(halo_ms(),wallSaved)?tr({"Saved","Guardado","Desat","Salvato"}):
    tr({"Save","Guardar","Desa","Salva"});
  l.button(CX,353,205,56,action,wallError?0xFFABA0:color);
  l.dots(5,3,408,color);
}
static void clocks_update(float) {
  auto &c=chronoWatch;
  int old=clockPage;
  clockPage=swipe_page(&clockPage,clockPage,5);
  if (clockPage==4) {
    if (old!=4) ReminderView::reset();
    ReminderView::update();
    return;
  }
  if (clockPage==3) {
    if (old!=3) load_wall();
    edit_wall();
    return;
  }
  const int change=tapped(95,197,72,86) ? -1 : tapped(371,197,72,86) ? 1 : 0;
  bool action=tapped(CX,334,216,66);
  const auto now=uptime_ms();
  if (clockPage==0) {
    if (change) {
      const bool hours=halo_finger.y<197;
      int h=ui.alarm/60,m=ui.alarm%60;
      if (hours) h=(h+change+24)%24;
      else m=(m+change+60)%60;
      ui.alarm=h*60+m;
    }
    if (action) ui.daily=!ui.daily;
    if (change || action) Mica::change(ui);
  } else if (clockPage==1) {
    if (change && !c.timer) {
      c.minutes=constrain(int(c.minutes)+change,1,180);
      c.left=0;
    }
    if (action) c.countdown(now);
    if (tapped(CX,262,180,51)) c.left=c.timer=0;
  } else {
    if (action) c.toggle(now);
    if (tapped(CX,257,220,68)) c.lapOrReset(now);
  }
}
static void time_counter(char *s,size_t n,int64_t ms,bool fractions=false) {
  const unsigned sec=unsigned(ms>0 ? ms/1000 : 0);
  snprintf(s,n,fractions?"%02u:%02u.%01u":"%02u:%02u",sec/60,sec%60,unsigned(ms%1000)/100);
}
static const char *clock_name(int i) {
  static constexpr LocalText labels[]={{"Alarm","Alarma","Alarma", "Sveglia"},{"Timer","Temporizador","Temporitzador", "Timer"},
                                        {"Stopwatch","Cronómetro","Cronòmetre", "Cronometro"}};
  return tr(labels[i]);
}
static void clocks_layout(const HaloView &v) {
  auto &l=clocks;
  if (!l.begin(v)) return;
  if (clockPage==3) {wall_layout(l);l.finish();return;}
  if (clockPage==4) {ReminderView::layout(l);l.finish();return;}
  auto &c=chronoWatch;
  const auto now=uptime_ms();
  char time[24], aux[28];
  const char *desc="", *action="";
  l.label(t_title,clock_name(clockPage),CX,80,TEXT,1,290);
  if (clockPage==0) {
    snprintf(time,sizeof(time),"%02u:%02u",ui.alarm/60,ui.alarm%60);
    desc=!halo_clock_valid()?tr({"Set time first","Ajusta la hora primero","Ajusta l’hora primer", "Imposta prima l’ora"}):
          ui.daily?tr({"Every day","Cada día","Cada dia", "Ogni giorno"}):tr({"Off","Desactivada","Desactivada", "Disattivata"});
    action=ui.daily?tr({"Disable","Desactivar","Desactiva", "Disattiva"}):tr({"Enable","Activar","Activa", "Attiva"});
    for (int i=0;i<2;++i) {
      float x=i?371:95;
      l.button(x,169,74,46,i?"+ h":"- h",CARD_HI,tint());
      l.button(x,225,74,46,i?"+ m":"- m",CARD_HI,tint());
    }
  } else if (clockPage==1) {
    const int64_t left=c.timer?c.timer-now:c.left?c.left:int64_t(c.minutes)*60000;
    time_counter(time,sizeof(time),left+999);
    if (c.timer || c.left) {
      l.arc(CX,CX,224,6,0,HALO_PI*2,0x29302E);
      l.arc(CX,CX,224,6,0,HALO_PI*2*halo_clamp01(float(left)/(c.minutes*60000)),tint());
    }
    desc=tr({"Reset","Reiniciar","Reinicia", "Azzera"});
    action=c.timer?tr({"Pause","Pausar","Pausa", "Pausa"}):c.left?tr({"Resume","Continuar","Continua", "Riprendi"}):tr({"Start","Iniciar","Inicia", "Avvia"});
    if (!c.timer) {
      l.button(95,197,68,68,"-",CARD_HI,tint());
      l.button(371,197,68,68,"+",CARD_HI,tint());
    }
  } else {
    time_counter(time,sizeof(time),c.elapsed(now),true);
    if (c.split) {
      time_counter(aux,sizeof(aux),c.split,true);
      l.label(t20,aux,CX,129,DIM);
    }
    desc=c.running?tr({"Split","Parcial","Parcial", "Parziale"}):tr({"Reset","Reiniciar","Reinicia", "Azzera"});
    action=c.running?tr({"Stop","Parar","Atura", "Stop"}):tr({"Start","Iniciar","Inicia", "Avvia"});
  }
  l.label(n48,time,CX,194,TEXT,1.35f,clockPage==2?348:196);
  l.label(t24,desc,CX,clockPage?258:270,clockPage?tint():DIM,1,310);
  l.button(CX,334,215,64,action,tint());
  l.dots(5,clockPage,408,tint());
  l.finish();
}
static void clocks_draw() { clocks.draw(); }
static const HaloScreen CLOCKS = {clocks_enter,clocks_update,clocks_layout,clocks_draw,false,HALO_HOME_UP};
static void bell_layout() {
  auto &l=bellLayer;
  if (!l.begin({})) return;
  l.disc(CX,CX,234,0x071816);
  if (chronoWatch.bell==Mica::Chrono::Timed) {
    ReminderView::bell(l);
  } else {
  l.disc(CX,135,49+5*sinf(halo_ms()*.008f),tint());
  l.label(ic24,"\uf0f3",CX,135,0x10201C,1.4f);
  l.label(t_title,clock_name(chronoWatch.bell==Mica::Chrono::Alarm?0:1),CX,227,TEXT);
  l.label(t24,faceTime,CX,275,DIM);
  }
  l.button(CX,357,204,64,tr({"Dismiss","Cerrar","Tanca", "Chiudi"}),tint());
  l.finish();
}
