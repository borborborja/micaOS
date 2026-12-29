package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.content.pm.ServiceInfo;
import android.hardware.usb.*;
import android.os.*;
import java.io.IOException;
import java.lang.ref.WeakReference;
import java.util.UUID;

/** A confirmed one-shot transfer. It is never restarted or replayed after
 * process death. The activity can be recreated without losing the port. */
public final class UsbService extends Service {
  private static final String CHANNEL="mica-usb";
  private static final int NOTICE=38;
  private static final class Job {
    final UsbDevice device;
    final UsbFirmware firmware;
    final EspUsb.Mode mode;
    final String id=UUID.randomUUID().toString();
    Job(UsbDevice d,UsbFirmware fw,EspUsb.Mode m){device=d;firmware=fw;mode=m;}
  }
  private static Job active;
  private static WeakReference<UsbInstall> observer=new WeakReference<>(null);
  static String message="";
  static int progress;
  static boolean success;
  static boolean busy(){return active!=null;}
  static void acknowledge(){
    if(busy())return;
    message="";progress=0;success=false;
  }
  static void bind(UsbInstall view){observer=new WeakReference<>(view);}
  static void detach(UsbInstall view){if(observer.get()==view)observer.clear();}
  static void start(Context c,UsbDevice device,UsbFirmware fw,EspUsb.Mode mode){
    if(active!=null)return;
    DebugLog.init(c);
    DebugLog.record(DebugLog.Step.USB,mode.ordinal());
    active=new Job(device,fw,mode);
    message="Preparant l’actualització…";progress=0;success=false;
    try{c.startForegroundService(new Intent(c,UsbService.class).setAction(active.id));}
    catch(RuntimeException e){DebugLog.record(DebugLog.Step.USB_FAILURE,0);active=null;message="Obre l’app i torna a donar accés a la Mica.";}
    refresh();
  }
  private static void refresh(){
    UsbInstall v=observer.get();
    if(v!=null)v.render();
  }
  private final Handler main=new Handler(Looper.getMainLooper());
  private boolean started;
  @Override public IBinder onBind(Intent intent){return null;}
  private Notification notice(){
    PendingIntent open=PendingIntent.getActivity(this,NOTICE,new Intent(this,UsbInstall.class)
      .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP|Intent.FLAG_ACTIVITY_SINGLE_TOP),
      PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
    return new Notification.Builder(this,CHANNEL).setSmallIcon(getApplicationInfo().icon)
      .setContentTitle("Mica · Instal·lació per USB").setContentText(message)
      .setOngoing(true).setOnlyAlertOnce(true).setContentIntent(open)
      .setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE)
      .setProgress(100,progress,false).build();
  }
  @Override public int onStartCommand(Intent intent,int flags,int startId){
    final Job job=active;
    if(started)return START_NOT_STICKY;
    if(intent==null||job==null||!job.id.equals(intent.getAction())){stopSelf(startId);return START_NOT_STICKY;}
    started=true;
    try{
      getSystemService(NotificationManager.class).createNotificationChannel(
          new NotificationChannel(CHANNEL,"Actualització per USB",NotificationManager.IMPORTANCE_LOW));
      startForeground(NOTICE,notice(),ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
      new Thread(()->transfer(job),"MicaUsb").start();
    }catch(RuntimeException e){finish(job,false,"No es pot iniciar la instal·lació. Revisa el permís USB.");}
    return START_NOT_STICKY;
  }
  private void update(Job job,int percent,String text){
    if(active!=job)return;
    message=text;progress=percent;refresh();
    if(percent%5==0)try{getSystemService(NotificationManager.class).notify(NOTICE,notice());}
      catch(RuntimeException ignored){}
  }
  private void finish(Job job,boolean ok,String text){
    if(job!=active)return;
    if(ok)DebugLog.record(DebugLog.Step.USB,3);else DebugLog.record(DebugLog.Step.USB_FAILURE,progress);
    active=null;started=false;success=ok;message=text;if(ok)progress=100;
    stopForeground(STOP_FOREGROUND_REMOVE);stopSelf();refresh();
  }
  private void transfer(Job job){
    PowerManager.WakeLock wake=null;
    EspUsb client=null;
    try{
      wake=getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK,"Mica:PocketUsb");
      wake.acquire(15*60*1000L);
      UsbManager manager=getSystemService(UsbManager.class);
      UsbDevice now=UsbPort.find(manager);
      if(now.getDeviceId()!=job.device.getDeviceId() || !now.getDeviceName().equals(job.device.getDeviceName()))
        throw new IOException("La placa ha canviat. Torna a connectar-la.");
      try(UsbPort port=new UsbPort(manager,now)){
        client=new EspUsb(port,(p,s)->main.post(()->update(job,p,s)));
        client.install(job.firmware,job.mode);
      }
      main.post(()->finish(job,true,job.mode==EspUsb.Mode.FORMAT?
          "Sistema escrit. La Mica el comprovarà abans de formatar. Mantén el cable connectat fins que vegis «Rellotge formatat» i torni l’esfera. Després, torna a vincular la Mica.":
          "Escriptura verificada. Espera que la Mica arrenqui abans de desconnectar el cable."));
    }catch(IOException|RuntimeException e){
      boolean ok=client!=null && client.verified();
      String detail=e instanceof IOException?e.getMessage():"Revisa el cable de dades i el permís USB.";
      String text=ok?"Escriptura verificada. Reinicia la Mica amb PWR."+
        (job.mode==EspUsb.Mode.FORMAT?" Espera que el rellotge confirmi el format.":""):detail+
        (client!=null&&client.wrote()?(job.mode==EspUsb.Mode.FORMAT?
          " Comprova l’estat de la Mica. El format podria haver començat.":" Torna a comprovar la placa abans de repetir."):" No s’ha escrit res.");
      main.post(()->finish(job,ok,text));
    }finally{if(wake!=null && wake.isHeld())wake.release();}
  }
}
