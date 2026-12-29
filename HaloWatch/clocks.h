#pragma once
#include "layer.h"
#include "src/watch_audio.h"
#include "reminder_view.h"
#include "src/wake.h"

static int clockPage;
static uint32_t clockFromDay;
static bool dayReminder;
static Layer clocks, bellLayer;
static std::atomic<bool> ringing, audible;
static std::atomic<uint8_t> alarmVoice;
static std::atomic<uint32_t> sampleUntil,focusUntil;
static bool tunePage, singleAlarm;
static unsigned singleMinute;
static const char *clockMessage;
static uint32_t clockMessageUntil;
static void tell_clock(const char *msg){
  clockMessage=msg;
  clockMessageUntil=millis()+2600;
}
static void bell_dismiss(bool snooze=false) {
  if(chronoWatch.bell==Mica::Chrono::Handset){
    if(!Mica::Wake::shared.stopMobile(millis())){audible=false;return;}
  } else if(Mica::Wake::shared.firing()) {
    if(!Mica::Wake::shared.dismiss(chronoWatch,ReminderView::active,Mica::reminders,snooze,time(nullptr),millis())) {
      if(snooze)return;
      // A broken flash must not prevent silencing an already audible bell.
      Mica::Wake::shared.silence(chronoWatch,ReminderView::active,millis());
    }
  } else if (chronoWatch.bell==Mica::Chrono::Timed && !dp_locked && !Mica::locked) {
    if (snooze) {
      if (!Mica::reminders.snooze(ReminderView::active,time(nullptr))) return;
    } else Mica::reminders.erase(ReminderView::active);
  }
  chronoWatch.bell=Mica::Chrono::None;
  ReminderView::active=-1;
  audible=ringing=false;
  halo_damage_all();
}

static std::atomic<bool> restartTone;
static int alarm_fill(int16_t *out, int samples) {
  static int phase;
  if(restartTone.exchange(false))phase=0;
  const auto voice=alarmVoice.load();
  for (int i=0;i<samples;i++) {
    // All pitches reference the codec's 24 kHz sample clock. Time-domain
    // attack and release avoid clicks at each note boundary.
    const int step=voice==1?8800:voice==2?4100:7200;
    const int length=voice==1?7800:voice==2?2750:4500;
    const int t=phase%step, index=phase/step;
    const bool note=index<(voice==0?2:3) && t<length && voice<3;
    const float volume=note?fminf(1,fminf(t,length-t)/300.f):0.f;
    float hz=index==0?800:1008;
    if(voice==1)hz=index==0?440:index==1?554:659;
    if(voice==2)hz=index==1?1047:880;
    out[i]=int16_t(8700*volume*sinf(t*hz*(2.f*HALO_PI/WATCH_AUDIO_RATE)));
    phase=(phase+1)%(voice==1?42000:voice==2?20500:32000);
  }
  return samples;
}
static void alarm_audio_poll() {
  static bool claimed;
  static uint32_t tried;
  const uint32_t until=sampleUntil;
  const auto focusEnd=focusUntil.load();
  const bool play=ringing?audible.load():(focusEnd && !Mica::due(millis(),focusEnd)) || (until && !Mica::due(millis(),until) && !Mica::locked);
  if (play && !claimed && millis()-tried>400) {
    restartTone=true;
    claimed=watch_audio_claim(alarm_fill);
    tried=millis();
  } else if (claimed && !play) {
    watch_audio_release(alarm_fill);
    claimed=false;
  }
}

static void clocks_tick() {
  const auto now=uptime_ms();
  const time_t stamp=time(nullptr);
  const auto before=chronoWatch.rang;
  Mica::Wake::shared.tick(chronoWatch,ReminderView::active,ui,Mica::reminders,stamp,now,millis());
  if(before!=chronoWatch.rang && chronoWatch.bell==Mica::Chrono::Timed)ReminderView::reset();
  if(!chronoWatch.bell && ringing)halo_damage_all();
  if(!ringing && chronoWatch.bell!=Mica::Chrono::None) {
    focusUntil=0;sampleUntil=0;restartTone=true;
    if(assistantShown)claw_stop();
  }
  ringing=chronoWatch.bell!=Mica::Chrono::None;
  const bool handset=chronoWatch.bell==Mica::Chrono::Handset;
  if(ringing)alarmVoice=(handset || Mica::Wake::shared.firing())?Mica::Wake::shared.sound():0;
  if(focusUntil && (Mica::due(millis(),focusUntil) || ui.dnd || rec_capturing(recordings_state())))focusUntil=0;
  if(sampleUntil && (Mica::due(millis(),sampleUntil) || rec_capturing(recordings_state())))sampleUntil=0;
  audible=ringing && alarmVoice!=3 && !rec_capturing(recordings_state()) &&
    (!handset || Mica::Wake::shared.mobile().state<Mica::Wake::Handset::Failed) &&
    (chronoWatch.bell!=Mica::Chrono::Timed || !ui.dnd || Mica::reminders.read(ReminderView::active).alarm());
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
  tunePage=singleAlarm=false;clockMessage=nullptr;
  clockPage=!halo_clock_valid()?3:chronoWatch.timer || chronoWatch.left ? 1 : 0;
  if(clockFromDay && !Mica::due(halo_ms(),clockFromDay) && halo_clock_valid()){
    clockPage=dayReminder?4:0;
    if(dayReminder)ReminderView::reset();
  }
  clockFromDay=0;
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
static const char *ring_name(unsigned i) {
  constexpr LocalText labels[]={
    {"Chime","Campana","Campana","Campana"},{"Dawn","Amanecer","Albada","Alba"},
    {"Pulse","Pulso","Pols","Impulso"},{"Screen only","Solo pantalla","Només pantalla","Solo schermo"}
  };
  return tr(labels[i%4]);
}
static void edit_ring() {
  auto &wake=Mica::Wake::shared;
  if(tapped(CX,390,154,56)){tunePage=false;sampleUntil=0;clockMessage=nullptr;return;}
  if(tapped(CX,324,288,50) && wake.shared()){
    if(!wake.revoke())tell_clock(tr({"Could not save","Error de guardado","Error en desar","Errore salvataggio"}));
    return;
  }
  if(tapped(107,258,64,58) || tapped(359,258,64,58)){
    pl_volume_set(pl_vol+(halo_finger.x<CX?-1:1));
  } else if(tapped(87,134,65,58) || tapped(379,134,65,58)){
    if(!wake.tune(uint8_t((wake.sound()+(halo_finger.x<CX?3:1))%4))){
      tell_clock(tr({"Could not save","Error de guardado","Error en desar","Errore salvataggio"}));return;
    }
  } else if(!tapped(CX,196,194,51))return;
  alarmVoice=wake.sound();
  restartTone=true;
  sampleUntil=wake.sound()!=3 && !rec_capturing(recordings_state()) ? millis()+1300:0;
}
static void ring_layout(Layer &l){
  const auto accent=tint();
  auto &wake=Mica::Wake::shared;
  l.label(t24,tr({"Alarm sound","Sonido de alarma","So de l’alarma","Suono sveglia"}),CX,67,TEXT);
  l.button(87,134,64,55,"<",CARD_HI,accent);
  l.button(379,134,64,55,">",CARD_HI,accent);
  l.label(t_title,ring_name(wake.sound()),CX,134,accent,1,215);
  if(wake.sound()!=3){
    l.button(CX,196,190,49,sampleUntil?tr({"Playing","Sonando","Sona","Riproduzione"}):
      tr({"Listen","Escuchar","Escolta","Ascolta"}),CARD_HI,TEXT);
  } else l.label(t20,tr({"No sound","Sin sonido","Sense so","Silenzioso"}),CX,196,DIM);
  char volume[28];snprintf(volume,sizeof(volume),"%s  %d%%",
    tr({"Volume","Volumen","Volum","Volume"}),pl_vol*10);
  l.button(107,258,62,54,"-",CARD_HI,accent);
  l.label(t24,volume,CX,258,pl_vol?TEXT:0xFFABA0,1,178);
  l.button(359,258,62,54,"+",CARD_HI,accent);
  if(clockMessage && !Mica::due(millis(),clockMessageUntil))l.label(t20,clockMessage,CX,324,0xFFABA0,1,280);
  else if(wake.shared())l.button(CX,324,288,49,
       tr({"Unlink alarms","Desvincular alarmas","Desvincula les alarmes","Scollega sveglie"}),CARD_HI,0xFFBD8D);
  else l.label(t20,tr({"Link in Pocket","Vincula en Pocket","Vincula a Pocket","Collega in Pocket"}),CX,325,DIM);
  l.button(CX,390,150,52,tr({"Done","Listo","Fet","Fatto"}),accent);
}
static void clocks_update(float) {
  if(tunePage){edit_ring();return;}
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
    if(tapped(CX,117,220,43)){
      singleAlarm=!singleAlarm;singleMinute=ui.alarm;clockMessage=nullptr;return;
    }
    if(tapped(CX,271,278,50)){
      tunePage=true;clockMessage=nullptr;return;
    }
    if (change) {
      clockMessage=nullptr;
      const bool hours=halo_finger.y<197;
      const int value=singleAlarm?singleMinute:ui.alarm;
      int h=value/60,m=value%60;
      if (hours) h=(h+change+24)%24;
      else m=(m+change+60)%60;
      if(singleAlarm)singleMinute=h*60+m;
      else ui.alarm=h*60+m;
    }
    if(singleAlarm) {
      if(action) {
        const auto stamp=time(nullptr);
        const auto at=Mica::nextAlarm(stamp,singleMinute);
        char name[16];snprintf(name,sizeof(name),"%02u:%02u",singleMinute/60,singleMinute%60);
        bool duplicate=false;
        for(unsigned i=0;i<Mica::Reminders::capacity;++i){
          auto r=Mica::reminders.read(i);
          if(r.alarm() && !r.past() && r.utc==at)duplicate=true;
        }
        if(!at)tell_clock(tr({"Check time","Revisa la hora","Revisa l’hora","Verifica l’ora"}));
        else if(duplicate)tell_clock(tr({"Already set","Ya creada","Ja està creada","Già impostata"}));
        else if(Mica::reminders.at(stamp,at,name,true)){
          clockPage=4;ReminderView::reset();
          for(unsigned i=0;i<Mica::reminders.count();++i)
            if(Mica::reminders.read(Mica::reminders.find(i)).utc==at)ReminderView::selected=int(i);
        } else tell_clock(tr({"Check reminders","Revisa los recordatorios","Revisa els recordatoris","Controlla promemoria"}));
      }
      return;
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
  if(tunePage){ring_layout(l);l.finish();return;}
  if (clockPage==3) {wall_layout(l);l.finish();return;}
  if (clockPage==4) {ReminderView::layout(l);l.finish();return;}
  auto &c=chronoWatch;
  const auto now=uptime_ms();
  char time[24], aux[28];
  const char *desc="", *action="";
  const time_t nextPhone=clockPage?0:Mica::Wake::shared.mobile().when;
  if(nextPhone) {
    tm t{};localtime_r(&nextPhone,&t);
    char next[40];
    snprintf(next,sizeof(next),"Android · %02d/%02d  %02d:%02d",t.tm_mday,t.tm_mon+1,t.tm_hour,t.tm_min);
    l.label(t20,next,CX,60,tint(),1,261);
  } else l.label(t_title,clock_name(clockPage),CX,clockPage?80:60,TEXT,1,290);
  if (clockPage==0) {
    const auto value=singleAlarm?singleMinute:ui.alarm;
    snprintf(time,sizeof(time),"%02u:%02u",value/60,value%60);
    desc=!halo_clock_valid()?tr({"Set time first","Ajusta la hora primero","Ajusta l’hora primer", "Imposta prima l’ora"}):
          ui.daily?tr({"Every day","Cada día","Cada dia", "Ogni giorno"}):tr({"Off","Desactivada","Desactivada", "Disattivata"});
    action=ui.daily?tr({"Disable","Desactivar","Desactiva", "Disattiva"}):tr({"Enable","Activar","Activa", "Attiva"});
    const auto rule=singleAlarm?tr({"Once","Una vez","Un cop","Una volta"}):
      ui.daily?desc:tr({"Daily · off","Diaria · no","Diària · off","Ogni giorno · no"});
    l.button(CX,117,220,41,rule,CARD_HI,singleAlarm||ui.daily?tint():DIM);
    if(singleAlarm)action=tr({"Add","Añadir","Afegeix","Aggiungi"});
    if(clockMessage && !Mica::due(millis(),clockMessageUntil))l.label(t20,clockMessage,CX,265,0xFFABA0,1,287);
    else {
      char tune[66];
      snprintf(tune,sizeof(tune),"%s  ·  %s  >",tr({"Sound","Sonido","So","Suono"}),ring_name(Mica::Wake::shared.sound()));
      l.button(CX,271,272,46,tune,CARD_HI,TEXT);
    }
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
  if(clockPage)l.label(t24,desc,CX,258,tint(),1,310);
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
  if(chronoWatch.bell==Mica::Chrono::Handset) {
    const auto phone=Mica::Wake::shared.mobile();
    const bool waiting=phone.state==Mica::Wake::Handset::Waiting;
    const bool remote=phone.state==Mica::Wake::Handset::Action;
    l.label(ic24,"\uf0f3",CX,77,tint(),1.45f);
    l.label(t_title,"Android",CX,136,TEXT,1,297);
    l.label(n48,faceTime,CX,201,TEXT,1.3f);
    l.lines(remote?tr({"Stop this alarm on both devices","Detén esta alarma en los dos dispositivos",
                      "Atura l’alarma als dos dispositius","Ferma la sveglia su entrambi"}):
            waiting?tr({"Checking…","Comprobando…","Comprovant…","Controllo…"}):
            tr({"Stop it on your phone","Párala en el móvil","Atura-la al mòbil","Fermala sul telefono"}),
            277,2,312,remote||waiting?DIM:0xFFBD8D,t20);
    l.button(CX,357,229,64,remote?tr({"Stop both","Parar ambas","Atura-les","Ferma entrambe"}):
              waiting?"...":tr({"Close","Cerrar","Tanca","Chiudi"}),remote?tint():CARD_HI,remote?0x10201C:TEXT);
    l.finish();return;
  } else if (Mica::Wake::shared.firing()) {
    l.disc(CX,87,38+4*sinf(halo_ms()*.008f),tint());
    l.label(ic24,"\uf0f3",CX,87,0x10201C,1.22f);
    l.label(t24,clock_name(0),CX,159,TEXT);
    l.label(n48,faceTime,CX,214,TEXT,1.2f);
    l.button(CX,284,156,53,"+ 5 min",CARD_HI,tint());
  } else if (chronoWatch.bell==Mica::Chrono::Timed) {
    ReminderView::bell(l);
  } else {
  l.disc(CX,135,49+5*sinf(halo_ms()*.008f),tint());
  l.label(ic24,"\uf0f3",CX,135,0x10201C,1.4f);
  l.label(t_title,clock_name(chronoWatch.bell==Mica::Chrono::Alarm?0:1),CX,227,TEXT);
  l.label(t24,faceTime,CX,275,DIM);
  }
  l.button(CX,357,204,64,Mica::Wake::shared.firing()?tr({"Stop","Parar","Atura","Ferma"}):tr({"Dismiss","Cerrar","Tanca", "Chiudi"}),tint());
  l.finish();
}
