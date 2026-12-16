package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.os.*;
import android.service.notification.StatusBarNotification;
import java.text.Normalizer;
import java.util.Locale;

/** Android only exposes the next AlarmClockInfo. Never enumerate notification
 * content. Forward a specific alarm's action only while all identities match.
 * No global dismiss intent, application launch, or generic notification clear. */
final class WakeMirror extends BroadcastReceiver {
  static final String OWNER="wakeClockPackage";
  final WakeAlarms owner;
  private final Handler timer=new Handler(Looper.getMainLooper());
  private String sender="",ringing="";
  private long next,offered,fired;
  private int uid=-1;
  private boolean listening,ambiguous;
  private PendingIntent stop;
  private final Runnable expire=()->{clear();scan();};
  private final Runnable update=this::scan;
  WakeMirror(WakeAlarms owner){this.owner=owner;}
  static boolean allowed(Context c){
    return c.getSystemService(NotificationManager.class)
      .isNotificationListenerAccessGranted(new ComponentName(c,Alerts.class));
  }
  static AlarmManager.AlarmClockInfo upcoming(Context c){
    AlarmManager.AlarmClockInfo info=c.getSystemService(AlarmManager.class).getNextAlarmClock();
    if(info==null || info.getShowIntent()==null)return null;
    String source=info.getShowIntent().getCreatorPackage();
    return source==null || source.isEmpty() || source.equals(c.getPackageName())?null:info;
  }
  private boolean enabled(){
    return owner.online && owner.link.authorized(WakeAlarms.PEER) && owner.p.contains(OWNER);
  }
  private void publish(int state){
    if(!owner.online || !owner.link.authorized(WakeAlarms.PEER))return;
    owner.link.wake("U%"+(state==0?0:next)+","+state);
  }
  void observe(){
    if(!enabled())return;
    if(!listening){
      if(!allowed(owner.ui)){forget();return;}
      try{
        owner.ui.registerReceiver(this,new IntentFilter(AlarmManager.ACTION_NEXT_ALARM_CLOCK_CHANGED),Context.RECEIVER_NOT_EXPORTED);
        listening=true;
      }catch(RuntimeException refused){return;}
    }
    scan();
  }
  private void clear(){
    timer.removeCallbacks(update);timer.removeCallbacks(expire);
    if(next!=0)publish(0);
    ringing=sender="";stop=null;ambiguous=false;next=offered=fired=0;uid=-1;
  }
  void disconnect(){
    if(listening)owner.ui.unregisterReceiver(this);
    listening=false;clear();
  }
  void forget(){
    owner.p.edit().remove(OWNER).apply();
    disconnect();owner.ui.wakeChanged();
  }
  void accept(String id){
    AlarmManager.AlarmClockInfo a=upcoming(owner.ui);
    if(!owner.online || !allowed(owner.ui) || id.isEmpty()||a==null ||
      !id.equals(a.getShowIntent().getCreatorPackage())){owner.ui.status("Torna a triar l’alarma d’Android.");return;}
    disconnect();
    owner.p.edit().putString(OWNER,id).apply();
    observe();owner.ui.wakeChanged();
  }
  void scan(){
    if(!enabled()||!listening)return;
    long now=WakeAlarms.now();
    // Android removes the pending AlarmClockInfo just before the alert is
    // posted. Retain the matching time for that narrow hand-off.
    if(!ringing.isEmpty() || (next!=0 && now>=next-4 && now<=next+30)){
      if(ringing.isEmpty()) {
        timer.removeCallbacks(update);
        timer.postDelayed(update,(next+32-now)*1000);
      }
      return;
    }
    AlarmManager.AlarmClockInfo info=upcoming(owner.ui);
    String approved=owner.p.getString(OWNER,"");
    if(info==null||!approved.equals(info.getShowIntent().getCreatorPackage())){clear();return;}
    long stamp=info.getTriggerTime()/1000;
    int clockUid=info.getShowIntent().getCreatorUid();
    if(!WakePlan.valid(stamp)||clockUid<0||stamp<now-3){clear();return;}
    if(next==stamp && uid==clockUid && sender.equals(approved))return;
    clear();sender=approved;next=stamp;uid=clockUid;publish(1);
    owner.ui.wakeChanged();
  }
  @Override public void onReceive(Context context,Intent intent) {
    if(!enabled() || !AlarmManager.ACTION_NEXT_ALARM_CLOCK_CHANGED.equals(intent.getAction()))return;
    timer.removeCallbacks(update);timer.postDelayed(update,125);
  }
  private static boolean stopLabel(CharSequence value){
    if(value==null||value.length()>30)return false;
    String word=Normalizer.normalize(value.toString(),Normalizer.Form.NFD)
      .replaceAll("\\p{M}","").trim().toLowerCase(Locale.ROOT);
    switch(word) {
      case "stop":case "stop alarm":case "dismiss":case "dismiss alarm":
      case "atura":case "atura l’alarma":case "atura l'alarma":case "atura alarma":
      case "descarta":case "descartar":case "detener":case "detener alarma":case "parar":case "parar alarma":
      case "ferma":case "interrompi":case "spegni":return true;
      default:return false;
    }
  }
  void posted(StatusBarNotification sbn){
    if(!enabled() || !listening || next==0 || sbn==null || !sender.equals(sbn.getPackageName()) ||
        !sender.equals(owner.p.getString(OWNER,"")) || uid!=sbn.getUid())return;
    long now=WakeAlarms.now();
    if(now<next-3 || now>next+75 || Math.abs(sbn.getPostTime()/1000-next)>75)return;
    Notification n=sbn.getNotification();
    if(n==null || !Notification.CATEGORY_ALARM.equals(n.category) ||
        (n.flags&(Notification.FLAG_GROUP_SUMMARY|Notification.FLAG_LOCAL_ONLY))!=0 ||
        n.visibility==Notification.VISIBILITY_SECRET)return;
    if(ambiguous || (!ringing.isEmpty() && !ringing.equals(sbn.getKey()))) {
      // Multiple alerts from one package are ambiguous. Never guess.
      stop=null;ambiguous=true;publish(2);return;
    }
    if(fired==next)return;
    ringing=sbn.getKey();
    offered=SystemClock.elapsedRealtime();
    stop=null;
    if(n.actions!=null)for(Notification.Action action:n.actions){
      if(action==null || !stopLabel(action.title))continue;
      PendingIntent intent=action.actionIntent;
      if(intent==null || !sender.equals(intent.getCreatorPackage()) || intent.getCreatorUid()!=uid ||
          action.isAuthenticationRequired() || !(intent.isBroadcast()||intent.isService()||intent.isForegroundService()))continue;
      if(stop!=null){stop=null;break;}
      stop=intent;
    }
    publish(stop==null?2:3);
    timer.removeCallbacks(expire);timer.postDelayed(expire,Math.max(1000,(next+80-now)*1000));
  }
  void removed(StatusBarNotification n){
    if(n!=null && !ringing.isEmpty() && ringing.equals(n.getKey())){
      clear();timer.postDelayed(update,450);
    }
  }
  void receive(String payload){
    if(!enabled() || !listening || next==0 || !payload.equals("%"+next+",5") || fired==next)return;
    PendingIntent selected=stop;
    stop=null;fired=next;
    if(selected==null || SystemClock.elapsedRealtime()-offered>75000 || !allowed(owner.ui) ||
      !sender.equals(owner.p.getString(OWNER,"")) || Math.abs(WakeAlarms.now()-next)>75){
      publish(4);return;
    }
    try{
      selected.send();
      long target=next;
      // The removal callback is the only confirmation that the clock accepted it.
      timer.postDelayed(()->{if(next==target&&fired==target&&!ringing.isEmpty())publish(4);},3000);
    }catch(PendingIntent.CanceledException|SecurityException ignored){publish(4);}
  }
}
