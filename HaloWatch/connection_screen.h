#pragma once
#include "wifi_screen.h"
#include "src/pocket_lan.h"

namespace ConnectionScreen {
namespace Net=Mica::Wireless;
namespace Routes=Mica::Connections;
using Routes::Order;
static constexpr LocalText title={"Connections","Conexiones","Connexions","Connessioni"};
static constexpr LocalText manual={"On demand","Cuando haga falta","Quan calgui","Su richiesta"};
static constexpr Order options[]={Order::Bluetooth,Order::Wifi,Order::Manual};
static Layer panel;
static constexpr LocalText dockTitle={"Wi-Fi on USB","Wi-Fi con USB","Wi-Fi amb USB","Wi-Fi con USB"};
static bool powerPage;
static void enter(){powerPage=false;}

static void update(float){
  if(dp_locked || Mica::locked || Mica::closing)return;
  if(powerPage){
    const uint8_t value=Routes::dock.setting.load();
    const int min=value&127;
    if(tapped(CX,139,308,57))Phone::Lan::configure(value^Routes::Dock::on);
    else if(tapped(127,221,89,61) && min>0)Phone::Lan::configure(min>=5?value-5:value-min);
    else if(tapped(339,221,89,61) && min<100)Phone::Lan::configure(min<=95?value+5:value-min+100);
    else if(tapped(CX,390,202,54))powerPage=false;
    return;
  }
  for(int i=0;i<3;i++)if(tapped(CX,145+64*i,332,55)){
    Routes::saveFailed=false;
    Routes::order=options[i];
    return;
  }
  if(tapped(150,345,155,56))halo_nav_open(MOBILE);
  else if(tapped(316,345,155,56))halo_nav_open(WifiScreen::screen);
  else if(tapped(CX,405,232,48))powerPage=true;
}
static void powerLayout(Layer &l){
  const auto &dock=Routes::dock;
  const auto wifi=Net::read();
  const bool on=dock.enabled();
  const char *state=dock.failed?tr({"Check Pocket","Revisa Pocket","Revisa Pocket","Controlla Pocket"}):
    !on?tr({"Normal priority","Prioridad normal","Prioritat normal","Priorità normale"}):
    !wifi.enabled?tr({"Wi-Fi paused","Wi-Fi en pausa","Wi-Fi en pausa","Wi-Fi sospeso"}):
    !wifi.count?tr({"Add a network","Añade una red","Afegeix una xarxa","Aggiungi una rete"}):
    !dock.powered?tr({"Waiting for USB + %","Espera USB y nivel","Espera USB i nivell","In attesa di USB e %"}):
    Routes::associated && dock.authorized && !wifi.trusted()?tr({"Internet only","Solo internet","Només internet","Solo internet"}):
    Phone::snapshot().local?"Pocket · Wi-Fi":
    dock.ready?tr({"Ready for Pocket","Listo para Pocket","A punt per a Pocket","Pronto per Pocket"}):
    Routes::associated?tr({"Wi-Fi connected","Wi-Fi conectado","Wi-Fi connectada","Wi-Fi connesso"}):
    tr({"Joining Wi-Fi…","Conectando al Wi-Fi…","Connectant al Wi-Fi…","Connessione Wi-Fi…"});
  l.label(t_title,tr(dockTitle),CX,49,TEXT,1,245);
  l.label(t20,state,CX,92,dock.failed?0xFFABA0:tint(),1,330);
  l.button(CX,139,308,57,on?tr({"Enabled","Activado","Activat","Attivo"}):
      tr({"Disabled","Desactivado","Desactivat","Disattivato"}),on?tint():CARD_HI,on?0x10201C:TEXT);
  char level[12];
  snprintf(level,sizeof(level),"%d%%",int(dock.threshold()));
  l.button(127,221,89,61,"-",CARD_HI,tint());
  l.label(t_title,level,CX,221,TEXT,1,115);
  l.button(339,221,89,61,"+",CARD_HI,tint());
  l.lines(on && !dock.authorized?
    tr({"Allow Pocket over Bluetooth first for local controls.","Para controlar por red, autoriza Pocket por Bluetooth.",
        "Per al control local, autoritza Pocket per Bluetooth.","Per il controllo locale autorizza Pocket via Bluetooth."}):
    tr({"Keep Wi-Fi on above this level with USB, even when locked.",
        "Con USB, mantén Wi-Fi desde este nivel, incluso en bloqueo.",
        "Amb USB, mantén Wi-Fi des d’aquest nivell, fins i tot amb bloqueig.",
        "Con USB, mantieni Wi-Fi da questa soglia anche con blocco."}),273,3,342,DIM,t20);
  l.button(CX,390,202,54,tr({"Back","Volver","Torna","Indietro"}),CARD_HI,TEXT);
}
static void layout(const HaloView &v){
  auto &l=panel;
  if(!l.begin(v))return;
  if(dp_locked || Mica::locked){l.finish();return;}
  if(powerPage){powerLayout(l);l.finish();return;}
  const auto wifi=Net::read();
  const auto phone=Phone::snapshot();
  const auto order=Routes::order.load();
  const bool bluetooth=phone.mode==Phone::Connected && !phone.local;
  const bool connected=wifi.state==Net::Link::Connected && wifi.last && wifi.last<=wifi.count;
  const char *status;
  char line[64];
  if(Routes::saveFailed)status=tr({"Could not save","Error al guardar","Error en desar","Errore salvataggio"});
  else if(phone.local)status="Wi-Fi · Pocket";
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
  l.button(CX,405,232,48,tr(dockTitle),CARD_HI,Routes::dock.enabled()?tint():TEXT);
  l.finish();
}
static void draw(){panel.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH};
}
