package cat.micaos.pocket;

import static cat.micaos.pocket.DebugLog.Step;

import android.Manifest;
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.media.RingtoneManager;
import android.net.Uri;
import android.hardware.usb.UsbManager;
import android.os.*;
import android.provider.Settings;
import android.text.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import java.text.DateFormat;
import java.util.*;
import java.util.concurrent.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;

public final class Main extends Activity {
  static final int PAPER=0xff0c1112,INK=0xffeff8f6,MINT=0xff90ebd1,MUTED=0xff9cb0ae,CARD=0xff182325,DARK=0xff11191b,SKY=0xffa3ccff,
    VIOLET=0xffcdb2ff,PEACH=0xffffb36c,RED=0xffffada9;
  static final String[] tabs={"Rellotge","Xat","Notes","Ajustos","Agenda"};
  static final String[] languages={"ca","es","en","it"};
  static final String[] languageNames={"Català","Castellano","English","Italiano"};
  static final String[] categories={"Veu","Reunió","Idea","Somni","Estèreo"};
  private final ExecutorService worker=Executors.newSingleThreadExecutor();
  SharedPreferences prefs;
  Link link;
  Workshop workshop;
  private FrameLayout badge;
  private byte[] portrait;
  private byte[][] selectedPets=new byte[3][];
  Bitmap[] portraits=new Bitmap[3];
  String petName(int profile){
    byte[] data=selectedPets[profile];
    return data==null?"":PetView.name(data);
  }
  private boolean tearingDown;
  private int petRevision;
  private long receivedAt=-2000;
  private int petState(){
    if(watchInput)return 1;
    if(sending)return 2;
    return SystemClock.uptimeMillis()-receivedAt<1900?3:0;
  }
  void refreshPet(){
    if(tearingDown||isFinishing()||isDestroyed())return;
    int request=++petRevision;
    searchWorker.submit(()->{
      PetShelf library=new PetShelf(this);
      byte[][] selected=new byte[3][];
      Bitmap[] icons=new Bitmap[3];
      for(int i=0;i<3;i++){
        selected[i]=library.selected(i);
        icons[i]=PetView.thumbnail(selected[i]);
      }
      runOnUiThread(()->{
        if(tearingDown||isFinishing()||isDestroyed()||request!=petRevision)return;
        byte[] latest=selected[link.node.active()?link.node.profiles.current:0];
        if(Arrays.deepEquals(selected,selectedPets)&&Arrays.equals(latest,portrait))return;
        selectedPets=selected;portraits=icons;portrait=latest;
        badge.removeAllViews();
        if(latest==null)systemBadge();
        else badge.addView(new PetView(this,latest,this::petState),-1,-1);
        if(tab==4||tab==1)show(tab);
      });
    });
  }
  private void systemBadge(){
    ImageView icon=new ImageView(this);
    icon.setImageResource(PocketArt.glyph(this));
    int pad=dp(6);
    icon.setPadding(pad,pad,pad,pad);
    badge.addView(icon,-1,-1);
  }
  private Brain brain;
  private Spoken speech;
  private NotePlayer player;
  private TextView status,connection;
  private Button backupKeep,shareVoice;
  private TextView voiceState;
  private AlertPanel alertsPage;
  private int backFromAlerts=-1;
  private Dashboard dashboard;
  private boolean keepAfterPair;
  private int optionPage;
  final VoiceSetup voiceSetup=new VoiceSetup(this);
  private int voiceFrom=-1;
  private boolean selectNode,jumpOptions;
  private int extraProvider;
  private DiagnosticPanel diagnosticPanel;
  private boolean diagnosticView;
  boolean ttsReady(){return speech.ready();}
  private final Runnable clearStatus=()->{if(status!=null)status.setVisibility(View.GONE);};
  static final String VOICE_PEER="voicePeer";
  private void updateSharing(){
    if(shareVoice!=null)shareVoice.setText(link.authorized(VOICE_PEER)?"Desactiva la veu del canell":
      prefs.contains(VOICE_PEER)?"Veu activa en una altra Mica · Retira":"Activa la veu en aquesta Mica");
    refreshVoiceState();alertStatus();
  }
  void refreshVoiceState(){
    voiceSetup.refresh();
    if(voiceState!=null)voiceState.setText(voiceSetup.summary());
    if(link!=null&&link.installed!=null&&link.installed.supports(11))
      link.voiceReady(voiceSetup.gate());
  }
  void alertStatus(){
    if(alertsPage!=null)alertsPage.refresh();
    if(tab==0&&dashboard!=null)dashboard.refresh();
  }
  void openAlerts(){backFromAlerts=tab;diagnosticView=false;show(3);}
  void closeAlerts(){int target=backFromAlerts;backFromAlerts=-1;show(target==3?3:0);}
  void shareWithWatch(boolean audio) {
    String key=audio?VOICE_PEER:Alerts.PEER;
    if(prefs.contains(key)){
      prefs.edit().remove(key).apply();
      if(audio)DebugLog.record(Step.VOICE_DISABLED);
      if(audio){link.stopWrist();cancelSpeech();}else Alerts.revoke(link);
      updateSharing();return;
    }
    String peer=link.peer();
    if(peer.isEmpty()){status("Primer connecta el rellotge que vols autoritzar.");return;}
    if(!audio&&prefs.getStringSet("allowed",Collections.emptySet()).isEmpty()){
      status("Tria les aplicacions que vols compartir.");return;
    }
    Runnable grant=()->{
      if(!peer.equals(link.peer())){status("Ha canviat l’enllaç. Torna-ho a provar.");return;}
      prefs.edit().putString(key,peer).apply();updateSharing();
      if(audio)DebugLog.record(Step.VOICE_UI,1);else link.notices.sync();
      status(audio?"Veu autoritzada en aquesta Mica.":"Notificacions autoritzades per a aquesta Mica.");
    };
    if(audio&&!nativeSpeech())authorize(new String[]{Manifest.permission.RECORD_AUDIO},grant);
    else grant.run();
  }
  void keepState(boolean active){
    if(backupKeep!=null)backupKeep.setText(active?"Atura el segon pla":"Mantén l’enllaç en segon pla");
    linkChanged();
  }
  void guide(String title,String message){
    new AlertDialog.Builder(this).setTitle(title).setMessage(message).setPositiveButton("Entesos",null).show();
  }
  void connect(){
    authorize(new String[]{Manifest.permission.BLUETOOTH_SCAN,Manifest.permission.BLUETOOTH_CONNECT},()->{
      try{
        android.bluetooth.BluetoothAdapter a=getSystemService(android.bluetooth.BluetoothManager.class).getAdapter();
        if(a==null){status("Aquest mòbil no admet Bluetooth.");return;}
        if(!a.isEnabled()){
          startActivityForResult(new Intent(android.bluetooth.BluetoothAdapter.ACTION_REQUEST_ENABLE),19);
        }else link.start();
      }catch(RuntimeException e){status("Activa el Bluetooth i comprova el permís de dispositius propers.");}
    });
  }
  void disconnect(){keepAfterPair=false;link.disconnect();}
  private enum PairStep { Confirm, Pin, Recovery }
  private PairStep pairStep;
  private AlertDialog pairWindow;
  private ScrollView pairInstructions;
  // Android's two-button alert footer can clip its second row at large
  // font sizes. Keep one exit fixed and scroll the action with its context.
  private void pairingDialog(PairStep step,String title,String[] paragraphs,String action,Runnable proceed,
                             String back,Runnable cancel){
    if(tearingDown || isFinishing() || isDestroyed()){
      if(step==PairStep.Confirm)cancel.run();
      return;
    }
    if(pairWindow!=null)pairWindow.dismiss();
    LinearLayout panel=group(LinearLayout.VERTICAL),body=group(LinearLayout.VERTICAL);
    panel.setPadding(dp(16),dp(10),dp(16),dp(14));
    ScrollView scroll=new ScrollView(this);
    panel.addView(scroll,new LinearLayout.LayoutParams(-1,-2,1));
    scroll.addView(body);
    body.setPadding(dp(3),0,dp(3),dp(2));
    label(body,title,21,INK).setAccessibilityHeading(true);
    for(int i=0;i<paragraphs.length;i++){
      TextView text=label(body,paragraphs[i],15,i==0?MINT:INK);
      text.setPadding(0,dp(6),0,0);
    }
    AlertDialog dialog=new AlertDialog.Builder(this).setView(panel).create();
    pairWindow=dialog;pairStep=step;pairInstructions=scroll;
    dialog.setOnDismissListener(d->{
      if(pairWindow==dialog){pairWindow=null;pairInstructions=null;}
    });
    button(body,action,MINT,()->{dialog.dismiss();proceed.run();});
    button(panel,back,INK,dialog::cancel);
    if(cancel!=null)dialog.setOnCancelListener(d->cancel.run());
    dialog.show();
    dialog.getWindow().setBackgroundDrawable(shape(CARD,23));
  }
  void reviewPairing(String address,boolean bonded,Runnable accept,Runnable cancel){
    String message=bonded?
        "Android ja té aquesta Mica vinculada. Desbloqueja el rellotge i obre Bluetooth. Es provarà l’enllaç desat sense demanar un altre PIN.":
        "Obre Bluetooth al rellotge i toca Mostra el PIN Bluetooth o Connecta. Quan vegis les sis xifres, toca Vincula i escriu-les a la finestra d’Android. Si no apareix, mira les notificacions.";
    pairingDialog(PairStep.Confirm,bonded?"Reconnecta la Mica?":"Vincula la Mica?",new String[]{
        "Bluetooth · "+address,message,"Confirma només si és el teu rellotge."},
        bonded?"Reconnecta":"Vincula",accept,"Cancel·la",cancel);
  }
  void repairBluetooth(){
    pairingDialog(PairStep.Pin,"Quin PIN he de fer servir?",new String[]{
        "Fes servir el PIN de Bluetooth. El codi de bloqueig i el PIN del panell web són diferents.",
        "1. Desbloqueja la Mica i obre Bluetooth. Si veus el QR del panell web, toca Bluetooth a baix.",
        "2. Al rellotge, toca Mostra el PIN Bluetooth o Connecta. A Pocket, toca Connecta per Bluetooth i després Vincula.",
        "3. Escriu les sis xifres a la finestra d’Android. Si no surt, mira les notificacions.",
        "Si ja estaven vinculats, prova Reconnecta. Pot ser que Android no et demani cap PIN."},
        "Ja estava vinculada",this::previousPairing,"Tanca",null);
  }
  private void previousPairing(){
    pairingDialog(PairStep.Recovery,"Recupera l’enllaç",new String[]{
        "Primer desconnecta altres mòbils o apps que facin servir la Mica i prova Reconnecta.",
        "Només si continua fallant, torna a vincular els dispositius. Perdràs l’enllaç Bluetooth, les alarmes compartides i les còpies automàtiques al mòbil. Les notes es conserven.",
        "1. Als ajustos Bluetooth d’Android, oblida només micaOS.",
        "2. A la Mica, obre Bluetooth → Torna a vincular → Esborra i mostra el PIN. En versions anteriors, toca Oblida dispositius → Confirma.",
        "3. Torna a Pocket i connecta la Mica amb el nou PIN de Bluetooth."},
        "Obre Bluetooth",()->{
          try{startActivity(new Intent(Settings.ACTION_BLUETOOTH_SETTINGS));}
          catch(ActivityNotFoundException|SecurityException ex){status("Obre els ajustos Bluetooth del mòbil.");}
        },"Enrere",this::repairBluetooth);
  }
  void needsWatch(Runnable action){
    if(link.connected){action.run();return;}
    if(link.limited()){guide("Desbloqueja la Mica","Prem BOOT una vegada. Amb versions anteriors, mantén premut PWR. Per canviar els ajustos de pantalla amb el rellotge bloquejat, activa Bluetooth → Sempre actiu a la Mica.");return;}
    if(link.busy()){status("Espera que acabi la connexió amb la Mica.");return;}
    dialog("Connecta el rellotge","A la Mica, obre Bluetooth i toca Mostra el PIN Bluetooth o Connecta. Escriu el codi de la pantalla quan Android te’l demani.","Connecta",this::connect);
  }
  void background(){
    if(WristService.keeping(link)){link.userStop();return;}
    if(!link.connected){
      if(link.busy()){status("Espera que acabi la connexió.");return;}
      dialog("Sempre connectada","Connecta primer la Mica. Android et demanarà permís per mostrar la notificació amb què pots aturar l’enllaç.","Connecta",()->{keepAfterPair=true;connect();});
      return;
    }
    String peer=link.peer();
    authorize(new String[]{Manifest.permission.POST_NOTIFICATIONS},()->{
      if(!link.connected || !peer.equals(link.peer())){status("Ha canviat l’enllaç. Torna-ho a provar.");return;}
      if(!getSystemService(NotificationManager.class).areNotificationsEnabled()){
        notificationSettings();return;
      }
      WristService.keep(link);
      if(WristService.keeping(link) && (link.settings==null||!link.settings.permanent))
        guide("Pots bloquejar el mòbil","Per parlar amb l’assistent, desbloqueja només la Mica. Pots aturar l’enllaç des de la notificació d’Android.\n\nPer mantenir també el Bluetooth quan es bloquegi el rellotge, a la Mica obre Bluetooth → Sempre actiu i toca Autoritza.");
    });
  }
  private void notificationSettings(){
    dialog("Notificacions de Pocket","Permet les notificacions per poder aturar l’enllaç des d’Android i rebre les alarmes que triïs. Després, torna a provar-ho.",
      "Obre les notificacions",()->backgroundSettings(false));
  }
  void backgroundSettings(boolean battery){
    Uri self=Uri.fromParts("package",getPackageName(),null);
    Intent details=new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,self);
    Intent page=battery?
      (WristPower.restricted(this)?details:new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,self)):
      new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE,getPackageName());
    try{startActivity(page);}
    catch(ActivityNotFoundException|SecurityException missing){
      try{startActivity(details);}
      catch(ActivityNotFoundException|SecurityException e){status("Obre els ajustos d’Android → Aplicacions → Mica Pocket.");}
    }
  }
  void openUpdates(){startActivity(new Intent(this,UpdateActivity.class));}
  void checkPocketUpdate(){startActivity(new Intent(this,UpdateActivity.class).putExtra("checkIncluded",true));}
  boolean cableHere,pocketOta;
  private boolean offerUsb;
  boolean offerCopy(){
    return cableHere?offerUsb:link.connected&&!link.watchLocked&&!link.limited()&&link.offerRestore;
  }
  private final BroadcastReceiver cableEvents=new BroadcastReceiver(){
    @Override public void onReceive(Context c,Intent i){cableState();}
  };
  private void cableState(){
    boolean attached=DevicePage.usbConnected(this);
    if(attached!=cableHere){
      cableHere=attached;offerUsb=attached;
      linkChanged();
    }
  }
  void openBackups(boolean choose){
    boolean usb=cableHere;
    dismissCopy();
    startActivity(new Intent(this,BackupActivity.class).putExtra("usb",usb).putExtra("open",choose));
  }
  void dismissCopy(){
    offerUsb=false;
    if(link.connected)link.offerRestore=false;
    refreshDashboard();
  }
  private int channelMark=-1;
  boolean canChangeChannel(){
    return !watchInput && !sending && !voice && talkingHere==null && styleSent==null && editor==null &&
        workshop==null && (dashboard==null || !dashboard.editing());
  }
  void linkChanged(){
    if(tearingDown||isDestroyed()||connection==null)return;
    if(nodeProgress!=null&&(!link.connected||link.watchLocked))updateNodeProgress(link.node.status);
    refreshVoiceState();
    boolean linked=link.connected||link.limited();
    boolean usb=cableHere&&!linked&&!link.busy();
    String label=usb?"USB detectat":linked?(link.watchLocked||link.limited()?"Bloquejada":"Connectada"):
        link.radioOff&&!link.lan.automatic()?"Bluetooth apagat":link.waiting?"Reconnectant":link.busy()?"Connectant":"Sense connexió";
    int mark=usb?PocketArt.USB:linked?(link.wifi()?PocketArt.WIFI:PocketArt.BT):-1;
    if(channelMark!=mark){
      channelMark=mark;
      android.graphics.drawable.Drawable icon=null;
      if(linked||usb){
        int size=dp(18);
        Bitmap bitmap=Bitmap.createBitmap(size,size,Bitmap.Config.ARGB_8888);
        PocketArt art=new PocketArt(this,mark,usb?SKY:MINT);
        art.layout(0,0,size,size);art.draw(new Canvas(bitmap));
        icon=new android.graphics.drawable.BitmapDrawable(getResources(),bitmap);
        icon.setBounds(0,0,size,size);
      }
      connection.setCompoundDrawablesRelative(icon,null,null,null);
    }
    connection.setText(linked||usb?label:"●  "+label);
    connection.setContentDescription(usb?"Cable USB detectat. Mostra les opcions del rellotge":linked?label+" per "+link.channel():label);
    connection.setTextColor(usb?SKY:linked?MINT:link.busy()?PEACH:MUTED);
    connection.setBackground(shape(usb?0xff16292e:linked?0xff17312b:CARD,30));
    connection.setOnClickListener(v->{if(usb)openWatch();else dashboard.dock();});
    dashboard.dockChanged();
    if(alertsPage!=null)alertsPage.refresh();
    if(tab==0 && dashboard!=null)dashboard.refresh();
  }
  void refreshDashboard(){
    if(tab!=0 || body==null || tearingDown)return;
    int pos=scroll.getScrollY();
    body.removeAllViews();dashboard.build(body);
    scroll.post(()->{if(tab==0)scroll.scrollTo(0,pos);});
  }
  void report(WatchSettings settings){
    if(tearingDown)return;
    dashboard.report(settings);linkChanged();
  }
  void settingRejected(){
    timer.removeCallbacks(styleTimeout);styleSent=null;
    dashboard.reject();
    status("El rellotge ha rebutjat el canvi. Desbloqueja’l i revisa la connexió.");
  }
  private LinearLayout body,mast;
  private PocketTabs nav;
  private ChatPanel chatPanel;
  private boolean keyboard,chatReady,canPick;
  private int keyboardSpace;
  private String pendingInput="",pendingCaption="";
  private String pendingSteps="";
  private ScrollView scroll;
  private File notes,export;
  private final ExecutorService searchWorker=Executors.newSingleThreadExecutor();
  private volatile int searchId;
  private final ArrayList<String[]> remote=new ArrayList<>();
  private ArrayList<String[]> chat=new ArrayList<>();
  private String conversationKey="";
  private PocketChats.Page conversation;
  private void stashDraft(){
    if(composer!=null){draft=composer.getText().toString();composer=null;}
    if(conversation!=null)conversation.draft=draft;
  }
  private void selectConversation(){
    String key=PocketChats.key(prefs,link.node);
    if(key.equals(conversationKey))return;
    stashDraft();
    conversationKey=key;conversation=link.chats.page(key);
    draft=conversation.draft;chat=conversation.turns;
  }
  void backgroundAnswer(String key){
    if(!tearingDown&&!isDestroyed()&&tab==1&&key.equals(conversationKey)){
      show(1);status("Resposta a la Mica");
    }
  }
  void wristProgress(String key){
    if(!tearingDown&&!isDestroyed()&&tab==1&&!sending&&key.equals(conversationKey))show(1);
  }
  void wristAction(String question,String language,boolean silent){
    watchSilent=silent;ask(question,question,language,true,false);
  }
  void agentChanged(){
    if(tearingDown||isDestroyed()||brain==null||link==null)return;
    cancelSpeech();selectConversation();refreshVoiceState();refreshPet();
    if(tab==1)show(1);
    status("Perfil actiu · "+link.node.profiles.name());
  }
  private void resetConversations(){
    composer=null;pendingCaption=pendingInput=draft="";
    link.chats.clear();conversation=null;conversationKey="";selectConversation();
  }
  private String draft="",details="";
  private int tab,revision;
  private boolean sending,phoneReply;
  private Future<?> current;
  private EditText composer;
  private Runnable permission;
  private String[] required;
  private boolean voice;
  private LocalAction pendingAction,pendingReading;
  private String actionLang;
  private final Runnable unavailable=()->{
    if(pendingReading==null)return;
    pendingReading=null;
    localResult(LocalAction.say("g",actionLang),actionLang,true);
  };
  void reading(String raw){
    if(pendingReading==null||!voice)return;
    String result=pendingReading.reading(raw);
    if(result==null)return;
    timer.removeCallbacks(unavailable);pendingReading=null;
    localResult(result,actionLang,true);
  }
  AgendaSync schedule;
  CalendarPage calendar;
  void calendarClosed(){if(tab==4&&!isDestroyed()&&!isFinishing())show(4);}
  WakeAlarms wake;
  private AlertDialog wakeDialog;
  private LinearLayout wakeForm;
  private boolean allowWeather;
  private int weatherGeneration;
  private String styleSent;
  private AlertDialog editor;
  private final Runnable styleTimeout=()->{
    styleSent=null;status("Sense confirmació. Desbloqueja la Mica i torna-hi.");
  };
  void requestProfile(String message) {
    if(!link.connected){status("Primer connecta el rellotge.");return;}
    timer.removeCallbacks(styleTimeout);
    styleSent=message;
    status("Esperant la resposta del rellotge…");
    link.send(message);
    timer.postDelayed(styleTimeout,8000);
  }
  void profile(Appearance current) {
    if(isDestroyed()||isFinishing()||styleSent==null)return;
    timer.removeCallbacks(styleTimeout);
    String expected=styleSent;styleSent=null;
    if(!expected.equals("H?")){
      status(expected.equals(current.packet())?"Canvis aplicats al rellotge.":"El rellotge ha retornat uns altres ajustos.");
      return;
    }
    status("Ajustos rebuts de "+current.name);
    showProfile(current);
  }
  void showProfile(Appearance current) {
    if(editor!=null)editor.dismiss();
    ScrollView container=new ScrollView(this);
    LinearLayout p=group(LinearLayout.VERTICAL);
    p.setBackgroundColor(PAPER);p.setPadding(dp(20),dp(10),dp(20),dp(16));
    container.addView(p);
    tag(p,"NOM",MINT);
    EditText name=input(p,"Ex. Mica",current.name,1);
    tag(p,"PERSONATGE",MINT);
    Spinner style=select(p,new String[]{"Halo","Píxel o mascota"},current.pixel);
    tag(p,"COLOR",MINT);
    Spinner color=select(p,new String[]{"Menta","Préssec","Cel","Corall","Lila"},current.color);
    tag(p,"ESFERA",MINT);
    final boolean custom=current.face>=4 && current.face<=7;
    final int[] dials={0,1,2,3,8,9,current.face};
    Spinner face=select(p,custom?
        new String[]{"Mica","Halo","Agulles","Matriu","Brisa","Anells","Personalitzada · "+(current.face-3)}:
        new String[]{"Mica","Halo","Agulles","Matriu","Brisa","Anells"},custom?6:current.face>=8?current.face-4:current.face);
    label(p,"Mantén premuda l’esfera al rellotge per ordenar l’inici i afegir ginys.",13,MINT);
    tag(p,"IDIOMA DEL RELLOTGE",MINT);
    Spinner language=select(p,new String[]{"English","Castellano","Català","Italiano"},current.language);
    editor=new AlertDialog.Builder(this).setTitle("Personalitza la Mica").setView(container)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Aplica al rellotge",null).show();
    editor.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
      String message=new Appearance(style.getSelectedItemPosition(),color.getSelectedItemPosition(),
        dials[face.getSelectedItemPosition()],language.getSelectedItemPosition(),name.getText().toString()).packet();
      if(message==null){
        name.setError("Tria un nom curt amb lletres, números o signes del teclat.");
        name.requestFocus();return;
      }
      requestProfile(message);editor.dismiss();
    });
    editor.setOnDismissListener(d->{if(d==editor)editor=null;});
  }
  void resetPhone(){
    if(dashboard!=null)dashboard.close();
    if(workshop!=null)workshop.connection();
    timer.removeCallbacks(styleTimeout);styleSent=null;
    if(editor!=null)editor.dismiss();
    weatherGeneration++;allowWeather=false;
    schedule.disconnect();
    wake.disconnected();
    updateSharing();
    if(!isFinishing() && tab==4 && body!=null)show(4);
  }
  void forecast(String request){
    if(request.equals("?")){status("Activa la previsió a Inici.");return;}
    if(request.equals("-")){allowWeather=false;status("Configura el municipi al rellotge.");if(tab==4)show(4);return;}
    if(!allowWeather)return;
    int key=++weatherGeneration;
    worker.submit(()->{
      String result;
      try{result=Weather.fetch(request);}
      catch(Exception e){result="W!";}
      final String outgoing=result;
      runOnUiThread(()->{
        if(isDestroyed()||key!=weatherGeneration||!link.connected||!allowWeather)return;
        link.send(outgoing);
        status(outgoing.equals("W!")?"Revisa la connexió amb Open-Meteo.":"Previsió a la cua d’enviament.");
      });
    });
  }
  private AlertDialog choice;
  final Handler timer=new Handler(Looper.getMainLooper());
  private final Runnable expireChoice=()->{
    if(pendingAction!=null)decision(pendingAction.nonce+"-",voice);
  };
  int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
  boolean narrowText(){
    android.content.res.Configuration c=getResources().getConfiguration();
    return c.screenWidthDp<330*Math.max(1,c.fontScale);
  }
  GradientDrawable shape(int color,int radius){
    GradientDrawable bg=new GradientDrawable();bg.setColor(color);bg.setCornerRadius(dp(radius));return bg;
  }
  LinearLayout group(int axis){
    LinearLayout l=new LinearLayout(this);l.setOrientation(axis);l.setGravity(Gravity.CENTER_VERTICAL);return l;
  }
  <T extends View>T put(LinearLayout parent,T child,int margin){
    boolean row=parent.getOrientation()==LinearLayout.HORIZONTAL;
    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(row?0:-1,-2,row?1:0);
    if(row)lp.leftMargin=dp(parent.getChildCount()==0?0:margin);else lp.topMargin=dp(margin);
    parent.addView(child,lp);return child;
  }
  LinearLayout row(LinearLayout p){return put(p,group(LinearLayout.HORIZONTAL),4);}
  private LinearLayout card(){
    LinearLayout pane=put(body,group(LinearLayout.VERTICAL),14);
    pane.setPadding(dp(18),dp(13),dp(18),dp(18));pane.setBackground(shape(CARD,22));
    return pane;
  }
  TextView label(LinearLayout p,String text,int size,int color){
    TextView t=put(p,new TextView(this),5);
    t.setText(text);t.setTextColor(color);t.setTextSize(size);t.setLineSpacing(0,1.08f);
    if(size>=19)t.setTypeface(Typeface.create("sans-serif-medium",0));
    return t;
  }
  private TextView tag(LinearLayout p,String text,int color){
    TextView t=label(p,text,12,color);t.setTypeface(Typeface.MONOSPACE);t.setLetterSpacing(.075f);return t;
  }
  private void title(String s,String h){label(body,s,29,INK);label(body,h,15,MUTED);}
  Button button(LinearLayout p,String s,int color,Runnable clicked){
    Button b=put(p,new Button(this),9);
    b.setBackground(shape(color==MINT?MINT:color==RED?0xff3d2429:0xff27383a,16));
    b.setTextColor(color==MINT?PAPER:color);b.setTextSize(15);b.setAllCaps(false);
    b.setMinHeight(dp(50));b.setMinimumHeight(dp(50));b.setGravity(Gravity.CENTER);
    b.setPadding(dp(8),dp(8),dp(8),dp(8));b.setText(s);b.setStateListAnimator(null);
    b.setOnClickListener(v->clicked.run());return b;
  }
  private EditText input(LinearLayout p,String hint,String value,int lines){
    EditText e=put(p,new EditText(this),9);
    e.setTextSize(16);e.setTextColor(INK);e.setHintTextColor(MUTED);e.setHint(hint);
    e.setBackground(shape(DARK,12));e.setPadding(dp(12),dp(11),dp(12),dp(11));
    e.setSaveEnabled(false);e.setMinHeight(dp(49));e.setMinLines(lines);
    if(lines==1)e.setSingleLine(true);else e.setGravity(Gravity.TOP|Gravity.START);
    e.setText(value);e.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    return e;
  }
  private Spinner select(LinearLayout p,String[] choices,int choice){
    Spinner s=put(p,new Spinner(this),7);
    ArrayAdapter<String> a=new ArrayAdapter<>(this,android.R.layout.simple_spinner_item,choices);
    a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
    s.setAdapter(a);s.setSelection(choice);s.setMinimumHeight(dp(50));return s;
  }
  private CheckBox toggle(LinearLayout p,String name,String key,boolean def){
    CheckBox b=put(p,new CheckBox(this),3);
    b.setText(name);b.setTextSize(15);b.setTextColor(INK);b.setMinHeight(dp(46));
    b.setChecked(prefs.getBoolean(key,def));
    b.setOnCheckedChangeListener((v,checked)->prefs.edit().putBoolean(key,checked).apply());
    return b;
  }
  void dialog(String title,String message,String action,Runnable yes){
    new AlertDialog.Builder(this).setTitle(title).setMessage(message).setNegativeButton("Cancel·la",null)
      .setPositiveButton(action,(d,w)->yes.run()).show();
  }
  private void edit(String title,String key){
    LinearLayout p=group(LinearLayout.VERTICAL);p.setPadding(dp(22),0,dp(22),0);
    EditText e=input(p,"Escriu aquí",prefs.getString(key,""),5);
    e.setMaxLines(10);e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(8000)});
    new AlertDialog.Builder(this).setTitle(title).setView(p).setNegativeButton("Cancel·la",null)
      .setPositiveButton("Desa",(d,w)->{prefs.edit().putString(key,e.getText().toString().trim()).apply();show(tab);}).show();
  }
  @Override public void onCreate(Bundle state){
    super.onCreate(state);
    prefs=getSharedPreferences("private",MODE_PRIVATE);
    if(state!=null){cableHere=state.getBoolean("cableHere");offerUsb=state.getBoolean("offerUsb");}
    try{pocketOta=Arrays.asList(getAssets().list("")).contains("pocket.header");}catch(Exception ignored){}
    notes=new File(getFilesDir(),"notes");notes.mkdirs();
    for(File f:Objects.requireNonNull(getCacheDir().listFiles()))if(f.getName().endsWith(".part")||
      f.getName().startsWith("mica-say-"))f.delete();
    brain=new Brain(prefs);speech=new Spoken(this);link=WristService.attach(this);brain.node=link.node;dashboard=new Dashboard(this);
    Object saved=getLastNonConfigurationInstance();
    if(saved instanceof PocketChats&&!WristService.keeping(link))link.chats=(PocketChats)saved;
    selectConversation();
    diagnosticPanel=new DiagnosticPanel(this,state);
    diagnosticView=state!=null&&state.getBoolean("diagnosticView");
    if(state!=null)voiceFrom=state.getInt("voiceFrom",-1);
    if(state!=null)backFromAlerts=state.getInt("backFromAlerts",-1);
    IntentFilter cables=new IntentFilter(UsbManager.ACTION_USB_DEVICE_ATTACHED);
    cables.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
    registerReceiver(cableEvents,cables,RECEIVER_EXPORTED);
    worker.execute(()->BackupFile.clean(this));
    calendar=new CalendarPage(this);
    schedule=new AgendaSync(this,prefs,link,s->{status(s);calendar.status(s);});
    schedule.remote=calendar;
    wake=new WakeAlarms(this);
    LinearLayout root=group(LinearLayout.VERTICAL);root.setBackgroundColor(PAPER);
    getWindow().setDecorFitsSystemWindows(false);
    root.setOnApplyWindowInsetsListener((v,i)->{
      Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
      v.setPadding(in.left,in.top,in.right,in.bottom);
      boolean visible=i.isVisible(WindowInsets.Type.ime());
      int height=getWindowManager().getCurrentWindowMetrics().getBounds().height()-in.top-in.bottom;
      if(visible!=keyboard||height!=keyboardSpace){
        keyboard=visible;keyboardSpace=height;chatInsets();
      }
      return i;
    });
    mast=put(root,group(LinearLayout.HORIZONTAL),0);
    int edge=dp(narrowText()?12:18);
    mast.setPadding(edge,dp(10),edge,dp(10));mast.setBaselineAligned(false);
    badge=new FrameLayout(this);systemBadge();
    badge.setClipToOutline(true);badge.setBackground(shape(CARD,13));
    mast.addView(badge,dp(40),dp(40));
    TextView brand=put(mast,new PocketTabs.Brand(this),10);
    ((LinearLayout.LayoutParams)brand.getLayoutParams()).rightMargin=dp(6);
    connection=new TextView(this);connection.setTextSize(12);connection.setPadding(dp(10),dp(7),dp(10),dp(7));
    connection.setGravity(Gravity.CENTER);connection.setCompoundDrawablePadding(dp(4));
    connection.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    mast.addView(connection,-2,-2);
    status=label(root,"",14,INK);
    status.setPadding(dp(20),dp(4),dp(20),dp(8));status.setVisibility(View.GONE);
    status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    scroll=new ScrollView(this);
    scroll.addOnLayoutChangeListener((view,l,t,r,b,ol,ot,or,ob)->{
      if(tab!=1||b-t>=ob-ot||body==null||composer==null||!composer.hasFocus())return;
      if(scroll.getScrollY()+ob-ot+dp(32)>=body.getHeight())
        scroll.post(()->{if(tab==1&&composer!=null&&composer.hasFocus())scroll.scrollTo(0,body.getHeight());});
    });
    root.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
    body=group(LinearLayout.VERTICAL);body.setPadding(dp(17),dp(3),dp(17),dp(24));scroll.addView(body);
    chatPanel=new ChatPanel(this,root);
    nav=put(root,new PocketTabs(this),0);
    getOnBackInvokedDispatcher().registerOnBackInvokedCallback(android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,()->{
      if(alertsPage!=null)closeAlerts();
      else if(diagnosticView)openDiagnostics(false);
      else if(voiceFrom>=0){int from=voiceFrom;voiceFrom=-1;show(from);}
      else if(!details.isEmpty()){details="";stopPlayer();show(2);}
      else if(tab!=0)show(0);
      else moveTaskToBack(true);
    });
    setContentView(root);show(state==null?0:state.getInt("tab",0));refreshPet();linkChanged();
    if(link.connected){connectedPhone();link.send("H?");}
    if(state!=null && state.containsKey("pairRecovery") && !link.connected && !link.busy()){
      if(state.getBoolean("pairRecovery"))previousPairing();else repairBluetooth();
      ScrollView instructions=pairInstructions;
      if(instructions!=null)instructions.post(()->instructions.scrollTo(0,state.getInt("pairScroll")));
    }
    if(state!=null && state.getBoolean("pairInterrupted") && !link.connected && !link.busy())
      status("S’ha interromput la confirmació. Toca Connecta per Bluetooth per tornar-ho a provar.");
    if(state!=null&&state.getBoolean("nodeProgress")&&link.node.confirming())showNodeProgress(link.node.pendingOrigin());
    if("mica-alarmes".equals(getIntent().getAction()))openWake();
    if(state!=null&&state.getBoolean("interruptedChat"))
      status("S’ha interromput l’espera. Comprova la resposta abans de repetir la pregunta.");
  }
  @Override public Object onRetainNonConfigurationInstance(){
    recoverInput();stashDraft();
    return link.chats;
  }
  @Override public void onSaveInstanceState(Bundle state){
    // Keep instructions across rotations, never the address or a pending approval.
    if(pairWindow!=null && pairWindow.isShowing()){
      if(pairStep==PairStep.Confirm)state.putBoolean("pairInterrupted",true);
      else{
        state.putBoolean("pairRecovery",pairStep==PairStep.Recovery);
        state.putInt("pairScroll",pairInstructions.getScrollY());
      }
    }
    state.putBoolean("interruptedChat",sending);
    state.putBoolean("cableHere",cableHere);state.putBoolean("offerUsb",offerUsb);
    state.putInt("backFromAlerts",backFromAlerts);
    state.putInt("voiceFrom",voiceFrom);
    state.putBoolean("nodeProgress",nodeProgress!=null);
    state.putBoolean("diagnosticView",diagnosticView);diagnosticPanel.saveState(state);
    state.putInt("tab",tab);super.onSaveInstanceState(state);
  }
  void status(String s){
    if(isDestroyed()||tearingDown||status==null)return;
    status.setOnClickListener(v->guide("Mica Pocket",s));
    status.setText(s);status.setTextColor(INK);timer.removeCallbacks(clearStatus);
    status.setVisibility(s.isEmpty()||s.equals("Cercant la Mica…")||s.equals("Esperant la Mica…")?View.GONE:View.VISIBLE);
    timer.postDelayed(clearStatus,6500);
  }
  private String language(){return SpeechLanguages.read(prefs).code();}
  void openDiagnostics(boolean active){voiceFrom=-1;diagnosticView=active;show(3);}
  void openWatch(){show(0);}
  void openChat(){show(1);}
  void openVoiceSetup(){
    if(voiceFrom<0)voiceFrom=tab;
    diagnosticView=false;backFromAlerts=-1;status("");show(3);
  }
  void openAssistantOptions(int section,boolean node){
    voiceFrom=-1;diagnosticView=false;backFromAlerts=-1;
    optionPage=section;selectNode=node;jumpOptions=true;show(3);
  }
  void openExtraProvider(int provider){
    if(!link.node.offersProfiles()||!canChangeChannel())return;
    extraProvider=provider;openAssistantOptions(0,false);
  }
  void allowLocalMic(){authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{voiceSetup.checkEngine();updateSharing();});}
  private void show(int i){
    if(isDestroyed())return;
    diagnosticPanel.detach();
    if(alertsPage!=null){alertsPage.close();alertsPage=null;}
    voiceSetup.detach();shareVoice=null;voiceState=null;
    if(i!=3){diagnosticView=false;backFromAlerts=-1;voiceFrom=-1;}
    searchId++;
    stashDraft();chatPanel.reset();
    if(player!=null){player.close();player=null;}
    if(tab!=i){details="";if(talkingHere!=null)cancelSpeech();}
    tab=i;nodeLabel=null;backupKeep=null;body.removeAllViews();
    nav.select(tab,j->{details="";backFromAlerts=-1;voiceFrom=-1;diagnosticView=false;show(j);});
    chatInsets();
    body.setPadding(dp(17),dp(3),dp(17),dp(i==1?10:24));
    if(i==0)dashboard.build(body);else if(i==4)agenda();else if(i==1)chat();else if(i==2)library();
    else if(backFromAlerts>=0){alertsPage=new AlertPanel(this,body);alertsPage.attach();}
    else if(diagnosticView)diagnosticPanel.attach(body);
    else if(voiceFrom>=0)voiceSetup.attach(body);
    else settings();
    if(jumpOptions){jumpOptions=false;return;}
    scroll.post(()->{
      if(tab!=i)return;
      if(tab==1&&(!chat.isEmpty()||sending||link.wristQuestion(conversationKey)!=null))
        scroll.scrollTo(0,Math.min(body.getHeight(),chatPanel.anchor()));
      else scroll.scrollTo(0,0);
    });
  }
  private void authorize(String[] perms,Runnable action){
    for(String p:perms)if(checkSelfPermission(p)!=PackageManager.PERMISSION_GRANTED){
      required=perms;permission=action;requestPermissions(perms,7);return;
    }
    action.run();
  }
  @Override public void onRequestPermissionsResult(int code,String[] p,int[] grant){
    super.onRequestPermissionsResult(code,p,grant);
    if(code==9){record();return;}
    if(code!=7||permission==null)return;
    Runnable after=permission;permission=null;
    for(String name:required)if(checkSelfPermission(name)!=PackageManager.PERMISSION_GRANTED){
      keepAfterPair=false;
      if(Manifest.permission.POST_NOTIFICATIONS.equals(name))notificationSettings();
      else status("Sense permís. Revisa els ajustos d’Android.");
      if(tab==3)show(3);return;
    }
    after.run();
  }
  private byte[] eventExport;
  private String selectedDraft="";
  private void draftCard(List<Draft> drafts){
    Draft current=drafts.get(0);
    for(Draft d:drafts)if(d.id.equals(selectedDraft))current=d;
    final Draft event=current;
    LinearLayout panel=card();
    tag(panel,"CITA PENDENT   ·   "+(drafts.indexOf(event)+1)+" / "+drafts.size(),PEACH);
    label(panel,event.title,22,INK);
    label(panel,event.date(),18,MINT);
    if(event.at>0)label(panel,java.time.ZoneId.systemDefault().toString()+"  ·  30 minuts",14,MUTED);
    if(drafts.size()>1){
      String[] choices=new String[drafts.size()];
      for(int i=0;i<drafts.size();i++)choices[i]=drafts.get(i).title+" · "+drafts.get(i).date();
      button(panel,"Tria un altre esborrany",INK,()->new AlertDialog.Builder(this).setTitle("Cites pendents")
        .setItems(choices,(d,i)->{selectedDraft=drafts.get(i).id;show(4);}).setNegativeButton("Cancel·la",null).show());
    }
    button(panel,"Edita el títol, el dia i l’hora",INK,()->editDate(event));
    if(event.at>0){
      button(panel,"Revisa la cita al calendari",MINT,()->{
        try{startActivity(event.calendar());}
        catch(ActivityNotFoundException|SecurityException e){status("No hi ha cap editor de calendari. Pots desar un fitxer ICS.");}
      });
      button(panel,"Desa un fitxer ICS",INK,()->{
        try{
          eventExport=event.ics();
          startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/calendar").addCategory(Intent.CATEGORY_OPENABLE)
            .putExtra(Intent.EXTRA_TITLE,"Mica.ics"),13);
        }catch(ActivityNotFoundException e){eventExport=null;status("No hi ha cap gestor de fitxers.");}
      });
      label(panel,"Confirma la cita al calendari o importa-hi l’ICS. El fitxer inclou un avís 10 minuts abans. En acabar, pots retirar l’esborrany.",14,MUTED);
    }
    button(panel,"Descarta l’esborrany",RED,()->dialog("Descarta aquesta proposta?",event.title+
      "\nLes cites que ja has desat al calendari es mantenen.","Descarta",()->{
        if(Draft.save(prefs,event,false,true)){selectedDraft="";show(4);}
        else status("No s’ha pogut retirar. Reobre l’agenda.");
      }));
  }
  private void editDate(Draft item){
    boolean adding=item==null;
    Draft event=adding?Draft.empty():item;
    LinearLayout form=group(LinearLayout.VERTICAL);
    form.setPadding(dp(20),0,dp(20),dp(10));
    EditText title=input(form,"Títol de la cita",event.title,1);
    title.setFilters(new InputFilter[]{new InputFilter.LengthFilter(180)});
    java.time.ZoneId zone=java.time.ZoneId.systemDefault();
    java.time.LocalDateTime start=event.at>0?java.time.Instant.ofEpochMilli(event.at).atZone(zone).toLocalDateTime():
      java.time.LocalDateTime.now(zone).plusHours(1);
    AlertDialog edit=new AlertDialog.Builder(this).setTitle("Esborrany de cita").setView(form)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Tria el dia",null).show();
    edit.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
      String text=title.getText().toString().trim();
      if(text.isEmpty()){title.setError("Escriu un títol.");return;}
      new DatePickerDialog(this,(picker,y,m,d)->new TimePickerDialog(this,(clock,h,min)->{
        Draft value=event.edit(text,java.time.LocalDateTime.of(y,m+1,d,h,min),zone);
        if(value==null){title.setError("Hora inexistent o repetida. Tria’n una altra.");return;}
        if(!Draft.save(prefs,value,adding,false)){title.setError("Revisa l’espai disponible i els esborranys.");return;}
        edit.dismiss();selectedDraft=value.id;show(4);status("Esborrany desat. Revisa’l abans d’afegir-lo al calendari.");
      },start.getHour(),start.getMinute(),true).show(),start.getYear(),start.getMonthValue()-1,start.getDayOfMonth()).show();
    });
  }
  private void agenda(){
    Calendar c=Calendar.getInstance();
    int hour=c.get(Calendar.HOUR_OF_DAY);
    title(hour<12?"Bon dia":hour<20?"Bona tarda":"Bona nit",DateFormat.getDateInstance(DateFormat.FULL,Locale.forLanguageTag("ca")).format(c.getTime()));
    if(portrait!=null){
      LinearLayout hello=row(card());
      PetView pet=new PetView(this,portrait,this::petState);
      int size=getResources().getConfiguration().screenWidthDp<360?95:124;
      hello.addView(pet,dp(size),dp(size*39/36));
      LinearLayout text=put(hello,group(LinearLayout.VERTICAL),10);
      TextView name=label(text,PetView.name(portrait),23,INK);
      name.setMaxLines(2);name.setEllipsize(TextUtils.TruncateAt.END);
      label(text,"Mou el dit o toca’m per saltar.",14,MUTED);
      button(text,"Obre el xat",MINT,()->show(1));
    }
    try{
      List<Draft> drafts=Draft.read(prefs);
      if(!drafts.isEmpty())draftCard(drafts);
    }catch(JSONException bad){label(body,"No s’han pogut llegir els esborranys. Es conserven al telèfon.",15,RED);}
    LinearLayout today=card();
    tag(today,"CALENDARI",PEACH);
    label(today,"Calendari i agenda",20,INK);
    int chosen=schedule.selected().size();
    label(today,"Dia, setmana, mes i llista. Combina els calendaris del telèfon amb iCal i CalDAV. La Mica conserva fins a 96 cites mentre hi està connectada.",15,MUTED);
    button(today,"Obre Calendari · iCal i CalDAV",MINT,calendar::show);
    button(today,"Tria calendaris"+(chosen>0?" · "+chosen:""),INK,()->
      authorize(new String[]{Manifest.permission.READ_CALENDAR},this::chooseCalendars));
    if(chosen>0&&checkSelfPermission(Manifest.permission.READ_CALENDAR)!=PackageManager.PERMISSION_GRANTED){
      button(today,"Deixa d’utilitzar els calendaris locals",PEACH,()->{
        schedule.set(Collections.emptySet(),prefs.getBoolean(AgendaSync.PLACE,false),false,schedule.lead());show(4);
      });
    }
    if(chosen>0||calendar.enabled()){
      String auto=prefs.getString(AgendaSync.AUTO,"");
      label(today,schedule.active()?"Sincronització automàtica activa":auto.isEmpty()?"Enviament manual":
        "Automàtica amb el rellotge autoritzat",14,schedule.active()?MINT:PEACH);
      button(today,"Sincronitza ara",INK,()->{
        if(!link.connected){status("Connecta la Mica per enviar l’agenda.");return;}
        if(chosen==0)schedule.refresh(true);
        else authorize(new String[]{Manifest.permission.READ_CALENDAR},()->schedule.refresh(true));
      });
      button(today,"Retira l’agenda de la Mica",RED,()->{
        schedule.stopSharing();show(4);
      });
    }
    button(today,"Prepara una nova cita",INK,()->editDate(null));
    button(today,allowWeather?"Atura la previsió per "+link.channel():"Temps amb Open-Meteo",INK,()->{
      if(!link.connected){status("Primer connecta el rellotge.");return;}
      if(allowWeather){
        allowWeather=false;weatherGeneration++;link.send("W-");show(4);
      }else dialog("Temps al rellotge","Durant aquesta connexió, envia a Open-Meteo les coordenades del municipi que has triat a la Mica. No cal accedir a la ubicació del telèfon.","Activa",()->{
        if(link.connected){allowWeather=true;link.send("W+");show(4);}
      });
    });
    LinearLayout memory=card();
    tag(memory,"MEMÒRIA LOCAL",VIOLET);
    label(memory,"Les teves llistes",21,INK);
    lists(memory,"Compra","shopping");lists(memory,"Recordatoris","reminders");lists(memory,"Diari","diary");
    label(memory,"Només es desen en aquest mòbil. Per rebre una alerta, crea un acte al calendari.",14,MUTED);
  }
  private void lists(LinearLayout box,String title,String key){
    button(box,"Edita · "+title,INK,()->edit(title,key));
    String text=prefs.getString(key,"");
    if(!text.isEmpty())label(box,text,16,INK).setTextIsSelectable(true);
  }
  void openWorkshop(){openWorkshop("pets");}
  void openWorkshop(String tab){openWorkshop(tab,false);}
  void openWorkshop(String tab,boolean usb){openWorkshop(tab,usb,-1);}
  void choosePet(int slot){openWorkshop("pets",false,slot);}
  private void openWorkshop(String tab,boolean usb,int slot){
    if(workshop!=null)return;
    try{
      workshop=new Workshop(this,tab,slot);workshop.show();
      if(usb)workshop.chooseCable();
    }
    catch(Exception e){
      if(workshop!=null)workshop.close();
      status("No s’ha pogut obrir el taller. Comprova Android System WebView.");
    }
  }
  void connectedPhone(){
    if(workshop!=null)workshop.connection();
    if(!link.watchLocked){schedule.connected();wake.connected();}
    updateSharing();linkChanged();
    if(tab==4)show(4);
    if(keepAfterPair){keepAfterPair=false;background();}
  }
  @Override protected void onNewIntent(Intent i){
    super.onNewIntent(i);
    if(UsbManager.ACTION_USB_DEVICE_ATTACHED.equals(i.getAction())&&DevicePage.usbConnected(this)){
      cableState();show(0);
    }
    if("mica-alarmes".equals(i.getAction()))openWake();
  }
  String wakeTitle(){
    if(WakeAlarmService.ringing()!=null)return "Sona l’alarma · Atura o ajorna";
    WakePlan v=WakeAlarms.plan(prefs);
    WakePlan.Event e=WakeAlarms.next(prefs);
    return e==null||v==null?"Alarmes compartides":"Alarmes · "+v.label(e.time);
  }
  void wakeChanged(){
    if(isDestroyed()||tearingDown)return;
    if(dashboard!=null && tab==0)dashboard.refresh();
    if(wakeDialog!=null&&wakeForm!=null)wakeContent();
  }
  void closeWake(){if(wakeDialog!=null)wakeDialog.dismiss();}
  void openWake(){
    if(wakeDialog!=null){wakeChanged();return;}
    ScrollView view=new ScrollView(this);
    wakeForm=group(LinearLayout.VERTICAL);
    wakeForm.setPadding(dp(21),dp(12),dp(21),dp(12));
    view.addView(wakeForm);
    wakeDialog=new AlertDialog.Builder(this).setTitle("Alarmes compartides")
      .setView(view).setNegativeButton("Fet",null).create();
    wakeDialog.setOnDismissListener(d->{wakeDialog=null;wakeForm=null;});
    wakeContent();
    wakeDialog.show();
    wakeDialog.getWindow().setBackgroundDrawable(shape(CARD,23));
  }
  private void alarmTime(WakePlan plan,boolean once){
    java.time.ZonedDateTime now=java.time.ZonedDateTime.now(plan.zone).plusMinutes(5);
    int h=once?now.getHour():plan.minute/60;
    int m=once?now.getMinute():plan.minute%60;
    new TimePickerDialog(this,(picker,hour,minute)->{
      if(!wake.online||!plan.source.equals(prefs.getString(WakeAlarms.PLAN,""))){
        status("Les alarmes han canviat. Torna a triar l’hora.");return;
      }
      wake.edit((once?"+":"=")+(hour*60+minute)+(once?"":",1"));
    },h,m,true).show();
  }
  private void ringPicker(){
    Uri selected=Uri.parse(prefs.getString(WakeAlarms.PICK,RingtoneManager.getDefaultUri(RingtoneManager.TYPE_ALARM).toString()));
    Intent i=new Intent(RingtoneManager.ACTION_RINGTONE_PICKER)
      .putExtra(RingtoneManager.EXTRA_RINGTONE_TYPE,RingtoneManager.TYPE_ALARM)
      .putExtra(RingtoneManager.EXTRA_RINGTONE_TITLE,"So de l’alarma del mòbil")
      .putExtra(RingtoneManager.EXTRA_RINGTONE_SHOW_DEFAULT,true)
      .putExtra(RingtoneManager.EXTRA_RINGTONE_SHOW_SILENT,false)
      .putExtra(RingtoneManager.EXTRA_RINGTONE_EXISTING_URI,selected);
    try{startActivityForResult(i,17);}
    catch(ActivityNotFoundException e){status("Android no ha trobat un selector de tons.");}
  }
  private void wakeContent(){
    LinearLayout p=wakeForm;p.removeAllViews();
    WakePlan.Event live=WakeAlarmService.ringing();
    if(live!=null){
      tag(p,"ARA   /   ALARMA",PEACH);
      LinearLayout controls=row(p);
      button(controls,"Atura",MINT,()->WakeAlarms.local(this,live,false));
      button(controls,"+ 5 min",INK,()->WakeAlarms.local(this,live,true));
    }
    if(!wake.paired()) {
      label(p,"Comparteix amb la Mica les alarmes que creïs aquí o al rellotge. Les de l’app Rellotge d’Android continuen al seu lloc.",16,INK);
      label(p,"Per aturar-les alhora, mantén l’enllaç amb Pocket. Si es desconnecten, cada dispositiu conserva la seva còpia.",14,MUTED);
      if(!wake.waiting)button(p,"Vincula les alarmes",MINT,()->{
        if(!link.connected){status("Primer connecta el rellotge.");return;}
        authorize(new String[]{Manifest.permission.POST_NOTIFICATIONS},wake::pair);
      });
    }
    if(!wake.notice.isEmpty())label(p,wake.notice,16,wake.waiting?PEACH:MINT);
    if(!wake.paired())return;
    if(!wake.online) {
      label(p,"Últims horaris desats. Cal connexió per editar o aturar les dues alarmes alhora.",14,PEACH);
      if(!wake.waiting&&link.authorized(WakeAlarms.PEER))button(p,"Sincronitza",INK,wake::connected);
    }
    String issue=prefs.getString(WakeAlarms.ERROR,"");
    if(!issue.isEmpty()){
      label(p,issue+" Ara només pot sonar al rellotge.",15,RED);
      button(p,"Obre els permisos d’Android",MINT,wake::ringSettings);
    }
    WakePlan plan=WakeAlarms.plan(prefs);
    boolean edit=wake.online&&!wake.waiting&&live==null;
    if(plan!=null){
      tag(p,"HORA DEL RELLOTGE   /   "+plan.zone.getId(),MINT);
      label(p,WakePlan.hour(plan.minute)+(plan.enabled?"   Cada dia":"   Diària desactivada"),21,INK);
      if(edit){
        LinearLayout controls=row(p);
        button(controls,"Canvia l’hora",INK,()->alarmTime(plan,false));
        button(controls,plan.enabled?"Desactiva":"Activa",plan.enabled?INK:MINT,()->
          wake.edit("="+plan.minute+","+(plan.enabled?"0":"1")));
      }
      for(int i=1;i<WakePlan.COUNT;i++)if(plan.at[i]!=0){
        final int index=i;
        String date=(i==7?"Ajornada · ":"Un cop · ")+plan.label(plan.at[i]);
        if(edit)button(p,date+"  ×",INK,()->dialog("Esborra aquesta alarma?",date,"Esborra",()->{
          if(plan.source.equals(prefs.getString(WakeAlarms.PLAN,"")))wake.edit("x"+index+","+plan.at[index]);
        }));
        else label(p,date,16,INK);
      }
      if(edit)button(p,"+ Alarma d’un sol ús",MINT,()->alarmTime(plan,true));
      tag(p,"AL RELLOTGE",PEACH);
      if(edit)button(p,"So · "+WakeAlarms.tones[plan.sound],INK,()->new AlertDialog.Builder(this)
        .setTitle("So al rellotge").setSingleChoiceItems(WakeAlarms.tones,plan.sound,(d,n)->{
          d.dismiss();if(plan.source.equals(prefs.getString(WakeAlarms.PLAN,"")))wake.edit("~"+n);
        }).show());
      else label(p,WakeAlarms.tones[plan.sound],16,INK);
    }
    int mode=WakeAlarms.mode(prefs);
    tag(p,"AL MÒBIL",VIOLET);
    button(p,WakeAlarms.modes[mode],INK,()->new AlertDialog.Builder(this)
      .setTitle("Com vols que t’avisi el mòbil?").setSingleChoiceItems(WakeAlarms.modes,mode,(d,n)->{
        d.dismiss();wake.chooseMode(n);
      }).show());
    if(mode<2)button(p,prefs.contains(WakeAlarms.PICK)?"Canvia el to del mòbil":"Tria el to del mòbil",INK,this::ringPicker);
    if(mode>1&&plan!=null&&plan.sound==3)label(p,"No hi haurà cap avís sonor.",14,PEACH);
    label(p,"La Mica de sèrie no vibra. Al mòbil, comprova el volum d’alarmes i els permisos. Per mantenir la connexió, activa l’enllaç en segon pla.",14,MUTED);
    tag(p,"ALTRES ALARMES D’ANDROID",PEACH);
    String clock=prefs.getString(WakeMirror.OWNER,"");
    if(clock.isEmpty()){
      label(p,"Pots compartir la propera alarma d’una altra app. Només la podràs aturar al canell si l’app ofereix una acció d’aturada compatible.",14,MUTED);
      if(wake.online)button(p,"Tria l’app de la propera alarma",INK,this::shareClock);
    }else{
      label(p,clock+" · Es comparteix l’hora. Els noms es queden aquí.",14,MUTED);
      button(p,"Retira aquesta app",RED,wake.mirror::forget);
    }
    button(p,"Desvincula les alarmes",RED,()->dialog("Desvincula les alarmes?",
      "S’esborraran els horaris de Pocket. Els del rellotge es conservaran.","Desvincula",wake::unlink));
  }
  private void shareClock(){
    if(!WakeMirror.allowed(this)){
      dialog("Accés a les notificacions d’Android",
        "Android permet llegir totes les notificacions. Per a les alarmes, Pocket només necessita identificar la notificació de l’app que triïs i l’acció d’aturar l’alarma. Activa l’accés i torna aquí per triar l’app.",
        "Obre els permisos",()->{
          try{startActivity(new Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS));}
          catch(ActivityNotFoundException e){status("Obre l’accés a les notificacions als ajustos d’Android.");}
        });
      return;
    }
    AlarmManager.AlarmClockInfo info=WakeMirror.upcoming(this);
    if(info==null){
      new AlertDialog.Builder(this).setTitle("Cap alarma compatible a continuació")
        .setMessage("Programa una alarma a l’altra app abans de la propera de Pocket. Android només mostra l’alarma més pròxima amb informació de l’app.")
        .setPositiveButton("D’acord",null).show();return;
    }
    String pkg=info.getShowIntent().getCreatorPackage();
    String time=new java.text.SimpleDateFormat("dd/MM · HH:mm",Locale.ROOT).format(new Date(info.getTriggerTime()));
    dialog("Comparteix "+time+"?",pkg+" podrà mostrar l’hora de la seva propera alarma a la Mica i atendre l’ordre d’aturada si la notificació ho permet. Només durant la connexió. Comparteix una app de confiança.",
      "Comparteix",()->wake.mirror.accept(pkg));
  }
  private void chooseCalendars(){
    schedule.list(entries->{
      if(isDestroyed()||isFinishing())return;
      final String peer=link.peer();
      Set<String> selected=schedule.selected();
      LinearLayout form=group(LinearLayout.VERTICAL);
      form.setPadding(dp(22),dp(10),dp(22),dp(6));
      label(form,"Només s’envien les cites dels calendaris marcats. No es comparteixen notes ni assistents amb el rellotge.",14,MUTED);
      ArrayList<CheckBox> choices=new ArrayList<>();
      if(entries.isEmpty())label(form,"No hi ha calendaris visibles al telèfon.",15,PEACH);
      for(Agenda.Source src:entries)choices.add(option(form,src.label,selected.contains(src.key)));
      tag(form,"PRIVACITAT",PEACH);
      CheckBox where=option(form,"Inclou el lloc de cada cita",prefs.getBoolean(AgendaSync.PLACE,false));
      CheckBox auto=option(form,"Sincronitza automàticament amb aquesta Mica",schedule.active());
      auto.setEnabled(link.connected&&(!entries.isEmpty()||schedule.subscribed()));
      label(form,link.connected?"S’actualitza en connectar, quan canvies una cita i en desbloquejar la Mica.":
        "Connecta el rellotge per activar la sincronització automàtica.",14,MUTED);
      tag(form,"AVÍS DE CITA AL CANELL",MINT);
      Spinner lead=select(form,new String[]{"Cap avís","5 minuts abans","10 minuts abans","15 minuts abans","30 minuts abans"},
        Agenda.LEADS.indexOf(schedule.lead()));
      label(form,"Avís visual de les cites amb hora mentre la Mica estigui connectada i desbloquejada. Respecta No molestis.",14,MUTED);
      ScrollView container=new ScrollView(this);container.addView(form);
      new AlertDialog.Builder(this).setTitle("Calendaris del telèfon").setView(container)
        .setNegativeButton("Cancel·la",null)
        .setNeutralButton("Desmarca-ho tot",(d,w)->{schedule.set(Collections.emptySet(),false,false);if(tab==4)show(4);})
        .setPositiveButton("Desa",(d,w)->{
          if(!peer.equals(link.peer())){status("Ha canviat l’enllaç. Revisa la Mica connectada.");return;}
          HashSet<String> ids=new HashSet<>();
          for(int i=0;i<choices.size();i++)if(choices.get(i).isChecked())ids.add(entries.get(i).key);
          schedule.set(ids,where.isChecked(),auto.isChecked(),Agenda.LEADS.get(lead.getSelectedItemPosition()));
          if(tab==4)show(4);
        }).show();
    });
  }
  private CheckBox option(LinearLayout form,String label,boolean on){
    CheckBox check=put(form,new CheckBox(this),6);
    check.setText(label);check.setTextSize(15);check.setTextColor(INK);check.setMinHeight(dp(48));check.setChecked(on);
    return check;
  }
  boolean showActivity(AgentActivity activity){
    if(isDestroyed()||tearingDown||!link.node.usesNode()||!conversationKey.equals(PocketChats.key(prefs,link.node)))return false;
    if(sending)pendingSteps=activity.summary();
    else if(link.wristQuestion(conversationKey)==null)return false;
    if(tab==1&&chatPanel!=null){
      boolean bottom=!scroll.canScrollVertically(1);
      chatPanel.activity(activity);
      if(bottom)scroll.post(()->{if(tab==1&&(sending||link.wristQuestion(conversationKey)!=null))scroll.scrollTo(0,body.getHeight());});
    }
    return voice&&voiceAllowed();
  }
  private void chat(){
    selectConversation();
    int index=brain.destination();
    String key=conversationKey;
    chatReady=link.node.chatReady();canPick=link.node.offersProfiles();
    String wristPrompt=link.wristQuestion(key);
    boolean pending=sending||wristPrompt!=null;
    chatPanel.start(index,body,!chat.isEmpty()||pending,()->{
      if(!key.equals(conversationKey)||tab!=1){status("Ha canviat el perfil.");return;}
      if(sending||voice||link.serviceVoice()){status("Espera que acabi la pregunta.");return;}
      conversation.clear();show(1);status("Conversa esborrada del mòbil.");
    });
    int from=chatPanel.visibleStart(chat.size()+(pending?1:0));
    for(int position=from;position<chat.size();position++){
      String[] pair=chat.get(position);
      LinearLayout paper=chatPanel.answer(body,pair,conversation.summary(pair),()->{
        String before=prefs.getString("diary","");
        String entry=DateFormat.getDateTimeInstance().format(new Date())+"\n"+pair[0]+"\n"+pair[1];
        if(before.length()+entry.length()>7998){status("El diari és ple. Edita’l per continuar.");return;}
        prefs.edit().putString("diary",entry+"\n\n"+before).apply();status("Desat al diari.");
      });
      for(int i=3;i<pair.length;i++){
        File source=new File(notes,pair[i]);
        if(source.isFile())button(paper,"Obre ["+pair[i]+"]",VIOLET,()->{details=source.getName();tab=2;show(2);});
        else label(paper,"Nota eliminada",14,MUTED);
      }
    }
    if(brain.realtime()){talkCard(card());return;}
    if(pending)chatPanel.pending(body,sending?pendingCaption:wristPrompt);
    composer=chatPanel.composer(draft,sending,
      ()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
        if(currentComposer(key))recognize(null,language(),false);
      }),
      ()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
        if(!currentComposer(key))return;
        if(Capture.active){status("Atura primer la gravació.");return;}
        stopPlayer();cancelSpeech();int ticket=revision;
        String lang=language();
        status("Escoltant · S’enviarà el text quan acabis.");
        speech.recognize(null,SpeechLanguages.read(prefs),text->{
          if(ticket==revision&&currentComposer(key))ask(text,text,lang,false,false,true);
        });
      }),
      ()->{
        if(!currentComposer(key))return;
        String text=composer.getText().toString().trim();
        if(text.isEmpty())return;
        if(brain.destination()==0&&LocalAction.parse(text)==null){openVoiceSetup();return;}
        composer.setText("");draft="";
        ask(text,text,language(),false,false);
        if(sending)pendingInput=text;
      },
      ()->{boolean wrist=voice;cancelSpeech();if(wrist)link.send("D");show(1);status("Aturat");});
    chatInsets();
  }
  private boolean currentComposer(String key){
    if(tab!=1||composer==null||!key.equals(conversationKey)||isDestroyed()||tearingDown||
        !key.equals(PocketChats.key(prefs,link.node)))return false;
    if(sending||watchInput||voice||link.serviceVoice()||link.node.selectingAgent()){
      status("Espera que la Mica acabi el torn o canviï de perfil.");return false;
    }
    return true;
  }
  private void recoverInput(){
    pendingSteps="";
    if(!pendingInput.isEmpty()){
      if(composer!=null){
        if(composer.length()==0)composer.setText(pendingInput);
      }else if(draft.isEmpty())draft=pendingInput;
    }
    pendingInput=pendingCaption="";
  }
  private void chatInsets(){
    if(nav==null||chatPanel==null)return;
    boolean compact=tab==1&&keyboard;
    nav.setVisibility(compact?View.GONE:View.VISIBLE);
    mast.setVisibility(compact&&keyboardSpace<dp(420)?View.GONE:View.VISIBLE);
    boolean tight=compact&&keyboardSpace<dp(290);
    status.setMaxLines(tight?1:compact||narrowText()?2:3);
    status.setEllipsize(TextUtils.TruncateAt.END);
    chatPanel.keyboard(compact,keyboardSpace);
  }
  private TalkAudio talkingHere;
  private boolean watchSilent;
  boolean nativeSpeech(){return brain.relaySpeech() || brain.realtime() || link.node.remoteVoice();}
  private boolean watchSpeaker(){return !watchSilent && prefs.getBoolean("read",true);}
  private void talkCard(LinearLayout compose) {
    tag(compose,"OPENCLAW REALTIME",MINT);
    boolean read=prefs.getBoolean("read",true);
    if(talkingHere!=null && !sending){
      label(compose,"Escoltant · S’enviarà la pregunta al cap de 25 segons o quan toquis Envia.",16,PEACH);
      button(compose,"Envia la pregunta",MINT,()->{talkingHere.submit=true;sending=true;show(1);});
    }else if(!sending){
      label(compose,"La veu va a OpenClaw a través del teu pont. El proveïdor pot consultar l’agent segons els permisos de la sessió.",15,MUTED);
      button(compose,read?"Resposta · Veu i text":"Resposta · Només text",VIOLET,()->{
        prefs.edit().putBoolean("read",!read).apply();show(1);
      });
      button(compose,"Parla",MINT,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
        if(tab!=1||!brain.realtime()||Capture.active||watchInput||voice){status("Acaba primer la conversa o la gravació.");return;}
        stopPlayer();cancelSpeech();talkingHere=new TalkAudio();
        realtime(null,language(),false);
      }));
    }else label(compose,"Esperant OpenClaw…",16,INK);
    if(talkingHere!=null||sending)button(compose,"Atura",RED,()->{
      boolean wrist=voice;cancelSpeech();if(wrist)link.send("D");show(1);status("Aturat");
    });
    label(compose,"Per iniciar un xat de text, tria el perfil d’agent d’OpenClaw a Mica Pont.",14,MUTED);
  }
  private void realtime(byte[] captured,String language,boolean wrist){
    DebugLog.record(Step.REALTIME,wrist?1:0);
    final boolean node=wrist&&link.node.usesNode()&&link.node.voiceMode()==NodeVoice.REALTIME;
    final int ticket=revision;
    final TalkAudio local=talkingHere;
    final SpeechLanguages input=wrist?link.turnLanguages():SpeechLanguages.read(prefs);
    final boolean sound=wrist?watchSpeaker():prefs.getBoolean("read",true);
    sending=wrist;
    if(wrist)link.send("AOpenClaw Realtime…");
    status(wrist?"OpenClaw Realtime · Esperant resposta…":"Escoltant · Màxim 25 s");
    if(tab==1)show(1);
    current=worker.submit(()->{
      byte[] samples=captured;
      try{
        if(samples==null){
          samples=local.record();
          runOnUiThread(()->{
            if(ticket!=revision||isDestroyed())return;
            sending=true;status("OpenClaw Realtime · Esperant resposta…");
            if(tab==1)show(1);
          });
        }
        if(Thread.currentThread().isInterrupted())return;
        PocketRelay.Reply result=node?link.node.realtime(samples,sound,null,input):brain.talk(samples,language,sound);
        DebugLog.record(Step.ANSWER,node?ClawNode.INDEX:PocketRelay.INDEX);
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed()||
             (node?!link.node.usesNode()||link.node.voiceMode()!=NodeVoice.REALTIME:!brain.realtime())||
             (wrist&&(!link.connected||!voiceAllowed()))){
            Arrays.fill(result.sound,(short)0);return;
          }
          String caption=result.question.isEmpty()?"Pregunta de veu":result.question;
          String words=result.answer.isEmpty()?"Resposta de veu":result.answer;
          conversation.append(new String[]{caption,words});
          receivedAt=SystemClock.uptimeMillis();
          boolean play=result.sound.length>0&&prefs.getBoolean("read",true);
          String message=result.clipped?"Àudio limitat a 32 s. Llegeix la resta al xat.":play?"Resposta de Realtime":"Resposta rebuda en text";
          sending=false;
          try{
            if(wrist){
              link.reply(result.question,words);
              if(play){link.speak(result.sound,words);voice=false;}else endSpeech(message);
            }else if(play){
              sending=true;
              local.play(result.sound,()->{
                if(ticket!=revision)return;
                talkingHere=null;sending=false;if(tab==1)show(1);
              });
            }else talkingHere=null;
            status(message);
          }catch(RuntimeException problem){
            sending=false;talkingHere=null;
            if(wrist)endSpeech("Consulta el text al canell.");
            status("No s’ha pogut reproduir la veu. Consulta la resposta al xat.");
          }finally{Arrays.fill(result.sound,(short)0);}
          if(tab==1||tab==4)show(tab);
        });
      }catch(Exception e){
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;talkingHere=null;
          DebugLog.record(Step.ASK_ERROR,DebugLog.error(e));
          String message=e instanceof PocketRelay.Failure||e instanceof ClawNode.Failure?e.getMessage():e instanceof javax.net.ssl.SSLException?
            "Comprova el certificat i l’hora.":e instanceof SecurityException?"Cal permís de micròfon.":
            "Sense resposta. Comprova OpenClaw abans de repetir l’acció.";
          if(node)voiceHelp("Revisa Realtime · Nota de veu",message,message);
          else{
            if(wrist&&link.connected)link.send("A"+message);
            endSpeech(message);
          }
          if(tab==1)show(1);
        });
      }finally{if(samples!=null)Arrays.fill(samples,(byte)0);}
    });
  }
  void installVoiceWhisper(){
    dialog("Torna a baixar Whisper",
      "Es descarregarà el model Small Q5 de Hugging Face (190 MB). Et recomanem Wi-Fi. "+
      "Mentre falti el model, Pocket no enviarà les preguntes de veu a OpenClaw en aquest mode.",
      "Baixa el model",()->{
        if(!canChangeChannel()||link.serviceVoice()){status("Acaba primer la pregunta.");return;}
        speech.whisper(null,link.spokenLanguages(),true,result->{
          refreshVoiceState();status("Whisper a punt per transcriure al mòbil.");
        });
      });
  }
  void chooseNoteEngine(){
    if(!canChangeChannel()||link.serviceVoice()){status("Acaba primer la pregunta.");return;}
    boolean current=link.localNote();
    boolean download=!current&&!WhisperNotes.installed(this);
    String peer=link.peer();
    Runnable apply=()->{
      if(!canChangeChannel()||link.serviceVoice()||peer.isEmpty()||!peer.equals(link.peer())||
         !link.node.usesNode()||link.node.voiceMode()!=NodeVoice.NOTE||link.localNote()!=current){
        status("Revisa la connexió i el mode Nota de veu.");return;
      }
      prefs.edit().putBoolean(WhisperNotes.FOR_WATCH,!current).apply();
      refreshVoiceState();
      status(current?"OpenClaw rebrà la nota de veu.":"Pocket transcriurà la veu i enviarà només el text.");
    };
    dialog(current?"Torna a transcriure al servidor?":"Transcriu al mòbil amb Whisper?",
      current?"Pocket tornarà a enviar l’àudio de les preguntes a OpenClaw.":
      "Amb Pocket, el mòbil transcriu la veu i l’agent rep només el text. Funciona amb un o dos idiomes. Pot trigar més.\n\n"+
      "Quan la Mica treballa sola per Wi-Fi, la nota de veu la transcriu el servidor."+
      (download?"\n\nCal baixar el model Small Q5 de Hugging Face (190 MB). Et recomanem Wi-Fi.":""),
      current?"Envia l’àudio":download?"Baixa i activa":"Activa",()->{
        if(!canChangeChannel()||link.serviceVoice()){status("Acaba primer la pregunta.");return;}
        if(download)speech.whisper(null,link.spokenLanguages(),true,result->apply.run());
        else apply.run();
      });
  }
  private WhisperNotes watchWhisper;
  private void sendVoiceNote(byte[] pcm,SpeechLanguages input){
    String language=input.code();
    final int ticket=revision;
    final AgentProfiles target=link.node.profiles;
    final WhisperNotes local=watchWhisper=link.turnLocal()?new WhisperNotes():null;
    final java.util.function.BooleanSupplier valid=()->ticket==revision&&!isDestroyed()&&link.connected&&
      !link.watchLocked&&voiceAllowed()&&voice&&link.node.usesNode()&&link.node.profiles==target&&
      link.node.voiceMode()==NodeVoice.NOTE&&link.localNote()==(local!=null);
    sending=true;pendingCaption="Nota de veu · Mica";pendingSteps="";
    link.send(local!=null?"AWhisper · "+input.codes()+"…":"A"+NodeVoice.progress(language,false));
    status(local!=null?"Whisper al mòbil · "+input.label()+"…":"OpenClaw · Enviant nota de veu al xat…");
    if(tab==1)show(1);
    current=worker.submit(()->{
      try{
        if(Thread.currentThread().isInterrupted())return;
        final PocketRelay.Reply turn;
        if(local!=null){
          DebugLog.record(Step.NOTE_WHISPER,6);
          turn=local.ask(link,target,pcm,input,valid);
        }else turn=NodeVoice.quoted(link.node.note(pcm,()->{
          if(!valid.getAsBoolean())return;
          DebugLog.record(Step.NOTE_ACCEPTED);
          link.send("A"+NodeVoice.progress(language,true));
          status("OpenClaw ha rebut la nota. Esperant la resposta…");
        },valid,input));
        DebugLog.record(Step.ANSWER,ClawNode.INDEX);
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;watchWhisper=null;
          if(!valid.getAsBoolean()){
            endSpeech("Ha canviat la connexió. Revisa el xat abans de repetir la pregunta.");return;
          }
          receivedAt=SystemClock.uptimeMillis();
          conversation.append(new String[]{turn.question.isEmpty()?"Nota de veu · Mica":turn.question,turn.answer},pendingSteps);
          pendingCaption=pendingSteps="";
          link.reply(turn.question,turn.answer);
          endSpeech("Resposta rebuda en text");
          if(tab==1)show(1);
        });
      }catch(Exception|LinkageError e){
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;watchWhisper=null;recoverInput();
          DebugLog.record(Step.ASK_ERROR,DebugLog.error(e));
          String message=e instanceof ClawNode.Failure||e instanceof WhisperNotes.Problem?e.getMessage():
            e instanceof LinkageError?"No s’ha pogut obrir Whisper al mòbil.":"Revisa el xat abans de repetir l’ordre.";
          voiceHelp("Revisa la nota a Pocket",message+(local!=null?" Revisa Whisper i els idiomes de veu.":
            " Comprova la transcripció del VPS o tria Whisper al mòbil."),message);
          if(tab==1)show(1);
        });
      }finally{Arrays.fill(pcm,(byte)0);}
    });
  }
  private int watchMode;
  private boolean watchInput;
  void cancelSpeech(){
    if(watchWhisper!=null){watchWhisper.cancel();watchWhisper=null;}
    recoverInput();
    if(watchInput||sending)DebugLog.record(Step.CANCEL,2);
    watchInput=false;
    revision++;
    timer.removeCallbacks(expireChoice);pendingAction=null;
    timer.removeCallbacks(unavailable);pendingReading=null;
    if(choice!=null){choice.dismiss();choice=null;}
    if(current!=null)current.cancel(true);
    current=null;sending=false;voice=false;phoneReply=false;
    if(talkingHere!=null){talkingHere.stop();talkingHere=null;}
    brain.cancel();speech.cancel();
  }
  void endSpeech(String reason){
    DebugLog.record(Step.SPEECH_END,voice&&link.connected?1:0);
    status(reason);
    if(link.connected&&voice)link.send("D");
    voice=false;
  }
  private void voiceHelp(String hint,String help,String reason){
    if(voice&&link.connected)link.voiceHelp(hint,help);
    endSpeech(reason+"  ·  Toca per revisar-ho");
    if(!tearingDown&&!isDestroyed()&&status!=null){
      status.setTextColor(PEACH);status.setOnClickListener(v->openVoiceSetup());
    }
  }
  void speechError(){
    DebugLog.record(Step.DECODE_FAILED);
    voiceHelp("Revisa el dictat a Pocket",
      "Pocket no ha reconegut la veu. A Rellotge, obre Assistent i veu. Revisa el dictat local i l’idioma."+
      (link.node.usesNode()?" Si el VPS té transcripció, pots activar el dictat amb OpenClaw.":""),
      "No s’ha reconegut la veu. Revisa el dictat i l’idioma.");
  }
  private boolean voiceAllowed(){
    return link.authorized(VOICE_PEER) &&
      (nativeSpeech()||checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED);
  }
  void startListening(String language,boolean textOnly){
    cancelSpeech();
    watchSilent=textOnly;
    if(DebugLog.enabled)DiagnosticReport.noteConfig(this);
    if(Capture.active||!voiceAllowed()){
      DebugLog.record(Step.BLOCKED,Capture.active?3:!link.authorized(VOICE_PEER)?4:5);return;
    }
    watchInput=true;
    watchMode=link.node.usesNode()?link.node.voiceMode():0;
    if(nativeSpeech())return;
    speech.begin(link.turnLanguages(),text->{
      if(link.connected && voiceAllowed())link.preview(text);
    });
  }
  void listen(byte[] block){speech.audio(block);}
  void recognize(byte[] audio,String language,boolean reply){
    if(reply&&watchInput&&watchMode!=(link.node.usesNode()?link.node.voiceMode():0)){
      Arrays.fill(audio,(byte)0);cancelSpeech();
      link.send("AEl mode de veu ha canviat");link.send("D");return;
    }
    if(reply && !watchInput && !Capture.active && voiceAllowed()){
      DebugLog.record(Step.BLOCKED,6);
      link.send("ATorn cancel·lat");link.send("D");return;
    }
    boolean early=reply&&speech.streaming()&&voiceAllowed()&&!Capture.active;
    watchInput=false;
    if(!early)cancelSpeech();
    voice=reply;
    if(Capture.active){
      DebugLog.record(Step.BLOCKED,3);
      if(reply)link.send("AEstàs gravant al mòbil");
      endSpeech("Atura primer la gravació.");return;
    }
    if(reply&&!voiceAllowed()){
      boolean missing=!link.authorized(VOICE_PEER);
      DebugLog.record(Step.BLOCKED,missing?4:5);
      voiceHelp(missing?"Falta permís de veu":"Falta permís de micròfon",
        "Pocket ha rebut la veu. Obre Pocket, Rellotge, Assistent i veu. "+
        (missing?"Revisa l’assistent i el dictat. Activa la veu en aquesta Mica.":"Dona permís de micròfon a Pocket per al dictat local."),
        missing?"Veu del rellotge sense autoritzar.":"Falta el permís de micròfon.");
      return;
    }
    final SpeechLanguages input=reply?link.turnLanguages():SpeechLanguages.read(prefs);
    final String selected=input.code();
    DebugLog.record(Step.RECOGNIZE,Arrays.asList(languages).indexOf(selected));
    if(reply&&link.node.usesNode()&&link.node.voiceMode()==NodeVoice.NOTE){
      sendVoiceNote(audio,input);return;
    }
    if(reply&&(brain.realtime()||link.node.usesNode()&&link.node.voiceMode()==NodeVoice.REALTIME)){
      realtime(audio,selected,true);return;
    }
    final boolean useNode=link.node.dictationEnabled();
    if(reply&&(useNode||brain.relaySpeech())){
      DebugLog.record(Step.DICTATE,useNode?1:0);
      final int ticket=revision;
      status(useNode?"OpenClaw · Transcrivint al VPS…":"Whisper · Transcrivint al teu pont…");
      link.send(useNode?"ADictant a OpenClaw…":"ADictant al pont…");
      current=worker.submit(()->{
        try{
          if(Thread.currentThread().isInterrupted())return;
          String text=useNode?link.node.dictate(audio,null,input):brain.dictate(audio,selected);
          DebugLog.record(Step.TRANSCRIPT);
          runOnUiThread(()->{
            if(ticket!=revision||isDestroyed()||!link.connected||!voiceAllowed()||
                !(useNode?link.node.dictationEnabled():brain.relaySpeech()))return;
            link.send("A"+Alerts.clean(text,110));ask(text,text,selected,true,false);
          });
        }catch(Exception e){
          runOnUiThread(()->{
            if(ticket!=revision||isDestroyed()||!link.connected)return;
            DebugLog.record(Step.DICTATE_ERROR,DebugLog.error(e));
            voiceHelp(useNode?"Revisa la veu del VPS":"Revisa el pont a Pocket",
              "Pocket no ha pogut transcriure la pregunta. A Rellotge, obre Assistent i veu. "+
              (useNode?"Prova el xat escrit i revisa la transcripció al servidor OpenClaw.":"Comprova la connexió i el dictat a Mica Pont."),
              e instanceof PocketRelay.Failure||e instanceof ClawNode.Failure?e.getMessage():
              useNode?"No s’ha pogut transcriure a OpenClaw.":"No s’ha pogut transcriure al pont.");
          });
        }finally{Arrays.fill(audio,(byte)0);}
      });
      return;
    }
    status("Escoltant en local…");
    if(early){
      speech.finish(audio,input,text->{
        if(!voiceAllowed()||!link.connected){endSpeech("Torn cancel·lat.");return;}
        link.send("A"+Alerts.clean(text,110));ask(text,text,selected,true,false);
      });
      return;
    }
    final String page=conversationKey;
    final int ticket=revision;
    speech.recognize(audio,input,text->{
      if(ticket!=revision||isDestroyed()||tearingDown)return;
      if(reply){link.send("A"+Alerts.clean(text,110));ask(text,text,selected,true,false);}
      else if(page.equals(conversationKey)&&page.equals(PocketChats.key(prefs,link.node))){
        String old=composer==null?draft:composer.getText().toString();
        String next=old.isEmpty()||Character.isWhitespace(old.charAt(old.length()-1))?old+text:old+" "+text;
        if(next.length()>8000){status("El text és massa llarg. Escurça l’esborrany i torna a dictar.");return;}
        if(composer!=null){composer.setText(next);composer.setSelection(composer.length());}
        else conversation.draft=draft=next;
        status("Revisa el text abans d’enviar-lo.");
      }
    });
  }
  private boolean allowed(File audio){return prefs.getBoolean("lookup."+audio.getName(),false);}
  private boolean allow(File audio,boolean on) {
    String key="lookup."+audio.getName();
    if(on)return prefs.edit().putBoolean(key,true).commit();
    link.chats.forgetLookup(audio.getName());
    return prefs.edit().remove(key).commit();
  }
  private void findNote(String query,String language,boolean reply){
    int ticket=revision;
    sending=true;
    status("Cercant al mòbil…");
    current=worker.submit(()->{
      File[] all=notes.listFiles((dir,n)->n.matches("[0-9]+\\.(ogg|wav)"));
      Review.Lookup lookup=new Review.Lookup(query);
      if(all!=null){
        Arrays.sort(all,Collections.reverseOrder());
        for(File f:all){
          if(lookup.done())break;
          if(!allowed(f))continue;
          String title=textOf(side(f,".name"));
          lookup.include(f,title.isEmpty()?date(f):title,textOf(side(f,".txt")),true);
        }
      }
      runOnUiThread(()->{
        if(ticket!=revision||isDestroyed())return;
        File source=lookup.source();
        if(source==null||!source.isFile()||!allowed(source))localResult(LocalAction.say("q",language),language,reply);
        else localResult(lookup.excerpt(),language,reply,source);
      });
    });
  }
  private void local(LocalAction action,String language,boolean fromWatch){
    if(action.fact()){
      if(fromWatch){
        pendingReading=action;actionLang=language;sending=true;
        timer.postDelayed(unavailable,3500);link.send(action.query());
      }else{
        boolean time=action.kind.equals("h"),date=action.kind.equals("d");
        String text=time||date?new java.text.SimpleDateFormat(time?"HH:mm":"EEEE, d MMMM yyyy",
          Locale.forLanguageTag(language)).format(new Date()):LocalAction.say("z",language);
        localResult(text,language,false);
      }
      return;
    }
    if(!action.writes()){
      String result;
      switch(action.kind){
        case "q":findNote(action.value,language,fromWatch);return;
        case "s":result=prefs.getString("shopping","");break;
        case "r":result=prefs.getString("reminders","");break;
        case "a":case "j":case "o":result=schedule.voice(language,action.kind);break;
        default:result=LocalAction.say(action.kind,language);
      }
      localResult(result.trim().isEmpty()?LocalAction.say("n",language):result,language,fromWatch);
      return;
    }
    if(!fromWatch&&"BAKC".contains(action.kind)){
      localResult(LocalAction.say("u",language),language,false);return;
    }
    if(!fromWatch&&action.kind.equals("T")){
      localResult(LocalAction.say("w",language),language,false);return;
    }
    pendingAction=action;actionLang=language;sending=true;
    timer.postDelayed(expireChoice,48000);
    if(fromWatch){
      link.send(action.wire());status("Confirma l’acció al rellotge.");
    } else {
      String title;
      switch(action.kind){
        case "S":title="Afegeix a la compra";break;
        case "D":title="Escriu al diari";break;
        case "R":title="Crea un recordatori";break;
        case "E":title="Prepara una cita";break;
        default:title="Desa a la memòria local";
      }
      choice=new AlertDialog.Builder(this).setTitle(title).setMessage(action.value)
        .setPositiveButton("Confirma",(d,w)->decision(action.nonce+"+",false))
        .setNegativeButton("Cancel·la",(d,w)->decision(action.nonce+"-",false))
        .setOnCancelListener(d->decision(action.nonce+"-",false)).show();
    }
  }
  void decision(String wire,boolean fromWatch){
    LocalAction a=pendingAction;
    if(a==null||fromWatch!=voice||!(wire.equals(a.nonce+"+")||wire.equals(a.nonce+"-")||wire.equals(a.nonce+"!")))return;
    timer.removeCallbacks(expireChoice);pendingAction=null;
    if(choice!=null){choice.dismiss();choice=null;}
    String result=wire.endsWith("!")?("BAKC".contains(a.kind)?"f":"!"):"-";
    if(wire.endsWith("+")){
      result=a.kind;
      if(a.kind.equals("E")){
        Draft next=Draft.proposed(a);
        if(Draft.save(prefs,next,true,false)){selectedDraft=next.id;show(4);}
        else result="!";
      } else if(!"TBAKC".contains(a.kind)){
        String key=a.kind.equals("R")?"reminders":a.kind.equals("D")?"diary":a.kind.equals("S")?"shopping":"memory";
        String prior=prefs.getString(key,"").trim();
        String value=a.kind.equals("D")?DateFormat.getDateTimeInstance().format(new Date())+" · "+a.value:a.value;
        String next=prior.isEmpty()?value:prior+"\n"+value;
        SharedPreferences.Editor change=prefs.edit().putString(key,next);
        if(a.kind.equals("M"))change.putBoolean("remember",false);
        if(next.length()>8000||!change.commit())result="!";
      }
    }
    localResult(LocalAction.say(result,actionLang),actionLang,fromWatch);
  }
  private void localResult(String value,String language,boolean reply){
    localResult(value,language,reply,null);
  }
  private void localResult(String value,String language,boolean reply,File source){
    String prompt=pendingCaption.isEmpty()?(source==null?"Acció local":"Cerca local"):pendingCaption;
    sending=false;pendingInput=pendingCaption="";receivedAt=SystemClock.uptimeMillis();
    // Private receipts and list contents are excluded from model context.
    conversation.append(source==null?new String[]{prompt,value,"local"}:
      new String[]{prompt,value,"lookup",source.getName()});
    if(tab==1||tab==4)show(tab);
    status("Acció local");
    if(phoneReply && prefs.getBoolean("read",true))speech.readHere(value,language);
    if(reply&&link.connected){
      link.reply(prompt,value);
      if(watchSpeaker())speech.read(Alerts.clean(value,900),language);
      else endSpeech("Resposta local en text");
    }
  }
  private void ask(String question,String caption,String language,boolean reply,boolean note){
    ask(question,caption,language,reply,note,false);
  }
  private void ask(String question,String caption,String language,boolean reply,boolean note,boolean aloud){
    cancelSpeech();
    selectConversation();
    voice=reply;phoneReply=aloud;
    if(!note){
      LocalAction action=LocalAction.parse(question);
      if(action!=null){
        pendingCaption=caption;
        DebugLog.record(Step.LOCAL);local(action.dated(language,java.time.ZonedDateTime.now()),language,reply);return;
      }
    }
    Brain.Destination route=brain.target();
    int index=route.index;
    DebugLog.record(Step.ASK,index);
    if(index==0){
      voiceHelp("Falta triar un assistent",
        "Només hi ha ordres locals. Obre Pocket, Rellotge, Assistent i veu. Tria un assistent i prova el xat escrit.",
        "Tria un assistent per enviar preguntes.");return;
    }
    final int ticket=revision;
    sending=true;pendingCaption=caption;pendingSteps="";
    if(reply)link.send("APensant…");
    status("Esperant "+Brain.providers[index]+"…");
    JSONArray history=note?new JSONArray():conversation.history();
    // Global reference notes belong to the configured default assistant.
    // They never cross into the second agent or an alternate provider.
    String memory=brain.reference();
    if(tab==1)show(1);
    current=worker.submit(()->{
      try{
        String result=brain.ask(route,question,memory,history,language,reply||aloud);
        DebugLog.record(Step.ANSWER,index);
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;receivedAt=SystemClock.uptimeMillis();conversation.append(new String[]{caption,result},pendingSteps);
          pendingInput=pendingCaption=pendingSteps="";
          if(note||tab==1)show(1);
          status("Resposta rebuda · "+Brain.providers[index]);
          String plain=Readable.plain(result);
          if(phoneReply && prefs.getBoolean("read",true))speech.readHere(plain,language);
          if(reply&&link.connected){
            link.reply(caption,plain);
            if(watchSpeaker())speech.read(plain,language);
            else endSpeech("Resposta rebuda en text");
          }
        });
      }catch(Exception e){
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;recoverInput();
          DebugLog.record(Step.ASK_ERROR,DebugLog.error(e));
          voiceHelp("Revisa l’assistent a Pocket",
            "L’assistent no ha respost. Obre Pocket, Rellotge, Assistent i veu. Comprova la connexió i prova el xat escrit.",
            e instanceof ClawNode.Failure || e instanceof PocketRelay.Failure || (e instanceof IllegalArgumentException&&e.getMessage()!=null&&e.getMessage().startsWith("Resposta HTTP"))?
            e.getMessage():"No hi ha resposta. Revisa la xarxa, el certificat i el model.");
          if(tab==1)show(1);
        });
      }
    });
  }

  private void invitePocket(PocketRelay relay){
    if(isFinishing()||isDestroyed())return;
    String notice=relay.label()+"\n\nPetjada del pont\n"+relay.code+
      "\n\nCompara-la amb la que mostra el pont al teu ordinador. Accepta només si coincideix i has creat tu la invitació.\n\n"+
      (relay.engine.equals("talk")?"Cada pregunta de veu es transmetrà a OpenClaw Realtime i al seu proveïdor. Pot utilitzar les eines de la sessió. ":
        relay.engine.equals("agent")?"Compartiràs amb el rellotge una sessió d’OpenClaw, el seu historial i les eines autoritzades. ":
        "El pont processarà el text amb el motor indicat. ")+
      "Substituiràs l’assistent actual. Es desactivaran la memòria compartida i la veu del canell fins que les tornis a autoritzar.";
    new AlertDialog.Builder(this).setTitle("Vincula Mica Pont").setMessage(notice)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Coincideix · Vincula",(d,w)->{
        cancelSpeech();final int ticket=revision;
        status("Vinculant el pont…");
        current=worker.submit(()->{
          try{
            String secret=relay.redeem(brain);
            runOnUiThread(()->{
              if(isDestroyed()||ticket!=revision)return;
              try{
                brain.link(relay,secret);
                resetConversations();show(3);status("Pont vinculat. Ja pots esborrar la invitació.");
              }catch(Exception e){status("No s’ha pogut desar la clau. Revoca l’accés al pont.");}
            });
          }catch(Exception e){
            runOnUiThread(()->{
              if(ticket==revision)status(e instanceof PocketRelay.Failure?e.getMessage():"Revisa la xarxa i el certificat del pont.");
            });
          }
        });
      }).show();
  }
  private static final int SCAN_NODE=68;
  private TextView nodeLabel;
  private Button stopSetup,useNode,recoverNode;
  private AlertDialog nodeProgress;
  private String nodeOrigin="";
  private void updateNodeProgress(String text){
    if(nodeProgress==null)return;
    boolean done=link.node.chatReady()&&nodeOrigin.equals(link.node.display());
    boolean repair=link.node.chatRecovery()&&nodeOrigin.equals(link.node.display());
    nodeProgress.setTitle(done?"Xat disponible":repair?"Node vinculat sense xat":link.node.chatApproval()?"Aprova el xat al VPS":"Vincula la Mica a OpenClaw");
    nodeProgress.setMessage(nodeOrigin+"\n\n"+(done?
      "Prova primer un missatge de text. Després, tria on transcriure la veu i autoritza aquesta Mica.":text));
    Button action=nodeProgress.getButton(AlertDialog.BUTTON_POSITIVE);
    action.setText(done?"Prova el xat":repair?"Recupera el xat":"Tanca");
    Button second=nodeProgress.getButton(AlertDialog.BUTTON_NEGATIVE);
    second.setText(done?"Prepara la veu":"Cancel·la");
    second.setVisibility(done||link.node.confirming()?View.VISIBLE:View.GONE);
  }
  private void showNodeProgress(String origin){
    if(nodeProgress!=null||isDestroyed()||tearingDown)return;
    nodeOrigin=origin;
    nodeProgress=new AlertDialog.Builder(this).setTitle("Vincula la Mica a OpenClaw")
      .setMessage(origin)
      .setPositiveButton("Tanca",(d,w)->{
        if(link.node.chatReady()&&origin.equals(link.node.display()))openChat();
        else if(link.node.chatRecovery()&&origin.equals(link.node.display()))recoverChat();
      })
      .setNegativeButton("Cancel·la",(d,w)->{
        if(link.node.chatReady()&&origin.equals(link.node.display()))openVoiceSetup();
        else if(link.node.confirming())link.node.cancelPair();
      }).create();
    nodeProgress.setOnDismissListener(d->{if(nodeProgress==d){nodeProgress=null;nodeOrigin="";}});
    nodeProgress.setCanceledOnTouchOutside(false);
    nodeProgress.show();
    TextView message=nodeProgress.findViewById(android.R.id.message);
    if(message!=null)message.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    updateNodeProgress(link.node.status);
  }
  private boolean canOfferNode(){
    if(link.node.confirming()){showNodeProgress(link.node.pendingOrigin());return false;}
    if(link.connected&&!link.watchLocked)return true;
    String hint=link.connected?"Desbloqueja la Mica abans d’enviar el codi.":ClawNode.OFFLINE;
    nodeStatus(hint,false);status(hint);return false;
  }
  void nodeStatus(String text,boolean refresh){
    if(isDestroyed()||tearingDown)return;
    updateNodeProgress(text);
    refreshVoiceState();
    if(tab==0&&dashboard!=null)dashboard.refresh();
    if(refresh){
      cancelSpeech();resetConversations();updateSharing();
      if(tab==1||tab==3)show(tab);
    }
    if(!refresh&&tab==1&&(chatReady!=link.node.chatReady()||canPick!=link.node.offersProfiles()))show(1);
    if(nodeLabel!=null){
      nodeLabel.setText(text);
      stopSetup.setVisibility(link.node.confirming()?View.VISIBLE:View.GONE);
      showNodeActions();
    }
    if(refresh)status(text);
  }
  private void showNodeActions(){
    ClawNode n=link.node;
    recoverNode.setVisibility(n.chatRecovery()?View.VISIBLE:View.GONE);
    useNode.setVisibility(!n.chatRecovery()&&!n.confirming()&&!n.chatReady()&&
      (n.paired()||!n.recoverable().isEmpty())?View.VISIBLE:View.GONE);
  }
  private void offerNode(String raw){offerNode(raw,"");}
  private void offerNode(String raw,String prior){
    try{
      SetupCode setup=SetupCode.parse(raw,System.currentTimeMillis());
      if(!canOfferNode())return;
      if(!prior.isEmpty()&&!link.node.sameRecovery(prior,setup.url)){
        status("El servidor o la Mica no coincideixen. Genera el codi al VPS del node vinculat.");return;
      }
      String message=setup.url+"\n\nComprova que és el teu VPS. Envia la petició amb la Mica desbloquejada. "+
        "Comprova el domini i toca Vincula al rellotge. Si no apareix, obre Ajustos → Node OpenClaw a la Mica.\n\n"+
        "Es registrarà un sol node amb xat. Pocket fa servir l’enllaç amb el rellotge. Sense mòbil, "+
        "la Mica farà servir el Wi-Fi. El servidor conserva la sessió. La veu s’autoritza a part.";
      dialog("És el teu servidor?",message,"Envia al rellotge",()->{
        if(!canOfferNode())return;
        if(!prior.isEmpty()&&!link.node.sameRecovery(prior,setup.url)){
          status("La connexió ha canviat. Torna a comprovar el node.");return;
        }
        cancelSpeech();link.node.pair(setup);showNodeProgress(setup.url);
      });
    }catch(IllegalArgumentException ex){nodeStatus(ex.getMessage(),false);status(ex.getMessage());}
  }
  void recoverChat(){
    String prior=link.node.recoveryId();
    if(!prior.isEmpty())pasteNode(prior);
    else status("Revisa l’estat del node abans de recuperar el xat.");
  }
  private void pasteNode(){pasteNode("");}
  private void pasteNode(String prior){
    if(!canOfferNode())return;
    LinearLayout p=group(LinearLayout.VERTICAL);p.setPadding(dp(22),0,dp(22),0);
    boolean repair=!prior.isEmpty();
    if(repair){
      // Only a previously validated endpoint. Never copy a gateway error
      // string into a shell command or put the returned code on the clipboard.
      String endpoint=SetupCode.endpoint(link.node.display());
      TextView cmd=label(p,"openclaw qr --limited --url "+endpoint+" --setup-code-only",15,MINT);
      cmd.setTypeface(Typeface.MONOSPACE);cmd.setTextIsSelectable(true);
    }
    EditText e=input(p,"Codi temporal","",1);
    e.setSaveEnabled(false);e.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    e.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_PASSWORD|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    e.setImeOptions(android.view.inputmethod.EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING);
    e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(8192)});
    ScrollView form=new ScrollView(this);form.addView(p);
    AlertDialog d=new AlertDialog.Builder(this).setTitle(repair?"Recupera el xat":"Enganxa el codi d’OpenClaw")
      .setMessage(repair?"Executa aquesta ordre al teu VPS i enganxa aquí només el codi temporal nou. "+
        "Confirma el domini al rellotge. Conservaràs la mateixa Mica i les teves dades.":
        "Al VPS, afegeix --setup-code-only a l’ordre del QR. El codi caduca. No enganxis la clau del servidor.")
      .setView(form).setNegativeButton("Cancel·la",null)
      .setPositiveButton("Revisa el servidor",(dialog,w)->offerNode(e.getText().toString(),prior)).create();
    d.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    d.setOnDismissListener(ignored->e.setText(""));
    d.show();
  }
  private void nodeOptions(LinearLayout p){
    ClawNode node=link.node;
    label(p,"Un sol node al teu VPS",20,INK);
    if(node.paired()){
      String id=prefs.getString(ClawNode.ID,"");
      label(p,node.display()+"  ·  "+id.substring(0,Math.min(id.length(),8)),14,MUTED);
    }
    nodeLabel=label(p,!link.connected?ClawNode.OFFLINE:link.watchLocked?"Desbloqueja la Mica.":
      node.paired()||node.confirming()?node.status:"Vincula el rellotge amb el codi temporal del servidor.",15,MINT);
    nodeLabel.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    stopSetup=button(p,"Cancel·la la vinculació",PEACH,node::cancelPair);
    stopSetup.setVisibility(node.confirming()?View.VISIBLE:View.GONE);
    recoverNode=button(p,"Recupera el xat",MINT,this::recoverChat);
    useNode=button(p,node.active()?"Torna a connectar el node":"Activa el node desat",MINT,()->{
      String origin=node.recoverable().isEmpty()?node.display():node.recoverable();
      String id=node.recoverable().isEmpty()?prefs.getString(ClawNode.ID,""):node.observedId();
      dialog("Utilitza aquest node?",origin+"\n\nEl xat es connectarà a aquest servidor amb la identitat de la Mica.",
        "Activa",()->node.activate(origin,id));
    });
    showNodeActions();
    if(node.active()){
      button(p,"Obre el xat",INK,()->show(1));
      button(p,"Prepara la veu del rellotge",MINT,this::openVoiceSetup);
    }
    if(!link.connected)button(p,"Connecta per Bluetooth",MINT,()->show(0));
    label(p,"1  ·  Genera el QR al VPS",17,INK);
    TextView command=label(p,"openclaw qr --limited --url wss://el-teu-domini",14,MINT);
    command.setTextIsSelectable(true);command.setTypeface(Typeface.MONOSPACE);
    label(p,"Substitueix el domini pel del teu servidor. Fes servir una adreça segura amb certificat vàlid.",14,MUTED);
    label(p,"2  ·  Amb la Mica desbloquejada",17,INK);
    button(p,"Escaneja el QR",node.paired()?INK:MINT,()->{
      if(!canOfferNode())return;
      startActivityForResult(new Intent(this,ScanNode.class),SCAN_NODE);
    });
    button(p,"Enganxa el codi",INK,this::pasteNode);
    label(p,"3  ·  Confirma el servidor al rellotge",17,INK);
    label(p,"Toca Envia al rellotge. Quan Pocket indiqui que la Mica ho ha rebut, comprova el domini i toca Vincula al rellotge. "+
      "Si no veus la petició, obre Ajustos → Node OpenClaw a la Mica, sota Wi-Fi.",14,MUTED);
    label(p,"4  ·  Comprova l’accés al xat",17,INK);
    label(p,"Si el VPS demana permís, revisa la petició de la Mica amb openclaw devices list i aprova-la. "+
      "Quan vegis Xat disponible, prova un missatge i prepara la veu.",14,MUTED);
    label(p,"Quan vagis sense mòbil, la Mica necessita una xarxa Wi-Fi desada. Pots canviar la prioritat a Ajustos → Connexions del rellotge.",14,MUTED);
    button(p,"Actualització i formatatge",INK,this::openUpdates);
    if(node.paired())button(p,"Retira el node de Pocket",RED,()->
      dialog("Retira l’accés d’aquest mòbil?","Per eliminar-lo també del rellotge, obre Ajustos → Node OpenClaw → Desvincula. Revoca l’accés al VPS si ja no el faràs servir.","Retira",node::forgetLocal));
  }

  private void assistant(LinearLayout ai){
    int index=prefs.getInt("provider",0);
    boolean editingProfile=extraProvider>0 && index==ClawNode.INDEX;
    Spinner provider=select(ai,Brain.providers,selectNode?ClawNode.INDEX:editingProfile?extraProvider:index);
    extraProvider=0;selectNode=false;
    Button shortcut=button(ai,"Configura OpenClaw com a node",INK,()->provider.setSelection(ClawNode.INDEX));
    LinearLayout nativePanel=put(ai,group(LinearLayout.VERTICAL),4);
    nodeOptions(nativePanel);
    LinearLayout bridge=put(ai,group(LinearLayout.VERTICAL),4);
    button(bridge,"Vincula el pont",MINT,()->{
      Intent open=new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE);
      try{startActivityForResult(open,12);}catch(ActivityNotFoundException e){status("Obre la invitació amb un gestor de fitxers.");}
    });
    if(brain.alternative()==PocketRelay.INDEX){
      try{
        PocketRelay relay=new PocketRelay(prefs.getString("relay",""),false);
        label(bridge,relay.label()+"\nPetjada · "+relay.code,15,MINT);
        label(bridge,"Revoca l’accés des de Mica Pont. Per eliminar la clau d’aquest mòbil, tria Sense enviament i desa.",14,MUTED);
      }catch(Exception ex){label(bridge,"Torna a vincular el pont.",14,RED);}
    }else label(bridge,"Per a Mica Pont, crea una invitació al teu ordinador i importa mica-pocket.json. Per a un VPS amb OpenClaw, tria Node de la Mica.",14,MUTED);
    EditText endpoint=input(ai,"https://…/v1/chat/completions",prefs.getString("url",""),1);
    endpoint.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_URI);
    EditText model=input(ai,"Identificador del model",prefs.getString("model",""),1);
    EditText api=input(ai,prefs.contains("key")?"Clau desada · deixa en blanc per conservar-la":"Clau d’accés (si cal)","",1);
    api.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_PASSWORD);
    TextView explain=label(ai,"",14,MUTED);
    Button alongside=button(ai,"Desa com a perfil de Pocket",MINT,()->{
      try{
        if(!canChangeChannel()){status("Acaba el torn i torna-hi.");return;}
        int which=provider.getSelectedItemPosition();
        brain.save(which,endpoint.getText().toString(),model.getText().toString(),api.getText().toString().trim(),true);
        api.setText("");
        openVoiceSetup();status("Confirma el tercer perfil a Agents i mascotes.");
        if(link.node.offersProfiles())AgentPicker.offerExtra(this);
      }catch(IllegalArgumentException ex){status(ex.getMessage());}
       catch(Exception ex){status("No s’ha pogut desar la clau al dispositiu.");}
    });
    Runnable replace=()->{
      try{
        if(!canChangeChannel()||index!=prefs.getInt("provider",0)||!ai.isAttachedToWindow()){
          status("Revisa el perfil actiu abans de canviar l’assistent.");return;
        }
        int which=provider.getSelectedItemPosition();
        if(which==ClawNode.INDEX)return;
        if(which==PocketRelay.INDEX){
          if(index==which){status("Pont ja vinculat.");return;}
          if(brain.alternative()!=which){status("Importa una invitació amb Vincula el pont.");return;}
          cancelSpeech();link.node.pause();
          prefs.edit().putInt("provider",which).putBoolean("remember",false).remove(VOICE_PEER).apply();
          resetConversations();show(3);status("Mica Pont activat.");return;
        }
        String url=Brain.endpoint(which,endpoint.getText().toString());
        String id=model.getText().toString().trim();
        boolean changed=!url.equals(prefs.getString("url",""))||which!=index||!id.equals(prefs.getString("model",""))||
          !api.getText().toString().trim().isEmpty();
        cancelSpeech();brain.save(which,url,id,api.getText().toString().trim());
        if(changed){resetConversations();prefs.edit().putBoolean("remember",false).remove(VOICE_PEER).apply();}
        api.setText("");status("Configuració desada");show(3);
      }catch(IllegalArgumentException ex){status(ex.getMessage());}
       catch(Exception ex){status("Error en desar la clau al dispositiu.");}
    };
    Button save=button(ai,"Desa l’assistent",MINT,()->{
      if(!canChangeChannel()){status("Acaba primer la pregunta.");return;}
      int which=provider.getSelectedItemPosition();
      if(link.node.active())dialog("Vols pausar el node OpenClaw?",
        "Se substituirà l’assistent actiu i caldrà tornar a autoritzar la veu."+
        (which>0&&which<PocketRelay.INDEX?" Per mantenir els dos assistents, cancel·la i tria «Desa com a perfil de Pocket».":""),
        "Pausa el node",replace);
      else replace.run();
    });
    provider.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
      public void onNothingSelected(AdapterView<?> v){}
      public void onItemSelected(AdapterView<?> parent,View v,int which,long id){
        boolean same=which==brain.alternative(),node=which==ClawNode.INDEX;
        boolean additional=index==ClawNode.INDEX&&which>0&&which<PocketRelay.INDEX;
        alongside.setVisibility(additional?View.VISIBLE:View.GONE);
        save.setText(additional?"Substitueix OpenClaw":"Desa l’assistent");
        nativePanel.setVisibility(node?View.VISIBLE:View.GONE);
        bridge.setVisibility(which==PocketRelay.INDEX?View.VISIBLE:View.GONE);
        shortcut.setVisibility(node||additional?View.GONE:View.VISIBLE);
        explain.setVisibility(node?View.GONE:View.VISIBLE);
        save.setVisibility(node||editingProfile&&additional||which==PocketRelay.INDEX&&!same?View.GONE:View.VISIBLE);
        save.setBackground(shape(additional?0xff27383a:MINT,16));
        save.setTextColor(additional?INK:PAPER);
        endpoint.setEnabled(which==1||which==5);
        endpoint.setText(same?prefs.getString("url",""):Brain.urls[which]);
        model.setText(same?prefs.getString("model",""):which==1?"openclaw:main":"");
        api.setText("");
        api.setHint(same&&prefs.contains("key")?"Clau desada · deixa en blanc per conservar-la":"Clau d’accés (si cal)");
        for(View field:new View[]{endpoint,model,api})field.setVisibility(which==0||which==PocketRelay.INDEX||node?View.GONE:View.VISIBLE);
        explain.setText(which==0?"Desa aquesta opció per esborrar la clau i desactivar les consultes.":
          which==PocketRelay.INDEX?(same?"Mica Pont ja està vinculat.":"Prem Vincula el pont i tria el fitxer d’invitació.") :
          which==1?"Activa Chat Completions a OpenClaw. Utilitza una passarel·la HTTPS amb permisos limitats. Evita la clau d’administració.":
          additional?"El perfil només rebrà les preguntes quan el triïs al rellotge o a Pocket. La clau es queda al mòbil.":
          "En desar, les consultes s’enviaran a aquest servei. Si canvies de destí caldrà reintroduir la clau.");
        if(node&&link.connected&&!link.watchLocked&&!link.node.confirming())link.node.probe();
      }
    });
  }
  private void settings(){
    String version="Mica Pocket";
    try {
      version+="  ·  "+getPackageManager().getPackageInfo(getPackageName(),0).versionName;
    }catch(PackageManager.NameNotFoundException ignored){}
    title("Ajustos del mòbil",version);
    button(body,"Assistent i veu",INK,this::openVoiceSetup);
    button(body,"Còpies i restauració",INK,()->openBackups(false));
    button(body,"Actualització i formatatge",INK,this::openUpdates);
    button(body,"Notificacions del mòbil",INK,this::openAlerts);
    button(body,DebugLog.enabled?"Diagnòstic i registres · Actiu":"Diagnòstic i registres",DebugLog.enabled?MINT:INK,()->openDiagnostics(true));
    LinearLayout picker=row(body);
    String[] choices={"Assistent","Veu"};
    for(int k=0;k<choices.length;k++){
      final int j=k;button(picker,choices[j],j==optionPage?MINT:INK,()->openAssistantOptions(j,false));
    }
    LinearLayout ai=card();
    tag(ai,"ASSISTENT",MINT);
    int index=prefs.getInt("provider",0);
    assistant(ai);
    if(!brain.realtime()){
      lists(ai,"Memòria de l’assistent","memory");
      toggle(ai,"Inclou la memòria en cada consulta","remember",false);
    }
    LinearLayout audio=card();
    tag(audio,"VEU",VIOLET);
    voiceState=label(audio,voiceSetup.summary(),15,INK);
    if(brain.realtime()){
      label(audio,"OpenClaw Realtime processa la veu de cada pregunta. Al canell, deixa anar la mascota per enviar fins a 15 segons. La veu de resposta és la del proveïdor. Les notes llargues no s’hi envien.",15,MUTED);
    }else if(index==ClawNode.INDEX&&link.node.profiles.external()){
      label(audio,link.node.profiles.name()+" necessita Mica Pocket. Per canviar el mode de veu d’OpenClaw, tria primer un dels seus agents.",15,INK);
      button(audio,"Agents i perfils",MINT,this::openVoiceSetup);
    }else if(index==ClawNode.INDEX){
      button(audio,"Tria el mode de veu d’OpenClaw",MINT,voiceSetup::choose);
      label(audio,"Nota de veu envia l’àudio al xat i sempre retorna text. Per sentir la resposta, tria Realtime o un mode de dictat.",14,MUTED);
    }else if(index==PocketRelay.INDEX){
      String speechKey="relaySpeech";
      CheckBox relay=toggle(audio,"Envia la veu del canell a Whisper del meu pont",speechKey,false);
      label(audio,"En activar-ho, cada pregunta del canell envia fins a 15 segons d’àudio al teu ordinador. Pocket interpreta el text abans de consultar el model. Les notes llargues no s’hi envien.",14,MUTED);
      relay.setOnCheckedChangeListener((v,on)->{
        cancelSpeech();prefs.edit().putBoolean(speechKey,on).apply();
        if(!on&&link.authorized(VOICE_PEER)&&checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){
          prefs.edit().remove(VOICE_PEER).apply();updateSharing();
        }
        refreshVoiceState();
      });
    }
    if(!brain.realtime())label(audio,"Per al dictat local, instal·la el reconeixement de veu i revisa el permís de micròfon. Per sentir les respostes amb Pocket, instal·la una veu d’Android.",14,MUTED);
    LanguagePicker.button(this,audio,false);
    label(audio,"El dictat del canell es processa amb l’assistent triat. Autoritza només el rellotge connectat.",14,MUTED);
    shareVoice=button(audio,"Activa la veu",INK,()->shareWithWatch(true));
    toggle(audio,"Resposta parlada i escrita","read",true);
    label(audio,"Desactiva-ho per rebre només text. Si al rellotge tries Text, la resposta sempre serà silenciosa.",14,MUTED);
    updateSharing();
    ai.setVisibility(optionPage==0?View.VISIBLE:View.GONE);
    audio.setVisibility(optionPage==1?View.VISIBLE:View.GONE);
    if(jumpOptions)scroll.post(()->{if(picker.isAttachedToWindow())scroll.scrollTo(0,picker.getTop());});
  }
  void receivedBackup(){
    status("Còpia automàtica verificada a Notes");
    if(tab==2&&details.isEmpty()&&workshop==null&&!showedCapture&&!(getCurrentFocus() instanceof EditText))show(2);
  }
  void remoteNote(String payload){
    if(payload.equals(".")){
      if(tab==2)show(2);
      status("Notes a la Mica · "+remote.size());return;
    }
    String[] row=payload.split(",");
    if(remote.size()<99&&row.length==4&&row[0].matches("[0-9]{1,10}")&&row[1].matches("[0-9]{1,10}")&&
       row[2].matches("[0-4]")&&row[3].matches("[0-9]{1,10}"))remote.add(row);
  }
  private static boolean validMarks(String data){
    for(String n:data.split("\n",-1))if(!n.isEmpty()&&!n.matches("[0-9]{1,8}"))return false;
    return !data.trim().isEmpty()&&!data.contains("\n\n")&&!data.startsWith("\n");
  }
  File importNote(File pending,String extension,String markers)throws IOException{
    File audio=new File(notes,System.currentTimeMillis()+"."+extension);
    if(audio.exists()||!pending.renameTo(audio))throw new IOException();
    if(!markers.isEmpty()&&validMarks(markers))Files.write(side(audio,".marks").toPath(),markers.getBytes(UTF_8));
    status("Nota desada al mòbil");
    if(tab==2){details=audio.getName();show(2);}
    return audio;
  }
  private File side(File audio,String suffix){return new File(notes,audio.getName()+suffix);}
  private String textOf(File file){
    try{
      if(file.length()>1600000)return "";
      return new String(Files.readAllBytes(file.toPath()),UTF_8);
    }catch(IOException e){return "";}
  }
  private TextView counter;
  private boolean showedCapture,foregroundOnly;
  private long startingUntil;
  private final Runnable monitor=new Runnable(){
    public void run(){
      if(isDestroyed())return;
      boolean active=Capture.active;
      if(active)startingUntil=0;
      if(!active && Capture.receipt!=null){
        String receipt=Capture.receipt;Capture.receipt=null;startingUntil=0;
        status(receipt);
      }
      boolean recording=active || SystemClock.elapsedRealtime()<startingUntil;
      if(recording!=showedCapture){
        showedCapture=recording;
        if(tab==2&&details.isEmpty())show(2);
      }
      if(recording && counter!=null){
        long seconds=Capture.duration/1000;
        counter.setText(active?String.format(Locale.ROOT,"●  %02d:%02d   ·   %d marques",seconds/60,seconds%60,Capture.marks):"Obrint el micròfon…");
      }
      if(recording)timer.postDelayed(this,300);
    }
  };
  private void checkCapture(){
    timer.removeCallbacks(monitor);timer.post(monitor);
  }
  boolean started;
  @Override public void onStart(){
    super.onStart();
    started=true;
    voiceSetup.checkEngine();refreshVoiceState();
    cableState();refreshPet();
    DebugLog.record(Step.FOREGROUND);
    diagnosticPanel.resume();
    WristService.resume(link);link.resumeLast();
    schedule.resume();
    if(wake.paired())WakeAlarms.schedule(this);
    Alerts.checkAccess(link);alertStatus();
    if(!Capture.active && startingUntil==0){
      File[] incomplete=notes.listFiles((d,n)->n.matches("[0-9]+\\.take"));
      if(incomplete!=null)for(File f:incomplete)try{
        if(Take.recover(f)!=null)status("Nota interrompuda recuperada.");
      }catch(IOException e){status("No s’ha pogut recuperar una nota. Comprova l’espai.");}
    }
    checkCapture();
  }
  @Override public void onResume(){
    super.onResume();
    refreshVoiceState();
  }
  @Override public void onStop(){
    started=false;
    if(WristService.keeping(link))refreshVoiceState();
    if(player!=null)player.pause();
    diagnosticPanel.pause();
    DebugLog.record(Step.BACKGROUND);DebugLog.flush();
    if(talkingHere!=null){cancelSpeech();if(tab==1)show(1);}
    timer.removeCallbacks(monitor);
    if(foregroundOnly&&!isChangingConfigurations())Capture.finish();
    super.onStop();
  }
  private void record(){
    if(Capture.active||startingUntil>SystemClock.elapsedRealtime())return;
    if(checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){
      status("Cal permís de micròfon.");return;
    }
    stopPlayer();cancelSpeech();
    foregroundOnly=!getSystemService(NotificationManager.class).areNotificationsEnabled();
    try{
      startingUntil=SystemClock.elapsedRealtime()+5000;
      startForegroundService(new Intent(this,Capture.class).setAction("Record"));
      status(foregroundOnly?"En sortir de l’app es desarà la nota.":"Pots bloquejar la pantalla mentre graves.");
      checkCapture();
    }catch(Exception e){startingUntil=0;status("No s’ha pogut començar la gravació.");}
  }
  private void recorder(){
    LinearLayout pane=card();
    tag(pane,"AL MÒBIL",PEACH);
    if(showedCapture){
      counter=label(pane,"Gravant…",20,RED);
      label(pane,foregroundOnly?"La gravació s’atura si surts de l’app.":"Pots aturar-la des de la notificació, també amb la pantalla bloquejada.",15,MUTED);
      LinearLayout controls=row(pane);
      button(controls,"Marca",INK,Capture::mark);
      button(controls,"Desa i atura",RED,Capture::finish);
    }else{
      counter=null;
      label(pane,"Per continuar gravant amb la pantalla bloquejada, permet les notificacions. L’àudio es queda al mòbil.",15,MUTED);
      button(pane,"Grava una nota",MINT,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
        if(checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)==PackageManager.PERMISSION_GRANTED)record();
        else requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},9);
      }));
    }
  }
  private void library(){
    if(!details.isEmpty()){
      File selected=new File(notes,details);
      if(selected.isFile()){reader(selected);return;}
      details="";
    }
    title("Notes de veu","Una biblioteca privada al mòbil");
    recorder();
    if(showedCapture)return;
    LinearLayout sync=card();
    tag(sync,"CÒPIES AUTOMÀTIQUES",MINT);
    label(sync,"Desa les gravacions a Pocket, a WebDAV o a tots dos. Per rebre-les amb la pantalla apagada, mantén l’enllaç en segon pla.",15,MUTED);
    button(sync,"Còpies d’àudio",MINT,()->openWorkshop("backup"));
    if(link.connected)backupKeep=button(sync,WristService.keeping(link)?"Atura el segon pla":"Mantén l’enllaç en segon pla",INK,this::background);
    tag(sync,"IMPORTACIÓ MANUAL",MINT);
    label(sync,"Al rellotge, obre "+(link.wifi()?"Pocket · Wi-Fi":"Bluetooth")+" i toca Comparteix les notes. L’accés es tanca al cap de deu minuts. Per a fitxers llargs utilitza el panell web.",15,MUTED);
    button(sync,"Cerca notes al canell",MINT,()->{remote.clear();link.send("L");});
    for(String[] r:remote){
      String name=categories[Integer.parseInt(r[2])]+" · "+Long.parseLong(r[1])/24000+" s · #"+r[0];
      button(sync,"Importa "+name,INK,()->link.send("G"+r[0]));
    }
    button(sync,"Obre un Ogg o WAV del panell",INK,()->{
      Intent open=new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("audio/*").addCategory(Intent.CATEGORY_OPENABLE);
      try{startActivityForResult(open,10);}catch(ActivityNotFoundException e){status("Gestor de fitxers no disponible.");}
    });
    File[] audio=notes.listFiles((dir,n)->n.matches("[0-9]+\\.(ogg|wav)"));
    tag(body,"BIBLIOTECA",VIOLET);
    if(audio==null||audio.length==0){label(body,"Encara no hi ha notes.",16,MUTED);return;}
    Arrays.sort(audio,Collections.reverseOrder());
    ArrayList<File> transcribed=new ArrayList<>();
    for(File f:audio)if(side(f,".txt").length()>0)transcribed.add(f);
    if(transcribed.size()>1)button(body,"Pregunta a diverses notes",VIOLET,()->selectNotes(transcribed));
    EditText filter=input(body,"Cerca títols, etiquetes i text","",1);
    LinearLayout matches=put(body,group(LinearLayout.VERTICAL),1);
    filter.addTextChangedListener(new TextWatcher(){
      public void beforeTextChanged(CharSequence s,int start,int before,int count){}
      public void afterTextChanged(Editable s){}
      public void onTextChanged(CharSequence s,int start,int before,int count){
        String term=Review.normalized(s.toString().trim());
        final int request=++searchId;
        if(term.isEmpty()){
          for(int i=0;i<matches.getChildCount();i++)matches.getChildAt(i).setVisibility(View.VISIBLE);
          return;
        }
        searchWorker.submit(()->{
          boolean[] found=new boolean[audio.length];
          for(int j=0;j<audio.length;j++){
            if(request!=searchId||Thread.currentThread().isInterrupted())return;
            File f=audio[j];
            found[j]=Review.normalized(textOf(side(f,".name"))+" "+textOf(side(f,".tags"))+" "+date(f)).contains(term)
              ||Review.normalized(textOf(side(f,".txt"))).contains(term)
              ||Review.normalized(textOf(side(f,".summary"))).contains(term);
          }
          runOnUiThread(()->{
            if(request!=searchId||isDestroyed())return;
            for(int j=0;j<found.length;j++)matches.getChildAt(j).setVisibility(found[j]?View.VISIBLE:View.GONE);
          });
        });
      }
    });
    for(File f:audio){
      String name=textOf(side(f,".name"));
      String source=side(f,".origin").isFile()?"Mica · ":"";
      button(matches,source+(name.isEmpty()?date(f)+"   ·   "+f.length()/1024+" kB":name),INK,()->{details=f.getName();show(2);});
    }
  }
  private String date(File file){
    return DateFormat.getDateTimeInstance(DateFormat.MEDIUM,DateFormat.SHORT,Locale.forLanguageTag("ca")).format(new Date(file.lastModified()));
  }
  private void stopPlayer(){if(player!=null)player.stop();}
  private void reader(File file){
    button(body,"‹  Totes les notes",INK,()->{stopPlayer();details="";show(2);});
    LinearLayout paper=card();
    tag(paper,(side(file,".origin").isFile()?"MICA":"NOTA")+"   ·   "+date(file),MINT);
    EditText title=input(paper,"Títol de la nota",textOf(side(file,".name")),1);
    EditText tags=input(paper,"Etiquetes",textOf(side(file,".tags")),1);
    tags.setFilters(new InputFilter[]{new InputFilter.LengthFilter(240)});
    title.setFilters(new InputFilter[]{new InputFilter.LengthFilter(80)});
    player=new NotePlayer(this,file,paper);
    NotePlayer note=player;
    String marks=textOf(side(file,".marks"));
    if(!marks.isEmpty()){
      tag(paper,"MARCADORS",PEACH);
      String[] times=marks.trim().split("\n");
      button(paper,"Salta a una marca · "+times.length,INK,()->{
        String[] timestrings=new String[times.length];
        for(int i=0;i<times.length;i++){
          long s=Long.parseLong(times[i])/1000;
          timestrings[i]=String.format(Locale.ROOT,"%02d:%02d",s/60,s%60);
        }
        new AlertDialog.Builder(this).setItems(timestrings,(d,i)->{if(player==note)note.play(Integer.parseInt(times[i]));}).show();
      });
    }
    File transcript=side(file,".txt");
    EditText text=input(paper,"Transcripció editable",textOf(transcript),4);
    text.setMaxLines(15);text.setFilters(new InputFilter[]{new InputFilter.LengthFilter(400000)});
    LanguagePicker.button(this,paper,true);
    java.util.function.Consumer<String> saveWords=words->{
      if(!file.exists()||!text.isAttachedToWindow())return;
      try{
        if(text.length()==0&&transcript.length()==0){
          Files.write(transcript.toPath(),words.getBytes(UTF_8));text.setText(words);status("Transcripció desada.");
        }else dialog("Substitueix el text?","La transcripció desada es conserva fins que premis Desa.","Substitueix",()->text.setText(words));
      }catch(IOException e){status("No s’ha pogut desar la transcripció.");}
    };
    button(paper,"Transcriu amb Android",INK,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
      stopPlayer();cancelSpeech();
      SpeechLanguages langs=SpeechLanguages.read(prefs);
      status("Transcrivint en local · "+langs.label());
      speech.transcribe(file,langs,saveWords);
    }));
    button(paper,"Transcriu amb Whisper",SKY,()->{
      boolean download=!WhisperNotes.installed(this);
      Runnable start=()->{
        if(!file.exists()||!text.isAttachedToWindow())return;
        stopPlayer();cancelSpeech();
        speech.whisper(file,SpeechLanguages.read(prefs),download,saveWords);
      };
      if(download)dialog("Descarrega Whisper al mòbil",
        "Pots transcriure en català encara que Android no el tingui instal·lat. Amb dos idiomes, Whisper tria entre els dos a cada tram.\n\n"+
        "La primera vegada cal baixar el model Small Q5 de Hugging Face (190 MB). Et recomanem Wi-Fi. L’àudio es queda al mòbil. "+
        "Pots treure el model des de Transcripció.","Baixa i transcriu",start);
      else start.run();
    });
    label(paper,"Si Android confon l’idioma, prova Whisper. Funciona al mòbil i només cal baixar el model una vegada.",14,MUTED);
    CheckBox lookup=put(paper,new CheckBox(this),3);
    lookup.setText("Inclou la nota en les cerques per veu");lookup.setTextSize(15);lookup.setTextColor(INK);
    lookup.setMinHeight(dp(48));lookup.setChecked(allowed(file));
    lookup.setOnCheckedChangeListener((b,on)->{
      if(!on){cancelSpeech();if(!allow(file,false))status("Revisa el permís de cerca.");}
    });
    label(paper,"Prova «Busca a les meves notes la factura». La Mica llegirà el títol i un fragment sense passar per la IA.",14,MUTED);
    button(paper,"Desa els canvis",MINT,()->{
      try{
        if(!file.isFile())throw new IOException();
        if(lookup.isChecked()&&text.getText().toString().trim().isEmpty()){
          status("Transcriu la nota abans d’activar la cerca per veu.");return;
        }
        cancelSpeech();
        if(!allow(file,false))throw new IOException();
        Files.write(side(file,".name").toPath(),title.getText().toString().trim().getBytes(UTF_8));
        Files.write(side(file,".tags").toPath(),tags.getText().toString().trim().getBytes(UTF_8));
        String current=text.getText().toString();
        if(!current.equals(textOf(transcript)))side(file,".summary").delete();
        Files.write(transcript.toPath(),current.getBytes(UTF_8));
        if(lookup.isChecked()&&!allow(file,true))throw new IOException();
        status("Canvis desats.");
      }catch(IOException e){status("No s’han pogut desar els canvis.");}
    });
    LinearLayout assistant=card();
    tag(assistant,"PREGUNTA A LA NOTA",VIOLET);
    String summary=textOf(side(file,".summary"));
    if(!summary.isEmpty())label(assistant,summary,16,INK).setTextIsSelectable(true);
    label(assistant,"Amb la teva confirmació s’enviarà el text d’aquesta nota a l’assistent configurat.",14,MUTED);
    EditText question=input(assistant,"Pregunta sobre el contingut","",2);
    button(assistant,"Pregunta",INK,()->analyze(new File[]{file},new String[]{text.getText().toString()},question.getText().toString(),false));
    button(assistant,"Resumeix i classifica",INK,()->{
      if(!text.getText().toString().equals(textOf(transcript))){status("Desa els canvis abans de resumir.");return;}
      analyze(new File[]{file},new String[]{text.getText().toString()},"Fes un resum, proposa una categoria i enumera els acords i les tasques, si n’hi ha.",true);
    });
    LinearLayout files=card();
    button(files,"Exporta l’àudio",INK,()->exportFile(file));
    button(files,"Exporta el text desat",INK,()->exportFile(transcript));
    button(files,"Esborra del mòbil",RED,()->dialog("Esborra la còpia local?","S’esborraran l’àudio, els marcadors i el text només del mòbil.","Esborra",()->{
      stopPlayer();cancelSpeech();
      if(!file.delete()){status("No s’ha pogut esborrar.");return;}
      allow(file,false);
      for(String suffix:new String[]{".marks",".txt",".name",".summary",".tags",".origin"})side(file,suffix).delete();
      details="";show(2);
    }));
  }
  private void selectNotes(ArrayList<File> available) {
    String[] labels=new String[available.size()];
    boolean[] picked=new boolean[labels.length];
    for(int i=0;i<available.size();i++){
      File f=available.get(i);String title=textOf(side(f,".name"));
      labels[i]=(title.isEmpty()?date(f):title)+" ["+f.getName()+"]";
    }
    new AlertDialog.Builder(this).setTitle("Tria fins a quatre notes")
      .setMultiChoiceItems(labels,picked,(d,index,checked)->picked[index]=checked)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Següent",(d,w)->{
        ArrayList<File> chosen=new ArrayList<>();
        for(int i=0;i<available.size();i++)if(picked[i])chosen.add(available.get(i));
        if(chosen.size()<1||chosen.size()>4){status("Selecciona entre una i quatre notes.");return;}
        LinearLayout form=group(LinearLayout.VERTICAL);form.setPadding(dp(20),dp(8),dp(20),dp(10));
        EditText query=input(form,"Què vols comparar?","",3);
        new AlertDialog.Builder(this).setTitle("Compara les notes").setView(form)
          .setNegativeButton("Cancel·la",null).setPositiveButton("Revisa",(item,which)->{
            File[] files=chosen.toArray(new File[0]);
            String[] transcripts=new String[files.length];
            for(int i=0;i<files.length;i++)transcripts[i]=textOf(side(files[i],".txt"));
            analyze(files,transcripts,query.getText().toString(),false);
          }).show();
      }).show();
  }
  private void analyze(File[] files,String[] words,String question,boolean summary){
    int index=prefs.getInt("provider",0);
    if(index==0){status("Tria l’assistent a Ajustos.");return;}
    if(Capture.active){status("Atura primer la gravació.");return;}
    cancelSpeech();stopPlayer();
    final int ticket=revision;
    status("Preparant les fonts al mòbil…");
    current=worker.submit(()->{
      try{
        Review review=new Review(files,words,question,summary);
        String scope=review.partial?"Fragments seleccionats al mòbil":"Text complet";
        String message=scope+" · "+review.size+" caràcters a "+Brain.providers[index]+". "+
          (review.calls>1?"Es faran "+review.calls+" consultes, que poden tenir cost. ":"")+
          "L’àudio, l’historial i la memòria queden fora de la consulta.";
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed()||isFinishing())return;
          dialog(summary?"Resumeix aquesta nota?":"Consulta les notes triades?",message,"Envia",()->{
            if(ticket==revision && prefs.getInt("provider",0)==index)review(review);
          });
        });
      }catch(IllegalArgumentException ex){
        runOnUiThread(()->{if(ticket==revision)status("Cal una transcripció i una pregunta de menys de 900 caràcters.");});
      }
    });
  }
  private void review(Review request){
    cancelSpeech();stopPlayer();
    final int ticket=revision;
    sending=true;
    String lang=language();
    Brain.Destination target=brain.target();
    show(1);
    current=worker.submit(()->{
      try{
        String answer=request.run((q,progress)->{
          runOnUiThread(()->{if(ticket==revision)status("Analitzant · "+progress+" de "+request.calls);});
          return brain.ask(target,q,"",new JSONArray(),lang,false);
        });
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;
          String[] pair=new String[request.files.length+3];
          pair[0]=request.question;pair[1]=(request.partial?"Resposta sobre fragments seleccionats\n\n":"")+answer;pair[2]="notes";
          for(int i=0;i<request.files.length;i++)pair[i+3]=request.files[i].getName();
          conversation.append(pair);
          status("Resposta rebuda.");
          if(request.summary){
            File f=request.files[0];
            if(f.exists()&&request.transcripts[0].equals(textOf(side(f,".txt"))))try{
              Files.write(side(f,".summary").toPath(),answer.getBytes(UTF_8));
              status("Resum desat a la nota.");
            }catch(IOException e){status("No s’ha pogut desar el resum.");}
          }
          if(tab==1)show(1);
        });
      }catch(Exception e){
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;status("Consulta interrompuda. Revisa la connexió i el model.");if(tab==1)show(1);
        });
      }
    });
  }
  private void exportFile(File file){
    if(!file.exists()){status("Desa la nota abans d’exportar-la.");return;}
    export=file;
    String mime=file.getName().endsWith(".txt")?"text/plain":file.getName().endsWith(".ogg")?"audio/ogg":"audio/wav";
    try{startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType(mime).addCategory(Intent.CATEGORY_OPENABLE)
        .putExtra(Intent.EXTRA_TITLE,"Mica-"+file.getName()),11);}
    catch(ActivityNotFoundException e){status("No hi ha cap gestor de fitxers.");}
  }
  @Override protected void onActivityResult(int requestCode,int resultCode,Intent data){
    super.onActivityResult(requestCode,resultCode,data);
    if(requestCode==DiagnosticPanel.SAVE){diagnosticPanel.saved(resultCode,data);return;}
    if(requestCode==SCAN_NODE){
      if(resultCode==RESULT_OK&&data!=null&&data.hasExtra("setup"))offerNode(data.getStringExtra("setup"));
      return;
    }
    if(requestCode==19){
      if(resultCode==RESULT_OK)link.start();
      else {keepAfterPair=false;status("Activa el Bluetooth quan vulguis connectar la Mica.");}
      return;
    }
    if(requestCode==17){
      if(resultCode==RESULT_OK&&data!=null){
        Uri picked=data.getParcelableExtra(RingtoneManager.EXTRA_RINGTONE_PICKED_URI,Uri.class);
        if(picked!=null&&"content".equals(picked.getScheme()))prefs.edit().putString(WakeAlarms.PICK,picked.toString()).apply();
        else prefs.edit().remove(WakeAlarms.PICK).apply();
        wakeChanged();
      }
      return;
    }
    if(requestCode==Workshop.OPEN||requestCode==Workshop.SAVE){
      if(workshop!=null)workshop.result(requestCode,resultCode==RESULT_OK&&data!=null?data.getData():null);
      return;
    }
    if(requestCode==13){
      byte[] content=eventExport;eventExport=null;
      if(resultCode!=RESULT_OK||data==null||data.getData()==null)return;
      if(content==null){status("Torna a triar la cita per desar-la.");return;}
      Uri destination=data.getData();
      worker.submit(()->{
        try(OutputStream out=getContentResolver().openOutputStream(destination,"wt")){
          if(out==null)throw new IOException();
          out.write(content);
        }catch(IOException|RuntimeException e){runOnUiThread(()->status("No s’ha pogut desar la cita."));return;}
        runOnUiThread(()->status("Obre l’ICS amb el calendari per confirmar la cita."));
      });
      return;
    }
    if(resultCode!=RESULT_OK||data==null||data.getData()==null)return;
    Uri uri=data.getData();
    if(requestCode==12){
      worker.submit(()->{
        try{
          PocketRelay invitation=PocketRelay.read(getContentResolver().openInputStream(uri));
          runOnUiThread(()->invitePocket(invitation));
        }catch(Exception e){runOnUiThread(()->status(e instanceof PocketRelay.Failure?e.getMessage():"Tria una invitació mica-pocket.json vàlida."));}
      });
      return;
    }
    File selected=export;
    worker.submit(()->{
      File pending=null;
      try{
        if(requestCode==10){
          pending=File.createTempFile("audio-",".part",getCacheDir());
          try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(pending)){
            byte[] buf=new byte[16384];
            for(int n;(n=in.read(buf))!=-1;){
              if(pending.length()+n>400000000L)throw new IOException();
              out.write(buf,0,n);
            }
          }
          String ext;
          try(DataInputStream audio=new DataInputStream(new FileInputStream(pending))){
            int id=audio.readInt();
            if(id==0x4f676753)ext="ogg";else if(id==0x52494646)ext="wav";else throw new IOException();
          }
          File file=pending;
          runOnUiThread(()->{try{importNote(file,ext,"");}catch(IOException e){file.delete();status("Error en importar la nota.");}});
        }else if(requestCode==11&&selected!=null){
          try(OutputStream out=getContentResolver().openOutputStream(uri,"wt")){Files.copy(selected.toPath(),out);}
          runOnUiThread(()->status("Fitxer exportat."));
        }
      }catch(Exception e){
        if(pending!=null)pending.delete();
        runOnUiThread(()->status("Error de fitxer. Comprova l’espai i el format."));
      }
    });
  }
  @Override public void onDestroy(){
    if(alertsPage!=null)alertsPage.close();
    tearingDown=true;
    if(pairWindow!=null && pairWindow.isShowing()){
      if(pairStep==PairStep.Confirm)pairWindow.cancel();else pairWindow.dismiss();
    }
    if(WristService.keeping(link)){recoverInput();stashDraft();}
    unregisterReceiver(cableEvents);
    diagnosticPanel.destroy();
    if(workshop!=null)workshop.close();
    timer.removeCallbacks(monitor);searchWorker.shutdownNow();
    wake.destroy();
    if(wakeDialog!=null)wakeDialog.dismiss();
    if(nodeProgress!=null)nodeProgress.dismiss();
    dashboard.close();dashboard.closeDock();stopPlayer();schedule.destroy();calendar.destroy();cancelSpeech();
    link.detach(this);speech.destroy();timer.removeCallbacksAndMessages(null);worker.shutdownNow();
    super.onDestroy();
  }
}
