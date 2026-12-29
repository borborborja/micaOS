#pragma once
#include "layer.h"
#include "src/phone.h"
static Layer skyLayer;
static bool weather_phone(){
  return Mica::radio==Mica::Radio::Phone && !Mica::Connections::preferWifi() &&
         Phone::snapshot().mode==Phone::Connected;
}
static const HaloImage *const skyIcons[] = {&img_wx,&img_wsun,&img_wcloud,&img_wrain};

static int weather_hour(const Mica::Forecast &w) {
  return ui.useWeather?Mica::forecastHour(w,time(nullptr)):-1;
}

static const char *sync_label() {
  using namespace Mica;
  if (!ui.useWeather) return tr({"Enable weather in the panel","Activa el tiempo en el panel","Activa el temps al panell", "Attiva il meteo dal pannello"});
  if (weather_phone()) {
    if (Mica::sync==Sync::Forecast) return tr({"Via phone…","Vía móvil…","Via mòbil…","Via telefono…"});
    if (Mica::sync!=Sync::WeatherFailed) return tr({"Enable in Mica Pocket","Actívalo en Mica Pocket","Activa-ho a Mica Pocket","Attiva in Mica Pocket"});
  }
  if (!network().ssid[0] && !weather_phone()) return tr({"Set up Wi-Fi","Configura la red Wi-Fi","Configura la xarxa Wi-Fi", "Configura il Wi-Fi"});
  switch (Mica::sync.load()) {
    case Sync::Clock: case Sync::Joining: case Sync::Forecast:
      return tr({"Connecting…","Conectando…","Connectant…", "Connessione…"});
    case Sync::WifiFailed: return tr({"Wi-Fi unavailable","Sin red Wi-Fi","Sense xarxa Wi-Fi", "Wi-Fi assente"});
    case Sync::NoTime: return tr({"Sync time first","Sincroniza la hora","Sincronitza l’hora", "Sincronizza l’ora"});
    case Sync::WeatherFailed: return tr({"Forecast unavailable","Previsión no disponible","Previsió no disponible", "Meteo non disponibile"});
    default: return tr({"No recent forecast","Sin previsión reciente","Sense previsió recent", "Nessun dato recente"});
  }
}
static void weather_update(float) {
  if (ui.useWeather && tapped(CX,384,252,70)) {
    if (weather_phone()) Phone::refreshWeather();
    else Mica::needsSync=true;
  }
}
static void weather_layout(const HaloView &v) {
  Layer &l=skyLayer;
  if (!l.begin(v)) return;
  const auto w=Mica::weather();
  char text[64];
  l.label(t_title,ui.city[0]?ui.city:tr({"Weather","Tiempo","Temps", "Meteo"}),CX,58,TEXT,1,260);
  const auto current=weather_hour(w);
  if (current<0) {
    l.image(CX,153,img_wx,1.3f);
    l.label(t24,sync_label(),CX,247,TEXT,1,400);
    l.label(t20,ui.useWeather && weather_phone() && !Phone::snapshot().local?"Bluetooth":Mica::Connections::associated?"Wi-Fi":
        tr({"Apps · Web panel","Apps · Panel web","Apps · Panell web", "App · Pannello web"}),CX,292,DIM);
  } else {
    l.image(155,146,*skyIcons[w.icon[current]],1.25f);
    snprintf(text,sizeof(text),"%d°",w.temperature[current]);
    l.label(f_temp,text,302,145,TEXT,1.45f,165);
    for (int i=current+1;i<=3;i++) {
      const float x=CX+100*(i-2-current*.5f);
      const time_t time=w.times[i];
      tm t{};
      localtime_r(&time,&t);
      strftime(text,sizeof(text),"%H:%M",&t);
      l.label(t20,text,x,223,DIM);
      l.image(x,270,*skyIcons[w.icon[i]],.66f);
      snprintf(text,sizeof(text),"%d°",w.temperature[i]);
      l.label(t24,text,x,321,TEXT);
    }
    if(current==3)l.label(t20,tr({"Refresh for more hours","Actualiza para ver más horas","Actualitza per veure més hores","Aggiorna per le prossime ore"}),CX,270,DIM,1,345);
    snprintf(text,sizeof(text),"Open-Meteo · %lu min",(unsigned long)(time(nullptr)-w.updated)/60);
    l.label(t20,text,CX,429,DIM,.8f,210);
  }
  if (ui.useWeather) l.button(CX,380,216,54,Mica::radio==Mica::Radio::Sync || Mica::sync==Mica::Sync::Forecast ? sync_label() :
                      tr({"Refresh","Actualizar","Actualitza", "Aggiorna"}),0x22302F,tint());
  l.finish();
}
static void weather_draw() { skyLayer.draw(); }
static const HaloScreen WEATHER = {nullptr,weather_update,weather_layout,weather_draw,false,HALO_HOME_UP};
