#pragma once
#include "src/online_update.h"
#include "wifi_request.h"

namespace UpdateScreen {
namespace Net=Mica::Online;
using Phase=Net::Phase;
static const LocalText title={"Updates","Actualizaciones","Actualitzacions","Aggiornamenti"};
static const LocalText back={"Back","Volver","Torna","Indietro"};
static const LocalText stop={"Cancel","Cancelar","Cancel·la","Annulla"};
static Layer display;
static WifiRequest radio;
static bool download;
static void leave(){radio.cancel();Net::cancel();}
static void enter(){leave();download=false;}
static void update(float){
  if(dp_locked || Mica::locked || Mica::closing){leave();return;}
  if(radio.active()){
    if(radio.update()){
      Net::request(download);
      radio.cancel();
    }
    return;
  }
  const auto phase=Net::view().phase;
  if(phase==Phase::Restarting)return;
  if(tapped(CX,386,208,55)){leave();halo_nav_back();return;}
  if(phase==Phase::Demo || phase==Phase::Checking || phase==Phase::Downloading || !tapped(CX,308,268,62))return;
  if(phase==Phase::Staged){Net::restart();return;}
  download=phase==Phase::Available;
  if(download)radio.request();
  else radio.review();
}
static const char *description(Phase phase){
  switch(phase){
    case Phase::Idle:return tr({"Look for a signed version over Wi-Fi.","Busca una versión firmada por Wi-Fi.","Cerca una versió signada per Wi-Fi.","Cerca una versione firmata via Wi-Fi."});
    case Phase::Demo:return tr({"Use your watch to update over Wi-Fi. This is a preview.","Actualiza por Wi-Fi en el reloj. Esto es una simulación.","Actualitza per Wi-Fi al rellotge. Això és una simulació.","Aggiorna via Wi-Fi sul tuo orologio. Questa è una demo."});
    case Phase::Current:return tr({"No newer version.","No hay una versión nueva.","Ja tens la versió més recent.","Nessuna nuova versione."});
    case Phase::Checking:return tr({"Checking signature and version…","Verificando firma y versión…","Comprovant signatura i versió…","Verifica firma e versione…"});
    case Phase::Missing:return tr({"No release published here yet.","Aún no hay versión publicada aquí.","Encara no hi ha cap versió publicada aquí.","Nessuna versione ancora pubblicata qui."});
    case Phase::Busy:return tr({"Finish recording or transferring first.","Finaliza la grabación o transferencia.","Acaba la gravació o la transferència.","Termina la registrazione o il trasferimento."});
    case Phase::Wifi:return tr({"Check Wi-Fi in Settings.","Revisa la Wi-Fi en Ajustes.","Revisa el Wi-Fi a Ajustos.","Verifica il Wi-Fi in Impostazioni."});
    case Phase::Clock:return tr({"Check the date and time.","Revisa la fecha y hora.","Revisa la data i l’hora.","Verifica data e ora."});
    case Phase::Battery:return tr({"Plug in or charge to 35%.","Conecta el USB o carga al 35 %.","Connecta l’USB o carrega fins al 35 %.","Collega USB o carica al 35%."});
    case Phase::Invalid:return tr({"Invalid package or signature. Not installed.","Paquete o firma no válidos. Sin instalar.","Paquet o signatura incorrectes. No s’ha instal·lat.","Pacchetto o firma non validi. Non installato."});
    case Phase::Changed:return tr({"The file changed. Check again.","El archivo ha cambiado. Vuelve a buscar.","El fitxer ha canviat. Torna a cercar.","Il file è cambiato. Cerca di nuovo."});
    case Phase::Storage:return tr({"Could not save. Try again.","No se pudo guardar. Inténtalo de nuevo.","No s’ha pogut desar. Torna-ho a provar.","Salvataggio non riuscito. Riprova."});
    case Phase::Restarting:return tr({"Restarting…","Reiniciando…","Reiniciant…","Riavvio…"});
    default:return tr({"Check your connection and try again.","Revisa la conexión y vuelve a intentarlo.","Revisa la connexió i torna-ho a provar.","Controlla la rete e riprova."});
  }
}
static void paint(const HaloView &v,const Net::View &s){
  auto &l=display;
  if(!l.begin(v))return;
  if(radio.active()){radio.layout(l);l.finish();return;}
  const auto p=s.phase;
  const bool offered=p==Phase::Available,fetching=p==Phase::Downloading,ready=p==Phase::Staged;
  const bool running=p==Phase::Checking || fetching || p==Phase::Restarting;
  char line[64];
  l.label(t24,tr(title),CX,56,DIM,1,266);
  if(offered || fetching || ready)Net::format(s.revision,line,sizeof(line));
  else snprintf(line,sizeof(line),"%s",Mica::version);
  l.label(t_title,line,CX,112,tint(),1,345);
  if(offered || ready){
    const char *caption=ready?tr({"Verified","Verificado","Verificada","Verificata"}):
        s.revision%1000==999?tr({"Stable","Estable","Estable","Stabile"}):
        tr({"Candidate","Candidata","Candidata","Candidata"});
    snprintf(line,sizeof(line),"%s · %u KiB",caption,unsigned((s.bytes+1023)/1024));
    l.label(t24,line,CX,168,TEXT,1,374);
    l.label(t20,s.digest,CX,209,DIM,1,360);
    l.label(t20,ready?tr({"Your data stays","Conserva tus datos","Conserva les dades","Conserva i dati"}):
      tr({"Wi-Fi · Bluetooth pauses","Wi-Fi · Bluetooth en pausa","Wi-Fi · Bluetooth en pausa","Wi-Fi · Bluetooth in pausa"}),CX,250,0xFFDE9B,1,384);
  }else if(fetching){
    l.label(t24,tr({"Downloading","Descargando","Descarregant","Download"}),CX,179,TEXT);
    snprintf(line,sizeof(line),"%u%%",unsigned(s.progress));
    l.label(t_title,line,CX,230,TEXT);
    l.pill(CX,285,290,14,CARD_HI);
    const int width=290*s.progress/100;
    if(width>13)l.pill(CX-145+width*.5f,285,width,14,tint());
  }else l.lines(description(p),p==Phase::Demo?226:204,4,363,TEXT,t24);
  if(!running && p!=Phase::Demo){
    const char *action=ready?tr({"Restart","Reiniciar","Reinicia","Riavvia"}):
        offered?tr({"Download","Descargar","Baixa","Scarica"}):tr({"Check","Buscar","Cerca","Cerca"});
    l.button(CX,308,263,60,action,tint());
  }
  if(p!=Phase::Restarting)l.button(CX,386,198,51,tr(ready || running?stop:back),CARD_HI,TEXT);
  l.finish();
}
static void layout(const HaloView &v){paint(v,Net::view());}
static void draw(){display.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH,leave};
} // namespace UpdateScreen
