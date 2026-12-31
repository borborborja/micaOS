package cat.micaos.pocket;

import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.SharedPreferences;
import android.os.*;
import android.util.Base64;
import java.security.MessageDigest;
import java.util.*;

/** Main-thread owner of the optional local path. BLE remains usable until
 * a mutually authenticated socket has offered the saved watch. */
final class LanClient {
  private static final String PEER="dockPeer",PIN="dockPin",ENABLED="dockEnabled";
  final Handler main=new Handler(Looper.getMainLooper());
  final Link link;
  private final SharedPreferences prefs;
  private LanSession candidate,route;
  private boolean joining,watching;
  private int attempts,revision,phase=-1;
  private long defer,activity;
  private BluetoothLeScanner scanner;
  private final Runnable probe=this::probe;
  private final Runnable expired=()->fail("Sense confirmació. Desbloqueja la Mica i torna-hi.");
  private final Runnable lost=this::lost;
  private byte[] enrolling;
  private int pending=-1;
  int level=50,flags,battery=-1,zone,trustedCount;
  boolean supported,enabled;
  String error="";
  LanClient(Link link){this.link=link;prefs=link.prefs;}
  boolean active(){return route!=null;}
  boolean switching(){return joining;}
  boolean saving(){return pending!=-1;}
  boolean allowed(){
    return Link.allowed(prefs.getString(PEER,""),prefs.getString("paired","")) &&
      prefs.contains(PIN);
  }
  boolean automatic(){return allowed() && prefs.getBoolean(ENABLED,false);}
  boolean paired(){return allowed() && (flags&2)!=0;}
  boolean first(){return (flags&8)==0;}
  String detail(){
    if(!error.isEmpty())return error;
    if(saving())return "Esperant la confirmació de la Mica…";
    if(!supported)return "Actualitza la Mica per activar el control per Wi-Fi.";
    if(!enabled)return "Desactivada. Es manté la prioritat habitual.";
    if((flags&16)==0)return "Activa la Wi-Fi al rellotge.";
    if((flags&32)==0)return "Desa una xarxa Wi-Fi al rellotge.";
    if(!paired())return "Autoritza aquest mòbil per Bluetooth.";
    if(trustedCount==0)return "Marca una Wi-Fi protegida com a Casa o De confiança a Xarxes de la Mica.";
    if((flags&128)==0)return "S’activarà en endollar la Mica.";
    if((flags&1)==0)return battery<0?"Esperant el nivell de bateria.":"Bateria al "+battery+" %. S’activarà al "+level+" %.";
    if((flags&64)!=0 && zone==0)return "Aquesta xarxa només permet internet. Pocket queda per Bluetooth.";
    if((flags&4)==0)return "La Mica es connecta a la Wi-Fi desada…";
    if(active())return zone==2?"Wi-Fi local activa · Casa":"Wi-Fi local activa · Xarxa de confiança";
    if(!first())return "Bluetooth té prioritat. La Wi-Fi està preparada.";
    if(phase==0)return "Connecta el mòbil a la mateixa Wi-Fi que la Mica.";
    if(phase==5)return "Revisa el permís de xarxa local d’Android.";
    if(phase==3)return "No s’ha pogut verificar la Mica per Wi-Fi. Revisa l’autorització local.";
    if(phase==1 || phase==2)return "Comprova que tots dos sou a la mateixa Wi-Fi i que el router permet la comunicació entre dispositius.";
    return "Wi-Fi preparada. Connecta el mòbil a la mateixa xarxa.";
  }
  private void changed(){if(link.ui!=null)link.ui.linkChanged();}
  void apply(boolean on,int min){
    if(saving() || !supported || !link.connected || link.watchLocked || min<0 || min>100)return;
    error="";pending=(on?128:0)|min;
    main.postDelayed(expired,20000);
    changed();
    if(on && !paired()){
      if(active()){fail("Torna a connectar per Bluetooth per autoritzar el mòbil.");return;}
      int id=++revision;
      String peer=link.peer();
      new Thread(()->{
        try{
          LanTls.Client client=LanKey.get(true);
          byte[] certificate=client.leaf.getEncoded(),hash=LanTls.pin(client.leaf);
          if(certificate.length==0 || certificate.length>512)throw new IllegalArgumentException();
          main.post(()->{
            if(id!=revision || !saving())return;
            if(!link.connected || link.watchLocked || active() || !peer.equals(link.peer())){
              fail("Connecta per Bluetooth amb la Mica desbloquejada.");return;
            }
            enrolling=hash;
            for(int offset=0;offset<certificate.length;offset+=165)
              link.localFrame(LanTls.enrollment(certificate,min,offset));
          });
        }catch(Exception e){main.post(()->{if(id==revision)fail("No s’ha pogut preparar la clau del mòbil.");});}
      },"mica-lan-key").start();
    }else link.localFrame(new byte[]{'&','=',(byte)pending});
  }
  void revoke(){
    if(!supported || !link.connected || link.watchLocked || saving())return;
    pending=256;error="";main.postDelayed(expired,16000);
    link.localFrame(new byte[]{'&','-'});
    changed();
  }
  private void clearPending(){
    ++revision;main.removeCallbacks(expired);pending=-1;enrolling=null;
  }
  private void fail(String why){
    clearPending();error=why;link.cancelLocalFrames();changed();
  }
  private void forget(){
    prefs.edit().remove(PEER).remove(PIN).remove(ENABLED).apply();
    new Thread(LanKey::remove,"mica-lan-forget").start();
  }
  void replaced(){stop();forget();}
  void written(byte[] frame,int status){
    if(status!=0){
      if(saving())fail("La Mica ha rebutjat el canvi. Desbloqueja-la i torna-hi.");
      return;
    }
    // Disabling or raising the threshold can close the local path before
    // the next status report. Stop probing immediately on an acknowledged
    // opt-out. Reconcile all settings from the next watch report.
    if(frame.length==2 && frame[1]=='-')forget();
    if(frame.length==3 && frame[1]=='=' && frame[2]>=0)prefs.edit().putBoolean(ENABLED,false).apply();
  }
  void receive(byte[] b){
    if(b.length==98 && b[1]=='K' && enrolling!=null && !active() && !link.peer().isEmpty()){
      if(!MessageDigest.isEqual(enrolling,Arrays.copyOfRange(b,2,34))){
        fail("No s’ha pogut confirmar el mòbil.");return;
      }
      String peer=link.peer(),pin=Base64.encodeToString(Arrays.copyOfRange(b,34,66),Base64.NO_WRAP);
      byte[] secret=Arrays.copyOfRange(b,66,98);
      Arrays.fill(b,66,98,(byte)0);
      int id=revision;
      new Thread(()->{
        try{
          LanKey.saveBeacon(secret);
          main.post(()->{
            if(id!=revision || !peer.equals(link.peer()) || active())return;
            prefs.edit().putString(PEER,peer).putString(PIN,pin).apply();
            enrolling=null;link.send("&?");
          });
        }catch(Exception e){main.post(()->{if(id==revision)fail("No s’ha pogut desar la clau local.");});}
        finally{Arrays.fill(secret,(byte)0);}
      },"mica-lan-authorize").start();
      return;
    }
    if(b.length!=10 || b[1]!='S' || (b[2]&127)>100)return;
    supported=true;
    level=b[2]&127;enabled=b[2]<0;flags=b[3]&255;battery=b[9]&255;
    if(battery>100)battery=-1;
    zone=b[4]&255;trustedCount=b[5]&255;
    boolean saved=(b[2]&255)==pending || (pending==256 && (flags&2)==0);
    if(b[8]!=0){
      if(saving())fail("No s’ha pogut activar o desar la Wi-Fi. Revisa la Mica.");
      else error="Revisa la Wi-Fi i l’espai de la Mica.";
    }else if(saved && enrolling==null){clearPending();error="";}
    if(!saving() && allowed()){
      if((flags&2)==0)forget();
      else{
        prefs.edit().putBoolean(ENABLED,enabled).apply();
      }
    }
    changed();
    if(active())preferBluetooth(!first());
    else if(automatic())seek(1000);
  }
  void resetReport(){
    clearPending();supported=enabled=false;error="";level=50;flags=zone=trustedCount=0;battery=-1;
  }
  void touched(){activity=SystemClock.elapsedRealtime();}
  private boolean idle(){
    return !saving() && link.idleForSwitch() && SystemClock.elapsedRealtime()-activity>=1800;
  }
  void seek(long delay){
    main.removeCallbacks(probe);
    if(automatic() && !joining && !active() && link.autoResume())
      main.postDelayed(probe,Math.max(delay,defer-SystemClock.elapsedRealtime()));
  }
  private void probe(){
    if(!automatic() || candidate!=null || !link.autoResume())return;
    if(link.radioOff && bluetoothOn()){link.retryPeer();return;}
    if(link.connected || link.limited()){
      if(!first() || (flags&4)==0)return;
      if(!idle()){seek(3000);return;}
    }
    try{
      byte[] pin=Base64.decode(prefs.getString(PIN,""),Base64.NO_WRAP);
      if(pin.length!=32)return;
      candidate=new LanSession(this,prefs.getString(PEER,""),pin);
      new Thread(candidate,"mica-lan-rx").start();
    }catch(IllegalArgumentException corrupt){forget();}
  }
  void offer(LanSession socket,boolean bluetoothFirst){
    if(candidate!=socket || !automatic() || !socket.address.equals(prefs.getString(PEER,"")) ||
       !link.autoResume() || !bondValid() ||
       ((link.connected || link.limited()) && (bluetoothFirst || !idle())) || !link.canYield()){
      socket.close();return;
    }
    joining=true;
    link.beginWifi();
    socket.accept();
  }
  void granted(LanSession socket,boolean bluetoothFirst){
    if(candidate!=socket || !joining || !automatic() || !link.autoResume() || !bondValid()){
      socket.close();return;
    }
    joining=false;route=socket;attempts=0;phase=-1;
    link.wifiReady();
    preferBluetooth(bluetoothFirst);
  }
  boolean send(byte[] data){
    if(route==null || !route.write(data)){main.post(lost);return false;}
    main.removeCallbacks(lost);main.postDelayed(lost,9500);
    return true;
  }
  void incoming(LanSession socket,byte[] frame){
    if(socket!=route)return;
    switch(frame[0]){
      case 'A':main.removeCallbacks(lost);link.written(null,frame[1]&255);break;
      case 'N':link.notified(Arrays.copyOfRange(frame,1,frame.length));break;
      case 'P':
        if(!bondValid()){link.forgotten();return;}
        preferBluetooth(frame[1]!=0);
        break;
    }
  }
  void ended(LanSession socket,int reason){
    if(socket!=candidate)return;
    if(phase!=reason){
      phase=reason;
      DebugLog.record(DebugLog.Step.LAN_STATE,reason);
      if(!active() && !joining)changed();
    }
    candidate=null;
    if(active() || joining){lost();return;}
    seek(Math.min(30000,2000L<<Math.min(4,attempts++)));
  }
  private void lost(){
    if(!active() && !joining)return;
    stop();
    defer=SystemClock.elapsedRealtime()+2500;
    link.retryPeer();
  }
  void stop(){
    main.removeCallbacks(probe);main.removeCallbacks(lost);
    main.removeCallbacks(returnBle);
    preferBluetooth(false);
    if(candidate!=null)candidate.close();
    candidate=route=null;joining=false;attempts=0;phase=-1;
    resetReport();
  }
  private BluetoothAdapter adapter(){return link.app.getSystemService(BluetoothManager.class).getAdapter();}
  private boolean bluetoothOn(){
    try{return adapter()!=null && adapter().isEnabled();}catch(RuntimeException ignored){return false;}
  }
  private boolean bondValid(){
    try{
      BluetoothAdapter a=adapter();
      return a!=null && (!a.isEnabled() || a.getRemoteDevice(prefs.getString(PEER,"")).getBondState()==BluetoothDevice.BOND_BONDED);
    }catch(RuntimeException ex){return false;}
  }
  private final Runnable returnBle=this::backToBluetooth;
  private void backToBluetooth(){
    if(!active() || !watching || !idle() || !bluetoothOn() || !bondValid())return;
    stop();
    defer=SystemClock.elapsedRealtime()+15000;
    link.retryPeer();
  }
  private final ScanCallback nearby=new ScanCallback(){
    @Override public void onScanResult(int type,ScanResult result){
      if(!watching || !result.getDevice().getAddress().equals(prefs.getString(PEER,"")))return;
      main.removeCallbacks(returnBle);main.post(returnBle);
    }
    @Override public void onScanFailed(int code){watching=false;scanner=null;}
  };
  // Only watch for this specific bonded device when the watch explicitly
  // prefers Bluetooth. Keep the LAN session until a matching advertisement.
  private void preferBluetooth(boolean prefer){
    try{
      if(!prefer || !active() || !bluetoothOn()){
        if(scanner!=null)scanner.stopScan(nearby);
        scanner=null;watching=false;
      }else if(!watching){
        scanner=adapter().getBluetoothLeScanner();
        if(scanner==null)return;
        ScanFilter target=new ScanFilter.Builder().setDeviceAddress(route.address).setServiceUuid(new ParcelUuid(Link.SERVICE)).build();
        scanner.startScan(Collections.singletonList(target),
            new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_POWER).build(),nearby);
        watching=true;
      }
    }catch(RuntimeException e){scanner=null;watching=false;}
  }
}
