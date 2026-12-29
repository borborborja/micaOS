package cat.micaos.pocket;

import android.Manifest;
import android.app.*;
import android.bluetooth.*;
import android.content.*;
import android.content.pm.ServiceInfo;
import android.content.pm.PackageManager;
import android.os.IBinder;
import java.util.UUID;

/** Owns the phone transport independently of the visible activity. A sticky
 * restart can rejoin only the device the user explicitly opted into. */
public final class WristService extends Service {
  private static final String CHANNEL="mica-companion";
  private static final int NOTICE=24;
  private static Link client;
  private static java.lang.ref.WeakReference<Link> screenLink=new java.lang.ref.WeakReference<>(null);
  static Link foreground(){return client!=null?client:screenLink.get();}
  private static WristService running;
  private static String session="";
  static Link attach(Main screen){
    Link link=client==null?new Link(screen):client;
    link.ui=screen;
    screenLink=new java.lang.ref.WeakReference<>(link);
    Alerts.bind(link);
    return link;
  }
  static boolean keeping(Link link){return link!=null && client==link && !session.isEmpty();}
  static void keep(Link link){
    if(keeping(link)||!link.connected)return;
    if(!link.peer().isEmpty())link.prefs.edit().putString(Link.ALWAYS,link.peer()).apply();
    start(link);
  }
  static void resume(Link link){
    if(client==null && link.permanent() && !link.busy() && !link.connected && allowed(link.app))start(link);
  }
  private static boolean allowed(Context c){
    return c.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT)==PackageManager.PERMISSION_GRANTED &&
      c.getSystemService(NotificationManager.class).areNotificationsEnabled();
  }
  private static void start(Link link){
    session=UUID.randomUUID().toString();
    client=link;
    try{
      link.app.startForegroundService(new Intent(link.app,WristService.class).setAction("start").putExtra("session",session));
      link.keepState(true);
    }catch(RuntimeException e){
      stop(link);link.note("Cal iniciar l’enllaç amb l’aplicació oberta.");
    }
  }
  static void stop(Link link){
    if(!keeping(link))return;
    link.prefs.edit().remove(Link.ALWAYS).apply();
    client=null;session="";
    link.app.stopService(new Intent(link.app,WristService.class));
    link.keepState(false);
  }
  static void refresh(Link link){
    if(keeping(link)&&running!=null&&running.instance.equals(session))running.update(link,false);
  }
  private String instance="",previous="";
  private final BroadcastReceiver radio=new BroadcastReceiver(){
    @Override public void onReceive(Context c,Intent intent){
      // Check the adapter and the saved bond directly. Broadcast extras
      // cannot select a peer or trigger a new pairing.
      if(client!=null && instance.equals(session))client.radioChanged();
    }
  };
  @Override public void onCreate(){
    super.onCreate();
    IntentFilter changes=new IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED);
    changes.addAction(BluetoothDevice.ACTION_BOND_STATE_CHANGED);
    registerReceiver(radio,changes,RECEIVER_EXPORTED);
    running=this;
  }
  @Override public IBinder onBind(Intent intent){return null;}
  @Override public int onStartCommand(Intent intent,int flags,int startId){
    if(intent==null && client==null && allowed(this)){
      Link restored=new Link(this);
      if(restored.permanent()){
        client=restored;session=UUID.randomUUID().toString();
        Alerts.bind(restored);
      }else restored.copies.close();
    }
    Link link=client;
    if(link==null||session.isEmpty()){
      stopSelf(startId);
      return START_NOT_STICKY;
    }
    if(intent!=null && !session.equals(intent.getStringExtra("session")))
      return link.permanent()?START_STICKY:START_NOT_STICKY;
    if(intent!=null && "disconnect".equals(intent.getAction())){
      link.disconnect();return START_NOT_STICKY;
    }
    instance=session;
    if(!update(link,true))return START_NOT_STICKY;
    if(!link.connected && !link.busy())link.radioChanged();
    return link.permanent()?START_STICKY:START_NOT_STICKY;
  }
  private boolean update(Link link,boolean first){
    try{
      String text=link.summary();
      if(!first && text.equals(previous))return true;
      NotificationManager manager=getSystemService(NotificationManager.class);
      if(first)manager.createNotificationChannel(new NotificationChannel(CHANNEL,"Rellotge enllaçat",NotificationManager.IMPORTANCE_LOW));
      Intent open=new Intent(this,Main.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP|Intent.FLAG_ACTIVITY_CLEAR_TOP);
      Intent stop=new Intent(this,WristService.class).setAction("disconnect").putExtra("session",session);
      int opts=PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT;
      Notification n=new Notification.Builder(this,CHANNEL).setSmallIcon(getApplicationInfo().icon)
        .setContentTitle("Mica · Sempre connectada").setContentText(text)
        .setContentIntent(PendingIntent.getActivity(this,24,open,opts))
        .addAction(new Notification.Action.Builder(null,"Desconnecta",PendingIntent.getService(this,session.hashCode(),stop,opts)).build())
        .setCategory(Notification.CATEGORY_SERVICE).setOnlyAlertOnce(true).setOngoing(true).setVisibility(Notification.VISIBILITY_PRIVATE)
        .setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE).build();
      if(first)startForeground(NOTICE,n,ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
      else manager.notify(NOTICE,n);
      previous=text;
      return true;
    }catch(RuntimeException e){
      if(first){stop(link);stopSelf();link.note("No s’ha pogut mantenir l’enllaç en segon pla.");}
      return false;
    }
  }
  @Override public void onDestroy(){
    unregisterReceiver(radio);
    if(running==this)running=null;
    Link link=client;
    if(link!=null&&!instance.isEmpty()&&instance.equals(session)){
      client=null;session="";link.keepState(false);
      if(link.ui==null)link.close("Desconnectada");
    }
    super.onDestroy();
  }
}
