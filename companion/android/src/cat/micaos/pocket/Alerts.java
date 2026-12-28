package cat.micaos.pocket;

import android.app.Notification;
import android.app.PendingIntent;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.SystemClock;
import android.service.notification.NotificationListenerService;
import android.service.notification.StatusBarNotification;
import java.lang.ref.WeakReference;
import java.security.SecureRandom;
import java.util.Collections;

public final class Alerts extends NotificationListenerService {
  private static WeakReference<Link> client=new WeakReference<>(null);
  private static final SecureRandom rng=new SecureRandom();
  private static PendingIntent decline;
  private static String key="",code="";
  private static long issued;

  static final String PEER="notificationsPeer";
  static void bind(Link link){reset();client=new WeakReference<>(link);}
  static void unbind(Link link){if(client.get()==link)bind(null);}
  static void end(Link link){if(client.get()==link)reset();}
  private static void reset(){
    Link link=client.get();
    String stale=code;
    decline=null;key="";code="";
    if(link!=null&&link.connected&&!stale.isEmpty())link.send("R-"+stale);
  }
  static void revoke(Link link) {
    if(client.get()==link)reset();
    link.clearAlerts();
  }
  static void reject(String requested){
    Link l=client.get();
    if(l==null||!l.authorized(PEER)||!requested.equals(code)||decline==null)return;
    if(SystemClock.elapsedRealtime()-issued>60000||!l.prefs.getBoolean("calls",false)){
      reset();return;
    }
    PendingIntent action=decline;
    reset();
    try{action.send();}
    catch(PendingIntent.CanceledException e){l.note("La trucada ja no està activa.");}
  }
  static String clean(CharSequence val,int limit){
    if(val==null)return "";
    String s=val.toString().replaceAll("\\p{Cntrl}"," ").trim();
    return s.substring(0,s.offsetByCodePoints(0,Math.min(limit,s.codePointCount(0,s.length()))));
  }
  @Override public void onNotificationPosted(StatusBarNotification sbn){
    Link l=client.get();
    if(l!=null&&l.ui!=null)try{l.ui.wake.mirror.posted(sbn);}catch(RuntimeException ignored){}
    if(l==null||l.watchLocked||!l.authorized(PEER)||sbn==null||sbn.getPackageName().equals(getPackageName()))return;
    if(sbn.getKey().equals(key))reset();
    SharedPreferences p=l.prefs;
    if(!p.getStringSet("allowed",Collections.emptySet()).contains(sbn.getPackageName()))return;
    Notification n=sbn.getNotification();
    if(n==null || n.visibility==Notification.VISIBILITY_SECRET ||
        (n.flags&(Notification.FLAG_GROUP_SUMMARY|Notification.FLAG_LOCAL_ONLY))!=0)return;
    Bundle b=n.extras;
    if(b==null)return;
    try {
      String title=clean(b.getCharSequence(Notification.EXTRA_TITLE),34);
      String msg=clean(b.getCharSequence(Notification.EXTRA_TEXT),90);
      if(title.isEmpty())title=clean(sbn.getPackageName(),32);
      String prefix="N"+sbn.getPostTime()/1000;
      if(Notification.CATEGORY_CALL.equals(n.category)&&p.getBoolean("calls",false)){
        PendingIntent act=b.getParcelable(Notification.EXTRA_DECLINE_INTENT,PendingIntent.class);
        if(act!=null&&sbn.getPackageName().equals(act.getCreatorPackage())){
          reset();
          decline=act;key=sbn.getKey();issued=SystemClock.elapsedRealtime();
          code=Integer.toString(1+rng.nextInt(Integer.MAX_VALUE-1));
          prefix="R"+sbn.getPostTime()/1000+"#"+code;
        }
      }
      if(!p.getBoolean("details",false)){title=clean(sbn.getPackageName(),34);msg="Avís nou";}
      l.send(prefix+"\t"+title+"\t"+msg);
    } catch(RuntimeException ignored){ /* Invalid third-party notification. */ }
  }
  @Override public void onNotificationRemoved(StatusBarNotification sbn){
    Link l=client.get();
    if(l!=null&&l.ui!=null)l.ui.wake.mirror.removed(sbn);
    if(sbn!=null&&sbn.getKey().equals(key))reset();
  }
  static void checkAccess(Link link) {
    if(link==null)return;
    if(link.ui!=null&&link.prefs.contains(WakeMirror.OWNER)&&!WakeMirror.allowed(link.ui))link.ui.wake.mirror.forget();
    if(!link.prefs.contains(PEER))return;
    android.app.NotificationManager nm=link.app.getSystemService(android.app.NotificationManager.class);
    if(!nm.isNotificationListenerAccessGranted(new android.content.ComponentName(link.app,Alerts.class))){
      link.prefs.edit().remove(PEER).apply();
      revoke(link);
    }
  }
  @Override public void onListenerConnected(){
    Link link=client.get();
    if(link!=null&&link.ui!=null)link.ui.wake.mirror.observe();
  }
  @Override public void onListenerDisconnected(){
    Link link=client.get();
    if(link!=null&&link.authorized(PEER))revoke(link);
    reset();
    if(link!=null){
      if(link.ui!=null)link.ui.wake.mirror.disconnect();
      checkAccess(link);
    }
  }
}
