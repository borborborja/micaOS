#pragma once
namespace HomePages {
static void inbox();
static void badge(Layer &out,char code,float x,float y,float s=1){
  const auto &item=tile(code);
  const uint32_t ink=0x142127,fill=item.color;
  out.disc(x,y,31*s,fill);
  if(*item.glyph){out.label(ic24,item.glyph,x,y,ink,1.21f*s);return;}
  auto bar=[&](float a,float b,float w,float h,uint32_t color){
    out.pill(x+a*s,y+b*s,w*s,h*s,color,1,3*s);
  };
  if(code=='D'){
    bar(0,1,29,25,ink);
    bar(0,4,22,12,fill);
    for(int i:{-1,1})bar(7*i,-12,4,9,ink);
    bar(0,4,9,4,ink);
  }else if(code=='L'){
    for(int i=-2;i<=2;++i)bar(7*i,0,4,32-10*abs(i),ink);
  }else if(code=='R'){
    out.arc(x,y+2*s,13*s,3.8f*s,0,2*HALO_PI,ink);
    bar(0,-2,3.5f,11,ink);bar(4,2,11,3.5f,ink);
    bar(0,-16,11,4,ink);
  }else if(code=='P'){
    out.disc(x-6*s,y+3*s,10*s,ink);out.disc(x+6*s,y+3*s,10*s,ink);
    bar(0,-10,5,12,ink);bar(6,-12,13,5,ink);
    bar(-8,0,4,5,fill);
  }else if(code=='T'){
    TaskApp::check(out,x,y,1.29f*s,ink);
  }else if(code=='H'){
    // Rounded gable and a door cut out in the badge colour.
    for(int i=-10;i<=10;++i){
      const float top=1.38f*abs(i)-14;
      bar(1.48f*i,top*.5f,5,5-top,ink);
    }
    bar(0,6,26,18,ink);bar(0,11,8,13,fill);
  }
}
// No active clients here. Visiting a tile reads local snapshots only.
static void widgetLayout(Layer &l){
  if(Mica::locked || dp_locked)return;
  const auto &item=tile(widget);
  const auto color=item.color;
  l.label(t24,faceTime,CX,47,TEXT,.96f,148);
  badge(l,widget,CX,108);
  if(widget=='T'){TaskApp::widget(l);return;}
  if(widget=='P'){
    char time[16],label[84];Focus::display(time,sizeof(time));
    const auto &timer=Focus::timer;
    snprintf(label,sizeof(label),"%s  ·  %u / %u",tr(Focus::phases[timer.phase]),
      unsigned(timer.round+(timer.phase==Productivity::Timer::Work)),unsigned(timer.every));
    l.label(t24,"Pomodoro",CX,167,color,1.07f,325);
    l.label(n48,time,CX,233,TEXT,1.36f,322);
    l.label(t24,label,CX,298,0xCBD3D6,1,344);
    l.button(154,371,128,59,tr({"Open","Abrir","Obre","Apri"}),Focus::base,TEXT);
    l.button(309,371,157,59,Focus::action(),Focus::ink());
    return;
  }
  l.label(t24,tr(item.title),CX,167,color,1.07f,325);
  char value[64]{},detail[98]{};
  const char *caption=tr({"Open","Abrir","Obre","Apri"});
  const char *headline=value,*sub=detail;
  bool number=false;
  switch(widget){
    case 'D': {
      Mica::Day event;
      const auto now=time(nullptr);
      event.read(now);
      if(event.kind!=Mica::Day::Empty){
        event.when(now,value,sizeof(value));
        strlcpy(detail,event.name(),sizeof(detail));
      }else{
        headline=tr({"All clear","Todo libre","Res pendent","Niente in agenda"});
        sub=dateText;
      }
      break;
    }
    case 'W': {
      const auto forecast=Mica::weather();
      const int i=weather_hour(forecast);
      if(i>=0 && i<4 && forecast.icon[i]<4){
        snprintf(value,sizeof(value),"%d°",forecast.temperature[i]);
        l.image(169,230,*skyIcons[forecast.icon[i]],.98f);
        l.label(n48,value,282,230,TEXT,1.3f,126);
        value[0]=0;
        sub=ui.city[0]?ui.city:tr({"Now","Ahora","Ara","Ora"});
      }else{
        headline=tr({"No forecast","Sin previsión","Sense previsió","Nessun dato"});
        sub=ui.useWeather?tr({"Refresh in Weather","Actualiza en Tiempo","Actualitza a Temps","Aggiorna in Meteo"}):
            tr({"Set your city","Indica tu ciudad","Indica la població","Imposta la città"});
      }
      break;
    }
    case 'A': {
      const auto count=Mica::cardCount(false);
      if(ui.dnd){
        headline=tr({"Do not disturb","No molestar","No molestis","Non disturbare"});
        sub=tr({"Preview hidden","Vista oculta","Previsualització oculta","Anteprima nascosta"});
      }else if(count){
        snprintf(value,sizeof(value),"%u",count);number=true;
        const auto latest=Mica::card(0,false);
        strlcpy(detail,latest.title,sizeof(detail));
      }else headline=tr({"No notifications","Sin notificaciones","Cap notificació","Nessuna notifica"});
      break;
    }
    case 'L': {
      if(recordings_state()==RecordingState::Unavailable){
        headline=tr({"Storage unavailable","Sin espacio disponible","Espai no disponible","Memoria non disponibile"});
      }else{
        snprintf(value,sizeof(value),"%u",recordings_count());number=true;
        snprintf(detail,sizeof(detail),tr({"%u min left","Quedan %u min","Queden %u min","Restano %u min"}),recordings_available(true)/60);
      }
      caption=tr(ENTRIES[ENTRY_RECORDER].title);
      break;
    }
    case 'R': {
      const auto &c=chronoWatch;
      if(c.timer || c.left){
        const auto ms=c.timer?c.timer-uptime_ms():c.left;
        const unsigned secs=ms>0?unsigned((ms+999)/1000):0;
        snprintf(value,sizeof(value),"%02u:%02u",secs/60,secs%60);
        sub=c.timer?tr({"Timer","Temporizador","Temporitzador","Timer"}):tr({"Paused","En pausa","En pausa","In pausa"});
      }else if(ui.daily){
        snprintf(value,sizeof(value),"%02u:%02u",unsigned(ui.alarm/60),unsigned(ui.alarm%60));
        sub=tr({"Daily alarm","Alarma diaria","Alarma diària","Sveglia giornaliera"});
      }else{
        snprintf(value,sizeof(value),"%02u:00",unsigned(c.minutes));
        sub=tr({"Start a timer","Inicia un temporizador","Inicia un temporitzador","Avvia un timer"});
      }
      number=true;
      break;
    }
    case 'B': {
      const auto b=halo_battery();
      if(b.ok && b.present && b.percent>=0){
        snprintf(value,sizeof(value),"%d%%",b.percent);number=true;
      }else headline=tr({"No battery","Sin batería","Sense bateria","Nessuna batteria"});
      sub=b.charging?tr({"Charging","Cargando","Carregant","In carica"}):b.usb?"USB":
          ui.economy?tr({"Battery saver","Ahorro","Estalvi","Risparmio"}):"";
      break;
    }
    case 'V':
      headline="OpenClaw";
      snprintf(detail,sizeof(detail),"%s · %s",Phone::snapshot().mode==Phone::Connected && !Phone::snapshot().local?"Bluetooth":"Wi-Fi",
        ui.textOnly()?tr({"Text","Texto","Text","Testo"}):tr({"Voice","Voz","Veu","Voce"}));
      break;
    case 'H':
      headline="Home Assistant";
      snprintf(detail,sizeof(detail),tr({"%u entities","%u entidades","%u entitats","%u entità"}),Studio::homeCount());
      break;
  }
  if(number)l.label(n48,headline,CX,229,TEXT,1.21f,332);
  else l.label(t_title,headline,CX,229,TEXT,1,366);
  l.lines(sub,285,2,343,0xC5D0D0,t24);
  if(widget=='D'){
    l.button(164,365,148,62,tr(item.title),0x212B30,color);
    l.button(313,365,138,62,tr(CALENDAR_TITLE),color);
  }else l.button(CX,371,245,65,caption,color);
}
static void widgetTap(){
  if(!halo_finger.tap || halo_finger.owner || !halo_nav_on_face() || Mica::locked || dp_locked)return;
  if(tapped(CX,47,190,65)){clockOnly();return;}
  if(!tapped(CX,239,392,328))return;
  switch(widget){
    case 'P':case 'T':{
      if(widget=='P' && tapped(309,371,165,65)){Focus::toggle();break;}
      if(widget=='T' && TaskApp::widgetTap())break;
      const int slot=Studio::findApp(widget=='P'?Mini::focusId:Mini::tasksId);
      if(slot>=0)launch_from_face(FIRST_MINI+slot);
      break;
    }
    case 'D':launch_from_face(tapped(313,365,138,64)?ENTRY_CALENDAR:ENTRY_TODAY);break;
    case 'W':launch_from_face(ENTRY_WEATHER);break;
    case 'A':inbox();break;
    case 'L':launch_from_face(ENTRY_RECORDER);break;
    case 'R':
      launch_from_face(ENTRY_ALARM);
      // clocks_enter prefers the alarm unless a timer is running or paused.
      // The idle widget shows a timer preset when no daily alarm is enabled.
      if(clockPage==0 && !ui.daily)clockPage=1;
      break;
    case 'B':halo_nav_face_open(BATTERY_SCREEN,HALO_FX_FADE,CX,370,240,64);break;
    case 'V':launch_from_face(ENTRY_OPENCLAW);break;
    case 'H':{
      const auto slot=Studio::homeSlot(true);
      if(slot>=0)launch_from_face(FIRST_MINI+slot);
      break;
    }
  }
}
}
