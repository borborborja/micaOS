package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.os.Build;

/** Auxiliary package, only installed on a disposable Android emulator. Its
 * explicit receiver requires shell diagnostics permission. It does not share
 * the app UID and knows nothing about Pocket or its Bluetooth protocol. */
public final class DemoClock extends BroadcastReceiver {
  static final int NOTICE=822;
  @Override public void onReceive(Context c,Intent intent) {
    if(!Build.FINGERPRINT.contains("generic")&&!Build.MODEL.contains("sdk_")&&!Build.PRODUCT.startsWith("sdk_"))return;
    NotificationManager nm=c.getSystemService(NotificationManager.class);
    int flags=PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT;
    String action=intent.getAction();
    SharedPreferences p=c.getSharedPreferences("alarm",Context.MODE_PRIVATE);
    if("prepare".equals(action)){
      p.edit().clear().commit();
      PendingIntent show=PendingIntent.getActivity(c,1,new Intent(android.provider.Settings.ACTION_SETTINGS),flags);
      Intent alarm=new Intent(c,DemoClock.class).setAction("ring");
      PendingIntent ring=PendingIntent.getBroadcast(c,2,alarm,flags);
      c.getSystemService(AlarmManager.class).setAlarmClock(
        new AlarmManager.AlarmClockInfo(System.currentTimeMillis()+7300,show),ring);
    }else if("ring".equals(action)){
      NotificationChannel n=new NotificationChannel("test","Test alarm",NotificationManager.IMPORTANCE_DEFAULT);
      n.setSound(null,null);nm.createNotificationChannel(n);
      PendingIntent stop=PendingIntent.getBroadcast(c,11,new Intent(c,DemoClock.class).setAction("dismiss"),flags);
      PendingIntent delay=PendingIntent.getBroadcast(c,12,new Intent(c,DemoClock.class).setAction("snooze"),flags);
      nm.notify(NOTICE,new Notification.Builder(c,"test").setSmallIcon(android.R.drawable.ic_lock_idle_alarm)
        .setContentTitle("Synthetic wake-up").setContentText("Do not transfer this body")
        .setOngoing(true).setCategory(Notification.CATEGORY_ALARM)
        .addAction(new Notification.Action.Builder(null,"Snooze",delay).build())
        .addAction(new Notification.Action.Builder(null,"Atura",stop).build()).build());
    }else if("dismiss".equals(action)||"snooze".equals(action)){
      p.edit().putString("last",action).apply();nm.cancel(NOTICE);
    }else if("last".equals(action))setResultData("last="+p.getString("last","none"));
  }
}
