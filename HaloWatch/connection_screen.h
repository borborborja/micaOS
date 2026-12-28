#pragma once
#include "wifi_screen.h"

namespace ConnectionScreen {
namespace Net=Mica::Wireless;
namespace Routes=Mica::Connections;
using Routes::Order;
static constexpr LocalText title={"Connections","Conexiones","Connexions","Connessioni"};
static constexpr LocalText manual={"On demand","Cuando haga falta","Quan calgui","Su richiesta"};
static constexpr Order options[]={Order::Bluetooth,Order::Wifi,Order::Manual};
static Layer panel;

static void update(float){
  if(dp_locked || Mica::locked || Mica::closing)return;
  for(int i=0;i<3;i++)if(tapped(CX,145+64*i,332,55)){
    Routes::saveFailed=false;
    Routes::order=options[i];
    return;
  }
  if(tapped(150,345,155,56))halo_nav_open(MOBILE);
  else if(tapped(316,345,155,56))halo_nav_open(WifiScreen::screen);
}
static void layout(const HaloView &v){
  auto &l=panel;
  if(!l.begin(v))return;
  if(dp_locked || Mica::locked){l.finish();return;}
  const auto wifi=Net::read();
  const auto phone=Phone::snapshot();
  const auto order=Routes::order.load();
  const bool bluetooth=phone.mode==Phone::Connected;
  const bool connected=wifi.state==Net::Link::Connected && wifi.last && wifi.last<=wifi.count;
  const char *status;
  char line[64];
  if(Routes::saveFailed)status=tr({"Could not save","Error al guardar","Error en desar","Errore salvataggio"});
  else if(bluetooth && (!connected || order!=Order::Wifi))
    status=tr({"Bluetooth · phone","Bluetooth · móvil","Bluetooth · mòbil","Bluetooth · telefono"});
  else if(connected){
    snprintf(line,sizeof(line),"Wi-Fi · %s",wifi.names[wifi.last-1].ssid);
    status=line;
  }else if(wifi.state==Net::Link::Trying)status=tr({"Joining Wi-Fi…","Conectando al Wi-Fi…","Connectant al Wi-Fi…","Connessione Wi-Fi…"});
  else if(phone.mode==Phone::Advertising && !phone.resuming)status=tr({"Pair your phone","Vincula el móvil","Vincula el mòbil","Associa il telefono"});
  else if(order!=Order::Manual && !wifi.enabled)status=tr({"Wi-Fi paused","Wi-Fi en pausa","Wi-Fi en pausa","Wi-Fi in pausa"});
  else if(order!=Order::Manual && !wifi.count)status=tr({"Add a Wi-Fi network","Añade una red Wi-Fi","Afegeix una xarxa Wi-Fi","Aggiungi una rete Wi-Fi"});
  else if(wifi.state==Net::Link::Failed && order!=Order::Manual)status=tr({"Offline · will retry","Sin red · reintentaré","Sense xarxa · ho tornaré a provar","Offline · riproverò"});
  else if(phone.mode==Phone::Advertising)status=tr({"Waiting for phone","Esperando al móvil","Esperant el mòbil","Attendo il telefono"});
  else status=tr({"Offline","Sin conexión","Sense connexió","Non connesso"});
  l.label(t_title,tr(title),CX,49,TEXT,1,242);
  l.label(t20,status,CX,92,Routes::saveFailed?0xFFABA0:tint(),1,323);
  for(int i=0;i<3;i++){
    const bool active=options[i]==order;
    const int y=145+64*i;
    l.pill(CX,y,332,55,active?tint():CARD_HI);
    const auto ink=active?0x10201C:TEXT;
    l.disc(99,y,10,ink);
    l.disc(99,y,7,active?tint():CARD_HI);
    if(active)l.disc(99,y,4,ink);
    l.label(t24,i==0?"Bluetooth  »  Wi-Fi":i==1?"Wi-Fi  »  Bluetooth":tr(manual),CX+12,y,ink,1,261);
  }
  l.button(150,345,155,56,"Bluetooth",CARD_HI,tint());
  snprintf(line,sizeof(line),"Wi-Fi · %u",unsigned(wifi.count));
  l.button(316,345,155,56,line,CARD_HI,tint());
  l.label(t20,order==Order::Manual?tr({"Saves battery","Ahorra batería","Estalvia bateria","Risparmia batteria"}):
      tr({"Auto · uses more power","Auto · más consumo","Auto · més consum","Auto · più consumo"}),CX,402,DIM,1,256);
  l.finish();
}
static void draw(){panel.draw();}
static const HaloScreen screen={nullptr,update,layout,draw,false,HALO_HOME_BOTH};
}
