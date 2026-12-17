#pragma once
#include "src/backup.h"

namespace BackupScreen {
namespace Copy=VoiceBackup;
static constexpr LocalText title={"Audio backups","Copias de audio","Còpies d’àudio","Copie audio"};
static constexpr LocalText disable={"Turn off","Desactivar","Desactiva","Disattiva"};
static constexpr uint32_t warn=0xFFABA0;
static Layer display;
static bool confirm;
static void enter(){confirm=false;}
static void update(float){
  if(dp_locked || Mica::locked)return;
  auto v=Copy::view();
  if(!v.targets){if(tapped(CX,349,228,63))halo_nav_back();return;}
  if(confirm){
    if(tapped(150,337,146,64))confirm=false;
    else if(tapped(316,337,146,64)){Copy::action(Copy::Disable);confirm=false;}
    return;
  }
  if(tapped(147,302,157,61))Copy::action(v.paused?Copy::Resume:Copy::Pause);
  else if(!v.paused && !v.active && tapped(320,302,156,61))Copy::action(Copy::Retry);
  else if(tapped(CX,382,209,59))confirm=true;
}
static const char *state(Copy::Issue issue){
  using Copy::Issue;
  switch(issue){
    case Issue::Ok:return tr({"Up to date","Al día","Al dia","Aggiornato"});
    case Issue::Pending:return tr({"Waiting","En espera","En espera","In attesa"});
    case Issue::Transfer:return tr({"Copying…","Copiando…","Copiant…","Copia…"});
    case Issue::Phone:return tr({"Connect Pocket","Conecta Pocket","Connecta Pocket","Collega Pocket"});
    case Issue::Wifi:return tr({"Check Wi-Fi","Revisa el Wi-Fi","Revisa el Wi-Fi","Verifica Wi-Fi"});
    case Issue::Clock:return tr({"Check time","Revisa la hora","Revisa l’hora","Verifica l’ora"});
    case Issue::Login:return tr({"Check login","Revisa el acceso","Revisa l’accés","Verifica accesso"});
    case Issue::Directory:return tr({"Check folder","Revisa la carpeta","Revisa la carpeta","Verifica cartella"});
    case Issue::Mismatch:return tr({"Copy differs","Copia distinta","Còpia diferent","Copia diversa"});
    case Issue::Power:return tr({"Plug in","Conecta el USB","Connecta l’USB","Collega USB"});
    case Issue::Paused:return tr({"Paused","En pausa","En pausa","In pausa"});
    case Issue::Storage:case Issue::Local:return tr({"Storage error","Error de memoria","Error de memòria","Errore memoria"});
    default:return tr({"Will retry","Se repetirá","Es reintentarà","Nuovo tentativo"});
  }
}
static void paint(const HaloView &v,const Copy::View &status){
  auto &l=display;
  if(!l.begin(v))return;
  if(dp_locked || Mica::locked){l.finish();return;}
  const auto color=tint();
  l.label(t24,tr(title),CX,58,color,1,285);
  if(!status.targets){
    l.label(t_title,status.paused?tr({"Error","Error","Error","Errore"}):
      tr({"Off","Desactivado","Desactivades","Disattivate"}),CX,123,status.paused?warn:TEXT,1,331);
    l.lines(tr({"Choose Android or WebDAV in Workshop. Confirm here.",
      "Elige Android o WebDAV en el Taller. Confirma aquí.",
      "Tria Android o WebDAV al Taller i confirma-ho aquí.",
      "Scegli Android o WebDAV nel Lab e conferma qui."}),183,4,340,DIM,t24);
    l.button(CX,349,204,56,tr(HomePages::back),color);
  }else if(confirm){
    l.label(t24,tr({"Turn off backups?","¿Desactivar copias?","Desactives les còpies?","Disattivare le copie?"}),CX,122,TEXT,1,355);
    l.lines(tr({"The watch forgets both destinations. Your files stay where they are.",
      "Se olvidarán los destinos. Se conservan todos los archivos.",
      "S’oblidaran les destinacions. Es conservaran tots els fitxers.",
      "Le destinazioni saranno rimosse. Tutti i file verranno conservati."}),182,4,354,DIM,t24);
    l.button(150,337,146,64,tr(HomePages::cancel),CARD_HI,TEXT);
    l.button(316,337,146,64,tr(disable),warn);
  }else{
    const char *text=status.paused?state(Copy::Issue::Paused):
      (status.flags&Copy::reclaim)?tr({"Free space after verification","Liberar tras verificar","Allibera espai en verificar","Libera dopo la verifica"}):
      tr({"Keep originals","Conservar originales","Conserva els originals","Conserva originali"});
    l.label(t20,text,CX,99,status.flags&Copy::reclaim?warn:DIM,.96f,343);
    for(unsigned i=0;i<2;++i){
      char row[88];
      const bool on=status.targets&(1u<<i);
      const auto issue=status.issues[i];
      if(on)snprintf(row,sizeof(row),"%u · %s",unsigned(status.pending[i]),state(issue));
      l.label(t20,i?"WebDAV":"Android",124,156+54*i,on?TEXT:DIM);
      l.label(t20,on?row:"—",299,156+54*i,on?issue==Copy::Issue::Ok?color:issue<=Copy::Issue::Transfer?TEXT:warn:DIM,.95f,222);
    }
    l.label(t20,status.flags&Copy::charging?tr({"USB power only","Solo con USB","Només amb USB","Solo con USB"}):
      tr({"Pending copies","Copias pendientes","Còpies pendents","Copie in attesa"}),CX,252,DIM,.86f,310);
    l.button(147,302,157,58,status.paused?tr({"Resume","Reanudar","Reprèn","Riprendi"}):
      tr({"Pause","Pausar","Pausa","Pausa"}),color);
    l.button(320,302,156,58,tr({"Retry","Reintentar","Reintenta","Riprova"}),CARD_HI,
             !status.paused && !status.active?TEXT:DIM);
    l.button(CX,382,209,54,tr(disable),CARD_HI,warn);
  }
  l.finish();
}
static void layout(const HaloView &v){paint(v,Copy::view());}
static void draw(){display.draw();}
static const HaloScreen screen={enter,update,layout,draw,false,HALO_HOME_BOTH};
} // namespace BackupScreen
