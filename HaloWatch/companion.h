#pragma once
#include "layer.h"
#include "src/phone.h"
#include "src/day.h"

static Layer todayLayer, phoneLayer, prefsLayer;
static int todayPage, optionPage;
static uint32_t visibleCall,visibleSerial,touchedSerial,dayRead;
static unsigned dayEvents;
static Mica::Day dayItem;
static bool todayShown;
#ifdef MICA_WEB
static bool dayRequest;
#endif
static void today_leave() {todayShown=false;dayItem={};}
static void today_enter() {
  todayShown=true;
  todayPage=0;
  dayEvents=UINT32_MAX;visibleSerial=touchedSerial=visibleCall=0;
  if (noticeJump) {
    const auto top=Mica::card(0,false);
    if(top.serial==noticeJump) {
      const unsigned n=Mica::cardCount(true);
      todayPage=1+n;
      if(top.lead)for(unsigned i=0;i<n;++i) {
        const auto event=Mica::card(i,true);
        if(top.utc==event.utc && !strcmp(event.title,top.title)){todayPage=i+1;break;}
      }
    }
  }
  noticeJump=0;
}
static void today_update(float) {
  const int events=int(Mica::cardCount(true)),notes=int(Mica::cardCount(false));
  const int count=1+events+notes;
  if(halo_finger.pressed)touchedSerial=visibleSerial;
  todayPage=swipe_page(&todayPage,min(todayPage,count-1),count);
  if (!todayPage) {
    if(notes && tapped(CX,378,250,59)){todayPage=events+1;return;}
    if(!tapped(CX,277,348,127))return;
    if(dayItem.kind==Mica::Day::Event && dayItem.index<events) {
      auto current=Mica::card(dayItem.index,true);
      if(current.utc==dayItem.start && !strcmp(dayItem.title,current.title))todayPage=1+dayItem.index;
      else dayEvents=UINT32_MAX;
    } else if(dayItem.kind==Mica::Day::Reminder || dayItem.kind==Mica::Day::Alarm){
      clockFromDay=halo_ms()+1900;dayReminder=dayItem.kind==Mica::Day::Reminder;
      shortcut(ENTRY_ALARM);
    } else if(notes)todayPage=events+1;
#ifdef MICA_WEB
    else dayRequest=true;
#else
    else shortcut(ENTRY_PHONE);
#endif
  } else if (tapped(CX,366,244,64)) {
    if(todayPage<=events){
      if(recordings_state()==RecordingState::Idle)rec_kind=1;
      shortcut(ENTRY_RECORDER); // Preparation only. Never start the microphone from a calendar item.
      return;
    }
    const auto item=Mica::card(todayPage-1-events,false);
    if (!visibleSerial || item.serial!=visibleSerial || touchedSerial!=visibleSerial || item.call!=visibleCall)return;
    if(item.android){Panels::openNotice(item.serial,false);return;}
    if (item.call) Phone::decline(item.call);
    else Mica::dismissAlert(item.serial);
    visibleCall=visibleSerial=0;todayPage=0;
  }
}
static void today_layout(const HaloView &v) {
  Layer &l=todayLayer;
  if (!l.begin(v)) return;
  visibleSerial=visibleCall=0;
  const auto events=Mica::cardCount(true), notes=Mica::cardCount(false);
  const auto count=1+events+notes;
  char text[65];
  if (!todayPage || unsigned(todayPage)>=count) {
    auto title=fc_hour<0 ? tr({"Today","Hoy","Avui", "Oggi"}) : fc_hour<12 ?
         tr({"Good morning","Buenos días","Bon dia", "Buongiorno"}) : fc_hour<20 ?
         tr({"Good afternoon","Buenas tardes","Bona tarda", "Buon pomeriggio"}) : tr({"Good evening","Buenas noches","Bona nit", "Buonasera"});
    l.label(t_title,title,CX,71,TEXT,1,307);
    const auto w=Mica::weather();
    const int hour=weather_hour(w);
    if (hour>=0) {
      l.image(169,162,*skyIcons[w.icon[hour]],.95f);
      snprintf(text,sizeof(text),"%d°",w.temperature[hour]);
      l.label(n48,text,282,162,tint());
    } else l.label(n48,faceTime,CX,161,tint(),1.48f);
    const auto now=time(nullptr);
    if(dayEvents!=events || halo_ms()-dayRead>=1000){
      dayRead=halo_ms();dayEvents=events;dayItem.read(now);
    }
    l.pill(CX,277,352,122,0x1C2729,1,39);
    if(dayItem.kind!=Mica::Day::Empty){
      dayItem.when(now,text,sizeof(text));
      l.label(t20,text,CX,254,tint(),1,304);
      l.lines(dayItem.name(),294,1,297,TEXT);
    }else{
      l.label(t24,tr({"No events","Sin citas","Cap cita","Nessun evento"}),CX,254,TEXT);
      l.label(t20,notes?tr({"View notifications","Ver notificaciones","Mostra les notificacions","Vedi notifiche"}):
#ifdef MICA_WEB
              tr({"Add on the web","Añade una cita en la web","Afegeix una cita al web","Aggiungi sul web"}),
#else
              tr({"Sync with Pocket","Sincroniza con Pocket","Sincronitza amb Pocket","Sincronizza Pocket"}),
#endif
              CX,294,tint(),1,300);
    }
    snprintf(text,sizeof(text),tr({"Notifications · %u","Notificaciones · %u","Notificacions · %u","Notifiche · %u"}),notes);
    if(notes)l.pill(CX,378,223,56,CARD_HI);
    l.label(t24,text,CX,378,notes?tint():DIM,1,210);
  } else {
    bool agenda=unsigned(todayPage)<=events;
    const auto c=Mica::card(todayPage-1-(agenda?0:events),agenda);
    l.label(t24,(agenda||c.lead)?tr({"Agenda","Agenda","Agenda", "Agenda"}):tr({"Notifications","Notificaciones","Notificacions", "Notifiche"}),CX,63,tint());
    if (Mica::validTime(c.utc)) {
      time_t t=c.utc;
      tm local{};
      localtime_r(&t,&local);
      if (agenda && c.allDay) {
        char date[12];
        strftime(date,sizeof(date),"%d/%m",&local);
        snprintf(text,sizeof(text),"%s · %s",date,tr({"All day","Todo el día","Tot el dia","Tutto il giorno"}));
      } else if (agenda && c.ends) {
        time_t until=c.ends;
        tm finish{};
        localtime_r(&until,&finish);
        char a[24],b[24];
        strftime(a,sizeof(a),"%d/%m · %H:%M",&local);
        strftime(b,sizeof(b),local.tm_yday==finish.tm_yday && local.tm_year==finish.tm_year?"%H:%M":"%d/%m %H:%M",&finish);
        snprintf(text,sizeof(text),"%s – %s",a,b);
      } else strftime(text,sizeof(text),"%d/%m · %H:%M",&local);
      l.label(t20,text,CX,104,DIM,1,345);
    }
    l.label(t_title,c.title,CX,157,TEXT,1,376);
    l.lines(c.body,209,4,346,0xD4DBDE);
    visibleCall=c.call;visibleSerial=c.serial;
    if(agenda) {
      const auto label=recorder_busy()?tr({"Notes","Notas","Notes","Note"}):
          tr({"Meeting note","Nota de reunión","Nota de reunió","Nota riunione"});
      l.button(CX,366,239,58,label,tint());
    } else if(c.android)l.button(CX,366,218,58,tr({"View notification","Ver notificación","Obre la notificació","Apri notifica"}),tint());
    else l.button(CX,366,218,58,c.call ? (c.action[0] ? c.action : tr({"Decline","Rechazar","Rebutja","Rifiuta"})) :
                   tr({"Dismiss","Quitar","Treu","Rimuovi"}),0x4C2528,0xFFBDB9);
  }
  if (count<=9) l.dots(count,todayPage,421,tint());
  else {
    snprintf(text,sizeof(text),"%d / %u",todayPage+1,count);
    l.label(t20,text,CX,420,DIM);
  }
  l.finish();
}
static void today_draw() { todayLayer.draw(); }
static const HaloScreen TODAY = {today_enter,today_update,today_layout,today_draw,false,HALO_HOME_UP,today_leave};

static uint32_t forgetBefore, approveSession;
static bool repairReview,repairWaiting;
static void phone_enter() { forgetBefore=approveSession=0;repairReview=repairWaiting=false; }
static void phone_update(float) {
  auto s=Phone::snapshot();
  if(dp_locked || Mica::locked || Mica::closing){phone_enter();return;}
  if(repairWaiting){
    if(s.forgetting)return;
    if(s.mode==Phone::Off || s.mode==Phone::Error || s.mode==Phone::Busy){
      repairWaiting=false;
      if(s.mode==Phone::Off && !s.saveFailed)Phone::enable(true);
    }
    return;
  }
  if(repairReview){
    if(s.mode!=Phone::Advertising || tapped(CX,386,173,54))repairReview=false;
    else if(tapped(CX,309,293,62) && !s.transferring && !s.streaming && !Studio::busy()){
      repairReview=false;
      repairWaiting=true;
      Phone::eraseBonds();
    }
    return;
  }
  if(approveSession){
    if(s.mode!=Phone::Connected || approveSession!=s.session || tapped(CX,386,173,54))approveSession=0;
    else if(tapped(CX,309,247,62)){
      Phone::permanent(true,approveSession);
      approveSession=0;
    }
    return;
  }
  if(s.mode==Phone::Connected && tapped(CX,175,326,62)){
    if(s.permanent)Phone::permanent(false,0);
    else approveSession=s.session;
    return;
  }
  if(s.mode==Phone::Advertising && tapped(CX,269,290,51)){
    repairReview=true;forgetBefore=0;return;
  }
  if(s.mode==Phone::Off){
    if(tapped(CX,206,310,66))Phone::enable(true);
    else if(tapped(CX,326,266,55))shortcut(ENTRY_WEB);
  }else if (tapped(CX,341,264,62)) {
    const bool start=s.mode==Phone::Off || s.mode==Phone::Error || s.mode==Phone::Busy;
    if(start)Phone::enable(true);else Phone::standalone();
  }
  if (s.mode==Phone::Connected && tapped(CX,250,316,56)) Phone::allowNotes(!s.access);
  if (tapped(CX,401,212,42)) {
    if (forgetBefore && !Mica::due(halo_ms(),forgetBefore)) {
      Phone::eraseBonds();
      forgetBefore=0;
    } else forgetBefore=halo_ms()+3200;
  }
}
static void phone_layout(const HaloView &v) {
  const auto s=Phone::snapshot();
  auto &l=phoneLayer;
  if (!l.begin(v)) return;
  char pin[12];
  snprintf(pin,sizeof(pin),"%06lu",(unsigned long)s.pin);
  const bool active=s.mode==Phone::Starting || s.mode==Phone::Advertising || s.mode==Phone::Connected;
  if(repairReview || repairWaiting){
    l.label(t_title,tr({"Pair again","Volver a vincular","Torna a vincular","Abbina di nuovo"}),CX,68,TEXT,1,294);
    if(repairWaiting)l.label(t24,tr({"One moment…","Un momento…","Un moment…","Un attimo…"}),CX,221,tint());
    else{
      l.lines(tr({"First forget micaOS on the phone. This unlinks Bluetooth, shared alarms and phone backups. Notes stay on the watch.",
        "Olvida micaOS en el móvil. Se desvinculan Bluetooth, alarmas compartidas y copias al móvil. Conservas las notas.",
        "Oblida micaOS al mòbil. Es desvinculen Bluetooth, alarmes compartides i còpies al mòbil. Conservaràs les notes.",
        "Dissocia micaOS sul telefono. Scollegherai Bluetooth, sveglie condivise e copie sul telefono. Le note rimarranno."}),
        122,6,355,DIM,t20);
      l.button(CX,309,293,61,tr({"Clear and show PIN","Borrar y mostrar PIN","Esborra i mostra el PIN","Cancella e mostra PIN"}),0xFFB4AB);
      l.button(CX,386,173,53,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
    }
    l.finish();return;
  }
  if(approveSession){
    l.label(t_title,tr({"Stay connected","Siempre activo","Sempre actiu","Sempre attivo"}),CX,68,TEXT,1,289);
    l.lines(tr({"This phone can change the display, gestures and volume while locked. Bluetooth uses extra battery.",
        "Este móvil podrá ajustar pantalla, gestos y volumen con el reloj bloqueado. Gasta más batería.",
        "Aquest mòbil podrà ajustar pantalla, gestos i volum amb el rellotge bloquejat. Gasta més bateria.",
        "Questo telefono potrà regolare schermo, gesti e volume anche con blocco. Consuma più batteria."}),
        123,6,350,DIM,t20);
    l.button(CX,309,247,61,tr({"Allow","Autorizar","Autoritza","Autorizza"}),tint());
    l.button(CX,386,173,53,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
    l.finish();
    return;
  }
  l.label(t_title,s.local?"Pocket · Wi-Fi":"Bluetooth",CX,62,TEXT);
  if (s.mode==Phone::Connected) {
    l.label(t20,s.saveFailed?tr({"Could not save","Error al guardar","Error en desar","Errore salvataggio"}):
        tr({"Phone connected","Móvil conectado","Mòbil connectat","Telefono connesso"}),CX,109,s.saveFailed?0xFFABA0:tint());
    l.button(CX,175,328,62,s.permanent?tr({"Always on · Yes","Siempre activo · Sí","Sempre actiu · Sí","Sempre attivo · Sì"}):
        tr({"Always on · No","Siempre activo · No","Sempre actiu · No","Sempre attivo · No"}),
        s.permanent?tint():CARD_HI,s.permanent?0x10201C:TEXT);
    l.button(CX,250,316,55,s.access?tr({"Block note transfer","Bloquear notas","Bloqueja les notes","Blocca le note"}):
        tr({"Allow note transfer","Compartir notas","Comparteix les notes","Condividi le note"}),CARD_HI,tint());
  } else if((s.permanent || s.resuming) && s.mode==Phone::Advertising){
    l.label(t24,s.permanent?tr({"Always on","Siempre activo","Sempre actiu","Sempre attivo"}):
        tr({"Reconnecting","Reconectando","Reconnectant","Riconnessione"}),CX,117,tint());
    l.lines(tr({"Waiting for your paired phone","Esperando al móvil autorizado","Esperant el mòbil autoritzat","In attesa del telefono associato"}),
        166,2,330,TEXT,t24);
  } else if(s.mode==Phone::Advertising){
    l.label(t20,tr({"Enter PIN on phone","Escribe el PIN en el móvil","Escriu el PIN al mòbil","Inserisci il PIN sul telefono"}),CX,114,tint(),1,330);
    l.label(n48,pin,CX,180,TEXT,1.25f);
  } else if(s.mode==Phone::Off){
    l.label(t24,s.saveFailed?tr({"Could not save","Error al guardar","Error en desar","Errore salvataggio"}):"micaOS",CX,129,s.saveFailed?0xFFABA0:tint());
    l.button(CX,206,310,66,tr({"Show Bluetooth PIN","Mostrar PIN Bluetooth","Mostra el PIN Bluetooth","Mostra PIN Bluetooth"}),tint());
    l.label(t20,tr({"Or without a phone","O sin vincular","O sense vincular","O senza abbinare"}),CX,270,DIM);
    l.button(CX,326,266,55,tr({"Wi-Fi · QR code","Wi-Fi · Código QR","Wi-Fi · Codi QR","Wi-Fi · Codice QR"}),CARD_HI,TEXT);
  } else {
    l.label(t24,"micaOS",CX,130,tint());
    const char *msg=s.mode==Phone::Starting?tr({"Starting…","Iniciando…","Iniciant…","Avvio…"}):
      tr({"Close Wi-Fi and retry","Cierra Wi-Fi y reintenta","Tanca el Wi-Fi i torna-hi","Chiudi il Wi-Fi e riprova"});
    l.label(t24,msg,CX,208,TEXT);
    l.label(t20,tr({"Keep your phone nearby","Acerca el móvil","Acosta el mòbil","Avvicina il telefono"}),CX,252,DIM);
  }
  if(s.mode==Phone::Advertising)
    l.button(CX,269,290,51,tr({"Pair again","Volver a vincular","Torna a vincular","Abbina di nuovo"}),CARD_HI,tint());
  if(s.mode!=Phone::Off)l.button(CX,341,254,60,active?tr({"Disconnect","Desconectar","Desconnecta","Disconnetti"}):
     tr({"Connect","Conectar","Connecta","Connetti"}),active?CARD_HI:tint(),active?TEXT:0x10201C);
  l.label(t20,forgetBefore && !Mica::due(halo_ms(),forgetBefore)?tr({"Confirm","Confirmar","Confirma","Conferma"}):
      tr({"Forget devices","Olvidar dispositivos","Oblida dispositius","Dimentica dispositivi"}),CX,401,0xFFABA0,1,243);
  l.finish();
}
static void phone_draw() { phoneLayer.draw(); }
static const HaloScreen MOBILE = {phone_enter,phone_update,phone_layout,phone_draw,false,HALO_HOME_UP};

#include "shortcuts.h"
static constexpr LocalText swipeTitle={"Dial gestures","Gestos de esfera","Gestos de l’esfera","Gesti quadrante"};
static const char *swipeDownLabel(){
  return ui.swipes==Mica::AlertsApps ? tr({"Notifications","Notificaciones","Notificacions","Notifiche"}) :
    tr({"Quick settings","Atajos","Dreceres","Comandi"});
}
static const char *swipeUpLabel(){
  return ui.swipes==Mica::QuickAlerts ? tr({"Notifications","Notificaciones","Notificacions","Notifiche"}) : tr(GALLERY_TITLE);
}
static void swipeLabels(Layer &l,float y,uint32_t color){
  char text[64];
  snprintf(text,sizeof(text),"%s · %s",tr({"Down","Abajo","Avall","Giù"}),swipeDownLabel());
  l.label(t20,text,CX,y-16,color,1,205);
  snprintf(text,sizeof(text),"%s · %s",tr({"Up","Arriba","Amunt","Su"}),swipeUpLabel());
  l.label(t20,text,CX,y+16,color,1,205);
}
static void nextSwipes(int d){
  ui.swipes=(ui.swipes+Mica::SwipeCount+d)%Mica::SwipeCount;
  Mica::change(ui);
}
static constexpr LocalText optLabels[]={
  {"Face","Esfera","Esfera", "Quadrante"}, {"Colour","Color","Color", "Colore"}, {"Volume","Volumen","Volum", "Volume"},
  {"On standby","En reposo","En repòs","A riposo"},{"Standby after","Reposo tras","Repòs al cap de","Riposo dopo"},
  {"Sleep after","Apagar tras","Apaga al cap de", "Spegni dopo"}, {"Do not disturb","No molestar","No molestis", "Non disturbare"},
  {"Battery saver","Ahorro","Estalvi", "Risparmio"}, ButtonSettings::title,
  {"Character","Personaje","Personatge","Personaggio"},swipeTitle
};
static void options_enter() { optionPage=0; }
static void options_update(float) {
  optionPage=swipe_page(&optionPage,optionPage,11);
  if(!optionPage && tapped(CX,340,288,66)){HomePages::fromOptions();return;}
  if (!tapped(CX,234,396,124)) return;
  const int d=halo_finger.x<184?-1:1;
  auto &o=ui;
  switch (optionPage) {
    case 0:HomePages::clockOnly();o.face=Studio::nextFace(o.face,d);break;
    case 1:o.color=(o.color+d+5)%5;break;
    case 2:o.volume=constrain(o.volume+10*d,0,100);break;
    case 3:o.aod=!o.aod;break;
    case 4:o.idle=(o.idle+d+5)%5;break;
    case 5:o.dark=(o.dark+d+5)%5;break;
    case 6:o.dnd=!o.dnd;break;
    case 7:o.economy=!o.economy;break;
    case 8:halo_nav_open(ButtonSettings::screen);return;
    case 9:o.pixel^=1;break;
    case 10:nextSwipes(d);return;
  }
  Mica::change(o);
}
static void options_layout(const HaloView &v) {
  auto &l=prefsLayer;
  if (!l.begin(v)) return;
  static constexpr LocalText colors[]={{"Mint","Menta","Menta", "Menta"},{"Peach","Melocotón","Préssec", "Pesca"},
      {"Sky","Cielo","Cel", "Cielo"},{"Coral","Coral","Corall", "Corallo"},{"Lilac","Lila","Lila", "Lilla"}};
  const auto yes=tr({"On","Sí","Sí", "Sì"}), no=tr({"Off","No","No", "No"});
  char text[25];
  const char *value=text;
  switch (optionPage) {
    case 0:value=HomePages::name(char('0'+ui.face));break;
    case 1:value=tr(colors[ui.color]);break;
    case 2:snprintf(text,sizeof(text),"%d%%",ui.volume);break;
    case 3:value=ui.aod?tr({"Clock","Reloj","Rellotge","Orologio"}):
        tr({"Screen off","Apagada","Apagada","Spento"});break;
    case 4:snprintf(text,sizeof(text),"%u s",Mica::idleTimes[ui.idle]);break;
    case 5:if(!ui.aod)value=tr({"At once","Al instante","A l’instant","Subito"});
           else if (!ui.dark) value=tr({"Never","Nunca","Mai", "Mai"});
           else snprintf(text,sizeof(text),"%u min",Mica::darkTimes[ui.dark]/60);break;
    case 6:value=ui.dnd?yes:no;break;
    case 7:value=ui.economy?yes:no;break;
    case 8:value=tr({"Shortcuts","Atajos","Dreceres","Scorciatoie"});break;
    case 9:value=!ui.pixel?"Halo":Studio::smoothPet()?tr({"Smooth","Suave","Suau","Morbido"}):
      tr({"Pixel","Píxel","Píxel","Pixel"});break;
  }
  l.label(t_title,tr(optLabels[optionPage]),CX,108,TEXT,1,327);
  l.pill(CX,232,400,111,0x202426);
  if(optionPage==8)l.label(t_title,">",384,232,tint());
  else {
    l.button(81,232,71,71,"-",tint());
    l.button(385,232,71,71,"+",tint());
  }
  if(optionPage==10)swipeLabels(l,232,TEXT);
  else l.label(t_title,value,CX,232,TEXT,1,210);
  if(!optionPage)l.button(CX,340,274,62,tr(HomePages::title),CARD_HI,tint());
  else l.label(t20,tr({"Swipe to change setting","Desliza para cambiar el ajuste","Llisca per canviar d’ajust", "Scorri per cambiare opzione"}),CX,346,DIM);
  l.dots(11,optionPage,410,tint());
  l.finish();
}
static void options_draw() { prefsLayer.draw(); }
static const HaloScreen OPTIONS_SCREEN={options_enter,options_update,options_layout,options_draw,false,HALO_HOME_UP};
