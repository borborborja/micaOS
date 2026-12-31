package cat.micaos.pocket;

import android.Manifest;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.PowerManager;
import android.speech.SpeechRecognizer;
import java.time.Instant;
import java.time.ZoneOffset;
import java.time.format.DateTimeFormatter;
import java.util.*;
import static cat.micaos.pocket.DebugLog.*;
import static cat.micaos.pocket.WatchDiagnostics.*;

// Do not dump preferences, logcat, exception messages, editable values or
// network responses. Only known enums, counts, permission and presence bits.
final class DiagnosticReport {
  private static final DateTimeFormatter UTC=DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm:ss.SSS",Locale.ROOT)
    .withZone(ZoneOffset.UTC);
  private static String stamp(long t){return UTC.format(Instant.ofEpochMilli(t));}
  private static boolean granted(Main ui,String k){return ui.checkSelfPermission(k)==PackageManager.PERMISSION_GRANTED;}
  private static int mode(Main ui){
    Brain b=new Brain(ui.prefs);
    return ui.link.node.remoteVoice()?1:b.realtime()?3:b.relaySpeech()?2:0;
  }
  static void noteConfig(Main ui){
    int flags=(ui.link.authorized(Main.VOICE_PEER)?1:0)|(granted(ui,Manifest.permission.RECORD_AUDIO)?2:0)|
      (Capture.active?4:0)|(ui.prefs.getBoolean("read",true)?8:0)|(mode(ui)<<4)|(ui.prefs.getInt("provider",0)<<6);
    record(Step.VOICE_CONFIG,flags);
    if(ui.link.node.active())record(Step.NODE_VOICE,ui.link.node.voiceMode());
    record(Step.VOICE_FLAGS,DebugLog.options(ui.prefs));
  }
  private static String authorization(Link link,String key){
    String value=link.prefs.getString(key,"");
    if(value.isEmpty())return "no";
    if(!link.connected)return Link.allowed(value,link.prefs.getString("paired",""))?"desada per a l’última Mica":"una altra Mica";
    return link.authorized(key)?"sí":"una altra Mica";
  }
  private static String present(SharedPreferences p,String key){return yes(!p.getString(key,"").isEmpty());}
  private static String config(Main ui){
    SharedPreferences p=ui.prefs;
    Link l=ui.link;
    String version="desconeguda",engine="desconegut",battery="desconeguda";
    try{
      PackageInfo info=ui.getPackageManager().getPackageInfo(ui.getPackageName(),0);
      version=info.versionName+" ("+info.getLongVersionCode()+")";
    }catch(PackageManager.NameNotFoundException ignored){}
    try{engine=yes(SpeechRecognizer.isOnDeviceRecognitionAvailable(ui));}catch(RuntimeException ignored){}
    try{battery=yes(ui.getSystemService(PowerManager.class).isIgnoringBatteryOptimizations(ui.getPackageName()));}catch(RuntimeException ignored){}
    int mode=mode(ui);
    return "Mica Pocket "+version+" · Android API "+Build.VERSION.SDK_INT+"\n"+
      "Firmware comunicat="+(l.installed==null?"desconegut":l.installed.title())+"\n"+
      "Idiomes de veu="+SpeechLanguages.read(p).codes()+", canell="+(l.languageControl?l.spokenLanguages().codes():"—")+
      ", Whisper local="+yes(WhisperNotes.installed(ui))+", transcripció al mòbil="+yes(l.localNote())+
      ", assistent="+pick(p.getInt("provider",0),Brain.providers)+
      ", dictat del canell="+PocketDiagnostics.mode(mode)+"\n"+
      "Configuració desada · URL="+present(p,"url")+", model="+present(p,"model")+", clau="+present(p,"key")+
      ", pont="+present(p,"relay")+", node vinculat="+yes(l.node.paired())+"\n"+
      "Node · "+pick(l.node.diagnosticState(),"sense sessió","en pausa","connectant","registrat","xat preparat",
        "node aprovat, xat pendent d’aprovació","registrat sense xat, cal recuperar l’accés")+
      ", revisió pendent="+yes(l.node.confirming())+", associació="+authorization(l,ClawNode.PEER)+"\n"+
      (l.node.active()?"Mode de veu OpenClaw · "+NodeVoice.name(l.node.voiceMode())+"\n":"")+
      "Opcions · "+PocketDiagnostics.options(DebugLog.options(p))+"\n"+
      "Veu del canell autoritzada="+authorization(l,Main.VOICE_PEER)+", permís de micròfon="+yes(granted(ui,Manifest.permission.RECORD_AUDIO))+
      ", necessari per al dictat local del canell="+yes(mode==0)+"\n"+
      "Reconeixedor local disponible="+engine+", síntesi inicialitzada="+yes(ui.ttsReady())+", gravadora activa="+yes(Capture.active)+"\n"+
      (l.connected||l.limited()?l.channel():"Enllaç")+" · connectat="+yes(l.connected)+", limitat="+yes(l.limited())+", bloqueig conegut="+yes(l.watchLocked)+
      ", cerca o reconnexió="+yes(l.busy())+", esperant="+yes(l.waiting)+", permanent="+yes(l.permanent())+
      ", servei en segon pla="+yes(WristService.keeping(l))+"\n"+
      "Mòbil · activitat en segon pla restringida="+yes(WristPower.restricted(ui))+
      ", veu remota amb el mòbil bloquejat="+yes(WristService.keeping(l)&&l.authorized(Link.ALWAYS)&&
        ui.nativeSpeech()&&ui.voiceSetup.gate()==1&&!l.watchLocked&&!Capture.active&&!WristPower.restricted(ui))+"\n"+
      "Wi-Fi amb USB · mòbil autoritzat="+yes(l.lan.allowed())+(l.lan.supported?
        ", activada="+yes(l.lan.enabled)+", llindar="+l.lan.level+" %, xarxes de confiança="+l.lan.trustedCount+
        ", USB="+yes((l.lan.flags&128)!=0)+", nivell assolit="+yes((l.lan.flags&1)!=0)+
        ", xarxa actual autoritzada="+yes(l.lan.zone!=0)+", servei preparat="+yes((l.lan.flags&4)!=0)+
        ", Bluetooth primer="+yes(!l.lan.first()):", sense lectura actual del rellotge")+
      ", enllaç local actiu="+yes(l.wifi())+"\n"+
      "Permisos · cerca BLE="+yes(granted(ui,Manifest.permission.BLUETOOTH_SCAN))+", connexió BLE="+yes(granted(ui,Manifest.permission.BLUETOOTH_CONNECT))+
      ", notificacions="+yes(granted(ui,Manifest.permission.POST_NOTIFICATIONS))+", calendari="+yes(granted(ui,Manifest.permission.READ_CALENDAR))+
      ", excepció d’estalvi de bateria="+battery+"\n"+
      "Notificacions · accés concedit="+yes(WakeMirror.allowed(ui))+", servei actiu="+yes(Alerts.listener()!=null)+
      ", apps triades="+p.getStringSet("allowed",Collections.emptySet()).size()+", accions compatibles="+yes(l.notices.capable())+
      ", text="+yes(p.getBoolean("details",false))+", imatges="+yes(p.getBoolean(AlertMirror.PICTURES,false))+
      ", resposta="+yes(p.getBoolean(AlertMirror.ANSWER,false))+", esborrat="+yes(p.getBoolean(AlertMirror.DELETE,false))+"\n"+
      "Autoritzacions · agenda automàtica="+authorization(l,AgendaSync.AUTO)+", notificacions="+authorization(l,Alerts.PEER)+
      ", despertador="+authorization(l,WakeAlarms.PEER)+", instal·lació USB en curs="+yes(UsbService.busy())+"\n";
  }
  static String describe(Row r){return r.watch?WatchDiagnostics.describe(r.id,r.value):PocketDiagnostics.describe(r);}
  private static boolean attempt(Row r){return r.watch&&(r.id==21||r.id==48||r.id==51);}
  // Observations, not a diagnosis. Do not equate delayed/missing data with
  // microphone failure. Show the most recent attempt separately for each side.
  static String voiceSummary(State s){
    Row touch=null,start=null,mic=null,levels=null,packets=null,problem=null,phone=null,answer=null,init=null,input=null,mode=null;
    for(Row r:s.rows){
      if(attempt(r)){touch=r;mic=levels=packets=problem=init=input=mode=null;}
      if(r.watch){
        if(r.id==25)mic=r;
        if(r.id==30)levels=r;
        if(r.id==31)packets=r;
        if(r.id==60 || r.id==63)init=r;
        if(r.id==64||r.id==65)input=r;
        if(r.id==67)mode=r;
        if(r.id==23||r.id==26||r.id==59||(r.id==35&&(r.value>=6&&r.value<=8||r.value>=10&&r.value<=13)))problem=r;
      }else{
        if(r.is(Step.VOICE_START)||(r.is(Step.BLOCKED)&&r.value==1)){start=r;phone=answer=null;}
        if(start!=null&&r.time-start.time<120000){
          if(r.is(Step.VOICE_MS)||r.is(Step.VOICE_MISSED))phone=r;
          if(r.is(Step.NOTE_SENT)||r.is(Step.NOTE_ACCEPTED)||r.is(Step.NOTE_RESULT)||
             r.is(Step.BLOCKED)||r.is(Step.DECODE_FAILED)||r.is(Step.ASK_ERROR)||r.is(Step.DICTATE_ERROR)||
             r.is(Step.NO_ENGINE)||r.is(Step.ANSWER)||r.is(Step.TRANSCRIPT)||(r.is(Step.VOICE_END)&&r.value!=0)||
             r.is(Step.ASR_ERROR)||r.is(Step.ASR_DONE)||r.is(Step.LOCAL))answer=r;
        }
      }
    }
    StringBuilder out=new StringBuilder("Últimes observacions de veu · hores UTC\n");
    if(touch==null&&mic==null&&problem==null)out.append("Mica · no consta cap intent en el tram recollit.\n");
    else{
      for(Row r:new Row[]{touch,mode,init,input,mic,levels,packets,problem})if(r!=null)out.append("Mica · ").append(stamp(r.time)).append(" · ").append(describe(r)).append('\n');
    }
    if(touch!=null && start!=null && touch.time-start.time>30000)
      out.append("Pocket · l’última captura rebuda és d’un intent anterior.\n");
    else if(start==null)out.append("Pocket · no consta cap inici de veu del canell en el tram recollit.\n");
    else{
      for(Row r:new Row[]{start,phone,answer})if(r!=null)out.append("Pocket · ").append(stamp(r.time)).append(" · ").append(describe(r)).append('\n');
    }
    return out.toString();
  }
  static String make(Main ui){
    State state=state();
    long now=System.currentTimeMillis();
    StringBuilder out=new StringBuilder("MICA · INFORME DE DIAGNÒSTIC / 1\n");
    out.append("Creat ").append(stamp(now)).append(" UTC · registre de Pocket ").append(state.collecting?"actiu":"aturat");
    if(state.since!=0)out.append(" · inici ").append(stamp(state.since));
    out.append("\n").append(ui.link.diagnostics.status()).append("\n");
    if(state.last!=0)out.append("Última lectura de la Mica ").append(stamp(state.last)).append(" UTC · fa ")
      .append(Math.max(0,now-state.last)/1000).append(" s. Les dades del rellotge arriben fins aquí.\n");
    out.append("Inclou ajustos tècnics i esdeveniments. Sense àudio, missatges, adreces ni secrets.\n\n")
      .append(voiceSummary(state)).append("\nPOCKET · en crear l’informe\n").append(config(ui))
      .append("\nMICA · última configuració recollida\n");
    if(state.config==null)out.append("Cap registre de la Mica disponible. Aquest informe només conté dades de Pocket.\n");
    else out.append(WatchDiagnostics.config(state.config,state.remoteTime));
    out.append("\nCRONOLOGIA · UTC · hora de la Mica estimada a partir de la recepció a Pocket\n")
      .append("Esdeveniments fora del límit local · Pocket ").append(state.droppedPhone).append(", Mica ").append(state.droppedWatch).append("\n");
    for(Row r:state.rows)out.append(stamp(r.time)).append(r.watch?"  Mica    ":"  Pocket  ").append(describe(r)).append('\n');
    return out.toString();
  }
}
