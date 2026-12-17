package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.content.pm.ServiceInfo;
import android.os.IBinder;
import java.lang.ref.WeakReference;
import java.util.UUID;

/** An opt-in foreground session, started from a visible, already linked screen.
 * No auto-start on phone reboot. The disconnect action is bound to this session. */
public final class WristService extends Service {
  private static final String CHANNEL="mica-companion";
  private static final int NOTICE=24;
  private static WeakReference<Link> client=new WeakReference<>(null);
  private static String session="";
  static boolean keeping(Link link){return client.get()==link&&!session.isEmpty();}
  static void keep(Link link){
    if(keeping(link)||!link.connected)return;
    session=UUID.randomUUID().toString();
    client=new WeakReference<>(link);
    try{
      link.ui.startForegroundService(new Intent(link.ui,WristService.class).setAction("start").putExtra("session",session));
      link.ui.keepState(true);
    }catch(RuntimeException e){
      session="";client.clear();
      link.ui.keepState(false);link.ui.status("Cal iniciar l’enllaç amb l’aplicació oberta.");
    }
  }
  static void stop(Link link){
    if(!keeping(link))return;
    client.clear();session="";
    link.ui.stopService(new Intent(link.ui,WristService.class));
    link.ui.keepState(false);
  }
  private String instance="";
  @Override public IBinder onBind(Intent intent){return null;}
  @Override public int onStartCommand(Intent intent,int flags,int startId){
    Link link=client.get();
    if(link==null||session.isEmpty()){
      stopSelf(startId);
      return START_NOT_STICKY;
    }
    if(intent==null || !session.equals(intent.getStringExtra("session")))return START_NOT_STICKY;
    if("disconnect".equals(intent.getAction())){
      link.close("Desconnectada");return START_NOT_STICKY;
    }
    instance=session;
    try{
      NotificationManager manager=getSystemService(NotificationManager.class);
      manager.createNotificationChannel(new NotificationChannel(CHANNEL,"Rellotge enllaçat",NotificationManager.IMPORTANCE_LOW));
      Intent open=new Intent(this,Main.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP|Intent.FLAG_ACTIVITY_CLEAR_TOP);
      Intent stop=new Intent(this,WristService.class).setAction("disconnect").putExtra("session",session);
      int opts=PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT;
      Notification n=new Notification.Builder(this,CHANNEL).setSmallIcon(getApplicationInfo().icon)
        .setContentTitle("Mica · Enllaç en segon pla").setContentText("Bluetooth per a les còpies, l’agenda i els avisos autoritzats")
        .setContentIntent(PendingIntent.getActivity(this,24,open,opts))
        .addAction(new Notification.Action.Builder(null,"Desconnecta",PendingIntent.getService(this,session.hashCode(),stop,opts)).build())
        .setCategory(Notification.CATEGORY_SERVICE).setOngoing(true).setVisibility(Notification.VISIBILITY_PRIVATE)
        .setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE).build();
      startForeground(NOTICE,n,ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
    }catch(RuntimeException e){
      stop(link);stopSelf(startId);link.ui.status("No s’ha pogut mantenir l’enllaç en segon pla.");
    }
    return START_NOT_STICKY;
  }
  @Override public void onDestroy(){
    Link link=client.get();
    if(link!=null&&!instance.isEmpty()&&instance.equals(session)){
      client.clear();session="";link.ui.keepState(false);
    }
    super.onDestroy();
  }
}
