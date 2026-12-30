package cat.micaos.pocket;

import android.app.ActivityManager;
import android.app.KeyguardManager;
import android.content.Context;
import android.os.PowerManager;

/** Only the paired watch can start a bounded CPU reservation. Never lights
 * the display, never dismisses keyguard and never runs a polling timer. */
final class WristPower {
  private final Link link;
  private PowerManager.WakeLock cpu;
  private byte[] lastPacket;
  private boolean voice;
  WristPower(Link owner){link=owner;}

  static boolean optimized(Context app){
    return !app.getSystemService(PowerManager.class).isIgnoringBatteryOptimizations(app.getPackageName());
  }
  static boolean restricted(Context app){
    return app.getSystemService(ActivityManager.class).isBackgroundRestricted();
  }
  static boolean hidden(Context app){
    return !app.getSystemService(PowerManager.class).isInteractive()||
      app.getSystemService(KeyguardManager.class).isDeviceLocked();
  }
  boolean held(){return cpu!=null&&cpu.isHeld();}
  boolean delivering(){return lastPacket!=null;}
  void record(){
    if(!DebugLog.enabled)return;
    PowerManager p=link.app.getSystemService(PowerManager.class);
    int flags=(p.isInteractive()?1:0)|(link.app.getSystemService(KeyguardManager.class).isDeviceLocked()?2:0)|
      (p.isDeviceIdleMode()?4:0)|(optimized(link.app)?0:8)|(held()?16:0)|(restricted(link.app)?32:0);
    DebugLog.record(DebugLog.Step.PHONE_POWER,flags);
  }
  private void hold(int seconds,boolean turn){
    if(!WristService.keeping(link)||!link.permanent()||!link.authorized(Link.ALWAYS)||
        !link.authorized(Main.VOICE_PEER)||link.watchLocked)return;
    if(!turn&&voice&&held())return;
    if(cpu==null){
      cpu=link.app.getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,
        "MicaPocket:WristAssistant");
      cpu.setReferenceCounted(false);
    }
    voice=turn;
    lastPacket=null;
    cpu.acquire(seconds*1000L);
  }
  // An unlock of the watch can require two signed WebSocket handshakes.
  void connecting(){if(link.node.active()&&!link.node.chatReady())hold(24,false);}
  void connected(){if(!voice)release();}
  void capturing(){hold(23,true);record();}
  void asking(){hold(105,true);}
  void playing(int samples){if(voice)hold(Math.min(60,samples/16000)+12,true);}
  void ending(byte[] frame){if(voice)lastPacket=frame;}
  void written(byte[] frame){if(frame!=null&&frame==lastPacket)release();}
  void release(){
    lastPacket=null;voice=false;
    if(held())cpu.release();
  }
}
