package cat.micaos.pocket;

import android.Manifest;
import android.app.AlertDialog;
import android.content.pm.PackageManager;
import android.speech.SpeechRecognizer;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.view.View;
import static cat.micaos.pocket.Main.*;

/** Explain the three separate decisions without connecting or granting any on a user's behalf. */
final class VoiceSetup {
  private final Main ui;
  private LinearLayout pane;
  private LinearLayout report;
  private TextView message;
  private View debug;
  private boolean local;
  private String last="";
  VoiceSetup(Main ui){this.ui=ui;}
  void checkEngine(){
    try{local=SpeechRecognizer.isOnDeviceRecognitionAvailable(ui);}
    catch(RuntimeException ignored){local=false;}
    refresh();
  }
  private int provider(){return ui.prefs.getInt("provider",0);}
  private boolean mic(){return ui.checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED;}
  private boolean authorized(){return ui.link.authorized(VOICE_PEER);}
  private boolean nodeReady(){return ui.link.node.chatReady();}
  private boolean watch(){return !ui.link.peer().isEmpty()&&!ui.link.watchLocked;}
  // See Phone::VoiceGate. This indicates readiness, never an authorization.
  int gate(){
    if(ui.link.node.active()&&!nodeReady())return ui.link.node.chatApproval()?3:ui.link.node.chatRecovery()?7:2;
    if(ui.link.node.selectingVoice()||ui.link.node.selectingAgent())return 2;
    if(ui.link.node.active()&&ui.link.node.profiles.external()&&!ui.link.node.profiles.matches(ui.prefs))return 8;
    if(ui.link.missingVoiceModel()||!ui.nativeSpeech()&&!local)return 4;
    if(!authorized())return 5;
    if(!ui.nativeSpeech()&&!mic())return 6;
    return 1;
  }
  String summary(){
    if(provider()==0)return "Tria un assistent · Només ordres locals";
    if(!watch())return ui.link.watchLocked?"Desbloqueja la Mica":"Connecta la Mica per comprovar la veu";
    if(ui.link.node.chatRecovery())return "Node vinculat · Recupera el xat";
    if(ui.link.node.active()&&!nodeReady())return ui.link.node.chatApproval()?
      "Node aprovat · Aprova el xat al VPS":"Revisa la connexió amb OpenClaw";
    if(ui.link.node.active()&&ui.link.node.profiles.external()&&!ui.link.node.profiles.matches(ui.prefs))
      return "Revisa el perfil de Pocket";
    if(ui.link.missingVoiceModel())return "Falta el model de Whisper al mòbil";
    if(!ui.nativeSpeech()&&!local)return "Falta el reconeixement de veu";
    if(!authorized())return "Activa la veu en aquesta Mica";
    if(!ui.nativeSpeech()&&!mic())return "Permet el micròfon del mòbil";
    if(ui.link.node.active())return ui.link.node.profiles.name()+" · "+
      (ui.link.node.usesNode()?NodeVoice.name(ui.link.node.voiceMode()):"Via Pocket");
    return Brain.providers[provider()]+" · Veu autoritzada";
  }
  void choose(){
    ClawNode node=ui.link.node;
    if(!nodeReady()||!node.usesNode()||node.selectingVoice()||node.selectingAgent()){
      ui.status("Connecta la Mica i espera que el xat estigui disponible.");return;
    }
    final String origin=node.display(),id=ui.prefs.getString(ClawNode.ID,""),peer=ui.link.peer();
    final AgentProfiles target=node.profiles;
    int[] modes={NodeVoice.NOTE,NodeVoice.REALTIME,NodeVoice.DICTATION,NodeVoice.ANDROID};
    String[] options={"Nota de veu · resposta escrita","Realtime · veu del VPS","Dictat Talk · veu a text","Dictat d’Android · local"};
    int selected=-1;
    if(!node.defaultVoice())for(int i=0;i<modes.length;i++)if(modes[i]==node.voiceMode())selected=i;
    new AlertDialog.Builder(ui).setTitle("Veu amb OpenClaw")
      .setSingleChoiceItems(options,selected,(d,index)->{
        d.dismiss();
        final int choice=modes[index];
        boolean whisper=choice==NodeVoice.NOTE&&ui.prefs.getBoolean(WhisperNotes.FOR_WATCH,false);
        String detail=whisper?"Whisper transcriu al mòbil i envia només el text al xat d’OpenClaw. Reps la resposta escrita.":NodeVoice.detail(choice);
        String what=choice==NodeVoice.ANDROID?"":whisper?
          "\n\nSense Pocket, si la Mica es connecta directament per Wi-Fi, "+origin+" rebrà l’àudio i el pot conservar.":
          "\n\nL’àudio (màxim 15 s) arribarà a "+origin+
          " i al servei que hi tinguis configurat. Pot quedar desat al servidor.";
        String where=node.voiceOnWatch()?"El canvi també es desarà a la Mica.":
          "Només per a Pocket. Actualitza la Mica per triar també al rellotge.";
        ui.dialog(NodeVoice.name(choice),detail+what+"\n\n"+where,"Tria aquest mode",()->{
          if(!nodeReady()||!node.usesNode()||target!=node.profiles||!origin.equals(node.display())||
             !id.equals(ui.prefs.getString(ClawNode.ID,""))||!peer.equals(ui.link.peer())){
            ui.status("Ha canviat la connexió. Revisa el node.");return;
          }
          if(!node.chooseVoice(choice)){ui.status("Acaba primer la pregunta i torna-ho a provar.");return;}
          ui.refreshVoiceState();
        });
      }).setNegativeButton("Cancel·la",null).show();
  }

  void attach(LinearLayout parent){
    pane=ui.put(parent,ui.group(LinearLayout.VERTICAL),0);last="";
    checkEngine();
  }
  void detach(){pane=report=null;message=null;debug=null;}
  void progress(){
    if(report==null)return;
    Link link=ui.link;
    VoiceProgress step=link.voiceProgress;
    boolean visible=step!=null && watch();
    report.setVisibility(visible?View.VISIBLE:View.GONE);
    if(!visible){message.setText("");return;}
    String time=android.text.format.DateFormat.getTimeFormat(ui).format(new java.util.Date(link.voiceTime));
    String duration=link.voiceMillis>0?String.format(java.util.Locale.forLanguageTag("ca")," · %.1f s",link.voiceMillis/1000f):"";
    message.setText("Últim intent · "+time+duration+"\n"+(link.voiceInBackground?"En segon pla · ":"")+step.description);
    message.setTextColor(step.warning?PEACH:MINT);
    debug.setVisibility(step.warning?View.VISIBLE:View.GONE);
  }
  void refresh(){
    if(pane==null)return;
    Link link=ui.link;
    ClawNode node=link.node;
    boolean authorized=authorized(),saved=ui.prefs.contains(VOICE_PEER);
    boolean mic=mic(),remote=ui.nativeSpeech(),here=watch(),nodeUp=nodeReady();
    boolean keeping=WristService.keeping(link)&&link.authorized(Link.ALWAYS);
    boolean optimized=WristPower.optimized(ui),restricted=WristPower.restricted(ui);
    int provider=provider();
    String key=link.channel()+"|"+provider+"|"+here+"|"+link.watchLocked+"|"+node.status+"|"+nodeUp+"|"+node.confirming()+"|"+
      local+"|"+remote+"|"+mic+"|"+authorized+"|"+saved+"|"+ui.ttsReady()+"|"+node.checkingVoice()+"|"+node.lastVoiceCheck()+"|"+
      node.voiceMode()+"|"+node.selectingVoice()+"|"+node.voiceOnWatch()+"|"+node.defaultVoice()+"|"+
      node.profiles.revision+"|"+node.selectingAgent()+"|"+node.profiles.current+"|"+gate()+"|"+
      (link.installed!=null?link.installed.title():"")+"|"+keeping+"|"+optimized+"|"+restricted+"|"+
      SpeechLanguages.read(ui.prefs).wire()+"|"+link.spokenLanguages().wire()+"|"+link.languageControl+"|"+link.localNote();
    if(key.equals(last))return;
    last=key;
    pane.removeAllViews();
    ui.label(pane,"Assistent i veu",27,INK);
    boolean agent=provider!=0&&(!node.active()||nodeUp);
    final int next=gate();
    String channel=here?"Mica · "+link.channel():link.watchLocked?"Desbloqueja la Mica per comprovar els permisos.":"Connecta la Mica per autoritzar la veu.";
    ui.label(pane,here&&agent?channel+" · "+(next==1?"Veu a punt":summary()):channel,15,here&&(!agent||next==1)?MINT:PEACH);
    report=ui.put(pane,ui.group(LinearLayout.VERTICAL),8);
    report.setBackground(ui.shape(CARD,17));report.setPadding(ui.dp(15),ui.dp(6),ui.dp(15),ui.dp(12));
    message=ui.label(report,"",15,INK);
    message.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    debug=ui.button(report,"Obre el diagnòstic",INK,()->ui.openDiagnostics(true));
    progress();
    if(!here)ui.button(pane,"Torna al rellotge",INK,ui::openWatch);
    else if(agent){
      if(next==5&&!saved)ui.button(pane,"Activa la veu en aquesta Mica",MINT,()->ui.shareWithWatch(true));
      else if(next==5)ui.button(pane,"Revisa els permisos",MINT,()->ui.openAssistantOptions(1,false));
      else if(next==6)ui.button(pane,"Permet el micròfon del mòbil",MINT,ui::allowLocalMic);
      else if(next==4&&node.usesNode()&&!ui.link.missingVoiceModel())ui.button(pane,"Tria un mode de veu del servidor",MINT,this::choose);
      else if(next==8&&node.offersProfiles())ui.button(pane,"Revisa els perfils",MINT,()->AgentPicker.edit(ui));
      else if(next==1&&link.installed!=null&&link.installed.supports(15)){
        ui.label(pane,"Toca el micròfon de la Mica, espera «Escoltant», parla i toca «Envia». També pots mantenir premut el nom i deixar-lo anar per enviar.",15,INK);
        if(link.installed.supports(19))
          ui.label(pane,"Al rellotge, toca l’engranatge de l’assistent i tria «Xat continu». Llisca per llegir els missatges i toca «Parla» per continuar.",15,MINT);
        else if(link.installed.pocketOtaAvailable()){
          ui.label(pane,"La Mica té la beta "+link.installed.beta+". Actualitza el rellotge per veure la resposta directament al xat, fins i tot mentre sona la veu.",15,PEACH);
          ui.button(pane,"Comprova micaOS "+UsbFirmware.VERSION+" · OTA",MINT,ui::checkPocketUpdate);
        }
      }
    }
    if(node.offersProfiles())AgentPicker.buttons(ui,pane);
    if(here&&agent&&authorized)lockedPhone(remote,keeping,optimized,restricted,next);
    LinearLayout ai=block("1  ·  Assistent",agent);
    if(provider==0){
      ui.label(ai,"Sense enviament. Pocket pot fer ordres locals, però les preguntes no arriben a cap agent.",15,INK);
      ui.button(ai,"Configura OpenClaw com a node",MINT,()->ui.openAssistantOptions(0,true));
      ui.button(ai,"Tria un altre assistent",INK,()->ui.openAssistantOptions(0,false));
    }else{
      ui.label(ai,node.active()&&node.profiles.external()?node.profiles.name():Brain.providers[provider],17,INK);
      if(node.active())ui.label(ai,node.status,15,nodeUp?MINT:PEACH);
      if(!node.offersProfiles()&&nodeUp)ui.label(ai,"Per triar agents, actualitza també el rellotge.",14,MUTED);
      if(node.chatRecovery())ui.button(ai,"Recupera el xat",MINT,ui::recoverChat);
      if(agent)ui.button(ai,"Prova el xat escrit",INK,ui::openChat);
      ui.button(ai,node.active()&&!nodeUp?"Revisa el node OpenClaw":"Ajustos de l’assistent",
        agent||node.chatRecovery()?INK:MINT,()->ui.openAssistantOptions(0,false));
    }

    NodeDictation.Result check=node.lastVoiceCheck();
    boolean service=check==null||check==NodeDictation.Result.AVAILABLE||check==NodeDictation.Result.TRANSCRIBED||
      check==NodeDictation.Result.EMPTY;
    boolean canDictate=remote?(!ui.link.missingVoiceModel()&&(!node.dictationEnabled()||service)):local&&mic;
    LinearLayout speech=block(node.usesNode()?"2  ·  Veu amb OpenClaw":"2  ·  Dictat",canDictate);
    LanguagePicker.button(ui,speech,false);
    SpeechLanguages mobile=SpeechLanguages.read(ui.prefs);
    if(!mobile.wire().equals(link.spokenLanguages().wire()))
      ui.label(speech,"Aquests són els idiomes del canell. Al mòbil fas servir "+mobile.label()+".",14,MUTED);
    if(ui.link.missingVoiceModel()){
      ui.label(speech,"Falta el model de Whisper. Pocket no enviarà l’àudio al servidor si falla la transcripció local.",15,PEACH);
      ui.button(speech,"Torna a baixar Whisper · 190 MB",MINT,ui::installVoiceWhisper);
    }
    if(nodeUp&&node.usesNode()){
      ui.button(speech,node.selectingVoice()?"Desant el mode a la Mica…":"Mode · "+NodeVoice.name(node.voiceMode())+"  ›",MINT,this::choose);
      if(node.voiceMode()==NodeVoice.NOTE)
        ui.button(speech,link.localNote()?"Transcripció · Whisper al mòbil  ›":"Transcripció · OpenClaw  ›",SKY,ui::chooseNoteEngine);
      ui.label(speech,link.localNote()?"Pocket envia només el text a l’agent. Sense Pocket, la Mica utilitza el dictat del servidor.":
        node.defaultVoice()?"Amb Pocket ara fas servir "+NodeVoice.name(node.voiceMode())+
        ". Sense el mòbil, la Mica utilitza Dictat Talk. Tria un mode per desar-lo als dos dispositius.":
        NodeVoice.detail(node.voiceMode()),15,INK);
      if(node.voiceMode()!=NodeVoice.NOTE)ui.label(speech,"Per enviar àudio i rebre text sense Realtime, tria Nota de veu.",14,MUTED);
      if(!node.voiceOnWatch())ui.label(speech,"Actualitza la Mica per sincronitzar el mode.",14,PEACH);
    }
    String message=remote?node.active()?"":"Veu a través de Mica Pont.":
      !local?"Android no ofereix reconeixement de veu local en aquest mòbil.":
      mic?"Reconeixedor local d’Android disponible.":"Falta el permís de micròfon d’Android per al dictat local.";
    if(!message.isEmpty())ui.label(speech,message,15,INK);
    if(nodeUp&&node.usesNode()&&node.voiceMode()==NodeVoice.DICTATION){
      if(node.checkingVoice())ui.label(speech,"Comprovant Talk al VPS…",15,MINT);
      else{
        if(check!=null)ui.label(speech,check.hint,15,service?MINT:PEACH);
        ui.button(speech,"Comprova el dictat del VPS",check==null&&!local?MINT:INK,()->{
          if(!node.checkVoice())ui.status("Espera que el xat estigui lliure i torna-hi.");
        });
        ui.label(speech,"Obre i tanca una sessió de Talk sense activar el micròfon ni enviar àudio.",14,MUTED);
      }
    }
    if(!remote&&!local&&!node.usesNode()){
      ui.label(speech,provider==PocketRelay.INDEX?"Pots activar Whisper al pont si hi tens el dictat configurat.":
        "Pots instal·lar un reconeixedor local compatible o utilitzar el dictat d’un node OpenClaw o de Mica Pont.",14,MUTED);
    }
    if(!remote&&local&&!mic&&authorized&&(!here||!agent||next!=6))ui.button(speech,"Permet el micròfon",MINT,ui::allowLocalMic);
    ui.button(speech,"Ajustos de veu",!nodeUp&&!canDictate&&agent?MINT:INK,()->ui.openAssistantOptions(1,false));

    LinearLayout permission=block("3  ·  Permís del rellotge",authorized);
    ui.label(permission,!here?"L’autorització és específica de cada Mica.":authorized?
      "Aquesta Mica té permís per enviar les preguntes de veu a Pocket.":
      saved?"Hi ha una altra Mica autoritzada. Retira primer el seu permís a Ajustos de veu.":
      "Encara no has autoritzat aquesta Mica. Si canvies d’assistent, caldrà tornar-la a autoritzar.",15,INK);
    if(here&&!saved&&!node.selectingVoice()&&(!agent||next!=5))ui.button(permission,"Activa la veu en aquesta Mica",canDictate?MINT:INK,()->ui.shareWithWatch(true));
    if(here&&saved&&!authorized&&(!agent||next!=5))ui.button(permission,"Revisa els permisos",INK,()->ui.openAssistantOptions(1,false));
    if(here&&authorized&&canDictate){
      if(link.installed==null||!link.installed.supports(15))ui.label(permission,link.installed!=null&&link.installed.supports(14)?
        "A l’inici, mantén premut el botó del micròfon amb el nom. Parla quan digui «Escoltant» i deixa’l anar. Continua amb el micròfon del xat.":
        "Obre Assistent al rellotge. Mantén premuda la mascota, espera que digui «Escoltant», parla i deixa-la anar.",15,MINT);
      if(!ui.ttsReady()&&(!node.active()||node.dictationEnabled()||!remote)&&(provider!=PocketRelay.INDEX||!remote))
        ui.label(permission,"Si no sents la resposta, consulta el xat i revisa la síntesi de veu del mòbil.",14,MUTED);
    }
  }
  private void lockedPhone(boolean remote,boolean keeping,boolean optimized,boolean restricted,int next){
    boolean ready=keeping&&remote&&next==1&&!restricted;
    LinearLayout box=block("Amb el mòbil bloquejat",ready);
    if(!remote){
      ui.label(box,"El dictat d’Android necessita Pocket obert. Amb el mòbil bloquejat pots triar Nota de veu amb Whisper a Pocket o fer servir el dictat del servidor.",15,INK);
      if(ui.link.node.usesNode()&&next!=4)ui.button(box,"Tria el mode de veu",INK,this::choose);
      return;
    }
    if(!keeping){
      ui.label(box,"Mantén la connexió amb la Mica encara que tanquis Pocket. Android mostrarà una notificació per aturar-la.",15,INK);
      ui.button(box,"Activa Sempre connectada",MINT,ui::background);
      return;
    }
    if(restricted){
      ui.label(box,"Android limita Pocket en segon pla. A Bateria, permet l’activitat sense restriccions.",15,INK);
      ui.button(box,"Revisa la bateria",MINT,()->ui.backgroundSettings(true));
      return;
    }
    ui.label(box,ready?"Desbloqueja només la Mica i toca el micròfon. Pots deixar el mòbil amb la pantalla apagada.":
      "L’enllaç està actiu. Acaba de preparar la veu abans de provar-la.",15,INK);
    if(optimized){
      ui.label(box,"En repòs profund, Android pot aturar la xarxa. Permetre l’ús de bateria sense restriccions ho pot evitar, però pot augmentar el consum.",14,MUTED);
      ui.button(box,"Evita pauses d’Android",INK,()->ui.backgroundSettings(true));
    }
  }
  private LinearLayout block(String title,boolean ok){
    LinearLayout box=ui.put(pane,ui.group(LinearLayout.VERTICAL),12);
    box.setPadding(ui.dp(17),ui.dp(11),ui.dp(17),ui.dp(16));
    box.setBackground(ui.shape(CARD,20));
    ui.label(box,title,19,ok?MINT:PEACH);
    return box;
  }
}
