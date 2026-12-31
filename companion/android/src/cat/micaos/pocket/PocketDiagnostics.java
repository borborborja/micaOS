package cat.micaos.pocket;

import static cat.micaos.pocket.WatchDiagnostics.*;
import static cat.micaos.pocket.DebugLog.Step;

final class PocketDiagnostics {
  private static final Step[] codes=Step.values();
  private static String failure(int v){
    return pick(v,"altre error","DNS","temps esgotat","TLS","permís","node OpenClaw","Mica Pont","entrada o sortida","configuració o resposta","cancel·lació");
  }
  static String mode(int v){return pick(v,"Android local","OpenClaw al VPS","Whisper al pont","OpenClaw Realtime");}
  static String options(int v){return bits(v,"dictat VPS","dictat pont","llegir resposta","memòria");}
  static String voice(int v){
    return "Veu · "+bits(v,"autoritzada en aquesta Mica","permís de micròfon","gravant al mòbil","llegir resposta")+
      ", dictat="+mode((v>>4)&3)+", assistent="+pick(v>>6,Brain.providers);
  }
  static String describe(DebugLog.Row row){
    int v=row.value;
    switch(codes[row.id]){
      case ENABLE:return v==1?"Registre activat":"Registre aturat";
      case BOOT:return "Procés de Pocket reiniciat";
      case MARK:return "★ MARCA DE L’ERROR";
      case FOREGROUND:return "Pocket visible";
      case BACKGROUND:return "Pocket en segon pla";
      case LINK_START:return "Cerca Bluetooth iniciada";
      case LAN_STATE:return "Wi-Fi local · "+pick(v,"sense xarxa al mòbil","sense anunci de la Mica",
          "no s’ha obert la connexió","no s’ha pogut verificar l’enllaç","sessió interrompuda",
          "permís de xarxa no disponible","canvi de canal ajornat");
      case CHANNEL:return v==2?"Enllaç amb la Mica per Wi-Fi local":"Enllaç amb la Mica per Bluetooth";
      case SCAN_FAILED:return "Error de cerca BLE · "+v;
      case PAIR:return "Vinculació iniciada · vincle Android previ="+yes(v==1);
      case PAIR_FAILED:return "Vinculació interrompuda";
      case BOND:return "Vincle Android · "+pick(v-10,"cap","en curs","desat");
      case MTU:return v<0?"Error de MTU · "+(-v):"MTU · "+v;
      case SERVICES:return "Serveis BLE · estat "+v;
      case SUBSCRIBE:return "Subscripció GATT · estat "+v;
      case CONNECTED:return "Enllaç verificat · "+pick(v,"complet","bloquejat","només còpies");
      case LOST:return "Enllaç perdut · estat "+v;
      case RETRY:return "Reconnexió prevista en "+v+" ms";
      case DISCONNECT:return "Desconnexió manual";
      case LOCK:return "Bloqueig de la Mica="+yes(v!=0);
      case WRITE_ERROR:return "Error d’escriptura GATT · "+v;
      case DIAG_FAILURE:return "Lectura del diagnòstic · "+(v==-1?"temps esgotat":"rebutjada, estat "+v);
      case DIAG_RESUME:return "Nou registre de la Mica";
      case WATCH_STOP:return "Registre de la Mica inactiu";
      case WATCH_GAP:return "Esdeveniments sobreescrits abans de recollir-los · "+v;
      case VOICE_START:return "Inici de veu rebut · "+pick(v&3,Main.languages)+" · "+(v>=4?"només text":"veu i text");
      case VOICE_CONFIG:return voice(v);
      case BLOCKED:return "Veu bloquejada · "+pick(v,"desconegut","cal obrir Pocket","inici de veu invàlid","gravació en curs al mòbil",
        "veu del canell no autoritzada per a aquesta Mica","falta el permís de micròfon d’Android","torn cancel·lat","mode de veu pendent o diferent");
      case FIRST_AUDIO:return "Primer paquet de veu descodificat";
      case BAD_FRAME:return "Paquet de veu rebutjat · "+pick(v,"desconegut","sense inici","més de 15 s","format o seqüència");
      case VOICE_MS:return "Àudio rebut · "+v+" ms";
      case VOICE_END:return "Fi de veu · "+pick(v,"rebut","sense inici","paquet perdut o invàlid","massa curt (≤100 ms)","error comunicat per la Mica");
      case VOICE_MISSED:return "Enllaç interromput durant la veu · rebuts "+v+" ms";
      case CANCEL:return "Torn interromput · "+(v==1?"Mica":"Pocket");
      case RECOGNIZE:return (v>=4?"Idioma de Pocket · ":"Idioma de dictat · ")+pick(v%4,Main.languages);
      case ENGINE:return "Reconeixedor local · "+pick(v,"micròfon del mòbil","en directe","àudio complet");
      case READY:return "Reconeixedor preparat";
      case SOUND:return "Android ha detectat l’inici de veu";
      case ASR_ERROR:return "Error del reconeixedor · "+(v<0?failure(-1-v):v+" ("+pick(v,"desconegut","temps de xarxa","xarxa","àudio",
        "servidor","client","temps sense veu","sense coincidència","ocupat","permís","massa peticions","servidor desconnectat",
        "idioma incompatible","idioma no disponible","consulta de suport","descàrrega del model")+")");
      case ASR_DONE:return "Reconeixement local · "+pick(v,"sense text","text obtingut","error");
      case ASR_FALLBACK:return "Reintent amb àudio complet · "+pick(v,"desconegut","sense flux","flux incompatible","final prematur","cap resultat");
      case SERVICE_VOICE:return "Veu amb el servei de Pocket · "+(v==0?"Mica Pont":NodeVoice.name(v));
      case PHONE_POWER:return "Mòbil · pantalla "+((v&1)!=0?"encesa":"apagada")+
        ((v&2)!=0?", bloquejat":", desbloquejat")+((v&4)!=0?", en repòs profund":"")+
        ((v&8)!=0?", sense optimització":", amb optimització")+((v&16)!=0?", CPU reservada":"")+
        ((v&32)!=0?", restricció en segon pla":"");
      case LINK_RESTORE:return "Servei de connexió · "+pick(v,"inici pendent","reinici d’Android","Pocket actualitzat","servei recuperat","inici no permès");
      case NODE_RETRY:return "OpenClaw · reprenent la connexió sense repetir la pregunta";
      case NOTE_WHISPER:return "Whisper al mòbil · "+pick(v,"inici","baixada del model","transcripció feta","error","cancel·lat","model instal·lat","veu del canell");
      case NODE_VOICE:return "Veu del node · "+NodeVoice.name(v);
      case NOTE_SENT:return "Enviament de nota al xat · "+v+" ms";
      case NOTE_ACCEPTED:return "OpenClaw ha acceptat la nota de veu";
      case NOTE_RESULT:return "Resposta a la nota · "+pick(v,"sense text","text rebut","temps exhaurit");
      case DICTATE:return "Transcripció iniciada · "+(v==1?"OpenClaw al VPS":"Whisper al pont");
      case TRANSCRIPT:return "Transcripció rebuda";
      case DICTATE_ERROR:return "Error de transcripció · "+failure(v);
      case REALTIME:return "OpenClaw Realtime · "+(v==1?"Mica":"mòbil");
      case LOCAL:return "Acció local";
      case ASK:return "Consulta · "+pick(v,Brain.providers);
      case ANSWER:return "Resposta rebuda · "+pick(v,Brain.providers);
      case ASK_ERROR:return "Error de consulta · "+failure(v);
      case TTS:return "Síntesi de veu · "+pick(v,"per al canell","al mòbil","preparada","no disponible");
      case REPLY:return "Resposta a la cua BLE · "+(v==1?"veu":"text");
      case SPEECH_END:return "Torn acabat · final enviat a la Mica="+yes(v==1);
      case NODE:return "Node OpenClaw · "+pick(v,"inactiu","obrint el node","obrint el xat","registrat","xat preparat","pendent d’aprovació",
        "accés denegat","protocol incompatible","connexió perduda","desconegut","un altre mòbil","memòria","error","codi caducat",
        "petició rebuda a la Mica","buit","en pausa","rebutjat","enviant la petició a la Mica",
        "sense confirmació de recepció","cancel·lat al rellotge","bloqueig durant la vinculació",
        "Bluetooth perdut durant la vinculació","confirmat al rellotge","node aprovat, xat pendent d’aprovació",
        "registrat sense xat, cal recuperar l’accés");
      case TALK_CHECK:case TALK_RESULT:
        return (codes[row.id]==DebugLog.Step.TALK_CHECK?"Prova de Talk sense àudio · ":"Dictat de Talk · ")+
          pick(v,"disponible","transcripció rebuda","sense proveïdor","servei no disponible","accés denegat",
            "format incompatible","sense veu","error de sessió","temps exhaurit");
      case USB:return "USB · "+pick(v,"actualització","format","instal·lació nova","escriptura verificada");
      case USB_FAILURE:return "Error USB al "+v+" %";
      case STUDIO:return "Taller · operació "+v;
      case STUDIO_ERROR:return "Taller · paquet rebutjat";
      case TRANSFER:return "Transferència · "+pick(v,"desconegut","inici","completada","interrompuda");
      case APP_SETTINGS:return "Canvi d’assistent · "+pick(v,Brain.providers);
      case VOICE_FLAGS:return "Opcions · "+options(v);
      case FRAME_COUNT:return "Paquets de veu descodificats · "+v;
      case PCM_PEAK:return "Pic descodificat · "+v+"/32768";
      case NO_ENGINE:return "Android no disposa de reconeixedor local";
      case ASR_TIMEOUT:return "Temps esgotat al reconeixedor local";
      case PIPE_FAILED:return "S’ha tallat el canal d’àudio del reconeixedor";
      case DECODE_FAILED:return "No s’ha obtingut cap transcripció local";
      case VOICE_UI:return "Veu del canell autoritzada";
      case VOICE_DISABLED:return "Autorització de veu retirada";
      case HTTP_STATUS:return "Resposta HTTP · "+v;
      case RECORDING:return "Gravadora del mòbil activa="+yes(v==1);
      case NOTE_PLAYER:return "Reproducció al mòbil · "+pick(v,"sol·licitada","iniciada","en pausa","salt","aturada","completada","avança");
      case NOTE_ERROR:return "Error de reproducció · "+pick(v,"desconegut","sense fitxer","lectura o format","sortida ocupada","sense progrés");
      case NOTE_ROUTE:return "Sortida del mòbil · "+pick(v,"pendent","volum a zero","altaveu","externa");
      case CALENDAR:return "Agenda · "+pick(v,"enviant","confirmada","no confirmada");
      default:return "Esdeveniment #"+row.id;
    }
  }
}
