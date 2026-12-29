package cat.micaos.pocket;

import android.Manifest;
import android.content.pm.PackageManager;
import android.speech.SpeechRecognizer;
import android.widget.LinearLayout;
import static cat.micaos.pocket.Main.*;

/** Explain the three separate decisions without connecting or granting any on a user's behalf. */
final class VoiceSetup {
  private final Main ui;
  private LinearLayout pane;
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
  String summary(){
    if(provider()==0)return "Tria un assistent · Només ordres locals";
    if(!watch())return ui.link.watchLocked?"Desbloqueja la Mica":"Connecta la Mica per comprovar la veu";
    if(ui.link.node.active()&&!nodeReady())return "Revisa la connexió amb OpenClaw";
    if(!ui.nativeSpeech()&&!local)return "Falta el reconeixement de veu";
    if(!authorized())return "Activa la veu en aquesta Mica";
    if(!ui.nativeSpeech()&&!mic())return "Permet el micròfon del mòbil";
    return Brain.providers[provider()]+" · Veu autoritzada";
  }

  void attach(LinearLayout parent){
    pane=ui.put(parent,ui.group(LinearLayout.VERTICAL),0);last="";
    checkEngine();
  }
  void detach(){pane=null;}
  void refresh(){
    if(pane==null)return;
    Link link=ui.link;
    ClawNode node=link.node;
    boolean authorized=authorized(),saved=ui.prefs.contains(VOICE_PEER);
    boolean mic=mic(),remote=ui.nativeSpeech(),here=watch(),nodeUp=nodeReady();
    int provider=provider();
    String key=provider+"|"+here+"|"+link.watchLocked+"|"+node.status+"|"+nodeUp+"|"+node.confirming()+"|"+
      local+"|"+remote+"|"+mic+"|"+authorized+"|"+saved+"|"+ui.ttsReady();
    if(key.equals(last))return;
    last=key;
    pane.removeAllViews();
    ui.label(pane,"Assistent i veu",27,INK);
    ui.label(pane,here?"Mica connectada per Bluetooth":link.watchLocked?"Desbloqueja la Mica per comprovar els permisos.":"Connecta la Mica per autoritzar la veu.",15,here?MINT:PEACH);
    if(!here)ui.button(pane,"Torna al rellotge",INK,ui::openWatch);

    boolean agent=provider!=0&&(!node.active()||nodeUp);
    LinearLayout ai=block("1  ·  Assistent",agent);
    if(provider==0){
      ui.label(ai,"Sense enviament. Pocket pot fer ordres locals, però les preguntes no arriben a cap agent.",15,INK);
      ui.button(ai,"Configura OpenClaw com a node",MINT,()->ui.openAssistantOptions(0,true));
      ui.button(ai,"Tria un altre assistent",INK,()->ui.openAssistantOptions(0,false));
    }else{
      ui.label(ai,Brain.providers[provider],17,INK);
      if(node.active())ui.label(ai,node.status,15,nodeUp?MINT:PEACH);
      if(agent)ui.button(ai,"Prova el xat escrit",INK,ui::openChat);
      ui.button(ai,node.active()&&!nodeUp?"Revisa el node OpenClaw":"Ajustos de l’assistent",
        agent?INK:MINT,()->ui.openAssistantOptions(0,false));
    }

    boolean canDictate=remote||local&&mic;
    LinearLayout speech=block("2  ·  Dictat",canDictate);
    String message=remote?node.dictationEnabled()?"Transcripció al VPS amb OpenClaw.":"Veu a través de Mica Pont.":
      !local?"Android no ofereix reconeixement de veu local en aquest mòbil.":
      mic?"Reconeixedor local d’Android disponible.":"Falta el permís de micròfon d’Android per al dictat local.";
    ui.label(speech,message,15,INK);
    if(!remote&&!local){
      ui.label(speech,node.active()?"Si el VPS té transcripció, activa «Transcriu la veu del canell amb OpenClaw». Enviaràs l’àudio al servidor.":
        provider==PocketRelay.INDEX?"Pots activar Whisper al pont si hi tens el dictat configurat.":
        "Pots instal·lar un reconeixedor local compatible o utilitzar el dictat d’un node OpenClaw o de Mica Pont.",14,MUTED);
    }
    if(!remote&&local&&!mic&&authorized)ui.button(speech,"Permet el micròfon",MINT,ui::allowLocalMic);
    ui.button(speech,"Ajustos de veu",!canDictate&&agent?MINT:INK,()->ui.openAssistantOptions(1,false));

    LinearLayout permission=block("3  ·  Permís del rellotge",authorized);
    ui.label(permission,!here?"L’autorització és específica de cada Mica.":authorized?
      "Aquesta Mica té permís per enviar les preguntes de veu a Pocket.":
      saved?"Hi ha una altra Mica autoritzada. Retira primer el seu permís a Ajustos de veu.":
      "Encara no has autoritzat aquesta Mica. Si canvies d’assistent, caldrà tornar-la a autoritzar.",15,INK);
    if(here&&!saved)ui.button(permission,"Activa la veu en aquesta Mica",canDictate?MINT:INK,()->ui.shareWithWatch(true));
    if(here&&saved&&!authorized)ui.button(permission,"Revisa els permisos",INK,()->ui.openAssistantOptions(1,false));
    if(here&&authorized&&canDictate){
      ui.label(permission,"Obre Assistent al rellotge. Mantén premuda la mascota mentre parles i deixa-la anar per enviar la pregunta.",15,MINT);
      if(!ui.ttsReady()&&(provider!=PocketRelay.INDEX||!remote))ui.label(permission,"Si no sents la resposta, toca Llegeix a la Mica i revisa la síntesi de veu del mòbil.",14,MUTED);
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
