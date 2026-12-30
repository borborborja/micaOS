#pragma once
#include "src/node.h"
#include "src/phone.h"

namespace NodeScreen {
static const char *activity(Mica::Node::Task task){
  using Mica::Node::Task;
  switch(task){
    case Task::Workspace:return tr({"Preparing workspace…","Preparando el espacio…","Preparant l’espai de treball…","Preparo lo spazio di lavoro…"});
    case Task::Context:return tr({"Preparing context…","Preparando el contexto…","Preparant el context…","Preparo il contesto…"});
    case Task::Model:return tr({"Starting the model…","Iniciando el modelo…","Iniciant el model…","Avvio il modello…"});
    case Task::Wait:return tr({"Waiting for a reply…","Esperando respuesta…","Esperant la resposta…","Attendo risposta…"});
    case Task::Tool:return tr({"Using a tool…","Usando una herramienta…","Utilitzant una eina…","Uso uno strumento…"});
    case Task::Search:return tr({"Searching the web…","Buscando en la web…","Cercant al web…","Cerco sul web…"});
    case Task::Browse:return tr({"Reading a page…","Consultando una página…","Consultant una pàgina…","Leggo una pagina…"});
    case Task::Read:return tr({"Reading a file…","Leyendo un archivo…","Llegint un fitxer…","Leggo un file…"});
    case Task::Write:return tr({"Editing a file…","Editando un archivo…","Editant un fitxer…","Modifico un file…"});
    case Task::Exec:return tr({"Running a command…","Ejecutando un comando…","Executant una ordre…","Eseguo un comando…"});
    case Task::Memory:return tr({"Checking memory…","Consultando la memoria…","Consultant la memòria…","Consulto la memoria…"});
    case Task::Calendar:return tr({"Checking the calendar…","Consultando el calendario…","Consultant el calendari…","Consulto il calendario…"});
    case Task::Message:return tr({"Working with messages…","Gestionando mensajes…","Gestionant missatges…","Gestisco i messaggi…"});
    case Task::Agent:return tr({"Asking another agent…","Consultando a otro agente…","Consultant un altre agent…","Consulto un altro agente…"});
    case Task::Image:return tr({"Processing images…","Procesando imágenes…","Processant imatges…","Elaboro immagini…"});
    case Task::Timer:return tr({"Managing tasks…","Gestionando tareas…","Gestionant tasques…","Gestisco le attività…"});
    case Task::Error:return tr({"A tool failed…","Ha fallado una herramienta…","Ha fallat una eina…","Uno strumento non è riuscito…"});
    default:return "";
  }
}

using Mica::Node::VoiceMode;
using Mica::Node::Status;
static constexpr VoiceMode modes[]={VoiceMode::Note,VoiceMode::Realtime,VoiceMode::Dictation,VoiceMode::Android};
static const char *voiceLabel(VoiceMode value){
  switch(value){
    case VoiceMode::Note:return tr({"Voice note","Nota de voz","Nota de veu","Nota vocale"});
    case VoiceMode::Realtime:return "Realtime";
    case VoiceMode::Dictation:return tr({"Talk dictation","Dictado Talk","Dictat Talk","Dettatura Talk"});
    case VoiceMode::Android:return tr({"Android dictation","Dictado Android","Dictat d’Android","Dettatura Android"});
    default:return tr({"Choose mode","Elige el modo","Tria el mode","Scegli modalità"});
  }
}

// An assistant opened over a watch face cannot push the regular settings
// stack. Draw the same picker in its own layer and keep the tap local.
struct VoicePicker {
  bool visible=false;
  VoiceMode pending=VoiceMode::Legacy;
  char host[104]={},fingerprint[9]={};
  void close(){visible=false;pending=VoiceMode::Legacy;host[0]=fingerprint[0]=0;}
  void open(const Status &s){
    close();
    if(!s.paired || s.review)return;
    snprintf(host,sizeof(host),"%s",s.host);
    snprintf(fingerprint,sizeof(fingerprint),"%s",s.fingerprint);
    visible=true;
  }
  bool current(const Status &s) const {
    return visible && s.paired && !s.review && !strcmp(host,s.host) && !strcmp(fingerprint,s.fingerprint);
  }
  void update(const Status &s){
    if(!current(s) || dp_locked || Mica::locked || Mica::closing){close();return;}
    if(pending==VoiceMode::Legacy){
      for(int i=0;i<4;i++)if(tapped(CX,117+64*i,302,54))pending=modes[i];
      if(tapped(CX,378,205,52))close();
    }else if(tapped(148,334,150,60))pending=VoiceMode::Legacy;
    else if(tapped(318,334,150,60) && !s.thinking && !Phone::snapshot().streaming){
      Mica::Node::action(Mica::Node::Action::SetVoice,unsigned(pending));close();
    }
  }
  void layout(Layer &l,const Status &s) const {
    if(!current(s))return;
    if(pending==VoiceMode::Legacy){
      l.label(t_title,tr({"Voice","Voz","Veu","Voce"}),CX,55,TEXT,1,240);
      for(int i=0;i<4;i++){
        const bool active=s.voiceMode==modes[i];
        l.button(CX,117+64*i,302,54,voiceLabel(modes[i]),active?tint():CARD_HI,active?0x10201C:TEXT);
      }
      l.button(CX,378,205,52,tr({"Back","Volver","Torna","Indietro"}),CARD_HI,tint());
      return;
    }
    const bool local=pending==VoiceMode::Android;
    const bool busy=s.thinking || Phone::snapshot().streaming;
    l.label(t_title,voiceLabel(pending),CX,60,TEXT,1,267);
    l.label(t24,local?tr({"Phone required","Necesita el móvil","Cal el mòbil","Serve il telefono"}):
      tr({"Send audio · up to 15 s","Envía audio · hasta 15 s","Envia àudio · fins a 15 s","Invia audio · fino a 15 s"}),CX,130,TEXT,1,340);
    const char *detail=local?tr({"Only text goes to the VPS","Al VPS solo va texto","Al VPS només va text","Solo testo al VPS"}):
      pending==VoiceMode::Note?tr({"Chat · text reply","Chat · respuesta escrita","Xat · resposta escrita","Chat · risposta scritta"}):
      pending==VoiceMode::Realtime?tr({"Realtime voice provider","Proveedor de voz Realtime","Proveïdor de veu Realtime","Provider vocale Realtime"}):
      tr({"Transcription + chat","Transcripción y chat","Transcripció i xat","Trascrizione e chat"});
    l.label(t24,detail,CX,178,TEXT,1,380);
    l.label(t20,s.host,CX,228,tint(),1,380);
    l.label(t20,busy?tr({"Finish the turn first","Termina la pregunta","Acaba la pregunta","Concludi la domanda"}):
      local?"Pocket · Android":tr({"VPS and its provider","VPS y su proveedor","VPS i el seu proveïdor","VPS e provider"}),CX,270,busy?0xFFABA0:DIM,1,330);
    l.button(148,334,150,60,tr({"Cancel","Cancelar","Cancel·la","Annulla"}),CARD_HI,TEXT);
    l.button(318,334,150,60,tr({"Select","Elegir","Tria","Scegli"}),busy?CARD_HI:tint(),busy?DIM:0x10201C);
  }
};
} // namespace NodeScreen
