#pragma once
#include "device.h"
#include "../localization.h"
#include <stdio.h>

// One bounded read per spoken turn. Replies contain a single requested
// measurement, never coordinates, credentials, agenda or other personal data.
namespace Mica {
struct Fact {
  uint32_t token=0;
  char kind=0;
  bool parse(const uint8_t *bytes,size_t n) {
    if(n!=9 || !bytes[8] || !strchr("hdpcy",bytes[8]))return false;
    uint32_t serial=0;
    for(unsigned i=0;i<8;i++){
      const auto c=bytes[i];
      if(!(c>='0'&&c<='9')&&!(c>='a'&&c<='f'))return false;
      serial=(serial<<4)|(c<='9'?c-'0':c-'a'+10);
    }
    if(!serial)return false;
    token=serial;kind=bytes[8];
    return true;
  }
  bool format(char (&out)[161],time_t stamp) const {
    if(!token||locked||!kind)return false;
    snprintf(out,sizeof(out),"K%08lx",(unsigned long)token);
    char *value=out+9;
    const auto capacity=sizeof(out)-9;
    const auto o=options();
    const auto say=[&](const char *s){snprintf(value,capacity,"%s",s);};
    if(kind=='p'){
      const int charge=batteryPercent();
      if(charge<0)say(tr({"Battery level unavailable.","Nivel de batería no disponible.","Nivell de bateria no disponible.","Livello della batteria non disponibile."}));
      else snprintf(value,capacity,tr({"Battery at %d percent.","Batería al %d por ciento.","Bateria al %d per cent.","Batteria al %d per cento."}),charge);
    }else if(kind=='c'){
      if(!o.daily)say(tr({"The daily alarm is off.","La alarma diaria está desactivada.","L’alarma diària està desactivada.","La sveglia giornaliera è disattivata."}));
      else snprintf(value,capacity,tr({"Daily alarm at %02d:%02d.","Alarma diaria a las %02d:%02d.","Alarma diària a les %02d:%02d.","Sveglia giornaliera alle %02d:%02d."}),o.alarm/60,o.alarm%60);
    }else if(kind=='y'){
      const auto w=weather();
      const int i=o.useWeather?forecastHour(w,stamp):-1;
      if(i<0)say(tr({"No recent forecast.","No hay previsión reciente.","No hi ha cap previsió recent.","Nessuna previsione recente."}));
      else {
        const auto state=w.icon[i]==0?tr({"Partly cloudy","Algo nublado","Cel mig ennuvolat","Parzialmente nuvoloso"}):
          w.icon[i]==1?tr({"Clear","Despejado","Cel serè","Sereno"}):
          w.icon[i]==2?tr({"Cloud or fog","Nubes o niebla","Núvols o boira","Nuvole o nebbia"}):
          tr({"Precipitation","Precipitaciones","Precipitacions","Precipitazioni"});
        snprintf(value,capacity,tr({"Forecast for this hour. %s, %d degrees Celsius.","Previsión de esta hora. %s, %d grados.",
          "Previsió per a aquesta hora. %s, %d graus.","Previsioni per questa ora. %s, %d gradi."}),state,w.temperature[i]);
      }
    }else{
      tm t{};
      if(!validTime(stamp)||!localtime_r(&stamp,&t))say(tr({"Set the time first.","Ajusta primero la hora.","Ajusta primer l’hora.","Prima regola l’ora."}));
      else if(kind=='h')snprintf(value,capacity,tr({"The time is %02d:%02d.","Son las %02d:%02d.","Són les %02d:%02d.","Sono le %02d:%02d."}),t.tm_hour,t.tm_min);
      else if(kind=='d'){
        const LocalText week[]={{"Sunday","Domingo","Diumenge","Domenica"},{"Monday","Lunes","Dilluns","Lunedì"},
          {"Tuesday","Martes","Dimarts","Martedì"},{"Wednesday","Miércoles","Dimecres","Mercoledì"},
          {"Thursday","Jueves","Dijous","Giovedì"},{"Friday","Viernes","Divendres","Venerdì"},{"Saturday","Sábado","Dissabte","Sabato"}};
        snprintf(value,capacity,"%s, %02d/%02d/%04d.",tr(week[t.tm_wday]),t.tm_mday,t.tm_mon+1,t.tm_year+1900);
      }else return false;
    }
    return true;
  }
};
}
