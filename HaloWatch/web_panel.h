#pragma once
#include "layer.h"
#include "src/phone.h"
#include <qrcode.h>

static void shortcut(int entry);
static Layer webLayer;
struct QRArt { uint8_t map[45][45]; };
static QRArt *qrArt;
static int qrSize, webPage;
enum class WebSwitch { Idle, Ask, Waiting };
static WebSwitch webSwitch;
static bool webPause,webToPhone;
static uint32_t webWait;
static HaloView qrView;
static bool qrVisible, webShown;
static char qrText[99];
static void read_qr(esp_qrcode_handle_t code) {
  const int n=esp_qrcode_get_size(code);
  if (n>45) return;
  for (int j=0;j<n;j++)
    for (int i=0;i<n;i++) qrArt->map[j][i]=esp_qrcode_get_module(code,i,j);
  qrSize=n;
}
static void web_enter() {
  webPage=0;
  webToPhone=false;
  webShown=true;
  qrText[0]=0;
  qrSize=0;
  webSwitch=Mica::radio==Mica::Radio::Phone ? WebSwitch::Ask : WebSwitch::Idle;
  if (webSwitch==WebSwitch::Idle) Mica::portalOpen();
}
static void web_leave() {
  webShown=false;
  webToPhone=false;
  webSwitch=WebSwitch::Idle;
  Mica::portalClose();
  if(webPause){webPause=false;Mica::wifiPending=false;}
  memset(qrText,0,sizeof(qrText));
  memset(qrArt->map,0,sizeof(qrArt->map));
}
static void web_switch_confirm() {
  if(Mica::Connections::automatic()){
    const auto phone=Phone::snapshot();
    if(phone.transferring || phone.streaming || phone.speaking || phone.answering ||
       Studio::busy() || Mica::wifiPending.exchange(true))return;
    webPause=true;
  }else Phone::standalone();
  webSwitch=WebSwitch::Waiting;
  webWait=millis()+10000;
}
static bool web_starting(const Mica::PortalInfo &p) {
  return p.phase==Mica::PortalInfo::Opening ||
         (Mica::radio==Mica::Radio::Sync && !p.saved && !p.pinLimit);
}
static void web_update(float) {
  if (webSwitch!=WebSwitch::Idle) {
    if (tapped(CX,420,150,44)) {halo_nav_back();return;}
    if (Mica::radio!=Mica::Radio::Phone) {
      webSwitch=WebSwitch::Idle;
      Mica::portalOpen();
    } else if (webSwitch==WebSwitch::Ask) {
      if (tapped(CX,303,272,66)) web_switch_confirm();
    } else if (Mica::due(millis(),webWait)){
      if(webPause){webPause=false;Mica::wifiPending=false;}
      webSwitch=WebSwitch::Ask;
    }
    return;
  }
  const auto p=Mica::portal();
  if(webToPhone){
    if(Mica::locked || Mica::closing){webToPhone=false;return;}
    if(Mica::radio==Mica::Radio::Portal)return;
    webToPhone=false;
    if(!webPause)Phone::enable(true);
    shortcut(ENTRY_PHONE);
    return;
  }
  if (p.phase==Mica::PortalInfo::Review) {
    if (tapped(148,337,140,64)) Mica::portalConfirm(false);
    if (tapped(318,337,140,64)) Mica::portalConfirm(true);
    return;
  }
  if (p.phase==Mica::PortalInfo::Writing) return;
  if (p.phase==Mica::PortalInfo::Ready) {
    if(tapped(281,422,125,44)){
      webToPhone=true;
      Mica::portalClose();
      return;
    }
    webPage=swipe_page(&webPage,webPage,2);
    if (tapped(CX,235,290,315)) webPage=1-webPage;
    char data[99];
    if (!webPage) snprintf(data,sizeof(data),"WIFI:T:WPA;S:%s;P:%s;;",p.ssid,p.pass);
    else strcpy(data,"http://192.168.4.1/");
    if (strcmp(data,qrText)) {
      qrSize=0;
      strlcpy(qrText,data,sizeof(qrText));
      esp_qrcode_config_t cfg={read_qr,7,ESP_QRCODE_ECC_LOW};
      esp_qrcode_generate(&cfg,data);
      halo_damage_all();
    }
  } else if (!web_starting(p) && (p.phase==Mica::PortalInfo::Closed || p.phase==Mica::PortalInfo::Failed)) {
    if(tapped(CX,276,242,58)) web_enter();
    else if(tapped(CX,348,250,57) && Mica::radio!=Mica::Radio::Portal) {
      Phone::enable(true);
      shortcut(ENTRY_PHONE);
    }
  }
  if (p.phase==Mica::PortalInfo::Ready?tapped(169,422,88,44):tapped(CX,420,150,44)) halo_nav_back();
}
static const char *web_result() {
  using namespace Mica;
  const auto view=Wireless::read();
  if (!view.enabled) return tr({"Wi-Fi paused","Wi-Fi en pausa","Wi-Fi en pausa","Wi-Fi in pausa"});
  if (!view.count) return tr({"No saved network","Sin red guardada","Sense xarxa desada","Nessuna rete salvata"});
  switch (Mica::sync.load()) {
    case Sync::WifiFailed:
      return tr({"Check Wi-Fi and password","Revisa red y contraseña","Revisa la xarxa i la clau","Controlla rete e password"});
    case Sync::NoTime:
      return tr({"Wi-Fi OK · Check time","Wi-Fi OK · Revisa la hora","Wi-Fi OK · Revisa l’hora","Wi-Fi OK · Controlla l’ora"});
    case Sync::WeatherFailed:
      return tr({"Wi-Fi OK · No weather","Wi-Fi OK · Sin previsión","Wi-Fi OK · Sense previsió","Wi-Fi OK · Meteo assente"});
    case Sync::Ready:
      return tr({"Wi-Fi verified","Wi-Fi comprobada","Wi-Fi comprovada","Wi-Fi verificata"});
    default:
      return tr({"Checking Wi-Fi…","Probando Wi-Fi…","Provant la Wi-Fi…","Verifica Wi-Fi…"});
  }
}
static void web_layout(const HaloView &v) {
  using Panel=Mica::PortalInfo;
  auto &l=webLayer;
  if (!l.begin(v)) return;
  const auto p=Mica::portal();
  qrView=v;
  qrVisible=webSwitch==WebSwitch::Idle && p.phase==Panel::Ready && !Mica::locked && qrSize;
  if (webSwitch!=WebSwitch::Idle) {
    l.label(t24,"Bluetooth",CX,74,tint());
    l.label(t_title,tr({"Switch to Wi-Fi?","¿Cambiar a Wi-Fi?","Canvia a Wi-Fi?","Passa al Wi-Fi?"}),CX,146,TEXT,1,388);
    l.lines(Mica::Connections::automatic()?
        tr({"Bluetooth will resume when you close the panel.","Bluetooth se reanudará al cerrar el panel.","El Bluetooth es reprendrà quan tanquis el panell.","Il Bluetooth riprenderà alla chiusura del pannello."}):
        tr({"Start without the phone until you reconnect Bluetooth.","Inicia sin móvil hasta que vuelvas a conectar Bluetooth.","Inicia sense mòbil fins que tornis a connectar el Bluetooth.","Avvio senza telefono finché non riattivi Bluetooth."}),195,3,354,0xCCD4D7,t20);
    if(webSwitch==WebSwitch::Ask)
      l.button(CX,303,272,64,tr({"Enable Wi-Fi","Activar Wi-Fi","Activa la Wi-Fi","Attiva Wi-Fi"}),tint());
    else l.label(t24,tr({"Switching…","Cambiando…","Canviant…","Cambio in corso…"}),CX,303,DIM);
  } else if (!Mica::locked && p.phase==Panel::Ready) {
    l.label(t24,webPage?"2 · 192.168.4.1":"1 · Wi-Fi",CX,41,tint(),1,226);
    l.pill(CX,189,238,238,0xffffff,1,18);
    l.label(t24,webPage?"PIN":p.ssid,CX,336,TEXT);
    l.label(webPage?n48:t20,webPage?p.pin:p.pass,CX,371,webPage?tint():TEXT,webPage?.72f:1,288);
    l.dots(2,webPage,397,tint());
  } else if (p.phase==Panel::Review) {
    l.label(t_title,tr({"Update?","¿Actualizar?","Actualitzes?", "Aggiornare?"}),CX,98,TEXT);
    l.label(t20,tr({"Check the SHA-256 prefix","Verifica el inicio del SHA-256","Comprova l’inici del SHA-256", "Verifica il prefisso SHA-256"}),CX,160,DIM);
    l.label(t_title,p.digest,CX,225,tint(),1,380);
    l.button(148,337,140,60,tr({"Cancel","Cancelar","Cancel·la", "Annulla"}),CARD_HI,TEXT);
    l.button(318,337,140,60,tr({"Install","Instalar","Instal·la", "Installa"}),tint());
  } else if (p.phase==Panel::Writing || p.phase==Panel::Restart) {
    char text[16];
    snprintf(text,sizeof(text),"%d%%",p.progress);
    l.arc(CX,CX,159,12,0,HALO_PI*2*p.progress/100,tint());
    l.label(n48,text,CX,202,TEXT);
    l.label(t20,tr({"Keep power connected","No desconectes el cable","Mantén el cable connectat", "Lascia il cavo collegato"}),CX,270,DIM);
  } else {
    l.label(t_title,tr({"Web panel","Panel web","Panell web", "Pannello web"}),CX,92,TEXT);
    if (p.pinLimit) {
      l.label(t24,tr({"5 failed attempts","5 intentos fallidos","5 intents fallits","5 tentativi falliti"}),CX,155,TEXT,1,356);
      l.label(t20,tr({"Open for a new PIN","Abre para renovar el PIN","Obre per tenir un PIN nou","Apri per un nuovo PIN"}),CX,199,DIM,1,370);
    } else if (web_starting(p))
      l.label(t24,tr({"Starting…","Iniciando…","Iniciant…", "Avvio…"}),CX,200,DIM);
    else {
      l.label(t24,p.saved ? tr({"Settings saved","Ajustes guardados","Ajustos desats","Impostazioni salvate"}):
              p.phase==Panel::Failed ? tr({"Could not start","No se pudo iniciar","No s’ha pogut obrir","Avvio non riuscito"}):
              tr({"Network closed","Red cerrada","Xarxa tancada", "Rete chiusa"}),CX,p.saved?159:183,TEXT,1,385);
      if(p.saved)l.label(t20,web_result(),CX,201,DIM,1,376);
    }
    if (!web_starting(p)) {
      l.button(CX,276,242,58,tr({"Open","Abrir","Obre", "Apri"}),tint());
      l.button(CX,348,250,57,"Bluetooth",CARD_HI,TEXT);
    }
  }
  if (webSwitch==WebSwitch::Idle && p.phase==Panel::Ready){
    l.label(t20,tr({"Close","Cerrar","Tanca","Chiudi"}),169,422,0xFFABA0,1,86);
    l.label(t20,"Bluetooth",281,422,tint(),1,119);
  }else if (p.phase!=Panel::Review && p.phase!=Panel::Writing && p.phase!=Panel::Restart)
    l.label(t20,tr({"Close","Cerrar","Tanca", "Chiudi"}),CX,423,0xFFABA0);
  l.finish();
}
static void web_draw() {
  webLayer.draw();
  if (!qrVisible || qrView.a<.1f || !qrSize) return;
  const float step=floorf(237.f/(qrSize+8))*qrView.s;
  const float x=halo_view_x(qrView,CX)-step*qrSize*.5f;
  const float y=halo_view_y(qrView,189)-step*qrSize*.5f;
  for (int j=0;j<qrSize;j++) {
    if (y+j*step>=hb.y+hb.rows || y+(j+1)*step<hb.y) continue;
    for (int i=0;i<qrSize;i++) if (qrArt->map[j][i])
      halo_rect(roundf(x+i*step),roundf(y+j*step),roundf(x+(i+1)*step)-1,roundf(y+(j+1)*step)-1,0);
  }
}
static const HaloScreen WEB_SCREEN = {web_enter,web_update,web_layout,web_draw,false,HALO_HOME_UP,web_leave};
