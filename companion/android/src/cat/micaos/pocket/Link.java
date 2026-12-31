package cat.micaos.pocket;

import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelUuid;
import android.os.SystemClock;
import java.io.*;
import java.util.*;
import java.util.zip.CRC32;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.DebugLog.Step;

final class Link implements AgendaSync.Sink {
  static final UUID SERVICE=id(0),WRITE=id(1),NOTIFY=id(2);
  static final UUID CCC=UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
  static UUID id(int last){return UUID.fromString("818fc000-7191-4918-b703-491a2a69010"+last);}
  private final Handler main=new Handler(Looper.getMainLooper());
  static final String ALWAYS="alwaysPeer", LAST="resumePeer";
  final Context app;
  final android.content.SharedPreferences prefs;
  PocketChats chats=new PocketChats();
  final LanClient lan;
  Main ui;
  WatchSettings settings;
  private String sleepReport,coverReport;
  Appearance appearance;
  boolean watchLocked,waiting,radioOff;
  String lastNote="";
  String pairingHint="",pairingError="";
  private boolean reviewing,manualAttempt,allowBond,negotiating;
  boolean limited(){return archiveOnly;}
  boolean busy(){return scanner!=null || reviewing || waiting || (!connected && (gatt!=null || lan.switching()));}
  boolean permanent(){return allowed(prefs.getString(ALWAYS,""),prefs.getString("paired",""));}
  boolean autoResume(){return last() || (WristService.keeping(this) && permanent());}
  boolean wifi(){return lan.active();}
  String channel(){return wifi()?"Wi-Fi":"Bluetooth";}
  boolean canYield(){
    return !authenticating && !manualAttempt && !reviewing && scanner==null &&
        (connected || archiveOnly || (input==null && !negotiating));
  }
  boolean idleForSwitch(){
    return canYield() && !writing && outgoing.isEmpty() && calendarFrames.isEmpty() &&
        backup==null && stream==null && turn==null && studioFrame==null && rejected==null &&
        !node.transferring() && !wrist.busy() && (ui==null || ui.canChangeChannel());
  }
  void localFrame(byte[] frame){if(connected && !watchLocked)enqueue(frame);}
  void cancelLocalFrames(){outgoing.removeIf(item->item[0]=='&');}
  void beginWifi(){
    keepDismissal();
    waiting=true;radioOff=false;reset("Comprovant la Wi-Fi local…");
  }
  void wifiReady(){
    authenticating=true;main.postDelayed(timeout,14000);
    enqueue("^P".getBytes(UTF_8));
  }
  void retryPeer(){
    keepDismissal();
    waiting=radioOff=false;
    reset("Reprenent l’enllaç amb la Mica…");
    if(WristService.keeping(this))radioChanged();
    else resumeLast();
  }
  private boolean dismissedBeforeSwitch;
  private void keepDismissal(){
    if(connected && !offerRestore)dismissedBeforeSwitch=true;
  }
  void forgotten(){
    lan.replaced();
    prefs.edit().remove(LAST).apply();
    close("Vinculació retirada. Torna a vincular la Mica.");
  }
  String summary(){
    if(connected || archiveOnly)return channel()+((watchLocked||archiveOnly)?" · Rellotge bloquejat":" · Mica connectada");
    if(lan.automatic() && (radioOff || waiting))return "Esperant la Mica per Wi-Fi o Bluetooth";
    if(radioOff)return "Bluetooth desactivat al mòbil";
    if(waiting)return "Esperant que la Mica torni a ser a prop";
    return busy()?"Cercant la Mica…":"Sense connexió";
  }
  void keepState(boolean active){
    if(!active){stopWrist();power.release();}
    if(ui!=null)ui.keepState(active);
  }
  void networkBack(){
    if(!WristService.keeping(this)||!permanent()||!authorized(ALWAYS)||watchLocked)return;
    if(node.networkBack())power.connecting();
  }
  boolean serviceVoice(){return wrist.busy()||power.delivering();}
  String wristQuestion(String key){return wrist.question(key);}
  void stopWrist(){
    if(!serviceVoice())return;
    main.removeCallbacks(captureExpired);
    if(wrist.active()){turn=null;voiceBlock="Torn cancel·lat";}
    wrist.cancel();power.release();
    outgoing.removeIf(Link::voiceFrame);
    if(!watchLocked)showVoice(VoiceProgress.STOPPED);
    if(connected&&!watchLocked&&voiceBlock.isEmpty())send("D");
  }
  void voiceReady(int gate){
    if(WristService.keeping(this)&&!visible())wrist.refresh();
    else voiceGate(gate);
  }
  void recorderChanged(){
    if(WristService.keeping(this)&&!visible())wrist.refresh();
  }
  boolean visible(){return ui!=null&&ui.started&&!WristPower.hidden(app);}
  void detach(Main owner){
    if(ui!=owner)return;
    ui=null;
    studioComplete(false);
    flushCalendar(false);
    discard();
    if(!wrist.active()&&turn!=null){main.removeCallbacks(captureExpired);turn=null;voiceBlock="Obre Mica Pocket al mòbil";}
    if(!WristService.keeping(this))close("Desconnectada");
    else wrist.refresh();
  }
  void disconnect(){
    DebugLog.record(Step.DISCONNECT);
    pairingError="";
    prefs.edit().remove(LAST).remove(ALWAYS).apply();
    close("Desconnectada");
  }
  private boolean last(){
    return ui!=null && allowed(prefs.getString(LAST,""),prefs.getString("paired",""));
  }
  void resumeLast(){
    if(!last()||busy()||connected||WristService.keeping(this))return;
    lan.seek(0);
    try{
      BluetoothAdapter a=app.getSystemService(BluetoothManager.class).getAdapter();
      if(a==null || !a.isEnabled()){
        if(lan.automatic()){radioOff=waiting=true;note("Cercant la Mica per Wi-Fi…");}
        return;
      }
      BluetoothDevice device=a.getRemoteDevice(prefs.getString(LAST,""));
      if(device.getBondState()!=BluetoothDevice.BOND_BONDED){forgotten();return;}
      attempts=0;reconnectUntil=SystemClock.elapsedRealtime()+145000;
      temporary(device,0);
    }catch(RuntimeException revoked){note("Revisa el permís de dispositius propers.");}
  }
  void connectKnown(){
    if(busy() || connected || !lan.automatic())return;
    prefs.edit().putString(LAST,prefs.getString("paired","")).apply();
    resumeLast();
  }
  void userStop(){
    if(!connected)close("Desconnectada");
    else WristService.stop(this);
  }
  void radioChanged(){
    if(!WristService.keeping(this) || !permanent())return;
    lan.seek(0);
    try{
      BluetoothAdapter a=app.getSystemService(BluetoothManager.class).getAdapter();
      if(a==null){close("Aquest mòbil no admet Bluetooth.");return;}
      if(!a.isEnabled()){
        if(wifi() || lan.switching())return;
        if(!radioOff){radioOff=waiting=true;reset(lan.automatic()?"Cercant la Mica per Wi-Fi…":"Activa el Bluetooth del mòbil per reprendre l’enllaç.");}
        return;
      }
      String saved=prefs.getString(ALWAYS,"");
      BluetoothDevice device=a.getRemoteDevice(saved);
      if(device.getBondState()!=BluetoothDevice.BOND_BONDED){
        forgotten();return;
      }
      if(connected || archiveOnly || wifi() || lan.switching() || (waiting && !radioOff) || gatt!=null)return;
      radioOff=false;attempts=0;
      rejoin(device,0);
    }catch(RuntimeException revoked){close("Revisa el permís de dispositius propers.");}
  }
  // Start with short directed attempts, then let Android wait for this
  // bonded peripheral, without scanning or waking the app on a timer.
  private void rejoin(BluetoothDevice device,int delay){
    DebugLog.record(Step.RETRY,delay);
    waiting=true;
    reset(wifiHandover?"La Mica està fent una còpia per Wi-Fi. Es reprendrà el Bluetooth.":"Esperant la Mica…");
    lan.seek(1000);
    int id=generation;
    main.postDelayed(()->{
      if(generation!=id || !WristService.keeping(this))return;
      try{
        BluetoothAdapter adapter=app.getSystemService(BluetoothManager.class).getAdapter();
        if(adapter==null || !adapter.isEnabled()){radioChanged();return;}
        if(!permanent() || !device.getAddress().equals(prefs.getString(ALWAYS,"")) ||
           device.getBondState()!=BluetoothDevice.BOND_BONDED){
          forgotten();return;
        }
        boolean background=attempts>=3;
        gatt=device.connectGatt(app,background,callback,BluetoothDevice.TRANSPORT_LE);
        if(gatt==null){attempts=3;rejoin(device,30000);}
        else if(!background)main.postDelayed(timeout,14000);
      }catch(SecurityException ex){close("Revisa el permís de dispositius propers.");}
       catch(RuntimeException ex){attempts=3;rejoin(device,30000);}
    },delay);
  }
  private BluetoothGatt gatt;
  private BluetoothGattCharacteristic input;
  private BluetoothLeScanner scanner;
  private final ArrayDeque<byte[]> outgoing=new ArrayDeque<>();
  private boolean writing,requesting,authenticating,archiveOnly;
  private byte[] currentWrite,endCalendar;
  private byte[] studioFrame;
  private boolean studioFast,studioPriority;
  private final Runnable balanceStudio=()->studioRate(false);
  private void studioRate(boolean high){
    main.removeCallbacks(balanceStudio);
    if(high)main.postDelayed(balanceStudio,16000);
    if(studioPriority==high)return;
    studioPriority=high;
    if(gatt!=null && !wifi() && backup==null)try{
      gatt.requestConnectionPriority(high?BluetoothGatt.CONNECTION_PRIORITY_HIGH:BluetoothGatt.CONNECTION_PRIORITY_BALANCED);
    }catch(SecurityException ignored){}
  }
  private java.util.function.Consumer<Boolean> studioAck;
  // Exactly one workshop part in flight. Binary blocks cannot go through send(String).
  void studio(byte[] frame,java.util.function.Consumer<Boolean> ack) {
    studio(frame,false,ack);
  }
  private void studio(byte[] frame,boolean fast,java.util.function.Consumer<Boolean> ack) {
    if(!connected||frame.length<10||frame.length>172||frame[0]!='@'||
        outgoing.size()>=64||studioFrame!=null||turn!=null||stream!=null){ack.accept(false);return;}
    if(frame.length==10 && frame[1]=='N' && lan.supported){
      frame=Arrays.copyOf(frame,11);frame[10]='2';
    }
    if(frame[1]==':' && studioPriority)studioRate(true);
    else if(frame[1]=='+' && frame.length>10 && "PUVAF".indexOf(frame[10])>=0)studioRate(true);
    else if(frame[1]=='=' || frame[1]=='X')studioRate(false);
    studioFast=fast && frame[1]==':' && studioPriority && !wifi();
    studioFrame=frame;studioAck=ack;enqueue(frame);
  }
  // Only intermediate binary continuations can write without a response.
  // Each window ends with a checked offset. The header, commit and physical
  // review still require confirmation, and the watch verifies the full CRC.
  void studioBatch(byte[][] frames,int at,boolean fast,java.util.function.Consumer<Boolean> done){
    boolean more=at+1<frames.length;
    studio(frames[at],fast&&more,accepted->{
      if(!accepted||!more)done.accept(accepted);
      else studioBatch(frames,at+1,fast,done);
    });
  }
  private void studioComplete(boolean success){
    java.util.function.Consumer<Boolean> listener=studioAck;
    studioAck=null;studioFrame=null;studioFast=false;
    if(!success)studioRate(false);
    if(listener!=null)listener.accept(success);
  }
  void cancelStudio(String id){
    studioRate(false);
    if(studioFrame!=null){outgoing.remove(studioFrame);studioComplete(false);}
    if(connected && id.matches("[a-f0-9]{8}") && outgoing.size()<64)enqueue(("@X"+id).getBytes(UTF_8));
  }
  private String authenticated="";
  private boolean fullCalendar;
  private final java.util.ArrayDeque<byte[]> calendarFrames=new java.util.ArrayDeque<>();
  @Override public boolean extended(){return fullCalendar;}
  private Runnable done,rejected;
  public String peer(){return connected?authenticated:"";}
  // Keep the limited channel out of the regular link and authorizations.
  String archivePeer(){return (connected||archiveOnly)?authenticated:"";}
  void archiveReply(String reply){
    if(!archivePeer().isEmpty()&&reply.startsWith("^")&&reply.length()<=100)enqueue(reply.getBytes(UTF_8));
  }
  static boolean allowed(String peer,String approved){return !peer.isEmpty() && peer.equals(approved);}
  boolean authorized(String option){return allowed(peer(),prefs.getString(option,""));}
  void dropPhoto(){
    outgoing.removeIf(d->d.length>=2&&d[0]==':'&&(d[1]=='i'||d[1]=='I'));
  }
  void dropAlerts(){outgoing.removeIf(d->d[0]=='N'||(d[0]=='R'&&d.length>1&&d[1]!='-')||d[0]==':');}
  void alertStatus(){if(ui!=null)ui.alertStatus();}
  void alertFrame(byte[] frame){
    if(!connected||watchLocked||!authorized(Alerts.PEER)||frame.length<2||frame.length>172||frame[0]!=':')return;
    enqueue(frame);
  }
  void clearAlerts() {
    notices.reset();
    if(connected){
      outgoing.addFirst(notices.capable()?new byte[]{':','C'}:new byte[]{'N','-'});
      drain();
    }
  }
  private static boolean calendarFrame(byte[] d){return d.length>1&&(d[0]=='C'||(d[0]=='E'&&d[1]=='+'));}
  public void flushCalendar(boolean clear){
    calendarFrames.clear();endCalendar=null;done=rejected=null;
    main.removeCallbacks(calendarTimeout);
    if(clear && connected){outgoing.addFirst(new byte[]{'C'});drain();}
  }
  private final Runnable calendarTimeout=()->{
    DebugLog.record(Step.CALENDAR,2);
    Runnable failure=rejected;flushCalendar(false);
    if(failure!=null)failure.run();
  };
  public void calendar(List<String> batch,Runnable ok,Runnable error){
    flushCalendar(false);
    if(!connected || outgoing.size()>64 || batch.isEmpty() || batch.size()>(fullCalendar?98:12)){error.run();return;}
    ArrayList<byte[]> messages=new ArrayList<>();
    for(String line:batch){
      byte[] data=line.getBytes(UTF_8);
      if(data.length>172 || !calendarFrame(data)){error.run();return;}
      messages.add(data);
    }
    done=ok;rejected=error;endCalendar=messages.get(messages.size()-1);
    calendarFrames.addAll(messages);
    DebugLog.record(Step.CALENDAR,0);
    main.postDelayed(calendarTimeout,batch.size()>12?55000:20000);
    drain();
  }
  private int generation;
  private long reconnectUntil,handoverUntil;
  private boolean wifiHandover;
  private int attempts;
  static int retryDelay(int status,boolean keeping,boolean bonded,long remaining,int attempt){
    if(!keeping||!bonded||status==19||status==22||remaining<4000||attempt<0||attempt>=7)return 0;
    int wait=Math.min(30000,2000<<Math.min(4,attempt));
    return remaining>wait+2000?wait:0;
  }
  static int archiveRetry(boolean bonded,long remaining,int attempt){
    if(!bonded||attempt<0||attempt>=19||remaining<4000)return 0;
    int wait=Math.min(30000,3000<<Math.min(4,attempt));
    return remaining>wait+2000?wait:0;
  }
  private void lost(BluetoothGatt old,int status,String message){
    DebugLog.record(Step.LOST,status);
    if(wifi()){lan.stop();retryPeer();return;}
    if(manualAttempt && !connected && !archiveOnly){
      if(status==19 || status==5 || status==6 || status==22)
        message="S’ha interromput l’enllaç. Comprova el PIN o revisa la vinculació desada.";
      pairingFailed(message);return;
    }
    if(old==null||old!=gatt||(!WristService.keeping(this)&&!last())){close(message);return;}
    BluetoothDevice device=old.getDevice();
    boolean own=false;
    try{own=device.getAddress().equals(prefs.getString("paired","")) &&
      device.getBondState()==BluetoothDevice.BOND_BONDED;}catch(SecurityException ignored){}
    long now=SystemClock.elapsedRealtime();
    if(connected||archiveOnly){
      wifiHandover=now<handoverUntil;handoverUntil=0;
      reconnectUntil=now+(wifiHandover?600000:145000);attempts=0;
    }
    if(lan.automatic() && !WristService.keeping(this)){
      try{
        if(!app.getSystemService(BluetoothManager.class).getAdapter().isEnabled()){
          radioOff=waiting=true;reset("Cercant la Mica per Wi-Fi…");lan.seek(0);return;
        }
      }catch(RuntimeException ignored){}
    }
    if(WristService.keeping(this)&&permanent()){
      try{
        BluetoothAdapter a=app.getSystemService(BluetoothManager.class).getAdapter();
        if(a==null || !a.isEnabled()){radioChanged();return;}
      }catch(SecurityException ex){close("Revisa el permís de dispositius propers.");return;}
      if(!own){forgotten();return;}
      attempts=Math.min(attempts+1,5);
      rejoin(device,attempts==1?2000:attempts==2?5000:attempts==3?9000:30000);
      return;
    }
    int delay=wifiHandover?archiveRetry(own,reconnectUntil-now,attempts++):
      retryDelay(last()?8:status,true,own,reconnectUntil-now,attempts++);
    if(delay==0){
      if(lan.automatic() && last() && own){temporary(device,30000);return;}
      close(message);return;
    }
    temporary(device,delay);
  }
  private void temporary(BluetoothDevice device,int delay){
    DebugLog.record(Step.RETRY,delay);
    final String message="Sense resposta. Obre Bluetooth a la Mica i mostra el PIN.";
    waiting=true;
    reset(wifiHandover?"La Mica està fent una còpia per Wi-Fi. Es reprendrà el Bluetooth.":"Esperant la Mica…");
    lan.seek(1000);
    int id=generation;
    main.postDelayed(()->{
      if(generation!=id)return;
      // Keep listening for this one bonded watch while Pocket is visible.
      // A late Bluetooth return must not depend on first finding it on Wi-Fi.
      boolean local=last() && lan.automatic();
      boolean background=local && (attempts>=3 || SystemClock.elapsedRealtime()>=reconnectUntil);
      if(!local && ((!last()&&!WristService.keeping(this))||SystemClock.elapsedRealtime()>=reconnectUntil)){close(message);return;}
      try{
        if(local && !app.getSystemService(BluetoothManager.class).getAdapter().isEnabled()){
          radioOff=waiting=true;reset("Cercant la Mica per Wi-Fi…");lan.seek(0);return;
        }
        if(device.getBondState()!=BluetoothDevice.BOND_BONDED){forgotten();return;}
        gatt=device.connectGatt(app,background,callback,BluetoothDevice.TRANSPORT_LE);
        if(gatt==null){if(local)temporary(device,30000);else close(message);return;}
        if(!background)main.postDelayed(timeout,14000);
      }catch(RuntimeException ex){close(message);}
    },delay);
  }
  boolean connected;
  private long nextAudio;
  private ByteArrayOutputStream turn;
  private int voiceFrames,peak;
  private boolean measure;
  private Voice codec;
  private String voiceBlock="";
  VoiceProgress voiceProgress;
  boolean voiceInBackground;
  long voiceTime;
  int voiceMillis;
  // The watch caps recordings at 15 seconds. A missing F must not retain
  // a half turn or block future channel switches after the CPU lease ends.
  private final Runnable captureExpired=this::expireCapture;
  private void expireCapture(){
    if(turn==null)return;
    DebugLog.record(Step.VOICE_MISSED,turn.size()/32);
    if(wrist.active())wrist.cancel();else if(ui!=null)ui.cancelSpeech();
    turn=null;power.release();voiceBlock="Àudio interromput · revisa Pocket";
    showVoice(VoiceProgress.LOST);
  }
  private void showVoice(VoiceProgress next){
    if(next==null||next==VoiceProgress.WATCH)voiceInBackground=false;
    if(next==VoiceProgress.START)voiceInBackground=!visible();
    if(next==null || next==VoiceProgress.START || next==VoiceProgress.WATCH)voiceMillis=0;
    if(next==VoiceProgress.RECEIVED && turn!=null)voiceMillis=turn.size()/32;
    voiceTime=next==null?0:System.currentTimeMillis();
    voiceProgress=next;
    if(ui!=null)ui.voiceSetup.progress();
  }
  private final WristVoice wrist=new WristVoice(this);
  final WristPower power=new WristPower(this);
  private String lang="ca",ext;
  boolean languageControl;
  private SpeechLanguages watchLanguages,requestedLanguages,voiceInput;
  private boolean localTurn;
  boolean localNote(){
    return node.usesNode()&&node.voiceMode()==NodeVoice.NOTE&&prefs.getBoolean(WhisperNotes.FOR_WATCH,false);
  }
  boolean missingVoiceModel(){return localNote()&&!WhisperNotes.installed(app);}
  boolean turnLocal(){return localTurn;}
  SpeechLanguages spokenLanguages(){
    return watchLanguages!=null?watchLanguages:SpeechLanguages.read(prefs);
  }
  SpeechLanguages turnLanguages(){return voiceInput!=null?voiceInput:spokenLanguages();}
  boolean acceptsLanguages(){
    return connected&&languageControl&&!watchLocked&&requestedLanguages==null&&turn==null&&
        !serviceVoice()&&!limited()&&backup==null&&(ui==null||ui.canChangeChannel());
  }
  boolean changeLanguages(SpeechLanguages next,String peer){
    if(!acceptsLanguages()||peer.isEmpty()||!peer.equals(peer()))return false;
    requestedLanguages=next;
    send("Sl"+next.wire());
    main.postDelayed(()->{
      if(requestedLanguages==next){
        requestedLanguages=null;
        if(connected)send("S?");
        note("Idiomes desats a Pocket. Comprova els del rellotge.");
      }
    },6500);
    return true;
  }
  private void observeLanguages(String digits){
    SpeechLanguages next=SpeechLanguages.parse(digits);
    if(next==null&&!"00".equals(digits))return;
    languageControl=true;
    watchLanguages=next;
    if(requestedLanguages!=null&&requestedLanguages.wire().equals(digits)){
      requestedLanguages=null;
      note("Idiomes desats a la Mica i a Pocket · "+next.label());
    }
    if(ui!=null)ui.voiceSetup.refresh();
  }
  private File pending;
  private FileOutputStream stream;
  private final CRC32 crc=new CRC32();
  private long bytes;
  private int seq;
  private final StringBuilder marks=new StringBuilder();
  private boolean failed;
  private final Runnable timeout=()->{if(!connected)lost(gatt,8,"Sense resposta. Obre Bluetooth a la Mica i torna-hi.");};

  final AutoCopies copies;
  final ClawNode node;
  final DiagnosticSync diagnostics;
  final AlertMirror notices=new AlertMirror(this);
  private BackupBle backup;
  UpdateWire.Version installed;
  boolean offerRestore;
  boolean sendBackup(BackupBle owner,byte[] frame){
    if(!connected||watchLocked||archiveOnly||peer().isEmpty()||(!wifi() && (gatt==null||input==null))||
       frame.length<10||frame.length>172||frame[0]!='~'||studioFrame!=null||stream!=null||turn!=null||
       (backup!=null&&backup!=owner))return false;
    if(backup==null){
      backup=owner;
      if(gatt!=null)try{gatt.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH);}catch(SecurityException ignored){}
    }
    outgoing.removeIf(item->item[0]=='~');
    outgoing.addFirst(frame);drain();
    return true;
  }
  void endBackup(BackupBle owner){
    if(owner==null||backup!=owner)return;
    backup=null;outgoing.removeIf(item->item[0]=='~');
    if(gatt!=null&&connected)try{gatt.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_BALANCED);}catch(SecurityException ignored){}
    diagnostics.refresh();
  }
  private void cancelBackup(){
    if(backup!=null){backup.lost();endBackup(backup);}
  }
  boolean sendDiagnostic(byte[] frame){
    if(backup!=null||!DebugLog.enabled||!connected||watchLocked||peer().isEmpty()||(!wifi() && (gatt==null||input==null))||
       writing||!outgoing.isEmpty()||!calendarFrames.isEmpty()||studioFrame!=null||
       turn!=null||stream!=null||frame.length!=14||frame[0]!='%')return false;
    enqueue(frame);return true;
  }
  void dropDiagnostic(){outgoing.removeIf(item->item[0]=='%');}
  Link(Context context){
    app=context.getApplicationContext();
    DebugLog.init(app);
    diagnostics=new DiagnosticSync(this);
    prefs=app.getSharedPreferences("private",Context.MODE_PRIVATE);
    lan=new LanClient(this);
    if(context instanceof Main)ui=(Main)context;
    copies=new AutoCopies(this);
    node=new ClawNode(prefs,new ClawNode.Transport(){
      public String address(){return peer();}
      public boolean available(){return connected&&!watchLocked&&!peer().isEmpty();}
      public boolean send(byte[] data){
        if(!available()||data.length==0||data.length>=2048||outgoing.size()>64)return false;
        int seq=0;
        for(int i=0;i<data.length;i+=170){
          int n=Math.min(170,data.length-i);
          byte[] frame=new byte[n+2];
          frame[0]='#';frame[1]=(byte)(seq++|(i+n==data.length?128:0));
          System.arraycopy(data,i,frame,2,n);
          outgoing.add(frame);
        }
        Arrays.fill(data,(byte)0);
        drain();return true;
      }
      public void status(String text,boolean refresh){
        if(node.chatReady())power.connected();
        if(ui!=null)ui.nodeStatus(text,refresh);else wrist.refresh();
      }
      public void voiceStatus(String text){
        if(ui!=null){ui.refreshVoiceState();ui.status(text);}else wrist.refresh();
      }
      public void activity(AgentActivity activity){
        boolean watch=wrist.progress(activity);
        if(ui!=null)watch|=ui.showActivity(activity);
        if(watch)activity.relay(main,()->{
          if(connected&&!watchLocked&&node.activity()==activity&&authorized(Main.VOICE_PEER)&&outgoing.size()<8)
            Link.this.send("A"+activity.current().label(lang)+"…");
        });
      }
      public void agentChanged(){
        stopWrist();
        showVoice(null);
        if(ui!=null)ui.agentChanged();else wrist.refresh();
      }
    });
  }
  void note(String s){
    lastNote=s;
    if(ui!=null){ui.status(s);ui.linkChanged();}
    WristService.refresh(this);
  }
  void close(String reason){
    dismissedBeforeSwitch=false;
    lan.stop();
    WristService.stop(this);reconnectUntil=handoverUntil=0;wifiHandover=false;attempts=0;
    waiting=radioOff=false;reset(reason);
    if(ui==null){Alerts.unbind(this);copies.close();}
  }
  private void reset(String reason){
    lan.resetReport();
    cancelBackup();
    notices.disconnect();
    diagnostics.stop();
    if(turn!=null)DebugLog.record(Step.VOICE_MISSED,turn.size()/32);
    generation++;copies.reset();
    wrist.cancel();power.release();voiceBlock="";showVoice(null);node.reset();
    reviewing=manualAttempt=allowBond=negotiating=false;pairingHint="";
    main.removeCallbacksAndMessages(null);
    if(connected && ui!=null)ui.cancelSpeech();
    watchLocked=false;settings=null;appearance=null;sleepReport=coverReport=null;installed=null;reportedGate=0;
    languageControl=localTurn=false;watchLanguages=requestedLanguages=voiceInput=null;
    flushCalendar(false);
    connected=archiveOnly=writing=requesting=authenticating=false;
    currentWrite=null;authenticated="";fullCalendar=false;studioComplete(false);
    Alerts.end(this);
    outgoing.clear();
    nextAudio=0;
    try{
      if(scanner!=null)scanner.stopScan(scan);
      if(gatt!=null){gatt.disconnect();gatt.close();}
    }catch(SecurityException ignored){}
    gatt=null;input=null;scanner=null;turn=null;
    if(ui!=null)ui.resetPhone();
    discard();
    note(reason);
  }
  void start(){
    DebugLog.record(Step.LINK_START);
    pairingError="";
    close("Cercant la Mica…");
    BluetoothAdapter adapter=app.getSystemService(BluetoothManager.class).getAdapter();
    if(adapter==null||!adapter.isEnabled()){note("Activa el Bluetooth del mòbil.");return;}
    scanner=adapter.getBluetoothLeScanner();
    if(scanner==null){note("Bluetooth no disponible");return;}
    try{
      scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()),
          new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(),scan);
      main.postDelayed(timeout,65000);note("Cercant la Mica…");
    }catch(SecurityException e){close("Cal autoritzar els dispositius propers.");}
  }
  final ScanCallback scan=new ScanCallback(){
    @Override public void onScanFailed(int code){main.post(()->{if(scanner!=null){
      DebugLog.record(Step.SCAN_FAILED,code);close("No es pot iniciar la cerca · "+code);
    }});}
    @Override public void onScanResult(int type,ScanResult result){
      if(gatt!=null||scanner==null||ui==null)return;
      try{scanner.stopScan(this);}catch(SecurityException revoked){close("Revisa el permís de Bluetooth.");return;}
      scanner=null;main.removeCallbacks(timeout);
      int session=generation;
      BluetoothDevice device=result.getDevice();
      final boolean bonded;
      try{bonded=device.getBondState()==BluetoothDevice.BOND_BONDED;}
      catch(SecurityException ex){close("Revisa el permís de dispositius propers.");return;}
      reviewing=true;
      Runnable pair=()->{
        if(generation!=session || !reviewing || ui==null)return;
        reviewing=false;manualAttempt=true;
        DebugLog.record(Step.PAIR,bonded?1:0);
        try{
          // A remembered Android bond can outlive the previous Pocket app.
          // Only a new, explicit Vincula permits initiating a system pairing.
          allowBond=!bonded;
          gatt=device.connectGatt(app,false,callback,BluetoothDevice.TRANSPORT_LE);
          if(gatt==null){pairingFailed("No s’ha pogut obrir el Bluetooth.");return;}
          main.postDelayed(timeout,18000);
          progress(bonded?"Provant l’enllaç desat a Android. Mantén el rellotge desbloquejat.":"Obrint la connexió Bluetooth amb la Mica…");
        }catch(SecurityException ex){pairingFailed("Revisa el permís de dispositius propers.");}
         catch(RuntimeException ex){pairingFailed("No s’ha pogut iniciar la connexió.");}
      };
      if(device.getAddress().equals(prefs.getString("paired",""))&&bonded)
        pair.run();
      else ui.reviewPairing(device.getAddress(),bonded,pair,()->{
        if(generation==session && reviewing)close("Connexió cancel·lada.");
      });
    }
  };
  private void progress(String text){pairingHint=text;note(text);}
  private void pairingFailed(String text){DebugLog.record(Step.PAIR_FAILED);pairingError=text;close(text);}
  // Some controllers do not ask for a PIN on their own. Request it through
  // Android after the user approves this exact peripheral. Never initiate
  // pairing from background retries or treat a GATT connection as a bond.
  private void secureLink(BluetoothGatt g){
    BluetoothDevice device=g.getDevice();
    int state=device.getBondState();
    DebugLog.record(Step.BOND,state);
    if(state==BluetoothDevice.BOND_BONDED){negotiate(g);return;}
    if(!allowBond){pairingFailed("Android ja no conserva l’enllaç. Torna a vincular la Mica.");return;}
    allowBond=false;
    if(state==BluetoothDevice.BOND_NONE)device.createBond();
    progress("Escriu el PIN del rellotge a la finestra d’Android. Si no surt, obre les notificacions.");
    awaitSystemPairing(g,SystemClock.elapsedRealtime(),state==BluetoothDevice.BOND_BONDING);
  }
  private void awaitSystemPairing(BluetoothGatt g,long start,boolean seen){
    main.postDelayed(()->{
      if(g!=gatt || negotiating || connected)return;
      try{
        int state=g.getDevice().getBondState();
        if(state==BluetoothDevice.BOND_BONDED){negotiate(g);return;}
        if(state==BluetoothDevice.BOND_NONE && (seen || SystemClock.elapsedRealtime()-start>=4000)){
          pairingFailed(seen?"Android ha cancel·lat la vinculació. Comprova el PIN i torna-hi.":
              "Android no ha iniciat la vinculació. Comprova que el rellotge mostra el PIN.");
          return;
        }
        awaitSystemPairing(g,start,seen || state==BluetoothDevice.BOND_BONDING);
      }catch(SecurityException ex){pairingFailed("Revisa el permís de dispositius propers.");}
    },300);
  }
  private void negotiate(BluetoothGatt g){
    if(negotiating)return;
    negotiating=true;
    main.removeCallbacks(timeout);main.postDelayed(timeout,20000);
    if(manualAttempt)progress("Verificant l’enllaç amb el rellotge…");
    if(!g.requestMtu(247))lost(g,8,"No es pot negociar la mida de paquet.");
  }
  private void current(BluetoothGatt g,Runnable task){
    main.post(()->{
      if(gatt!=g)return;
      try{task.run();}catch(SecurityException e){close("Revisa el permís de dispositius propers.");}
      catch(IllegalStateException e){close("Comprova que el Bluetooth del mòbil continua actiu.");}
    });
  }
  final BluetoothGattCallback callback=new BluetoothGattCallback(){
    @Override public void onConnectionStateChange(BluetoothGatt g,int status,int state){
      current(g,()->{
        if(state==BluetoothProfile.STATE_DISCONNECTED||status!=0)lost(g,status,"Connexió tancada · "+status);
        else if(state==BluetoothProfile.STATE_CONNECTED){
          main.removeCallbacks(timeout);main.postDelayed(timeout,waiting?20000:65000);
          secureLink(g);
        }
      });
    }
    @Override public void onMtuChanged(BluetoothGatt g,int mtu,int status){
      current(g,()->{
        if(!negotiating)return;
        DebugLog.record(Step.MTU,status==0?mtu:-status);
        if(status!=0||mtu<177)lost(g,8,"El mòbil necessita MTU 177 o superior.");
        else if(!requesting){requesting=true;if(!g.discoverServices())lost(g,8,"Error de descoberta");}
      });
    }
    @Override public void onServicesDiscovered(BluetoothGatt g,int status){
      current(g,()->{
        BluetoothGattService svc=g.getService(SERVICE);
        DebugLog.record(Step.SERVICES,svc==null&&status==0?-1:status);
        if(status!=0||svc==null){lost(g,8,"No s’ha trobat micaOS.");return;}
        input=svc.getCharacteristic(WRITE);
        BluetoothGattCharacteristic output=svc.getCharacteristic(NOTIFY);
        if(input==null||output==null||!g.setCharacteristicNotification(output,true)||output.getDescriptor(CCC)==null||
            g.writeDescriptor(output.getDescriptor(CCC),BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)!=BluetoothStatusCodes.SUCCESS)
          lost(g,8,"No s’han pogut activar les respostes.");
      });
    }
    @Override public void onDescriptorWrite(BluetoothGatt g,BluetoothGattDescriptor d,int status){
      current(g,()->{
        DebugLog.record(Step.SUBSCRIBE,status);
        if(status!=0){lost(g,8,"Revisa la vinculació i torna-ho a provar.");return;}
        waitForBond(g);
      });
    }
    @Override public void onCharacteristicWrite(BluetoothGatt g,BluetoothGattCharacteristic c,int status){
      current(g,()->written(g,status));
    }
    @Override public void onCharacteristicChanged(BluetoothGatt g,BluetoothGattCharacteristic c,byte[] data){
      current(g,()->notified(data));
    }
  };
  void written(BluetoothGatt g,int status){
    if(!writing || currentWrite==null)return;
    writing=false;
    byte[] sent=currentWrite;currentWrite=null;
    power.written(sent);
    if(sent[0]=='&'){lan.written(sent,status);drain();return;}
    if(sent!=null&&sent[0]=='v'){
      if(status!=BluetoothGatt.GATT_SUCCESS)reportedGate=0;
      drain();return;
    }
    if(sent!=null&&sent[0]==':'){
      boolean ok=status==BluetoothGatt.GATT_SUCCESS;
      notices.written(sent,ok);
      if(!ok&&sent.length==2&&sent[1]=='C'&&!watchLocked){
        close("No s’han pogut retirar les notificacions. S’ha tancat l’enllaç.");return;
      }
      drain();return;
    }
    if(sent!=null&&sent[0]=='~'){
      if(backup!=null&&status!=BluetoothGatt.GATT_SUCCESS)backup.rejected(sent);
      drain();return;
    }
    if(sent!=null&&sent[0]=='%'){
      if(status!=BluetoothGatt.GATT_SUCCESS)diagnostics.rejected(sent,status);
      drain();return;
    }
    if(status!=BluetoothGatt.GATT_SUCCESS)DebugLog.record(Step.WRITE_ERROR,status);
    if(sent!=null && sent[0]=='@'){
      if(sent==studioFrame)studioComplete(status==BluetoothGatt.GATT_SUCCESS);
      drain();return;
    }
    if(authenticating && sent!=null && sent.length==2 && sent[0]=='^' && sent[1]=='P'){
      if(status==BluetoothGatt.GATT_SUCCESS){authenticated(g,true);drain();}
      else enqueue("^L".getBytes(UTF_8));
      return;
    }
    if(authenticating && sent!=null && sent.length==2 && sent[0]=='^' && (sent[1]=='L'||sent[1]=='R')){
      if(status!=BluetoothGatt.GATT_SUCCESS){
        if(sent[1]=='L')enqueue("^R".getBytes(UTF_8));else clockProbe();
        return;
      }
      main.removeCallbacks(timeout);authenticating=false;waiting=false;archiveOnly=true;
      authenticated=identity(g);
      DebugLog.record(Step.CONNECTED,2);
      if(lan.allowed())enqueue("&?".getBytes(UTF_8));
      note("Mica connectada · Desbloqueja el rellotge per configurar-lo");
      drain();return;
    }
    if(status!=BluetoothGatt.GATT_SUCCESS){
      if(sent!=null && sent[0]=='#'){
        outgoing.removeIf(frame->frame[0]=='#');node.rejected();drain();return;
      }
      if(sent!=null && sent[0]=='^'){drain();return;}
      if(sent!=null && sent[0]=='U'){
        if(ui!=null)ui.wake.failed("Revisa el bloqueig del rellotge i la versió de micaOS.");drain();return;
      }
      if(authenticating){lost(g,8,"Desbloqueja la Mica i revisa la vinculació.");return;}
      if(sent!=null && (sent[0]=='S'||sent[0]=='H')){
        if(sent.length>=2&&sent[0]=='S'&&sent[1]=='l')requestedLanguages=null;
        if(ui!=null)ui.settingRejected();
        drain();return;
      }
      if(sent!=null && calendarFrame(sent)){calendarTimeout.run();drain();return;}
      if(sent!=null && (sent[0]=='N'||sent[0]=='R')){
        if(sent[0]=='N' && sent.length==2){close("S’han retirat les notificacions i s’ha tancat l’enllaç.");return;}
        drain();return;
      }
      if(rejected!=null)calendarTimeout.run();
      outgoing.clear();power.release();studioComplete(false);note("La Mica ha rebutjat la petició. Revisa els permisos i el bloqueig.");
      return;
    }
    if(authenticating && sent!=null && sent[0]=='T'){
      authenticated(g,false);
    }else if(sent!=null && sent==endCalendar){
      DebugLog.record(Step.CALENDAR,1);
      Runnable success=done;flushCalendar(false);
      if(success!=null)success.run();
    }
    drain();
  }
  void notified(byte[] data){
    if(connected || (archiveOnly && data.length>0 && (data[0]=='^' ||
        (data.length==10 && data[0]=='&' && data[1]=='S' && lan.allowed()))))receive(data);
    else if(archiveOnly && !authenticating && data.length==2 && data[0]=='C' && data[1]=='?'){
      // The watch sends the agenda refresh only after unlocking. Finish
      // the usual clock handshake before allowing any general traffic.
      authenticating=true;main.postDelayed(timeout,14000);clockProbe();
    }
  }
  private String identity(BluetoothGatt g){
    return g!=null?g.getDevice().getAddress():wifi()?prefs.getString("paired",""):"";
  }
  private void authenticated(BluetoothGatt g,boolean limited){
    if(g==null?!wifi() || !lan.allowed():g.getDevice().getBondState()!=BluetoothDevice.BOND_BONDED){
      close("Cal tornar a vincular el rellotge.");return;
    }
    archiveOnly=authenticating=waiting=radioOff=manualAttempt=allowBond=false;
    pairingHint=pairingError="";
    connected=true;watchLocked=limited;main.removeCallbacks(timeout);
    offerRestore=!dismissedBeforeSwitch;
    dismissedBeforeSwitch=false;
    reconnectUntil=handoverUntil=0;wifiHandover=false;attempts=0;
    authenticated=identity(g);
    String previous=prefs.getString("paired","");
    if(!previous.isEmpty()&&!previous.equals(authenticated)){DebugLog.replaced();lan.replaced();}
    DebugLog.record(Step.CONNECTED,limited?1:0);
    prefs.edit().putString("paired",authenticated).putString(LAST,authenticated).apply();
    if(g!=null)g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_BALANCED);
    lan.touched();
    DebugLog.record(Step.CHANNEL,wifi()?2:1);
    note(limited?"Mica bloquejada · Ajustos disponibles":"Mica connectada · Hora sincronitzada");
    if(!limited)send("^H");
    send("H?");
    if(lan.allowed())send("&?");
    if(!limited){power.connecting();node.linked();}
    if(ui!=null)ui.connectedPhone();
    diagnostics.refresh();
  }
  private void waitForBond(BluetoothGatt g){
    if(g!=gatt)return;
    if(g.getDevice().getBondState()!=BluetoothDevice.BOND_BONDED){
      main.postDelayed(()->waitForBond(g),350);return;
    }
    if(connected||authenticating)return;
    authenticating=true;
    note("Comprovant l’enllaç…");
    if(g.getDevice().getAddress().equals(prefs.getString("paired","")))
      enqueue("^P".getBytes(UTF_8));
    else clockProbe();
  }
  private void clockProbe(){
    enqueue(("T"+System.currentTimeMillis()/1000).getBytes(UTF_8));
  }
  void wake(String text){
    if(!connected || text.length()>40 || !text.startsWith("U"))return;
    if(text.startsWith("U-"))outgoing.removeIf(item->item[0]=='U');
    if(text.startsWith("U%"))outgoing.removeIf(item->item.length>1&&item[0]=='U'&&item[1]=='%');
    outgoing.addFirst(text.getBytes(UTF_8));drain();
  }
  private int reportedGate;
  private long reportedDestination;
  void voiceGate(int gate){
    if(!connected || watchLocked || peer().isEmpty() || installed==null || !installed.supports(11) ||
       gate<1 || gate>(installed.supports(13)?8:7) || outgoing.size()>64)return;
    long destination=0;
    if(installed.supports(15) && !node.active() && prefs.getInt("provider",0)>0){
      destination=prefs.getLong(AgentProfiles.OTHER_ID,0);
      if(destination==0){
        destination=Brain.newDestination();
        prefs.edit().putLong(AgentProfiles.OTHER_ID,destination).apply();
      }
    }
    if(gate==reportedGate && destination==reportedDestination)return;
    outgoing.removeIf(d->d.length>=2 && d[0]=='v');
    reportedGate=gate;
    reportedDestination=destination;
    send("v"+gate+(destination==0?"":"/"+destination));
  }
  void send(String s){
    if(!connected){note("Primer connecta la Mica.");return;}
    byte[] data=s.getBytes(UTF_8);
    if("D".equals(s))power.ending(data);
    if(data.length>172){
      int n=172;
      while(n>0 && (data[n]&192)==128)n--;
      data=Arrays.copyOf(data,n);
    }
    enqueue(data);
  }
  void preview(String words) {
    if(turn==null || failed)return;
    outgoing.removeIf(d->d[0]=='Q');
    send("Q"+words);
  }
  void reply(String text) {
    reply("",text);
  }
  void reply(String question,String text) {
    if(voiceProgress==VoiceProgress.RECEIVED)showVoice(VoiceProgress.ANSWER);
    DebugLog.record(Step.REPLY,0);
    if(installed!=null&&installed.supports(14)){
      java.util.List<String> quote=Voice.answer(question);
      if(quote.isEmpty())send("q!");
      else for(String part:quote)send("q"+part.substring(1));
    }
    for(String packet:Voice.answer(text))send(packet);
    send("A"+Alerts.clean(text,110));
  }
  // Keep the actionable instructions under Llegeix. An explanation from
  // Pocket is not a successful assistant reply in the diagnostic timeline.
  void voiceHelp(String hint,String instructions){
    if(voiceProgress==VoiceProgress.RECEIVED)showVoice(VoiceProgress.HELP);
    for(String packet:Voice.answer(instructions))send(packet);
    send("A"+hint);
  }
  void speak(short[] samples,String words){
    if(!connected)return;
    power.playing(samples.length);
    DebugLog.record(Step.REPLY,1);
    Voice encoder=new Voice();
    java.util.ArrayDeque<Voice.Page> pages=Voice.pages(words,samples.length);
    if(pages.size()<2)pages.clear();
    for(int i=0;i<samples.length && i<16000*60;i+=320){
      if(!pages.isEmpty()&&i>=pages.peek().offset)send("A"+pages.remove().text);
      enqueue(encoder.pack(samples,i));
    }
    send("D");
  }
  private void enqueue(byte[] data){
    if(outgoing.size()>=3200){close("La cua d’enviament és plena.");return;}
    outgoing.add(data);drain();
  }
  private void drain(){
    if((!connected&&!archiveOnly&&!authenticating)||(gatt==null&&!wifi())||writing)return;
    java.util.Deque<byte[]> queue=outgoing.isEmpty()?calendarFrames:outgoing;
    if(queue.isEmpty())return;
    byte[] data=queue.peek();
    boolean audio=data[0]=='P';
    long now=SystemClock.uptimeMillis();
    if(audio && now<nextAudio){main.removeCallbacks(next);main.postAtTime(next,nextAudio);return;}
    boolean queued;
    try{
      boolean command=audio || (data==studioFrame && studioFast);
      queued=wifi()?lan.send(data):gatt.writeCharacteristic(input,data,command?BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE:
        BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)==BluetoothStatusCodes.SUCCESS;
    }catch(SecurityException e){close("Revisa el permís de dispositius propers.");return;}
    if(queued){
      currentWrite=queue.remove();writing=true;
      if(data[0]!='%' && data[0]!='v' && data[0]!='&')lan.touched();
      if(audio)nextAudio=now+20;
    }else main.postDelayed(next,30);
  }
  private final Runnable next=this::drain;
  private void discard(){
    try{if(stream!=null)stream.close();}catch(IOException ignored){}
    if(pending!=null)pending.delete();
    pending=null;stream=null;
  }
  private static boolean voiceFrame(byte[] d){
    return d[0]=='P'||d[0]=='D'||d[0]=='A'||d[0]=='Q'||d[0]=='q'||d[0]=='Z';
  }
  private void receive(byte[] raw) {
    if(raw.length==0)return;
    if(raw[0]=='&'){lan.receive(raw);return;}
    if(raw[0]!='%')lan.touched();
    if(raw[0]==':'){notices.receive(raw);return;}
    if(raw[0]=='~'){if(backup!=null)backup.receive(raw);return;}
    if(raw[0]=='%'){diagnostics.receive(raw);return;}
    if(raw[0]=='#'){node.receive(raw);return;}
    if(raw[0]=='^'){
      if(raw.length==2&&raw[1]=='W'){
        if(WristService.keeping(this))handoverUntil=SystemClock.elapsedRealtime()+5000;
        note("La Mica pausa el Bluetooth per copiar a WebDAV.");
      }else copies.receive(raw);
      return;
    }
    String payload=raw[0]=='V'||raw[0]=='O'?"":new String(raw,1,raw.length-1,UTF_8);
    if(raw[0]=='S'){
      if(payload.startsWith("5")){observeLanguages(payload.substring(1));return;}
      if(payload.startsWith("3")){
        UpdateWire.Version advertised=UpdateWire.announcement(payload);
        if(advertised!=null&&connected&&!peer().isEmpty()){
          installed=advertised;
          if(installed.supports(12) && !lan.supported)send("&?");
          if(ui!=null)ui.linkChanged();else wrist.refresh();
        }
        return;
      }
      // USB beta 4 sends this short extension immediately before S1.
      // Older watches continue to use S1 without the new controls.
      if(payload.startsWith("4")){coverReport="S"+payload;return;}
      if(payload.startsWith("2")){sleepReport="S"+payload;return;}
      WatchSettings value=WatchSettings.parse("S"+payload,sleepReport,coverReport);
      if(value!=null){
        sleepReport=coverReport=null;
        boolean unlocked=watchLocked&&!value.locked;
        boolean locked=!watchLocked&&value.locked;
        settings=value;watchLocked=value.locked;
        if(locked||unlocked){
          DebugLog.record(Step.LOCK,locked?1:0);
          diagnostics.refresh();
        }
        if(locked){
          main.removeCallbacks(captureExpired);
          reportedGate=0;cancelBackup();notices.reset();wrist.cancel();power.release();turn=null;voiceBlock="";showVoice(null);
          outgoing.removeIf(item->item[0]=='#'||item[0]=='v'||voiceFrame(item));node.locked();
        }
        if(watchLocked)flushCalendar(false);
        if(ui!=null)ui.report(value);
        if(unlocked){
          power.connecting();clockProbe();send("^H");node.linked();notices.sync();
          if(ui!=null)ui.connectedPhone();else wrist.refresh();
        }
        WristService.refresh(this);
      }
      return;
    }
    if(raw[0]=='H'){
      Appearance value=Appearance.parse("H"+payload);
      if(value!=null){appearance=value;if(ui!=null){ui.profile(value);ui.linkChanged();}}
      return;
    }
    if(raw[0]=='R'){Alerts.reject(payload);return;}
    if(raw.length==2&&raw[0]=='C'&&raw[1]=='?'){
      diagnostics.refresh();
      // The ordinary bond never publishes settings while locked. C? is
      // its unlock signal. Permanent mode gets the S1 report just after it.
      if(!watchLocked)notices.sync();
    }
    if(raw[0]=='C' && payload.equals(":96")){
      if(!fullCalendar){fullCalendar=true;if(ui!=null)ui.schedule.unlocked();}
      return;
    }
    if(watchLocked&&"BVF".indexOf(raw[0])>=0)return;
    if(ui==null&&"BVFIX".indexOf(raw[0])<0)return;
    try {
      switch(raw[0]){
        case '@':if(ui.workshop!=null&&raw.length<=143)ui.workshop.line("@"+payload);break;
        case 'U':ui.wake.packet(payload);break;
        case 'C':if(payload.equals("?")&&!watchLocked)ui.schedule.unlocked();break;
        case 'B':
          main.removeCallbacks(captureExpired);
          outgoing.removeIf(Link::voiceFrame);
          wrist.cancel();power.release();turn=null;failed=true;voiceBlock="";
          showVoice(VoiceProgress.START);
          // The watch accepts a reply only after F. Rejecting at B with
          // an immediate A/D would leave it waiting for the whole timeout.
          int marker=payload.indexOf('/');
          if(!node.acceptsTarget(marker<0?"":payload.substring(marker))){
            DebugLog.record(Step.BLOCKED,7);
            voiceBlock="Revisa el perfil actiu a Pocket";break;
          }
          if(marker>=0)payload=payload.substring(0,marker);
          if(!payload.matches("(ca|it|en|es)(T|[TV][1-4])?")){
            DebugLog.record(Step.BLOCKED,2);voiceBlock="Inici de veu invàlid";break;
          }
          int selected=payload.length()==4?payload.charAt(3)-'0':0;
          if(!node.acceptsVoice(selected)){
            DebugLog.record(Step.BLOCKED,7);
            if(ui!=null)ui.cancelSpeech();
            voiceBlock="Revisa el mode de veu a Pocket";break;
          }
          // Old firmware put its display language in B. An explicit dictation
          // choice must win. Keep one immutable pair until the turn ends.
          voiceInput=spokenLanguages();
          localTurn=localNote();
          lang=voiceInput.code();
          boolean silent=payload.length()>=3&&payload.charAt(2)=='T';
          if(!wrist.begin(selected,silent)&&!visible()){
            DebugLog.record(Step.BLOCKED,1);voiceBlock="Obre Mica Pocket al mòbil";break;
          }
          if(wrist.active())power.capturing();else power.record();
          main.postDelayed(captureExpired,22000);
          measure=DebugLog.enabled;peak=voiceFrames=0;
          DebugLog.record(Step.VOICE_START,Arrays.asList(Main.languages).indexOf(lang)+(silent?4:0));
          if(!wrist.active())ui.startListening(lang,silent);
          turn=new ByteArrayOutputStream();codec=new Voice();failed=false;note("Escoltant…");break;
        case 'V':
          if(!voiceBlock.isEmpty())break;
          ByteArrayOutputStream part=new ByteArrayOutputStream(640);
          if(failed||turn==null||turn.size()>=15*32000 || !codec.unpack(raw,part)){
            if(!failed)DebugLog.record(Step.BAD_FRAME,turn==null?1:turn.size()>=15*32000?2:3);
            failed=true;
          }else{
            byte[] block=part.toByteArray();
            if(turn.size()==0)showVoice(VoiceProgress.AUDIO);
            if(measure&&DebugLog.enabled){
              if(++voiceFrames==1)DebugLog.record(Step.FIRST_AUDIO);
              for(int i=1;i<block.length;i+=2)
                peak=Math.max(peak,Math.abs((block[i]<<8)|(block[i-1]&255)));
            }
            turn.write(block);if(ui!=null&&!wrist.active())ui.listen(block);
          }
          break;
        case 'F':
          main.removeCallbacks(captureExpired);
          if(turn==null&&voiceBlock.isEmpty()&&serviceVoice())break;
          outgoing.removeIf(d->d[0]=='Q');
          if(measure&&turn!=null){
            DebugLog.record(Step.FRAME_COUNT,voiceFrames);DebugLog.record(Step.PCM_PEAK,peak);
            DebugLog.record(Step.VOICE_MS,turn.size()/32);
          }
          DebugLog.record(Step.VOICE_END,turn==null?1:failed?2:turn.size()<=3200?3:0);
          if(!voiceBlock.isEmpty()){
            showVoice(VoiceProgress.BLOCKED);
            send("A"+voiceBlock);send("D");voiceBlock="";
          }else if(!failed && turn!=null && turn.size()>3200&&(wrist.active()||ui!=null)){
            showVoice(VoiceProgress.RECEIVED);
            if(wrist.active()){power.asking();wrist.send(turn.toByteArray(),lang);}
            else ui.recognize(turn.toByteArray(),lang,true);
          }else{
            showVoice(turn!=null&&!failed?VoiceProgress.SHORT:VoiceProgress.LOST);
            wrist.cancel();if(ui!=null)ui.cancelSpeech();
            send(turn!=null&&!failed?"AMantén premuda la Mica mentre parles":"AÀudio interromput · revisa Pocket");send("D");
          }
          turn=null;diagnostics.refresh();break;
        case 'L':ui.remoteNote(payload);break;
        case 'G':
          DebugLog.record(Step.TRANSFER,1);
          if(!payload.equals("wav")&&!payload.equals("ogg"))throw new IOException();
          discard();ext=payload;seq=0;bytes=0;crc.reset();marks.setLength(0);
          pending=File.createTempFile("audio-",".part",ui.getCacheDir());
          stream=new FileOutputStream(pending);note("Transferint la nota…");break;
        case 'M':case 'O':
          if(raw.length<2||stream==null||raw[1]!=(byte)seq++)throw new IOException();
          if(raw[0]=='M'){
            if(marks.length()>500000)throw new IOException();
            marks.append(new String(raw,2,raw.length-2,UTF_8));
          }else{
            if((bytes+=raw.length-2)>18000000)throw new IOException();
            stream.write(raw,2,raw.length-2);crc.update(raw,2,raw.length-2);
          }
          break;
        case 'Z':
          if(stream==null || !payload.equals(bytes+","+String.format(Locale.ROOT,"%08x",crc.getValue())))throw new IOException();
          stream.close();stream=null;
          ui.importNote(pending,ext,marks.toString());pending=null;
          DebugLog.record(Step.TRANSFER,2);
          break;
        case 'W':ui.forecast(payload);break;
        case 'J':ui.decision(payload,true);break;
        case 'K':ui.reading(payload);break;
        case 'I':
          main.removeCallbacks(captureExpired);
          DebugLog.record(Step.CANCEL,1);
          if(!watchLocked && voiceProgress!=null)showVoice(VoiceProgress.STOPPED);
          outgoing.removeIf(Link::voiceFrame);
          turn=null;voiceBlock="";wrist.cancel();power.release();if(ui!=null)ui.cancelSpeech();note("Conversa aturada");break;
        case 'X':
          if(payload.equals("voice")){
            main.removeCallbacks(captureExpired);
            // A mic failure can arrive before B. It must not cancel an
            // unrelated chat question or speech request on the phone.
            DebugLog.record(Step.VOICE_END,4);
            if(!watchLocked)showVoice(VoiceProgress.WATCH);
            if(turn!=null){
              if(wrist.active())wrist.cancel();else if(ui!=null)ui.cancelSpeech();
              power.release();
            }
            turn=null;voiceBlock="";
            note("Error d’àudio a la Mica.");break;
          }
          if(ui==null)break;
          throw new IOException();
      }
    }catch(IOException e){DebugLog.record(Step.TRANSFER,3);discard();note("Transferència interrompuda. Torna-ho a provar.");}
  }
}
