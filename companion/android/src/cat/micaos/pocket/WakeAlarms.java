package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.provider.Settings;
import java.lang.ref.WeakReference;
import java.security.SecureRandom;
import java.util.Locale;
import static cat.micaos.pocket.WakePlan.Event;

/** Main-thread scheduler. No polling service, microphone or phone data is
 * needed. There is exactly one outstanding AlarmClock PendingIntent. */
final class WakeAlarms {
  static final String PEER="wakePeer",CODE="wakeCode",PLAN="wakePlan",MODE="wakeMode",
    PICK="wakeRingtone",PENDING="wakePending",ERROR="wakeError";
  static final String[] modes={"So i vibració","Només so","Només vibració","Només avís a la pantalla","Només al rellotge"};
  static final String[] tones={"Campana","Albada","Pols","Només pantalla"};
  private static final String CHANNEL="mica-wake",FIRE="cat.micaos.pocket.WAKE",ARG="occurrence";
  private static final int CLOCK_ID=91;
  private static WeakReference<WakeAlarms> target=new WeakReference<>(null);
  private static final Handler main=new Handler(Looper.getMainLooper());
  final Main ui;
  final SharedPreferences p;
  final Link link;
  final WakeMirror mirror=new WakeMirror(this);
  private String signing="",who="";
  String notice="";
  boolean online,waiting;
  private boolean requested;
  private int retransmit;
  private final Runnable timeout=()->failed("Sense resposta. Desbloqueja la Mica i torna-hi.");
  private final Runnable retry=this::reconcile;
  WakeAlarms(Main screen) {
    ui=screen;p=ui.prefs;link=ui.link;
    target=new WeakReference<>(this);
  }
  static WakePlan plan(SharedPreferences p){return WakePlan.parse(p.getString(PLAN,""));}
  static SharedPreferences prefs(Context context){return context.getSharedPreferences("private",Context.MODE_PRIVATE);}
  static long now(){return System.currentTimeMillis()/1000;}
  static int mode(SharedPreferences p){return Math.max(0,Math.min(4,p.getInt(MODE,0)));}
  static boolean scheduled(SharedPreferences p){return p.contains(PEER)&&mode(p)!=4;}
  private static void refresh() {
    WakeAlarms w=target.get();if(w!=null)w.ui.wakeChanged();
  }
  private static NotificationManager notifications(Context c){return c.getSystemService(NotificationManager.class);}
  static boolean visible(Context c) {
    NotificationManager nm=notifications(c);
    if(!nm.areNotificationsEnabled())return false;
    NotificationChannel channel=nm.getNotificationChannel(CHANNEL);
    if(channel==null){
      channel=new NotificationChannel(CHANNEL,"Alarmes de Mica",NotificationManager.IMPORTANCE_HIGH);
      channel.setSound(null,null);channel.enableVibration(false);
      channel.setDescription("Atura o ajorna l’alarma del rellotge i de Pocket.");
      nm.createNotificationChannel(channel);
    }
    return channel.getImportance()!=NotificationManager.IMPORTANCE_NONE;
  }
  static boolean precise(Context c){return c.getSystemService(AlarmManager.class).canScheduleExactAlarms();}
  private static PendingIntent fire(Context c,String key) {
    Intent intent=new Intent(c,WakeAlarmService.class).setAction(FIRE).putExtra(ARG,key);
    return PendingIntent.getForegroundService(c,CLOCK_ID,intent,PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
  }
  static PendingIntent open(Context c) {
    Intent show=new Intent(c,Main.class).setAction("mica-alarmes")
      .setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP|Intent.FLAG_ACTIVITY_CLEAR_TOP);
    return PendingIntent.getActivity(c,CLOCK_ID,show,PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
  }
  private static PendingIntent action(Context c,Event e,String action){
    // A user tapped Stop or Snooze. Run this short, local action promptly
    // even if background deliveries are queued. BLE remains asynchronous.
    Intent i=new Intent(c,WakeReceiver.class).setAction(action)
      .addFlags(Intent.FLAG_RECEIVER_FOREGROUND)
      .setData(Uri.parse("mica-private://wake/"+e.key())).putExtra(ARG,e.key());
    return PendingIntent.getBroadcast(c,CLOCK_ID,i,PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
  }
  static Notification notification(Context c,Event e) {
    return new Notification.Builder(c,CHANNEL).setSmallIcon(c.getApplicationInfo().icon)
      .setContentTitle("Alarma de la Mica").setContentText("Atura-la o ajorna-la cinc minuts.")
      .setShowWhen(true).setWhen(e.time*1000).setContentIntent(open(c))
      .addAction(new Notification.Action.Builder(null,"Atura",action(c,e,"stop")).build())
      .addAction(new Notification.Action.Builder(null,"+ 5 min",action(c,e,"later")).build())
      .setCategory(Notification.CATEGORY_ALARM).setOngoing(true).setVisibility(Notification.VISIBILITY_PUBLIC)
      .setDeleteIntent(action(c,e,"stop")).setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE).build();
  }
  static Event event(Intent i){return i==null?null:Event.read(i.getStringExtra(ARG));}
  static Event next(SharedPreferences p) {
    WakePlan v=plan(p);
    if(v==null)return null;
    long[] done=new long[WakePlan.COUNT],later=new long[WakePlan.COUNT];
    for(int i=0;i<done.length;i++){
      done[i]=p.getLong("wakeDone"+i,0);
      later[i]=p.getLong("wakeLater"+i,0);
    }
    return v.next(now(),done,later);
  }
  static boolean mayRing(Context c,Event e) {
    SharedPreferences p=prefs(c);
    if(e==null || !scheduled(p) || !visible(c) || !precise(c))return false;
    Event upcoming=next(p);
    return upcoming!=null && upcoming.key().equals(e.key()) && e.time<=now()+1 && e.time>now()-60;
  }
  static void schedule(Context c) {
    SharedPreferences p=prefs(c);
    AlarmManager am=c.getSystemService(AlarmManager.class);
    String error="";
    Event e=scheduled(p)?next(p):null;
    if(scheduled(p)) {
      if(!visible(c))error="Cal permetre els avisos d’alarmes a Android.";
      else if(!precise(c))error="Falta el permís d’alarmes exactes del mòbil.";
    }
    if(!error.isEmpty())e=null;
    Event active=WakeAlarmService.ringing();
    if(active!=null&&(e==null||!active.key().equals(e.key())))WakeAlarmService.quiet(active);
    try{
      if(e==null || WakeAlarmService.ringing()!=null){
        am.cancel(fire(c,""));
      } else {
        am.setAlarmClock(new AlarmManager.AlarmClockInfo(e.time*1000L,open(c)),fire(c,e.key()));
      }
    }catch(RuntimeException denied){error="Android no ha pogut programar l’alarma. Revisa els permisos.";}
    p.edit().putString(ERROR,error).apply();
    refresh();
  }
  static void broadcast(Context c,Intent intent) {
    if(intent==null)return;
    String action=intent.getAction();
    if("stop".equals(action)||"later".equals(action)){
      local(c,event(intent),"later".equals(action));return;
    }
    if(scheduled(prefs(c)) && (Intent.ACTION_BOOT_COMPLETED.equals(action)||Intent.ACTION_MY_PACKAGE_REPLACED.equals(action)
        ||Intent.ACTION_TIME_CHANGED.equals(action)||Intent.ACTION_TIMEZONE_CHANGED.equals(action)
        ||AlarmManager.ACTION_SCHEDULE_EXACT_ALARM_PERMISSION_STATE_CHANGED.equals(action)))schedule(c);
  }
  private static void record(Context c,Event e,long until,boolean send) {
    SharedPreferences p=prefs(c);
    int later=e.slot==0?7:e.slot;
    SharedPreferences.Editor m=p.edit().putLong("wakeDone"+e.slot,e.time);
    if(e.slot!=0 || until>0)m.putLong("wakeLater"+later,until);
    if(send)m.putString(PENDING,e.key()).putLong("wakeDefer",until);
    else if(e.key().equals(p.getString(PENDING,"")))m.remove(PENDING).remove("wakeDefer");
    m.apply();
    WakeAlarmService.quiet(e);
    schedule(c);
  }
  static void local(Context c,Event e,boolean snooze){
    Event active=WakeAlarmService.ringing();
    if(e==null||active==null||!e.key().equals(active.key()))return;
    long until=snooze?now()+300:0;
    record(c,e,until,true);
    WakeAlarms w=target.get();
    if(w!=null){w.retransmit=0;w.reconcile();}
  }
  private void reconcile(){
    main.removeCallbacks(retry);
    Event event=Event.read(p.getString(PENDING,""));
    if(event==null)return;
    if(Math.abs(now()-event.time)>75){
      p.edit().remove(PENDING).remove("wakeDefer").apply();return;
    }
    if(!online||!link.authorized(PEER)||retransmit>=5)return;
    long snooze=p.getLong("wakeDefer",0);
    link.wake(snooze==0?"US"+event.key():"UZ"+event.key()+","+snooze);
    retransmit++;
    main.postDelayed(retry,900);
  }
  private void receivedAction(String text) {
    if(!link.authorized(PEER)||text.length()<15)return;
    int pos=text.lastIndexOf(',');
    if(pos!=13 || text.length()>24)return;
    Event e=Event.read(text.substring(1,pos));
    if(e==null||Math.abs(now()-e.time)>90)return;
    long until;
    try{until=Long.parseLong(text.substring(pos+1));}catch(NumberFormatException ex){return;}
    boolean snooze=text.charAt(0)=='Z';
    if(snooze?(until<now()+200 || until>now()+309):until!=0)return;
    WakePlan plan=plan(p);
    if(plan==null)return;
    Event live=WakeAlarmService.ringing();
    boolean exact=(live!=null&&live.key().equals(e.key()))||plan.after(e.slot,e.time-1)==e.time||
      p.getLong("wakeLater"+e.slot,0)==e.time||e.key().equals(p.getString(PENDING,""));
    if(exact && !(p.getLong("wakeDone"+e.slot,0)==e.time && !e.key().equals(p.getString(PENDING,"")))) {
      main.removeCallbacks(retry);
      record(ui,e,until,false);
      notice=snooze?"Alarma ajornada cinc minuts.":"Alarma aturada.";
      ui.status(notice);
    }
    link.wake("UA"+e.key());
  }
  void ringSettings(){
    Intent i;
    if(!visible(ui))i=new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE,ui.getPackageName());
    else i=new Intent(Settings.ACTION_REQUEST_SCHEDULE_EXACT_ALARM,Uri.parse("package:"+ui.getPackageName()));
    try{ui.startActivity(i);}catch(ActivityNotFoundException ex){ui.status("Obre els permisos d’alarmes de Mica des dels ajustos d’Android.");}
  }
  void chooseMode(int value){
    if(value<0||value>4)return;
    p.edit().putInt(MODE,value).apply();
    schedule(ui);
  }
  boolean paired(){return p.contains(PEER);}
  private void clear() {
    SharedPreferences.Editor edit=p.edit().remove(PEER).remove(WakeMirror.OWNER).remove(PLAN).remove(CODE).remove(PENDING).remove("wakeDefer");
    for(int i=0;i<WakePlan.COUNT;i++)edit.remove("wakeDone"+i).remove("wakeLater"+i);
    edit.apply();
    schedule(ui);
  }
  void unlink() {
    mirror.forget();
    if(link.authorized(PEER))link.wake("U-"+p.getString(CODE,""));
    disconnected();
    clear();
    ui.status("Alarmes desvinculades. Les del rellotge es conserven.");
  }
  void disconnected() {
    main.removeCallbacks(timeout);main.removeCallbacks(retry);
    online=waiting=requested=false;signing=who=notice="";
    mirror.disconnect();
    retransmit=0;
  }
  void destroy() {
    disconnected();
    if(target.get()==this)target.clear();
  }
  void connected(){
    disconnected();
    if(link.authorized(PEER)){
      String token=p.getString(CODE,"");
      if(token.matches("[0-9a-f]{16}"))request("U:"+token);
    }
  }
  void pair() {
    String peer=link.peer();
    if(peer.isEmpty()){ui.status("Primer connecta la Mica.");return;}
    if(paired()){connected();return;}
    long code=(new SecureRandom().nextLong()&0x7fffffffffffffffL)|1;
    who=peer;
    signing=String.format(Locale.ROOT,"%016x",code);
    requested=true;
    notice=String.format(Locale.ROOT,"Comprova el codi %06d al rellotge i toca Vincula.",code%1000000);
    request("U?"+signing);
  }
  private void request(String data) {
    main.removeCallbacks(timeout);
    waiting=true;main.postDelayed(timeout,requested?47000:7000);
    link.wake(data);
    refresh();
  }
  void edit(String op) {
    WakePlan plan=plan(p);
    if(!online || !link.authorized(PEER)||waiting||plan==null){
      ui.status("Connecta la Mica i espera que estigui sincronitzada.");return;
    }
    notice="Esperant confirmació del rellotge…";
    request("U"+op.substring(0,1)+plan.revision+","+op.substring(1));
  }
  void failed(String reason) {
    requested=waiting=false;signing=who="";
    main.removeCallbacks(timeout);notice=reason;ui.status(reason);refresh();
  }
  void packet(String text){
    if(text.startsWith("%")){mirror.receive(text);return;}
    if(text.startsWith("S")||text.startsWith("Z")){receivedAction(text);return;}
    final boolean newPair=requested && !who.isEmpty() && who.equals(link.peer()) && signing.length()==16;
    if(!newPair&&!link.authorized(PEER))return;
    if(text.startsWith("!")){
      if(text.equals("!confirm")&&newPair){ui.status(notice);refresh();return;}
      if(text.equals("!off")){
        disconnected();clear();failed("La Mica ha tret el permís d’alarmes.");return;
      }
      switch(text){
        case "!no":failed("El rellotge no ha autoritzat les alarmes.");break;
        case "!time":failed("Comprova la data i l’hora. Aquesta hora podria no existir.");break;
        case "!duplicate":failed("Ja hi ha una alarma a aquesta hora.");break;
        case "!full":failed("Les sis places d’avisos i alarmes estan ocupades.");break;
        case "!changed":failed("Hi ha canvis al rellotge. Revisa les hores abans de tornar-hi.");break;
        case "!late":break;
        case "!lock":failed("Desbloqueja la Mica.");break;
        default:failed("No s’ha pogut desar el canvi al rellotge.");
      }
      return;
    }
    WakePlan plan=WakePlan.parse(text);
    if(plan==null){failed("Horaris incorrectes. Es conserva l’última sincronització.");return;}
    main.removeCallbacks(timeout);
    SharedPreferences.Editor save=p.edit().putString(PLAN,text);
    if(newPair)save.putString(PEER,who).putString(CODE,signing);
    Event pending=Event.read(p.getString(PENDING,""));
    for(int i=0;i<WakePlan.COUNT;i++){
      long old=p.getLong("wakeLater"+i,0);
      if(old>0 && (plan.at[i]==old || plan.at[i]!=0 && plan.at[i]!=p.getLong("wakeDone"+i,0)
          || pending==null && old<=now()-60))save.remove("wakeLater"+i);
    }
    save.apply();
    if(waiting||notice.startsWith("Alarma "))notice="Sincronitzat amb la Mica";
    online=true;waiting=requested=false;signing=who="";
    schedule(ui);mirror.observe();
    if(!notice.isEmpty())ui.status(notice);
    if(pending!=null&&plan.at[pending.slot]==pending.time)reconcile();
  }
}
