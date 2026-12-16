#pragma once
#include "layer.h"
#include <qrcode.h>

static Layer webLayer;
static uint8_t qrMap[45][45];
static int qrSize, webPage;
static HaloView qrView;
static bool qrVisible, webShown;
static char qrText[99];
static void read_qr(esp_qrcode_handle_t code) {
  const int n=esp_qrcode_get_size(code);
  if (n>45) return;
  for (int j=0;j<n;j++)
    for (int i=0;i<n;i++) qrMap[j][i]=esp_qrcode_get_module(code,i,j);
  qrSize=n;
}
static void web_enter() {
  webPage=0;
  webShown=true;
  qrText[0]=0;
  qrSize=0;
  Mica::portalOpen();
}
static void web_leave() {
  webShown=false;
  Mica::portalClose();
  memset(qrText,0,sizeof(qrText));
  memset(qrMap,0,sizeof(qrMap));
}
static void web_update(float) {
  const auto p=Mica::portal();
  if (p.phase==Mica::PortalInfo::Review) {
    if (tapped(148,337,140,64)) Mica::portalConfirm(false);
    if (tapped(318,337,140,64)) Mica::portalConfirm(true);
    return;
  }
  if (p.phase==Mica::PortalInfo::Writing) return;
  if (p.phase==Mica::PortalInfo::Ready) {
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
  } else if (tapped(CX,300,222,70)) web_enter();
  if (tapped(CX,420,150,44)) halo_nav_back();
}
static void web_layout(const HaloView &v) {
  using Panel=Mica::PortalInfo;
  auto &l=webLayer;
  if (!l.begin(v)) return;
  const auto p=Mica::portal();
  qrView=v;
  qrVisible=p.phase==Panel::Ready && !Mica::locked && qrSize;
  if (!Mica::locked && p.phase==Panel::Ready) {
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
    l.label(t_title,tr({"Web panel","Panel web","Panell web", "Pannello web"}),CX,105,TEXT);
    l.label(t24,p.phase==Panel::Opening || Mica::radio==Mica::Radio::Sync ?
        tr({"Starting…","Iniciando…","Iniciant…", "Avvio…"}) : tr({"Network closed","Red cerrada","Xarxa tancada", "Rete chiusa"}),CX,200,DIM);
    l.button(CX,300,222,63,tr({"Open","Abrir","Obre", "Apri"}),tint());
  }
  if (p.phase!=Panel::Review && p.phase!=Panel::Writing && p.phase!=Panel::Restart)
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
    for (int i=0;i<qrSize;i++) if (qrMap[j][i])
      halo_rect(roundf(x+i*step),roundf(y+j*step),roundf(x+(i+1)*step)-1,roundf(y+(j+1)*step)-1,0);
  }
}
static const HaloScreen WEB_SCREEN = {web_enter,web_update,web_layout,web_draw,false,HALO_HOME_UP,web_leave};
