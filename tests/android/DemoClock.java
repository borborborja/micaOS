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
    if("chat".equals(action)||"another".equals(action)||"alarmnotice".equals(action)||"callnotice".equals(action)){
      NotificationChannel n=new NotificationChannel("chat","Synthetic messages",NotificationManager.IMPORTANCE_DEFAULT);
      n.setSound(null,null);nm.createNotificationChannel(n);
      Notification.Builder builder=new Notification.Builder(c,"chat").setSmallIcon(android.R.drawable.ic_dialog_email)
        .setContentText("Missatge sintètic").setCategory(Notification.CATEGORY_MESSAGE);
      if("callnotice".equals(action))nm.notify(834,builder.setContentTitle("Trucada").setCategory(Notification.CATEGORY_CALL).build());
      else if("another".equals(action))nm.notify(832,builder.setContentTitle("Pau").build());
      else if("alarmnotice".equals(action))nm.notify(833,builder.setContentTitle("Despertador")
        .setCategory(Notification.CATEGORY_ALARM).setOngoing(true).build());
      else{
        PendingIntent answer=PendingIntent.getBroadcast(c,17,new Intent(c,DemoClock.class).setAction("receive"),
          PendingIntent.FLAG_MUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
        Notification.Action reply=new Notification.Action.Builder(null,"Respon",answer)
          .addRemoteInput(new RemoteInput.Builder("answer").setLabel("Resposta").build())
          .setSemanticAction(Notification.Action.SEMANTIC_ACTION_REPLY).build();
        android.graphics.Bitmap image=android.graphics.Bitmap.createBitmap(256,128,android.graphics.Bitmap.Config.ARGB_8888);
        image.eraseColor(android.graphics.Color.RED);
        nm.notify(831,builder.setContentTitle("Laia").addAction(reply)
          .setStyle(new Notification.BigPictureStyle().bigPicture(image)).build());
      }
    }else if("receive".equals(action)){
      android.os.Bundle result=RemoteInput.getResultsFromIntent(intent);
      if(result!=null&&"Gràcies!".contentEquals(result.getCharSequence("answer","")))
        p.edit().putInt("received",p.getInt("received",0)+1).commit();
    }else if("chatstate".equals(action)){
      int mask=0;
      for(android.service.notification.StatusBarNotification s:nm.getActiveNotifications()){
        if(s.getId()>=831&&s.getId()<=833)mask|=1<<(s.getId()-831);
      }
      setResultData("posted="+mask+",received="+p.getInt("received",0));
    }else if("cleanup".equals(action)){
      for(int id=831;id<=834;id++)nm.cancel(id);
      p.edit().remove("received").commit();
    }else if("prepare".equals(action)){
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
