package cat.micaos.pocket;

import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import org.json.*;
import java.util.UUID;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.function.BooleanSupplier;
import static java.nio.charset.StandardCharsets.UTF_8;

// Runs on the Link main handler, including when WristService owns the BLE
// connection. No private device key, setup code or grant is put in preferences.
final class ClawNode implements NodeGateway.Listener {
  static final int INDEX=7;
  static final String URL="nodeOrigin",ID="nodeDevice",PEER="nodePeer";
  static final String OFFLINE="Connecta la Mica a Pocket per fer servir el seu node.";
  static final String SENDING="Enviant la petició a la Mica… Mantén el rellotge desbloquejat.";
  static final String REVIEW="La Mica ha rebut la petició. Comprova que el domini coincideix i toca Vincula al rellotge.\n\n"+
    "Si no veus els botons, obre Ajustos → Node OpenClaw a la Mica, sota Wi-Fi. Mantén la pantalla activa fins que acabis.";
  static final String CANCELLED="Vinculació cancel·lada. Pots escanejar el QR o enganxar un altre codi.";
  private static final String INTERRUPTED="S’ha interromput el torn. Revisa OpenClaw abans de repetir l’ordre.";
  interface Transport {
    boolean available();
    String address();
    boolean send(byte[] data);
    void status(String text,boolean refresh);
    default void voiceStatus(String text){status(text,false);}
    default void agentChanged(){}
    default void activity(AgentActivity activity){}
  }
  static final class Failure extends Exception {Failure(String text){super(text);}}
  private final Handler main=new Handler(Looper.getMainLooper());
  private final SetupCode.Fragments input=new SetupCode.Fragments();
  private final SharedPreferences prefs;
  private final Transport ble;
  private String url="",device="",review="",observed="",seenId="";
  private long ticket,expires,endedTicket;
  private int generation,failures,retry;
  private Runnable reconnect;
  private boolean pendingChat,missingChat;
  private boolean connecting,ready,registered,paused,probing,sending,atWatch;
  private NodeGateway node,chat;
  private Call turn;
  // Only an authenticated, current watch can change the active voice mode.
  // -1 is an older watch and 0 means no explicit setting on the watch yet.
  private volatile int reportedMode=-1;
  private int pendingMode;
  volatile AgentProfiles profiles=AgentProfiles.SINGLE;
  private AgentProfiles pendingAgents;
  private Runnable afterProfiles;
  boolean selectingAgent(){return pendingAgents!=null;}
  boolean usesNode(){return active()&&!profiles.external();}
  boolean offersProfiles(){return chatReady()&&profiles.revision>0;}
  boolean acceptsTarget(String tag){
    if(selectingAgent())return false;
    if(!active())return tag.isEmpty();
    return profiles.voiceTag().equals(tag)&&(!profiles.external()||chatReady()&&profiles.matches(prefs));
  }
  void discover(java.util.function.Consumer<java.util.ArrayList<String>> result){
    directory(d->result.accept(new java.util.ArrayList<>(d.names.keySet())));
  }
  void directory(java.util.function.Consumer<AgentProfiles.Directory> result){
    if(!offersProfiles()){result.accept(AgentProfiles.Directory.offline());return;}
    int start=generation;
    NodeGateway source=chat;
    source.listAgents(d->result.accept(start==generation&&chat==source&&offersProfiles()?d:AgentProfiles.Directory.offline()));
  }
  boolean chooseAgent(AgentProfiles next){return chooseAgent(next,null);}
  boolean chooseAgent(AgentProfiles next,Runnable confirmed){
    if(!offersProfiles()||selectingVoice()||turn!=null||pendingAgents!=null||profiles.revision!=next.revision||
        !next.valid()||!profiles.supportsThird&&!next.third.isEmpty()||
        next.provider!=0&&!next.matches(prefs))return false;
    if(next.same(profiles)){if(confirmed!=null)confirmed.run();return true;}
    pendingAgents=next;afterProfiles=confirmed;
    if(!send(packet("agents","ticket",ticket,"id",device,"url",url,"previous",next.revision,
        "a",next.first,"b",next.second,"c",next.third,"provider",next.provider,"alternate",next.alternate,"current",next.current))){
      pendingAgents=null;afterProfiles=null;return false;
    }
    main.postDelayed(()->{
      if(pendingAgents==next){
        pendingAgents=null;afterProfiles=null;
        send(packet("info"));
        ble.voiceStatus("Sense confirmació del perfil. Revisa la Mica abans de parlar.");
      }
    },6500);
    return true;
  }
  private void observeAgent(JSONObject p)throws JSONException{
    AgentProfiles next=AgentProfiles.read(p.has("agents")?p.getJSONObject("agents"):null);
    boolean changed=!profiles.same(next)||profiles.revision!=next.revision||profiles.supportsThird!=next.supportsThird;
    Runnable confirmed=afterProfiles;
    AgentProfiles pending=pendingAgents;pendingAgents=null;afterProfiles=null;
    if(changed){
      if(turn!=null)abort(turn);
      profiles=next;
      ble.agentChanged();
    }
    if(confirmed!=null&&pending!=null&&next.same(pending)&&next.revision!=pending.revision)confirmed.run();
    if(pending!=null)ble.voiceStatus(next.same(pending)?"Perfil actiu · "+next.name():
        "No s’ha canviat de perfil. Acaba el torn i torna-ho a provar.");
  }
  boolean selectingVoice(){return pendingMode!=0;}
  boolean voiceOnWatch(){return reportedMode>=0;}
  boolean defaultVoice(){return reportedMode==0;}
  int voiceMode(){
    if(reportedMode>0)return reportedMode;
    if(reportedMode<0){
      int previous=prefs.getInt("nodePhoneVoice",0);
      if(NodeVoice.valid(previous))return previous;
    }
    return prefs.getBoolean("nodeSpeech",false)?NodeVoice.DICTATION:NodeVoice.ANDROID;
  }
  boolean remoteVoice(){return usesNode()&&voiceMode()!=NodeVoice.ANDROID;}
  boolean acceptsVoice(int choice){
    if(pendingMode!=0)return false;
    return choice==0?(!usesNode()||reportedMode<=0):usesNode()&&chatReady()&&choice==reportedMode;
  }
  private void observeVoice(JSONObject p)throws JSONException{
    observeAgent(p);
    int mode=p.optInt("voice",-1);
    if(mode!=0&&!NodeVoice.valid(mode))return;
    boolean changed=reportedMode!=mode;
    reportedMode=mode;
    if(pendingMode!=0){
      boolean accepted=pendingMode==mode;pendingMode=0;
      ble.voiceStatus(accepted?"Mode desat a la Mica · "+NodeVoice.name(mode):
        "La Mica no ha canviat de mode. Acaba el torn i torna-ho a provar.");
    }else if(changed&&ready)ble.status("Veu de la Mica · "+NodeVoice.name(voiceMode()),false);
  }
  boolean chooseVoice(int choice){
    if(!NodeVoice.valid(choice)||!chatReady()||turn!=null||pendingMode!=0||selectingAgent())return false;
    if(!voiceOnWatch()){
      prefs.edit().putInt("nodePhoneVoice",choice).putBoolean("nodeSpeech",choice==NodeVoice.DICTATION).apply();
      ble.voiceStatus("Mode de Pocket · "+NodeVoice.name(choice));return true;
    }
    if(reportedMode==choice)return true;
    pendingMode=choice;
    int now=generation;
    if(!send(packet("voice","mode",choice,"previous",reportedMode,"id",device,"url",url,"ticket",ticket))){
      pendingMode=0;return false;
    }
    main.postDelayed(()->{
      if(now==generation&&pendingMode==choice){
        pendingMode=0;
        send(packet("info"));
        ble.voiceStatus("Sense confirmació. Revisa el mode a la Mica.");
      }
    },6500);
    return true;
  }
  private NodeDictation.Result voiceResult;
  NodeDictation.Result lastVoiceCheck(){return voiceResult;}
  boolean checkingVoice(){return turn!=null&&turn.check;}
  String status=OFFLINE;
  ClawNode(SharedPreferences p,Transport t){prefs=p;ble=t;}
  boolean paired(){return prefs.contains(URL)&&prefs.contains(ID);}
  int diagnosticState(){return ready?4:chatApproval()?5:chatRecovery()?6:registered?3:connecting?2:paused?1:0;}
  boolean active(){return prefs.getInt("provider",0)==INDEX;}
  boolean chatReady(){return active()&&ready&&chat!=null&&ble.available()&&saved(url,device);}
  boolean chatApproval(){return registered&&pendingChat&&!ready;}
  boolean chatRecovery(){
    return missingChat&&!confirming()&&!pendingChat&&!ready&&active()&&ble.available()&&saved(url,device);
  }
  String recoveryId(){return chatRecovery()?device:"";}
  boolean sameRecovery(String id,String origin){
    return !id.isEmpty()&&id.equals(recoveryId())&&origin.equals(url);
  }
  private void needChat(){
    missingChat=true;
    DebugLog.record(DebugLog.Step.NODE,25);
    update("Node registrat sense xat. Recupera el xat amb un codi temporal nou del mateix VPS. "+
      "Conservaràs la identitat de la Mica. No cal desvincular-la.");
  }
  boolean confirming(){return !review.isEmpty();}
  boolean transferring(){return confirming() || turn!=null || sending || probing;}
  String pendingOrigin(){return review;}
  String display(){return paired()?prefs.getString(URL,""):"";}
  private void update(String text){status=text;ble.status(text,false);}
  private void updatePage(String text){status=text;ble.status(text,true);}
  private boolean bound(){
    return !ble.address().isEmpty()&&ble.address().equals(prefs.getString(PEER,""));
  }
  private boolean saved(String origin,String id){
    return bound()&&origin.equals(display())&&id.equals(prefs.getString(ID,""));
  }
  private static JSONObject packet(String op,Object... args){
    try{
      JSONObject out=new JSONObject().put("op",op);
      for(int i=0;i<args.length;i+=2)out.put((String)args[i],args[i+1]);
      return out;
    }catch(JSONException e){throw new IllegalArgumentException();}
  }
  private boolean send(JSONObject p){
    byte[] data=p.toString().getBytes(UTF_8);
    if(!ble.available()||data.length>=2048)return false;
    return ble.send(data);
  }
  private void stop(){
    reconnect=null;
    pendingAgents=null;afterProfiles=null;
    reportedMode=-1;pendingMode=0;
    pendingChat=missingChat=false;++retry;
    voiceResult=null;
    ++generation;connecting=registered=ready=probing=sending=atWatch=false;
    if(turn!=null)finish("",INTERRUPTED);
    if(chat!=null)chat.end();
    if(node!=null)node.end();
    chat=node=null;
    if(ticket!=0)endedTicket=ticket;
    ticket=0;
    input.reset();
  }
  void reset(){
    boolean interrupted=confirming();
    stop();review=url=device=seenId=observed="";expires=0;failures=0;
    status=interrupted?"S’ha perdut l’enllaç durant la vinculació. Torna a connectar la Mica i revisa el node.":OFFLINE;
    if(interrupted)DebugLog.record(DebugLog.Step.NODE,22);
    endedTicket=0;
  }
  void locked(){
    // A previously authenticated node may still reply to static device.info.
    // Tear down the operator session and do not obtain new grants while locked.
    reconnect=null;reportedMode=-1;pendingMode=0;
    boolean interrupted=confirming();
    pendingChat=missingChat=false;++retry;
    voiceResult=null;
    ++generation;ready=connecting=probing=sending=atWatch=false;
    if(turn!=null)finish("",INTERRUPTED);
    if(chat!=null)chat.end();
    chat=null;review="";input.reset();
    if(interrupted)DebugLog.record(DebugLog.Step.NODE,21);
    update(interrupted?"La Mica s’ha bloquejat durant la vinculació. Desbloqueja-la i torna a enviar el codi.":
      "Desbloqueja la Mica per continuar.");
  }
  void rejected(){
    boolean waiting=sending;
    stop();review="";
    if(waiting){
      DebugLog.record(DebugLog.Step.NODE,19);
      update("La Mica no ha confirmat la recepció. Obre Ajustos → Node OpenClaw al rellotge. "+
        "Si hi ha una petició pendent, cancel·la-la. Mantén la Mica desbloquejada i torna a enviar el codi.");
      return;
    }
    update("Desbloqueja la Mica. Si ja ho està, obre Actualització i formatatge a Pocket i comprova la versió.");
  }
  void linked(){
    if(!ble.available()||!bound()||(!active()&&!prefs.getBoolean("nodePausePending",false)))return;
    if(prefs.getBoolean("nodePausePending",false)&&!active())pause();
    else if(!ready&&!connecting&&!probing)probe();
  }
  // A new default network or the end of Doze can arrive well before
  // the 90 s backoff. Resume only a pending transport retry, never a turn.
  boolean networkBack(){
    if(reconnect==null||!active()||!bound()||!ble.available()||confirming()||
       connecting||ready||probing||pendingChat||missingChat||paused)return false;
    DebugLog.record(DebugLog.Step.NODE_RETRY);
    reconnect.run();
    return true;
  }
  void probe(){
    if(!ble.available()){update(OFFLINE);return;}
    if(probing||connecting||atWatch)return;
    probing=true;
    int now=generation;
    boolean sent=send(packet("info"));
    if(!sent){probing=false;update("Acaba primer la transferència i torna-hi.");return;}
    main.postDelayed(()->{if(generation==now&&probing)rejected();},6500);
  }
  void pair(SetupCode setup){
    if(!ble.available()){update(OFFLINE);return;}
    if(confirming())return;
    long ttl=setup.until-System.currentTimeMillis();
    if(ttl<5000){update("Genera un altre codi al VPS. Aquest ja ha caducat.");return;}
    stop();
    review=setup.url;expires=setup.until;failures=0;
    paused=false;sending=probing=true;
    if(!send(packet("pair","url",review,"code",setup.code,"ttl",Math.min(ttl,600000)))){
      sending=probing=false;review="";update("Espera que acabi la transferència i torna-hi.");return;
    }
    DebugLog.record(DebugLog.Step.NODE,18);
    update(SENDING);
    int now=generation;
    // Ask for state again if a notification was lost. Never resend the code.
    main.postDelayed(()->{if(generation==now&&sending)send(packet("info"));},3500);
    main.postDelayed(()->{if(generation==now&&sending)rejected();},8500);
  }
  void cancelPair(){
    if(confirming())send(packet("cancel"));
    review="";stop();update(CANCELLED);
  }
  void pause(){
    if(confirming())cancelPair();
    stop();
    if(!paired())return;
    prefs.edit().putBoolean("nodePausePending",true).apply();
    if(ble.available()&&bound())send(packet("pause","id",prefs.getString(ID,""),"url",display()));
    update("Node en pausa. Sense connexió, també el pots pausar als ajustos de la Mica.");
  }
  private void select(String origin,String id){
    SharedPreferences.Editor e=prefs.edit();
    if(!saved(origin,id))profiles=AgentProfiles.SINGLE;
    if(!active())e.putInt("otherProvider",prefs.getInt("provider",0));
    if(!active()||!saved(origin,id))e.remove(Main.VOICE_PEER).remove("nodeSpeech").remove("nodePhoneVoice").putBoolean("remember",false);
    e.putInt("provider",INDEX).putString(PEER,ble.address()).putString(URL,origin).putString(ID,id)
      .remove("nodePausePending").apply();
  }
  String recoverable(){
    return !observed.isEmpty()&&!seenId.isEmpty()&&!saved(observed,seenId)?observed:"";
  }
  void activate(String confirmedUrl,String confirmedDevice){
    if(!ble.available()){update(OFFLINE);return;}
    if(!saved(confirmedUrl,confirmedDevice)&&
        (!confirmedUrl.equals(observed)||!confirmedDevice.equals(seenId)||observed.isEmpty()||seenId.isEmpty())){
      update("Comprova la Mica vinculada abans d’activar el node.");return;
    }
    if(confirming()){update("Acaba la vinculació a la Mica.");return;}
    stop();failures=0;
    select(confirmedUrl,confirmedDevice);
    updatePage("Activant el node de la Mica…");
    send(packet("resume","url",confirmedUrl,"id",confirmedDevice));
    probe();
  }
  String observedId(){return seenId;}
  void forgetLocal(){
    if(active())pause();
    stop();review=observed=seenId="";
    profiles=AgentProfiles.SINGLE;
    SharedPreferences.Editor e=prefs.edit().remove(ID).remove(URL).remove(PEER).remove("nodePausePending").remove("nodeSpeech").remove("nodePhoneVoice");
    // Disabling sends nothing to the previous provider without user action.
    if(active())e.putInt("provider",0).remove(Main.VOICE_PEER).putBoolean("remember",false);
    e.apply();
    updatePage("Accés retirat de Pocket. Per eliminar el node, desvincula’l a la Mica i revoca’l al VPS.");
  }
  void receive(byte[] b){
    if(!ble.available())return;
    String line=input.receive(b,SystemClock.elapsedRealtime());
    if(line==null)return;
    try{
      JSONObject p=new JSONObject(line);
      String op=p.getString("op");
      if("state".equals(op)){state(p);return;}
      if("cancelled".equals(op)){
        DebugLog.record(DebugLog.Step.NODE,20);
        stop();review="";update(CANCELLED);return;
      }
      if("busy".equals(op)){
        stop();review="";update("Acaba el torn o cancel·la la petició pendent a Ajustos → Node OpenClaw del rellotge. Torna a enviar el codi.");return;
      }
      if(ticket==0||ticket!=p.optLong("ticket"))return;
      long rid=p.optLong("rid");
      if("ask".equals(op)){
        if(!profiles.external()&&p.optLong("revision",0)==profiles.revision)wrist(rid,p.getString("text"));
        else send(packet("reply","ticket",ticket,"rid",rid,"text",""));
        return;
      }
      if("abort".equals(op)&&turn!=null&&turn.watch==rid){abort(turn);return;}
      NodeGateway socket=node!=null && rid==node.request?node:chat!=null&&rid==chat.request?chat:null;
      if(socket==null)return;
      if("signed".equals(op))socket.signed(p.getJSONObject("request"));
      else if("accepted".equals(op)&&socket.chat==p.getBoolean("chat")){
        if(socket.chat){
          observeVoice(p);
          reconnect=null;pendingChat=missingChat=false;++retry;
          ready=true;connecting=false;failures=0;review="";
          DebugLog.record(DebugLog.Step.NODE,4);
          update("Connectat per Pocket · Xat disponible");
        }else if(!registered){
          registered=true;
          DebugLog.record(DebugLog.Step.NODE,3);
          boolean changed=confirming();
          if(changed)select(url,device);
          boolean setup=p.optBoolean("setup");
          if(!setup)review="";
          if(changed)updatePage("Node vinculat · Verificant l’accés al xat…");
          if(p.optBoolean("available")||setup)open(true);
          else{connecting=false;needChat();}
        }
      }
    }catch(Exception|StackOverflowError e){stop();update("Resposta de la Mica incompleta. Torna a connectar.");}
  }
  private void state(JSONObject p)throws JSONException{
    String phase=p.getString("phase");
    // A reply to a previous info probe may already be in the BLE queue.
    // Only the requested server's setup can acknowledge this new offer.
    if(sending && !p.optBoolean("setup") && !"error".equals(phase) && !"expired".equals(phase))return;
    probing=false;
    if(DebugLog.enabled){
      int event=java.util.Arrays.asList("other","storage","error","expired","review","empty","paused","denied").indexOf(phase);
      if(event>=0)DebugLog.record(DebugLog.Step.NODE,10+event);
    }
    if("other".equals(phase)){stop();review="";update("Aquest node es va vincular amb un altre mòbil. Torna’l a vincular des d’aquí.");return;}
    if("storage".equals(phase)||"error".equals(phase)){
      stop();review="";update("La Mica no ha pogut desar la vinculació. Revisa la memòria del rellotge.");return;
    }
    if("expired".equals(phase)){stop();review="";update("Codi caducat. Genera’n un altre al VPS.");return;}
    if("review".equals(phase)){
      if(!confirming()||!review.equals(SetupCode.endpoint(p.getString("url")))){
        stop();review="";
        update("Hi ha una altra petició a la Mica. Cancel·la-la a Ajustos → Node OpenClaw i envia el codi de nou.");return;
      }
      sending=false;
      if(!atWatch){
        atWatch=true;update(REVIEW);
        followReview(generation);
      }
      return;
    }
    if("empty".equals(phase)||p.optString("url").isEmpty()){
      boolean cancelled=atWatch||CANCELLED.equals(status);
      stop();review=observed=seenId="";
      update(cancelled?CANCELLED:"Aquesta Mica encara no té cap node. Escaneja el QR o enganxa el codi del VPS.");return;
    }
    String origin=SetupCode.endpoint(p.getString("url")),id=p.getString("id");
    if(!id.matches("[0-9a-f]{64}"))return;
    if((atWatch||sending) && !p.optBoolean("setup")){
      stop();review="";observed=origin;seenId=id;update(CANCELLED);return;
    }
    if(!p.optBoolean("setup")){observed=origin;seenId=id;}
    if("paused".equals(phase)){
      stop();paused=true;
      if(saved(origin,id))prefs.edit().remove("nodePausePending").apply();
      update("Node en pausa a la Mica.");return;
    }
    paused=false;
    if("denied".equals(phase)){
      boolean chatDenied=registered&&!ready&&saved(origin,id)&&origin.equals(url)&&id.equals(device);
      stop();review="";
      if(chatDenied)needChat();
      else update("OpenClaw ha rebutjat l’accés. Revisa el node o genera un altre codi --limited.");
      return;
    }
    boolean enrolling=review.equals(origin)&&p.optBoolean("setup")&&System.currentTimeMillis()<expires;
    if(enrolling && (atWatch||sending)){
      atWatch=sending=false;
      DebugLog.record(DebugLog.Step.NODE,23);
      update("Vinculació confirmada al rellotge. Contactant amb el VPS…");
    }
    if(!enrolling&&(!saved(origin,id)||!active())){
      if(!recoverable().isEmpty())update("Node desat a la Mica. Comprova l’adreça i activa’l.");
      return;
    }
    if("wifi".equals(p.optString("route"))){
      stop();update("El node va per Wi-Fi. Per utilitzar Pocket, prioritza Bluetooth als ajustos de la Mica.");return;
    }
    if(!"pocket".equals(p.optString("route"))||!p.optBoolean("enabled"))return;
    long next=p.optLong("ticket");
    if(next!=0&&next==endedTicket)return;
    if(next==0){
      if(!probing&&(!connecting||ticket!=0)){
        stop();url=origin;device=id;
        requestRoute();
      }
      return;
    }
    if(next==ticket&&origin.equals(url)&&id.equals(device)){
      if(ready&&saved(origin,id))observeVoice(p);
      return;
    }
    stop();
    url=origin;device=id;ticket=next;
    open(false);
  }
  private void followReview(int now){
    main.postDelayed(()->{
      if(generation!=now||!atWatch||!ble.available())return;
      if(System.currentTimeMillis()>=expires){cancelPair();update("Codi caducat. Genera’n un altre al VPS.");return;}
      send(packet("info"));
      followReview(now);
    },6000);
  }
  private void requestRoute(){
    if(!ble.available()||(!review.equals(url)&&!(active()&&saved(url,device))))return;
    if(confirming()&&System.currentTimeMillis()>=expires){review="";update("Codi caducat. Torna a escanejar el QR.");return;}
    if(!send(packet("route","url",url,"id",device))){update("Espera que acabi la transferència i torna-hi.");return;}
    connecting=true;int now=generation;
    main.postDelayed(()->{if(generation==now&&ticket==0&&connecting){connecting=false;probe();}},6000);
  }
  private void open(boolean role){
    ++retry;
    DebugLog.record(DebugLog.Step.NODE,role?2:1);
    connecting=true;
    if(!chatApproval())update(role?"Obrint el xat d’OpenClaw…":"Connectant la Mica al VPS…");
    try{
      long rid=1L+(UUID.randomUUID().getLeastSignificantBits()&0x7fffffffL);
      NodeGateway socket=new NodeGateway(main,this,url,device,role,rid);
      if(role)chat=socket;else node=socket;
      main.postDelayed(()->{
        if(current(socket)&&!(socket.chat?ready:registered))down(socket,"lost");
      },23000);
      socket.connect();
    }catch(Exception e){stop();update("No s’ha pogut obrir la connexió segura.");}
  }
  private boolean current(NodeGateway s){return ble.available()&&ticket!=0&&(s==node||s==chat);}
  public void challenge(NodeGateway socket,String nonce,long ts){
    if(!current(socket))return;
    if(!send(packet("sign","ticket",ticket,"rid",socket.request,"chat",socket.chat,"nonce",nonce,"ts",ts)))
      down(socket,"lost");
  }
  public void grant(NodeGateway socket,JSONObject auth){
    if(!current(socket))return;
    if(!send(packet("grant","ticket",ticket,"rid",socket.request,"chat",socket.chat,"auth",auth)))
      down(socket,"lost");
  }
  public void down(NodeGateway socket,String why){
    if(!current(socket))return;
    reconnect=null;
    DebugLog.record(DebugLog.Step.NODE,"approval".equals(why)?(socket.chat?24:5):"denied".equals(why)?6:"wire".equals(why)?7:8);
    send(packet("failed","ticket",ticket,"rid",socket.request,"chat",socket.chat,"why",why));
    boolean approval="approval".equals(why),denied="denied".equals(why);
    boolean keepNode=socket.chat&&registered&&node!=null&&node.isOpen();
    if(keepNode){
      if(turn!=null)finish("",INTERRUPTED);
      socket.end();chat=null;connecting=ready=false;
    }else stop();
    pendingChat=keepNode&&approval;
    if(denied||"wire".equals(why)){
      review="";
      if(keepNode&&denied){needChat();return;}
      update("wire".equals(why)?"Resposta incompatible. Comprova la versió d’OpenClaw al VPS.":
        "OpenClaw ha rebutjat la connexió. Comprova l’accés del node al VPS.");
      return;
    }
    update(approval?approvalGuide(pendingChat,device,socket.approvalId):
      "tls".equals(why)?"Revisa el certificat TLS del VPS i l’hora del mòbil.":
      "Sense resposta del VPS. Es tornarà a connectar sense repetir l’ordre.");
    int now=generation;
    int attempt=++retry;
    int wait=approval?9000:Math.min(90000,3000<<Math.min(5,failures++));
    Runnable resume=()->{
      if(now!=generation||attempt!=retry||!ble.available()||ready||connecting||(!active()&&!confirming()))return;
      reconnect=null;++retry;
      if(confirming()&&System.currentTimeMillis()>=expires){cancelPair();update("Codi caducat. Torna a escanejar el QR.");return;}
      if(keepNode&&node!=null&&node.isOpen())open(true);else requestRoute();
    };
    if("lost".equals(why))reconnect=resume;
    main.postDelayed(resume,wait);
  }

  static String approvalGuide(boolean chat,String id,String request){
    String who=id.length()==64?"Mica · "+id.substring(0,8)+"…"+id.substring(56):"Mica";
    return (chat?"Node aprovat. Falta el permís de xat per a la mateixa Mica. No cal un codi nou.":
        "Falta aprovar el node al VPS.")+
      "\n\n1. Al VPS executa openclaw devices list.\n2. Comprova "+who+
      (chat?", rol operator, permisos operator.read i operator.write.":", rol node.")+
      "\n3. Només si coincideix, executa\nopenclaw devices approve "+
      (request.isEmpty()?"<requestId>":request)+"\n\nPocket ho tornarà a provar automàticament.";
  }

  private final class Call {
    final AgentProfiles target=profiles;
    final AgentActivity activity=new AgentActivity();
    final String id=UUID.randomUUID().toString();
    final long watch;
    final CountDownLatch complete=new CountDownLatch(1);
    volatile boolean cancelled;
    boolean check;
    int mode,duration;
    boolean spoken;
    PocketRelay.Reply live;
    Runnable accepted;
    BooleanSupplier stillAllowed;
    byte[] clip;
    String result="",error="";
    final SpeechLanguages languages;
    Call(long wrist){this(wrist,SpeechLanguages.read(prefs));}
    Call(long wrist,SpeechLanguages input){watch=wrist;languages=input;}
  }
  private void complete(Call work,String text,String problem){
    work.accepted=null;work.stillAllowed=null;
    if(work.clip!=null){java.util.Arrays.fill(work.clip,(byte)0);work.clip=null;}
    work.result=text;work.error=problem;
    if(work.watch!=0&&ticket!=0&&ble.available()){
      // Limit the watch copy by UTF-8 bytes and JSON escaping. Never send
      // prior turns, provider memory or tool events over this response.
      int end=Math.min(text.length(),1350);
      JSONObject reply;
      do{
        if(end>0&&Character.isHighSurrogate(text.charAt(end-1)))end--;
        reply=packet("reply","ticket",ticket,"rid",work.watch,"text",text.substring(0,end));
        if(reply.toString().getBytes(UTF_8).length<1950)break;
        end=Math.max(0,end-80);
      }while(true);
      send(reply);
    }
    work.complete.countDown();
  }
  private void finish(String text,String problem){
    Call work=turn;turn=null;
    if(work!=null)complete(work,text,problem);
  }
  private void start(Call work,String question){
    if(work.cancelled||(work.stillAllowed!=null&&!work.stillAllowed.getAsBoolean())){
      complete(work,"",INTERRUPTED);return;
    }
    if(!chatReady()){
      complete(work,"",status);return;
    }
    if(turn!=null){complete(work,"","Espera que acabi la consulta anterior.");return;}
    if(selectingAgent()||profiles.external()||work.target!=profiles){
      complete(work,"","Revisa quin agent tens actiu a la Mica.");return;
    }
    turn=work;
    try{
      chat.target(work.target);
      if(work.check&&work.clip.length==0)chat.dictate(work.id,work.clip,work.languages);
      else if(work.mode==0)chat.ask(work.id,question);
      else if(!ble.address().equals(prefs.getString(Main.VOICE_PEER,""))||work.mode!=voiceMode()||selectingVoice()){
        finish("","Revisa el mode i el permís de veu d’aquesta Mica.");return;
      }else if(work.mode==NodeVoice.NOTE){
        chat.submit(work.id,question);
        DebugLog.record(DebugLog.Step.NOTE_SENT,work.duration);
      }else if(work.mode==NodeVoice.REALTIME)chat.realtime(work.id,work.clip,work.spoken,work.languages);
      else if(work.mode==NodeVoice.DICTATION)chat.dictate(work.id,work.clip,work.languages);
      else{finish("",INTERRUPTED);return;}
    }
    catch(Exception e){
      if(work.check)voiceResult=NodeDictation.Result.FAILED;
      finish("",INTERRUPTED);return;
    }
    main.postDelayed(()->{
      if(turn!=work)return;
      if(work.mode==NodeVoice.NOTE||work.mode==NodeVoice.REALTIME){
        if(work.mode==NodeVoice.NOTE)DebugLog.record(DebugLog.Step.NOTE_RESULT,2);
        abort(work);
      }else if(work.clip!=null){
        chat.abort(work.id);
        answeredVoice(NodeDictation.Result.TIMEOUT,"");
      }else abort(work);
    },work.check?20000:work.mode==NodeVoice.REALTIME?65000:work.mode==NodeVoice.NOTE?85000:90000);
  }
  // No microphone, voice permission or chat turn is used for this check.
  // It runs only on a user tap against the currently connected, saved node.
  boolean checkVoice(){
    if(!chatReady()||turn!=null)return false;
    Call work=new Call(0);
    work.clip=new byte[0];work.check=true;
    voiceResult=null;
    start(work,"");
    update(status);
    return true;
  }
  private void wrist(long request,String text){
    if(request>0&&request<=0xffffffffL&&!text.trim().isEmpty()&&text.getBytes(UTF_8).length<=1024)
      start(new Call(request),text);
  }
  private void answeredVoice(NodeDictation.Result result,String text){
    boolean check=turn.check;
    voiceResult=result;
    DebugLog.record(check?DebugLog.Step.TALK_CHECK:DebugLog.Step.TALK_RESULT,result.ordinal());
    finish(text,check||result==NodeDictation.Result.TRANSCRIBED?"":result.hint);
    update(status);
  }
  AgentActivity activity(){return turn==null||turn.activity.current()==null?null:turn.activity;}
  public void activity(NodeGateway socket,AgentActivity.Event event){
    Call work=turn;
    if(socket!=chat||work==null||work.cancelled||work.target!=profiles||!work.id.equals(event.run)||
        !chatReady()||work.stillAllowed!=null&&!work.stillAllowed.getAsBoolean()||!work.activity.apply(event))return;
    if(work.watch!=0){
      work.activity.relay(main,()->{
        if(turn==work&&!work.cancelled&&work.target==profiles&&socket==chat&&chatReady()&&ticket!=0)
          send(packet("step","ticket",ticket,"rid",work.watch,"task",work.activity.current().ordinal()));
      });
    }else ble.activity(work.activity);
  }
  public void accepted(NodeGateway socket,String run){
    if(socket!=chat||turn==null||turn.mode!=NodeVoice.NOTE||!turn.id.equals(run))return;
    Runnable notify=turn.accepted;
    turn.accepted=null;
    if(notify!=null&&!turn.cancelled&&chatReady())notify.run();
  }
  public void answer(NodeGateway socket,String run,String text,NodeDictation.Result voice){
    if(current(socket)&&turn!=null&&turn.id.equals(run)){
      if(turn.mode==NodeVoice.NOTE){
        DebugLog.record(DebugLog.Step.NOTE_RESULT,text.isEmpty()?0:1);
        finish(text,text.isEmpty()?"Sense resposta de text. Revisa les notes de veu i la transcripció del VPS.":"");
      }else if(turn.clip!=null)answeredVoice(voice==null?NodeDictation.Result.FAILED:voice,text);
      else finish(text,text.isEmpty()?INTERRUPTED:"");
    }
  }
  public void liveAnswer(NodeGateway socket,String run,PocketRelay.Reply reply,String problem){
    if(current(socket)&&turn!=null&&turn.id.equals(run)&&turn.mode==NodeVoice.REALTIME){
      turn.live=reply;
      finish("",reply==null?problem:"");
    }else if(reply!=null)java.util.Arrays.fill(reply.sound,(short)0);
  }
  private void abort(Call work){
    if(turn!=work)return;
    if(chat!=null)chat.abort(work.id);
    finish("",INTERRUPTED);
  }
  void cancel(){
    if(Looper.myLooper()!=Looper.getMainLooper()){main.post(this::cancel);return;}
    // Activity teardown must not cancel a service-owned wrist request.
    // Its own worker aborts by exact Call on interruption in submit().
    if(turn!=null&&turn.watch==0&&turn.stillAllowed==null)abort(turn);
  }
  String ask(String question)throws Exception{return ask(question,profiles);}
  String ask(String question,AgentProfiles target)throws Exception{
    return ask(question,target,null);
  }
  String ask(String question,AgentProfiles target,BooleanSupplier stillAllowed)throws Exception{
    if(question.trim().isEmpty()||question.getBytes(UTF_8).length>96000)throw new Failure("Redueix el text i torna-hi.");
    Call work=new Call(0);
    if(work.target!=target)throw new Failure(INTERRUPTED);
    work.stillAllowed=stillAllowed;
    return submit(work,question).result;
  }
  boolean dictationEnabled(){return usesNode()&&voiceMode()==NodeVoice.DICTATION;}
  String dictate(byte[] pcm)throws Exception{
    return dictate(pcm,null);
  }
  String dictate(byte[] pcm,BooleanSupplier stillAllowed)throws Exception{
    return dictate(pcm,stillAllowed,SpeechLanguages.read(prefs));
  }
  String dictate(byte[] pcm,BooleanSupplier stillAllowed,SpeechLanguages languages)throws Exception{
    if(!dictationEnabled())throw new Failure("Activa la transcripció amb OpenClaw a Ajustos → Veu.");
    Call work=new Call(0,languages);
    work.stillAllowed=stillAllowed;
    work.mode=NodeVoice.DICTATION;
    work.clip=NodeDictation.encode(pcm);
    return submit(work,"").result;
  }
  String note(byte[] pcm)throws Exception{return note(pcm,null);}
  String note(byte[] pcm,Runnable accepted)throws Exception{
    return note(pcm,accepted,null);
  }
  String note(byte[] pcm,Runnable accepted,BooleanSupplier stillAllowed)throws Exception{
    return note(pcm,accepted,stillAllowed,SpeechLanguages.read(prefs));
  }
  String note(byte[] pcm,Runnable accepted,BooleanSupplier stillAllowed,SpeechLanguages languages)throws Exception{
    Call work=new Call(0,languages);
    work.stillAllowed=stillAllowed;
    work.accepted=accepted;
    work.mode=NodeVoice.NOTE;
    String frame=NodeVoice.note(work.id,pcm,work.target.session(),work.languages);
    work.duration=pcm.length/32;
    return submit(work,frame).result;
  }
  PocketRelay.Reply realtime(byte[] pcm,boolean spoken)throws Exception{
    return realtime(pcm,spoken,null);
  }
  PocketRelay.Reply realtime(byte[] pcm,boolean spoken,BooleanSupplier stillAllowed)throws Exception{
    return realtime(pcm,spoken,stillAllowed,SpeechLanguages.read(prefs));
  }
  PocketRelay.Reply realtime(byte[] pcm,boolean spoken,BooleanSupplier stillAllowed,SpeechLanguages languages)throws Exception{
    Call work=new Call(0,languages);
    work.stillAllowed=stillAllowed;
    work.mode=NodeVoice.REALTIME;work.spoken=spoken;
    work.clip=NodeRealtime.encode(pcm);
    return submit(work,"").live;
  }
  private Call submit(Call work,String question)throws Exception{
    main.post(()->start(work,question));
    try{
      if(!work.complete.await(94,TimeUnit.SECONDS))throw new Failure(INTERRUPTED);
      if(!work.error.isEmpty())throw new Failure(work.error);
      return work;
    }finally{
      work.cancelled=true;
      main.post(()->abort(work));
    }
  }
}
