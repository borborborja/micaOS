#pragma once

// The timer advances independently of its screen. Only a change of state
// writes to flash. During light sleep it shares the RTC wake-up deadline.
namespace Focus {
using Productivity::Timer;
static constexpr uint32_t red=0xFFA694,mint=0x9FE5D4,base=0x23282A;
static constexpr LocalText phases[]={
  {"Focus","Concentración","Concentració","Concentrazione"},
  {"Short break","Pausa corta","Pausa curta","Pausa breve"},
  {"Long break","Pausa larga","Pausa llarga","Pausa lunga"},
  {"Rounds","Rondas","Rondes","Sessioni"}
};
static constexpr LocalText options={"Options","Opciones","Opcions","Opzioni"};
static constexpr LocalText timing={"Durations","Duraciones","Durades","Durate"};
static constexpr LocalText skip={"Skip","Saltar","Salta","Salta"};
static constexpr LocalText restart={"Reset cycle","Reiniciar ciclo","Reinicia el cicle","Azzera ciclo"};
static constexpr LocalText cancel={"Cancel","Cancelar","Cancel·la","Annulla"};
static constexpr LocalText back={"Back","Volver","Torna","Indietro"};
static constexpr LocalText save={"Save","Guardar","Desa","Salva"};
static constexpr LocalText failed={"Could not save","Error al guardar","No s’ha pogut desar","Errore salvataggio"};
enum Page {Main,Options,Durations,Skip,Reset};
static Page page=Main;
static Timer timer,draft;
static bool installed,pending;
static uint32_t retry;
static uint32_t ink(){return timer.phase==Timer::Work?red:mint;}
static const char *action(){
  return timer.state==Timer::Running?tr({"Pause","Pausar","Pausa","Pausa"}):
         timer.state==Timer::Paused?tr({"Resume","Reanudar","Reprèn","Riprendi"}):
         tr({"Start","Empezar","Comença","Inizia"});
}
static void display(char *out,size_t bytes){
  const auto left=(timer.left(uptime_ms())+999)/1000;
  snprintf(out,bytes,"%02u:%02u",unsigned(left/60),unsigned(left%60));
}
static uint32_t wakeIn(uint32_t limit){
  if(!installed || timer.state!=Timer::Running)return limit;
  return min(limit,max(uint32_t(1),timer.left(uptime_ms())));
}
static bool store(const Timer &next){
  if(!Studio::writeTimer(next,uptime_ms(),time(nullptr))){
    key_message(tr(failed));return false;
  }
  timer=next;pending=false;
  halo_damage_all();return true;
}
static void tick(){
  static uint32_t version=~0u;
  if(version!=Studio::revision()){
    version=Studio::revision();
    installed=Studio::findApp(Mini::focusId)>=0;
    if(!installed){pending=false;timer={};}
    else if(!pending)installed=Studio::readTimer(timer,uptime_ms(),time(nullptr));
  }
  if(!installed)return;
  if(pending){
    if(Mica::due(millis(),retry)){
      pending=!Studio::writeTimer(timer,uptime_ms(),time(nullptr));retry=millis()+30000;
    }
    return;
  }
  if(timer.state!=Timer::Running || timer.left(uptime_ms()))return;
  const auto now=time(nullptr);
  if(!timer.tick(uptime_ms(),Productivity::dayAt(now)))return;
  pending=!Studio::writeTimer(timer,uptime_ms(),now);retry=millis()+1600;
  page=Main;
  halo_damage_all();
  if(ringing || rec_capturing(recordings_state()) || claw_active())return;
  if(!ui.dnd){
    if(pw_mode!=PW_ACTIVE)pw_wake(HALO_WAKE_TIMER);
    pw_active_us=esp_timer_get_time();
    if(timer.sound){alarmVoice=1;restartTone=true;focusUntil=millis()+1250;}
  }
  if(!dp_locked && pw_mode==PW_ACTIVE){
    key_message(tr(timer.phase==Timer::Work?LocalText{"Break over","Fin de la pausa","Fi de la pausa","Pausa finita"}:
      LocalText{"Session complete","Sesión completada","Sessió feta","Sessione finita"}));
    quietUntil=halo_ms()+3200;
  }
}
static void toggle(){
  auto next=timer;
  if(next.toggle(uptime_ms()))store(next);
}
static void enter(){page=Main;tick();}
static int y(unsigned i){return 111+int(i)*63;}
static void update(){
  if(!halo_finger.tap || halo_finger.owner || !installed)return;
  auto next=timer;
  if(page==Main){
    if(tapped(CX,286,236,66))toggle();
    else if(tapped(155,359,147,61))page=Options;
    else if(tapped(311,359,147,61))page=Skip;
  }else if(page==Options){
    if(tapped(CX,129,302,61)){
      if(next.state==Timer::Ready){draft=timer;page=Durations;}
      else key_message(tr({"Finish or reset first","Termina o reinicia","Acaba o reinicia el cicle","Termina o azzera"}));
    }else if(tapped(CX,200,302,61)){
      next.sound=!next.sound;
      if(store(next) && next.sound && !ui.dnd && !ringing && !rec_capturing(recordings_state())){
        alarmVoice=1;restartTone=true;sampleUntil=millis()+1250;
      }
    }else if(tapped(CX,271,302,61))page=Reset;
    else if(tapped(CX,357,211,61))page=Main;
  }else if(page==Durations){
    for(unsigned i=0;i<4;i++){
      const int d=tapped(94,y(i),69,60)?-1:tapped(372,y(i),69,60)?1:0;
      if(!d)continue;
      auto &v=i==3?draft.every:draft.minutes[i];
      v=uint8_t(Mica::LocalClock::cycle(v,d,i==3?12:i?60:90,1));
    }
    if(tapped(155,377,144,61))page=Options;
    else if(tapped(311,377,144,61)){
      if(draft.every!=timer.every)draft.restart();
      else draft.reset(timer.phase);
      if(store(draft))page=Main;
    }
  }else{
    if(tapped(155,324,148,65))page=Main;
    else if(tapped(311,324,148,65)){
      if(page==Reset)next.restart();
      else next.advance(false,0);
      if(store(next))page=Main;
    }
  }
  halo_damage_all();
}
static void tomato(Layer &out,float x,float y,float s){
  // Tiny pixel fruit, with a leaf and a glint. The controls remain smooth.
  const uint8_t shape[]={0x08,0x5a,0x3c,0x7e,0xff,0xff,0x7e,0x3c};
  for(unsigned j=0;j<8;++j){
    for(unsigned i=0;i<8;){
      const auto from=i;
      while(i<8 && (shape[j]&(128u>>i)))++i;
      if(i==from){++i;continue;}
      out.pill(x+((from+i)*.5f-4)*s,y+(j-3.5f)*s,(i-from)*s,s,j<3?mint:red,1,0);
    }
  }
  out.pill(x-1.5f*s,y+.5f*s,s,s,0xFFF4E7,1,0);
}
static void layout(Layer &l,Studio::Screen &current){
  char line[92];
  strcpy(current.title,"Pomodoro");display(current.value,sizeof(current.value));
  const auto color=ink();
  if(page==Main){
    constexpr float full=2*HALO_PI;
    const auto left=(timer.left(uptime_ms())+999)/1000;
    const float ratio=(left*1000.f)/timer.duration();
    const float start=-HALO_PI*.5f;
    l.arc(CX,CX,223,8,start,start+full,0x2D3234);
    l.arc(CX,CX,223,8,start,start+full*ratio,color,timer.state==Timer::Paused?.48f:1.f);
    tomato(l,CX,55,5);
    l.label(t24,tr(phases[timer.phase]),CX,103,color,1.07f,303);
    l.label(n48,current.value,CX,170,TEXT,1.57f,320);
    const auto round=timer.phase==Timer::Work?timer.round+1:timer.round;
    snprintf(line,sizeof(line),"%s %u / %u  ·  %s %u",tr({"Round","Ronda","Ronda","Sessione"}),
        unsigned(round),unsigned(timer.every),tr({"Today","Hoy","Avui","Oggi"}),
        timer.count(Productivity::dayAt(time(nullptr))));
    l.label(t20,pending?tr(failed):line,CX,224,pending?red:0xCBD3D6,1,348);
    l.button(CX,286,238,64,action(),color);
    l.button(155,359,143,57,tr(options),base,TEXT);
    l.button(311,359,143,57,tr(skip),base,TEXT);
    const int dx=timer.every>8?15:19;
    for(int i=0;i<timer.every;++i)
      l.pill(CX+dx*(i-.5f*(timer.every-1)),408,dx-5,7,i<timer.round?color:0x465152);
  }else if(page==Options){
    l.label(t24,"Pomodoro",CX,59,red);
    l.button(CX,129,302,59,tr(timing),base,timer.state==Timer::Ready?TEXT:DIM);
    l.button(CX,200,302,59,timer.sound?tr({"Sound on","Con sonido","Amb so","Con suono"}):
       tr({"Silent","En silencio","En silenci","Silenzioso"}),base,timer.sound?mint:DIM);
    l.button(CX,271,302,59,tr(restart),base,red);
    l.button(CX,357,211,59,tr(back),CARD_HI,TEXT);
  }else if(page==Durations){
    l.label(t24,tr(timing),CX,51,red);
    for(unsigned i=0;i<4;++i){
      const int cy=y(i);
      snprintf(line,sizeof(line),i==3?"%u":"%u min",unsigned(i==3?draft.every:draft.minutes[i]));
      l.label(t20,tr(phases[i]),CX,cy-13,DIM,1,195);
      l.label(t24,line,CX,cy+12,TEXT);
      for(int d:{-1,1})l.button(CX+d*139,cy,62,54,d<0?"−":"+",base,red);
    }
    l.button(155,377,140,57,tr(cancel),base,TEXT);
    l.button(311,377,140,57,tr(save),red);
  }else{
    tomato(l,CX,95,8);
    l.label(t_title,page==Reset?tr(restart):tr({"Skip phase?","¿Saltar fase?","Saltes la fase?","Salta la fase?"}),CX,170,red,1,358);
    l.lines(page==Reset?tr({"Today's count stays.","Se conserva el total de hoy.","Es conserva el total d’avui.","Il totale di oggi resta."}):
      tr({"This phase will not count.","Esta fase no se contará.","Aquesta fase no comptarà.","Questa fase non conterà."}),224,2,321,TEXT);
    l.button(155,324,146,62,tr(cancel),base,TEXT);
    l.button(311,324,146,62,page==Reset?tr({"Reset","Reiniciar","Reinicia","Azzera"}):tr(skip),red);
  }
}
}
