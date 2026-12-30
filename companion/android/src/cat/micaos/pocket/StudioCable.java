package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.hardware.usb.*;
import android.widget.*;
import java.io.IOException;
import java.util.UUID;
import java.util.concurrent.*;
import java.util.function.Consumer;
import org.json.JSONArray;

/** One explicit choice of cable for a workshop window, independent of BLE.
 * Never redirect a partial transaction or a review to a different device. */
final class StudioCable {
  private final Main ui;
  private final UsbManager manager;
  private final String grant;
  private final ExecutorService io=Executors.newSingleThreadExecutor();
  private final Runnable changed;
  private final Button button;
  private UsbDevice attached;
  private volatile StudioSerial port;
  private boolean closed,opening,wantsUsb;
  private int generation;

  private void explain(String message){
    if(!closed)Toast.makeText(ui,message,Toast.LENGTH_LONG).show();
  }
  private final BroadcastReceiver receiver=new BroadcastReceiver(){
    @Override public void onReceive(Context c,Intent intent){
      if(attached==null||closed)return;
      if(grant.equals(intent.getAction())&&opening){
        if(manager.hasPermission(attached))connect();
        else failed("Permet l’accés al dispositiu USB per enviar-hi contingut.");
      }else if(UsbManager.ACTION_USB_DEVICE_DETACHED.equals(intent.getAction())){
        UsbDevice d=intent.getParcelableExtra(UsbManager.EXTRA_DEVICE,UsbDevice.class);
        if(d!=null&&d.getDeviceId()==attached.getDeviceId())failed("S’ha desconnectat el cable USB.");
      }
    }
  };
  StudioCable(Main activity,Button pick,Runnable onChange){
    ui=activity;button=pick;changed=onChange;
    manager=ui.getSystemService(UsbManager.class);
    grant=ui.getPackageName()+".STUDIO_"+UUID.randomUUID();
    IntentFilter filter=new IntentFilter(grant);
    filter.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
    ui.registerReceiver(receiver,filter,Context.RECEIVER_NOT_EXPORTED);
    update();
  }
  boolean active(){return port!=null;}
  // Keep the user's choice on permission denial, detach and failed discovery.
  // A retry must never silently use the radio, possibly on a different watch.
  boolean wired(){return wantsUsb;}
  private void update(){
    button.setText(active()?"USB ✓":opening?"…":wired()?"USB !":"USB");
    button.setContentDescription(active()?"Connexió USB activa. Canvia de connexió":opening?
      "Connectant per USB":wired()?"Sense connexió USB. Torna-ho a provar o canvia de canal":"Envia per cable USB");
    button.setEnabled(!opening);
  }
  void choose(){
    if(opening||closed)return;
    if(wired()){
      new AlertDialog.Builder(ui).setTitle("Connexió del catàleg i del taller")
          .setMessage(active()?"S’està utilitzant el cable.":"El cable s’ha desconnectat. Torna a connectar-lo o canvia de canal.")
          .setNegativeButton("Bluetooth o Wi-Fi",(d,w)->{disconnect();wantsUsb=false;attached=null;update();changed.run();})
          .setPositiveButton(active()?"Continua per USB":"Torna-ho a provar",(d,w)->{if(!active())request();})
          .show();
    }else request();
  }
  private void request(){
    wantsUsb=true;
    if(UsbService.busy()){failed("Espera que acabi l’actualització.");return;}
    try{
      UsbDevice found=UsbPort.find(manager);
      attached=found;
      opening=true;update();
      changed.run();
      if(manager.hasPermission(found)){connect();return;}
      PendingIntent result=PendingIntent.getBroadcast(ui,found.getDeviceId(),
          new Intent(grant).setPackage(ui.getPackageName()),PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
      manager.requestPermission(found,result);
    }catch(IOException e){failed(e.getMessage());}
    catch(RuntimeException e){failed("Android no ha pogut obrir el port USB.");}
  }
  private void connect(){
    final UsbDevice selected=attached;
    final int ticket=++generation;
    io.execute(()->{
      StudioSerial candidate=null;
      try{
        if(UsbService.busy()||UsbPort.find(manager).getDeviceId()!=selected.getDeviceId())throw new IOException();
        candidate=new StudioSerial(new UsbPort(manager,selected));
        candidate.open();
        final StudioSerial ready=candidate;
        ui.runOnUiThread(()->{
          if(closed||ticket!=generation){release(ready);return;}
          port=ready;opening=false;update();changed.run();
          explain("USB connectat. Confirma la instal·lació a la Mica.");
        });
      }catch(IOException|RuntimeException e){
        release(candidate);
        ui.runOnUiThread(()->{if(!closed&&ticket==generation)failed(problem(e));});
      }
    });
  }
  private static String problem(Exception e){
    return e instanceof IOException&&e.getMessage()!=null?e.getMessage():"No hi ha connexió USB. Revisa el cable i desbloqueja la Mica.";
  }
  private static void release(StudioSerial old){
    try{if(old!=null)old.close();}catch(IOException|RuntimeException ignored){}
  }
  private void disconnect(){
    ++generation;
    StudioSerial old=port;
    port=null;opening=false;
    if(old!=null)io.execute(()->release(old));
  }
  private void failed(String reason){
    if(closed)return;
    disconnect();update();changed.run();explain(reason);
  }
  // Serialize all port I/O on one worker, including disposal. Android's
  // main thread handles the grant, the WebView and the connection switch.
  void exchange(String nonce,byte[][] frames,Consumer<Object> success,Consumer<String> error){
    final StudioSerial link=port;
    if(closed||link==null){error.accept("Torna a connectar el cable.");return;}
    io.execute(()->{
      try{
        Object reply=Boolean.TRUE;
        if(frames!=null){
          for(int i=0;i<frames.length;){
            if(link!=port)throw new IOException();
            if(frames.length==1)link.send(frames[i++]);
            else i=link.chunks(frames,i);
          }
        }else{
          JSONArray lines=new JSONArray();
          for(int i=0;i<24&&link==port;++i){
            String line=link.read(nonce);
            if(line.isEmpty())break;
            lines.put(line);
            if("!+=?".indexOf(line.charAt(9))>=0)break;
          }
          reply=lines;
        }
        final Object result=reply;
        ui.runOnUiThread(()->{
          if(link==port)success.accept(result);
          else error.accept("Ha canviat la connexió USB.");
        });
      }catch(IOException|RuntimeException e){
        ui.runOnUiThread(()->{
          String message=problem(e);
          error.accept(message);
          if(link==port)failed(message);
        });
      }
    });
  }
  void close(){
    if(closed)return;
    closed=true;ui.unregisterReceiver(receiver);
    disconnect();io.shutdown();
  }
}
