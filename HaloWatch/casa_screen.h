#pragma once
#include "wifi_request.h"
#include "src/casa_link.h"

namespace House {
using Casa::Issue;
using Casa::Stage;
struct State {
  Casa::View view;
  Casa::Report report;
  WifiRequest wifi;
  Casa::Video::Feed *video=nullptr;
  HaloImage picture{};
  bool zoom=false,still=false;
  int page=0;
  bool confirming=false,want=false,storageError=false;
  uint32_t first=0;
};
static State *live;
static unsigned slot;
static constexpr uint32_t sky=0xADC8FF,good=0x8BEBCC,bad=0xFFB39E;
static constexpr uint8_t house[8]={0x18,0x3c,0x7e,0xff,0x66,0x66,0x6e,0x7e};
static constexpr uint8_t camera[8]={0x00,0x7c,0x86,0x85,0x85,0x86,0x7c,0x00};
static constexpr uint8_t bulb[8]={0x3c,0x42,0x81,0xa5,0x52,0x24,0x3c,0x18};
static constexpr uint8_t warm[8]={0x30,0x4a,0x48,0x6a,0x68,0x94,0xb4,0x78};
static constexpr uint8_t fan[8]={0x38,0x70,0x71,0xdb,0xdb,0x8e,0x0e,0x1c};
static constexpr uint8_t power[8]={0x18,0x5a,0x99,0x99,0x81,0x42,0x3c,0x00};
static const char *why(Issue issue) {
  switch(issue) {
    case Issue::Wifi:return tr({"Check Wi-Fi","Revisa el Wi-Fi","Revisa el Wi-Fi","Controlla il Wi-Fi"});
    case Issue::Clock:return tr({"Set date and time","Ajusta fecha y hora","Ajusta data i hora","Imposta data e ora"});
    case Issue::Network:return tr({"Different network","Red distinta","Xarxa diferent","Rete diversa"});
    case Issue::Certificate:return tr({"Check certificate","Revisa el certificado","Revisa el certificat","Controlla il certificato"});
    case Issue::Connect:return tr({"Check the server","Comprueba el servidor","Revisa el servidor","Controlla il server"});
    case Issue::Access:return tr({"Key or permissions","Clave o permisos","Clau o permisos","Chiave o permessi"});
    case Issue::Missing:return tr({"Unknown entity","Entidad no encontrada","No trobo l’entitat","Entità non trovata"});
    case Issue::Unavailable:return tr({"Unavailable","No disponible","No disponible","Non disponibile"});
    case Issue::Redirect:return tr({"Use the direct URL","Usa la URL directa","Usa l’URL directe","Usa l’URL diretto"});
    case Issue::Limit:return tr({"Limit reached","Límite alcanzado","Límit assolit","Limite raggiunto"});
    case Issue::Format:return tr({"Invalid response","Respuesta no válida","Resposta no vàlida","Risposta non valida"});
    case Issue::NoPicture:return tr({"No picture","Sin imagen","Sense imatge","Nessuna immagine"});
    case Issue::BadVideo:return tr({"Check JPEG format","Revisa el formato JPEG","Revisa el format JPEG","Verifica il formato JPEG"});
    case Issue::Server:return tr({"Server error","Error del servidor","Error del servidor","Errore del server"});
    case Issue::Memory:return tr({"Out of memory","Falta memoria","Falta memòria","Memoria esaurita"});
    case Issue::Stale:return tr({"Already changed","Ya ha cambiado","Ja ha canviat","Già cambiato"});
    case Issue::Unconfirmed:return tr({"Check the result","Comprueba el resultado","Comprova el resultat","Verifica il risultato"});
    case Issue::Cancelled:return tr({"Cancelled","Cancelado","Cancel·lat","Annullato"});
    default:return "";
  }
}
static const char *action(bool on) {
  return on?tr({"Turn on","Encender","Encén","Accendi"}):tr({"Turn off","Apagar","Apaga","Spegni"});
}
static void stopVideo() {
  if(!live || !live->video)return;
  auto &s=*live;
  s.video->abort=true;
  Casa::cancel();
  s.picture=HaloImage{};
  s.zoom=s.still=false;
  s.video->drop();s.video=nullptr;
  s.report.stage=Stage::Done;
  if(s.report.issue!=Issue::Ok)s.report.changed=int8_t(s.page);
  halo_damage_all();
}
static void leave() {
  if(!live)return;
  live->wifi.cancel();
  stopVideo();
  Casa::cancel();
  Studio::close();
  live->~State();
  free(live);live=nullptr;
}
static void enter() {
  leave();
  auto *memory=ps_malloc(sizeof(State));
  if(!memory)return;
  live=new(memory) State{};
  if(!Studio::openHome(slot,live->view)) {
    live->~State();free(live);live=nullptr;
  }
  halo_damage_all();
}
static void update(float) {
  if(!live){if(tapped(CX,339,224,64))halo_nav_back();return;}
  auto &s=*live;
  auto &r=s.report;
  const auto count=s.view.count;
  if(Mica::locked || Mica::closing){leave();return;}
  const bool viewing=count && s.view.tiles[s.page].camera();
  if(s.wifi.active()) {
    if(s.wifi.update(true,viewing)) {
      if(viewing)s.video=Casa::Video::Feed::make(unsigned(s.page));
      if((!viewing || s.video) && Casa::start(s.video))Casa::snapshot(r);
      else {
        stopVideo();
        r=Casa::emptyReport;r.issue=Issue::Memory;r.stage=Stage::Done;
      }
      s.wifi.cancel();
    }
    return;
  }
  if(r.stage!=Stage::Off && r.stage!=Stage::Done)Casa::snapshot(r);
  const auto &f=halo_finger;
  if(f.drag_start && f.horiz && !f.owner)halo_finger_claim(&s);
  if(f.released && f.owner==&s && fabsf(f.x-f.x0)>38) {
    if(s.video){stopVideo();return;}
    if(s.confirming){s.confirming=false;return;}
    if(f.x>f.x0){halo_nav_back();return;}
    if(count)s.page=(s.page+1)%count;
    return;
  }
  if(!count){if(tapped(CX,339,224,64))halo_nav_back();return;}
  if(s.video) {
    if(s.video->ended() || r.stage==Stage::Off || r.stage==Stage::Done || tapped(CX,408,188,61))stopVideo();
    else if(s.picture.stamp && tapped(CX,222,412,257)){s.zoom=!s.zoom;halo_damage_all();}
    return;
  }
  const bool actionable=Casa::changeable(s.view,r,s.page);
  if(s.confirming) {
    if(!actionable || tapped(146,337,161,65) || millis()-s.first>=12000){s.confirming=false;return;}
    if(tapped(320,337,161,65) && Mica::due(halo_finger.t0,s.first+400)) {
      if(Casa::change(s.page,s.want))Casa::snapshot(r);
      else {r.stage=Stage::Done;r.issue=Issue::Stale;}
      s.confirming=false;
    }
    return;
  }
  if(count>1) {
    if(tapped(52,193,78,100))s.page=(s.page+count-1)%count;
    if(tapped(414,193,78,100))s.page=(s.page+1)%count;
  }
  if(tapped(CX,404,217,46)) {
    s.storageError=!Studio::pinHome(!s.view.pinned);
    if(!s.storageError)s.view.pinned=!s.view.pinned;
    return;
  }
  if(!tapped(CX,339,248,60))return;
  if(viewing) {
    // Switching from sensor reads deliberately terminates that session.
    // Wi-Fi consent is specific to the camera the user has just selected.
    if(Casa::running()){Casa::cancel();r.stage=Stage::Done;}
    s.wifi.review();
  } else if(actionable) {
    s.want=!r.values[s.page].power;
    s.confirming=true;s.first=millis();
  } else if(Casa::running()) {
    Casa::cancel();r.stage=Stage::Done;
  } else s.wifi.review();
}
static void confirmation(Layer &l,const State &s) {
  const auto &tile=s.view.tiles[s.page];
  l.label(t20,"Home Assistant",CX,47,sky,1,206);
  l.label(t_title,tile.label,CX,105,TEXT,1.15f,310);
  l.fullText(tile.entity,201,sky);
  l.label(t20,tr({"Confirm on watch","Confirma en el reloj","Confirma al rellotge","Conferma qui"}),CX,270,DIM);
  l.button(146,337,159,62,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
  l.button(320,337,159,62,action(s.want),millis()-s.first<400?CARD_HI:good);
}
static void card(Layer &l,const State &s) {
  const auto &v=s.view;
  const auto &r=s.report;
  const auto &tile=v.tiles[s.page];
  const auto &reading=r.values[s.page];
  const bool viewing=tile.camera();
  const bool first=r.stage==Stage::Off || viewing;
  const bool ready=r.stage==Stage::Ready;
  const bool waiting=!first && !ready && r.stage!=Stage::Done;
  const bool available=reading.issue==Issue::Ok && reading.at;
  const bool change=Casa::changeable(v,r,s.page);
  const bool failed=r.issue!=Issue::Ok && (r.changed<0 || r.changed==s.page);
  const auto accent=available && reading.power==1 ? good:sky;
  char value[62]{},desc[96]{};
  const auto pos=unsigned(s.page);
  if(available) {
    if(reading.power>=0) {
      const bool binary=!strncmp(tile.entity,"binary_sensor.",14);
      strcpy(value,binary?(reading.power?tr({"Active","Activo","Actiu","Attivo"}):tr({"Inactive","Inactivo","Inactiu","Inattivo"})):
          (reading.power?tr({"On","Encendido","Encès","Acceso"}):tr({"Off","Apagado","Apagat","Spento"})));
    }
    else snprintf(value,sizeof(value),"%s%s%s",reading.text,reading.unit[0]?" ":"",reading.unit);
    if(watch_language()!=WatchLanguage::English && reading.unit[0]) {
      auto *point=strchr(value,'.');
      if(point && point!=value && point[-1]>='0' && point[-1]<='9' && point[1]>='0' && point[1]<='9')*point=',';
    }
  } else strcpy(value,first?tile.label:waiting?"…":"—");
  if(s.storageError)strcpy(desc,tr({"Failed to save","Error al guardar","No s’ha desat","Salvataggio fallito"}));
  else if(r.stage==Stage::Joining)strcpy(desc,tr({"Connecting…","Conectando…","Connectant…","Connessione…"}));
  else if(r.stage==Stage::Loading)snprintf(desc,sizeof(desc),"Home Assistant · %u / %u",unsigned(r.done),unsigned(v.count));
  else if(r.stage==Stage::Acting)strcpy(desc,tr({"Checking…","Comprobando…","Comprovant…","Verifica…"}));
  else if(failed)strcpy(desc,why(r.issue));
  else if(viewing)strcpy(desc,tile.still?
       tr({"Snapshots · 3 s","Capturas · 3 s","Captures · 3 s","Foto · 3 s"}):
       tr({"MJPEG · No audio","MJPEG · Sin audio","MJPEG · Sense àudio","MJPEG · Senza audio"}));
  else if(first)strcpy(desc,tile.control?tr({"Control allowed","Control permitido","Control permès","Controllo attivo"}):
                tr({"Read only","Solo lectura","Només lectura","Sola lettura"}));
  else if(!available)strcpy(desc,why(reading.issue));
  else {
    const auto age=unsigned((millis()-reading.at)/1000);
    const char *state=ready?"Wi-Fi":tr({"Saved reading","Último dato","Última lectura","Ultimo dato"});
    if(r.changed==s.page && ready && age<3)state=tr({"Confirmed","Confirmado","Confirmat","Confermato"});
    snprintf(desc,sizeof(desc),"%s · %u %s",state,age>=60?age/60:age,age>=60?"min":"s");
  }
  constexpr uint32_t panel=0x141E2E;
  l.label(t20,"Casa",CX,39,sky,1.08f,175);
  if(Casa::running())l.disc(CX-39,39,4,good);
  l.pill(CX,174,276,215,panel,1,39);
  const auto &image=viewing?camera:first?house:!strncmp(tile.entity,"light.",6)?bulb:
      !strncmp(tile.entity,"sensor.",7)?warm:!strncmp(tile.entity,"fan.",4)?fan:power;
  Workshop::icon(l,image,111,6.6f,accent);
  l.label(t24,viewing?tr({"Camera","Cámara","Càmera","Videocamera"}):first?"Home Assistant":tile.label,CX,161,0xC5D6EB,1,247);
  l.label(t_title,value,CX,210,available?TEXT:sky,1.42f,244);
  l.dots(v.count,pos,256,accent);
  if(v.count>1)for(int side:{-1,1}) {
    const float x=CX+181*side;
    l.disc(x,193,25,0x1B2636);
    for(int i=-2;i<=2;i++)l.pill(x+side*(4-abs(i)*4),193+i*4,5,5,sky,1,0);
  }
  l.label(t20,desc,CX,299,failed || s.storageError || (!first && !available && !waiting)?bad:DIM,1,369);
  const char *caption=viewing?tr({"View","Ver","Mira","Guarda"}):change?action(!reading.power):
    Casa::running()?(waiting?tr({"Cancel","Cancelar","Cancel·la","Annulla"}):
                               tr({"Turn Wi-Fi off","Apagar Wi-Fi","Apaga el Wi-Fi","Spegni Wi-Fi"})):
    first?tr({"Connect","Conectar","Connecta","Connetti"}):
          tr({"Refresh","Actualizar","Actualitza","Aggiorna"});
  l.button(CX,343,248,56,caption,(viewing || change)?good:Casa::running()?CARD_HI:sky,!viewing && !change && Casa::running()?TEXT:0x10201C);
  l.label(t20,v.pinned?tr({"Unpin from home","Quitar de inicio","Treu de l’inici","Rimuovi da Home"}):
                       tr({"+ Add to home","+ Añadir a inicio","+ Afegeix a l’inici","+ Aggiungi a Home"}),CX,405,sky,1,216);
}
static void player(Layer &l,State &s) {
  auto &video=*s.video;
  const auto *frame=video.pull();
  const auto now=millis();
  const char *state=tr({"Connecting…","Conectando…","Connectant…","Connessione…"});
  uint32_t color=sky;
  if(frame) {
    const auto w=float(frame->width),h=float(frame->height);
    s.picture=HaloImage{int16_t(w),int16_t(h),frame->pixels,nullptr,nullptr,nullptr,frame->stamp};
    s.still=frame->still;
    // Keep the entire picture inside the round panel. A tap fills the dial
    // with an aspect-preserving centre crop instead.
    const float fit=fminf(431.f/sqrtf(w*w+h*h),256.f/h);
    l.image(CX,s.zoom?233:218,s.picture,s.zoom?fmaxf(466.f/w,466.f/h):fit);
    const bool late=now-frame->received>(frame->still?5500u:3000u);
    const bool switching=video.fallback && !frame->still;
    state=switching?tr({"Trying JPEG","Probando JPEG","Provant JPEG","Provo JPEG"}):
      late?tr({"Waiting…","Esperando…","Esperant…","In attesa…"}):
      frame->still?tr({"Snapshots","Capturas","Captures","Foto"}):"MJPEG";
    color=late?bad:(frame->still || switching)?sky:good;
  } else {
    Workshop::icon(l,camera,182,11,sky);
    if(video.fallback)state=tr({"Trying JPEG","Probando JPEG","Provant JPEG","Provo JPEG"});
    l.label(t24,"Home Assistant",CX,264,TEXT);
  }
  const auto &tile=s.view.tiles[s.page];
  if(s.zoom) {
    l.pill(CX,49,216,39,0x071215,.86f);
    l.pill(CX,365,254,36,0x071215,.86f);
  }
  l.label(t24,tile.label,CX,49,TEXT,1,190);
  char detail[72];
  const auto elapsed=uint32_t(now-video.started);
  const auto left=elapsed>=Casa::Video::duration?0u:unsigned((Casa::Video::duration-elapsed+999)/1000);
  snprintf(detail,sizeof(detail),"%s · %u s",state,left);
  l.label(t20,detail,CX,365,color,1,230);
  l.button(CX,409,168,49,tr({"Stop","Parar","Atura","Ferma"}),bad);
}
static void layout(const HaloView &v) {
  auto &l=Workshop::app;
  if(!l.begin(v))return;
  if(!live || !live->view.count) {
    Workshop::icon(l,house,98,10,sky);
    l.label(t_title,"Casa",CX,173,TEXT,1.12f);
    l.lines(live?tr({"Set up Home Assistant in Workshop, under Apps.","Configura Home Assistant en Taller, en Apps.","Configura Home Assistant al Taller, dins d’Apps.","Configura Home Assistant nel Lab, in App."}):
            tr({"Open the app again.","Vuelve a abrir la app.","Torna a obrir l’app.","Riapri l’app."}),218,3,354,DIM);
    l.button(CX,339,224,61,tr({"Back","Volver","Torna","Indietro"}),sky);
  } else if(live->wifi.active())live->wifi.layout(l);
  else if(live->video)player(l,*live);
  else if(live->confirming)confirmation(l,*live);
  else card(l,*live);
  l.finish();
}
static const HaloScreen SCREEN={enter,update,layout,Workshop::draw,false,HALO_HOME_BOTH,leave};
} // namespace House
