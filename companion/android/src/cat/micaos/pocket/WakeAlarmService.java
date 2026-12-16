package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.content.pm.ServiceInfo;
import android.media.*;
import android.net.Uri;
import android.os.*;
import static cat.micaos.pocket.WakePlan.Event;

/** Not the BLE foreground service. A user-scheduled exact alarm may fire
 * without an open activity. Stop always releases audio, vibration and wake lock. */
public final class WakeAlarmService extends Service {
  private static WakeAlarmService current;
  private Event event;
  private Ringtone tone;
  private Vibrator vibrator;
  private PowerManager.WakeLock power;
  private final Handler timer=new Handler(Looper.getMainLooper());
  private final Runnable finish=()->WakeAlarms.local(this,event,false);
  static Event ringing(){return current==null?null:current.event;}
  static void quiet(Event e){
    if(current!=null && current.event!=null && current.event.key().equals(e.key())) {
      WakeAlarmService old=current;
      old.release();
      old.stopSelf();
    }
  }
  private void release() {
    if(current==this)current=null;
    event=null;
    timer.removeCallbacks(finish);
    if(tone!=null){try{tone.stop();}catch(RuntimeException ignored){}tone=null;}
    if(vibrator!=null){try{vibrator.cancel();}catch(RuntimeException ignored){}vibrator=null;}
    if(power!=null){try{if(power.isHeld())power.release();}catch(RuntimeException ignored){}power=null;}
    stopForeground(STOP_FOREGROUND_REMOVE);
  }
  private boolean play(Uri uri){
    if(uri==null)return false;
    try{
      tone=RingtoneManager.getRingtone(this,uri);
      if(tone==null)return false;
      tone.setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM)
        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build());
      tone.setLooping(true);
      tone.play();
      return true;
    } catch(RuntimeException denied){return false;}
  }
  @Override public IBinder onBind(Intent intent){return null;}
  @Override public int onStartCommand(Intent intent,int flags,int startId) {
    Event next=WakeAlarms.event(intent);
    if(event!=null)return START_NOT_STICKY;
    if(!WakeAlarms.mayRing(this,next)){stopSelf(startId);WakeAlarms.schedule(this);return START_NOT_STICKY;}
    try{
      startForeground(97,WakeAlarms.notification(this,next),ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
    }catch(RuntimeException failed){stopSelf(startId);return START_NOT_STICKY;}
    event=next;current=this;
    try{
      power=getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,"Mica::Alarma");
      power.acquire(65000);
    }catch(RuntimeException ignored){}
    SharedPreferences p=WakeAlarms.prefs(this);
    int mode=WakeAlarms.mode(p);
    if(mode==0||mode==1) {
      String selected=p.getString(WakeAlarms.PICK,"");
      if(selected.isEmpty()||!play(Uri.parse(selected))) {
        if(!play(RingtoneManager.getDefaultUri(RingtoneManager.TYPE_ALARM)))
          play(RingtoneManager.getDefaultUri(RingtoneManager.TYPE_NOTIFICATION));
      }
    }
    if(mode==0||mode==2)try{
      vibrator=getSystemService(VibratorManager.class).getDefaultVibrator();
      if(vibrator.hasVibrator())vibrator.vibrate(VibrationEffect.createWaveform(new long[]{0,410,180,220,840},0),
        new VibrationAttributes.Builder().setUsage(VibrationAttributes.USAGE_ALARM).build());
    }catch(RuntimeException ignored){}
    timer.postDelayed(finish,Math.min(60000,Math.max(1000,(event.time+60)*1000-System.currentTimeMillis())));
    WakeAlarms.schedule(this);
    return START_NOT_STICKY;
  }
  @Override public void onDestroy(){release();super.onDestroy();}
}
