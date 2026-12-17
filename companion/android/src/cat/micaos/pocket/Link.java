package cat.micaos.pocket;

import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelUuid;
import android.os.SystemClock;
import java.io.*;
import java.util.*;
import java.util.zip.CRC32;
import static java.nio.charset.StandardCharsets.UTF_8;

final class Link implements AgendaSync.Sink {
  static final UUID SERVICE=id(0),WRITE=id(1),NOTIFY=id(2);
  static final UUID CCC=UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
  static UUID id(int last){return UUID.fromString("818fc000-7191-4918-b703-491a2a69010"+last);}
  private final Handler main=new Handler(Looper.getMainLooper());
  final Main ui;
  private BluetoothGatt gatt;
  private BluetoothGattCharacteristic input;
  private BluetoothLeScanner scanner;
  private final ArrayDeque<byte[]> outgoing=new ArrayDeque<>();
  private boolean writing,requesting,authenticating,archiveOnly;
  private byte[] currentWrite,endCalendar;
  private byte[] studioFrame;
  private java.util.function.Consumer<Boolean> studioAck;
  // Exactly one workshop part in flight. Binary blocks cannot go through send(String).
  void studio(byte[] frame,java.util.function.Consumer<Boolean> ack) {
    if(!connected||frame.length<10||frame.length>172||frame[0]!='@'||
        outgoing.size()>=64||studioFrame!=null||turn!=null||stream!=null){ack.accept(false);return;}
    studioFrame=frame;studioAck=ack;enqueue(frame);
  }
  private void studioComplete(boolean success){
    java.util.function.Consumer<Boolean> listener=studioAck;
    studioAck=null;studioFrame=null;
    if(listener!=null)listener.accept(success);
  }
  void cancelStudio(String id){
    if(studioFrame!=null){outgoing.remove(studioFrame);studioComplete(false);}
    if(connected && id.matches("[a-f0-9]{8}") && outgoing.size()<64)enqueue(("@X"+id).getBytes(UTF_8));
  }
  private String authenticated="";
  private boolean fullCalendar;
  private final java.util.ArrayDeque<byte[]> calendarFrames=new java.util.ArrayDeque<>();
  @Override public boolean extended(){return fullCalendar;}
  private Runnable done,rejected;
  public String peer(){return connected?authenticated:"";}
  // Keep the limited channel out of the regular link and authorizations.
  String archivePeer(){return (connected||archiveOnly)?authenticated:"";}
  void archiveReply(String reply){
    if(!archivePeer().isEmpty()&&reply.startsWith("^")&&reply.length()<=100)enqueue(reply.getBytes(UTF_8));
  }
  static boolean allowed(String peer,String approved){return !peer.isEmpty() && peer.equals(approved);}
  boolean authorized(String option){return allowed(peer(),ui.prefs.getString(option,""));}
  void clearAlerts() {
    outgoing.removeIf(d->d[0]=='N'||d[0]=='R');
    if(connected){outgoing.addFirst(new byte[]{'N','-'});drain();}
  }
  private static boolean calendarFrame(byte[] d){return d.length>1&&(d[0]=='C'||(d[0]=='E'&&d[1]=='+'));}
  public void flushCalendar(boolean clear){
    calendarFrames.clear();endCalendar=null;done=rejected=null;
    main.removeCallbacks(calendarTimeout);
    if(clear && connected){outgoing.addFirst(new byte[]{'C'});drain();}
  }
  private final Runnable calendarTimeout=()->{
    Runnable failure=rejected;flushCalendar(false);
    if(failure!=null)failure.run();
  };
  public void calendar(List<String> batch,Runnable ok,Runnable error){
    flushCalendar(false);
    if(!connected || outgoing.size()>64 || batch.isEmpty() || batch.size()>(fullCalendar?98:12)){error.run();return;}
    ArrayList<byte[]> messages=new ArrayList<>();
    for(String line:batch){
      byte[] data=line.getBytes(UTF_8);
      if(data.length>172 || !calendarFrame(data)){error.run();return;}
      messages.add(data);
    }
    done=ok;rejected=error;endCalendar=messages.get(messages.size()-1);
    calendarFrames.addAll(messages);
    main.postDelayed(calendarTimeout,batch.size()>12?55000:20000);
    drain();
  }
  private int generation;
  private long reconnectUntil,handoverUntil;
  private boolean wifiHandover;
  private int attempts;
  static int retryDelay(int status,boolean keeping,boolean bonded,long remaining,int attempt){
    if(!keeping||!bonded||status==19||status==22||remaining<4000||attempt<0||attempt>=7)return 0;
    int wait=Math.min(30000,2000<<Math.min(4,attempt));
    return remaining>wait+2000?wait:0;
  }
  static int archiveRetry(boolean bonded,long remaining,int attempt){
    if(!bonded||attempt<0||attempt>=19||remaining<4000)return 0;
    int wait=Math.min(30000,3000<<Math.min(4,attempt));
    return remaining>wait+2000?wait:0;
  }
  private void lost(BluetoothGatt old,int status,String message){
    if(old==null||old!=gatt||!WristService.keeping(this)){close(message);return;}
    BluetoothDevice device=old.getDevice();
    boolean own=false;
    try{own=device.getAddress().equals(ui.prefs.getString("paired","")) &&
      device.getBondState()==BluetoothDevice.BOND_BONDED;}catch(SecurityException ignored){}
    long now=SystemClock.elapsedRealtime();
    if(connected||archiveOnly){
      wifiHandover=now<handoverUntil;handoverUntil=0;
      reconnectUntil=now+(wifiHandover?600000:145000);attempts=0;
    }
    int delay=wifiHandover?archiveRetry(own,reconnectUntil-now,attempts++):
      retryDelay(status,true,own,reconnectUntil-now,attempts++);
    if(delay==0){close(message);return;}
    reset(wifiHandover?"La Mica està fent una còpia per Wi-Fi. Es reprendrà el Bluetooth.":"Enllaç interromput. Tornant a connectar la Mica…");
    int id=generation;
    main.postDelayed(()->{
      if(generation!=id)return;
      if(!WristService.keeping(this)||SystemClock.elapsedRealtime()>=reconnectUntil){close(message);return;}
      try{
        if(device.getBondState()!=BluetoothDevice.BOND_BONDED){close(message);return;}
        gatt=device.connectGatt(ui,false,callback,BluetoothDevice.TRANSPORT_LE);
        if(gatt==null){close(message);return;}
        main.postDelayed(timeout,14000);
      }catch(RuntimeException ex){close(message);}
    },delay);
  }
  boolean connected;
  private long nextAudio;
  private ByteArrayOutputStream turn;
  private Voice codec;
  private String lang="ca",ext;
  private File pending;
  private FileOutputStream stream;
  private final CRC32 crc=new CRC32();
  private long bytes;
  private int seq;
  private final StringBuilder marks=new StringBuilder();
  private boolean failed;
  private final Runnable timeout=()->{if(!connected)lost(gatt,8,"Sense resposta. Obre Bluetooth a la Mica i torna-hi.");};

  final AutoCopies copies;
  Link(Main ui){this.ui=ui;copies=new AutoCopies(this);}
  private void note(String s){ui.status(s);}
  void close(String reason){
    WristService.stop(this);reconnectUntil=handoverUntil=0;wifiHandover=false;attempts=0;
    reset(reason);
  }
  private void reset(String reason){
    generation++;copies.reset();
    main.removeCallbacksAndMessages(null);
    if(connected)ui.cancelSpeech();
    connected=archiveOnly=writing=requesting=authenticating=false;
    currentWrite=null;authenticated="";fullCalendar=false;studioComplete(false);
    Alerts.end(this);
    outgoing.clear();
    nextAudio=0;
    try{
      if(scanner!=null)scanner.stopScan(scan);
      if(gatt!=null){gatt.disconnect();gatt.close();}
    }catch(SecurityException ignored){}
    gatt=null;input=null;scanner=null;turn=null;
    ui.resetPhone();
    discard();
    note(reason);
  }
  void start(){
    close("Cercant la Mica…");
    BluetoothAdapter adapter=ui.getSystemService(BluetoothManager.class).getAdapter();
    if(adapter==null||!adapter.isEnabled()){note("Activa el Bluetooth del mòbil.");return;}
    scanner=adapter.getBluetoothLeScanner();
    if(scanner==null){note("Bluetooth no disponible");return;}
    try{
      scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()),
          new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(),scan);
      main.postDelayed(timeout,65000);
    }catch(SecurityException e){close("Cal autoritzar els dispositius propers.");}
  }
  final ScanCallback scan=new ScanCallback(){
    @Override public void onScanFailed(int code){main.post(()->close("No es pot iniciar la cerca · "+code));}
    @Override public void onScanResult(int type,ScanResult result){
      if(gatt!=null||scanner==null)return;
      scanner.stopScan(this);scanner=null;
      int session=generation;
      BluetoothDevice device=result.getDevice();
      Runnable pair=()->{
        if(generation!=session)return;
        try{
          note("Vinculant… Escriu al mòbil el PIN de la Mica.");
          gatt=device.connectGatt(ui,false,callback,BluetoothDevice.TRANSPORT_LE);
        }catch(SecurityException ex){close("Revisa el permís de dispositius propers.");}
      };
      if(device.getAddress().equals(ui.prefs.getString("paired",""))&&device.getBondState()==BluetoothDevice.BOND_BONDED)
        pair.run();
      else ui.dialog("Vincula la Mica?", "Comprova que el rellotge mostra el PIN. Identificador Bluetooth "+device.getAddress()+
        ". Només vincula un dispositiu teu.","Vincula",pair);
    }
  };
  private void current(BluetoothGatt g,Runnable task){
    main.post(()->{
      if(gatt!=g)return;
      try{task.run();}catch(SecurityException e){close("Revisa el permís de dispositius propers.");}
    });
  }
  final BluetoothGattCallback callback=new BluetoothGattCallback(){
    @Override public void onConnectionStateChange(BluetoothGatt g,int status,int state){
      current(g,()->{
        if(state==BluetoothProfile.STATE_DISCONNECTED||status!=0)lost(g,status,"Connexió tancada · "+status);
        else if(state==BluetoothProfile.STATE_CONNECTED && !g.requestMtu(247))close("No es pot negociar la mida de paquet.");
      });
    }
    @Override public void onMtuChanged(BluetoothGatt g,int mtu,int status){
      current(g,()->{
        if(status!=0||mtu<177)close("El mòbil necessita MTU 177 o superior.");
        else if(!requesting){requesting=true;if(!g.discoverServices())close("Error de descoberta");}
      });
    }
    @Override public void onServicesDiscovered(BluetoothGatt g,int status){
      current(g,()->{
        BluetoothGattService svc=g.getService(SERVICE);
        if(status!=0||svc==null){close("No s’ha trobat micaOS.");return;}
        input=svc.getCharacteristic(WRITE);
        BluetoothGattCharacteristic output=svc.getCharacteristic(NOTIFY);
        if(input==null||output==null||!g.setCharacteristicNotification(output,true)||output.getDescriptor(CCC)==null||
            g.writeDescriptor(output.getDescriptor(CCC),BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)!=BluetoothStatusCodes.SUCCESS)
          close("No s’han pogut activar les respostes.");
      });
    }
    @Override public void onDescriptorWrite(BluetoothGatt g,BluetoothGattDescriptor d,int status){
      current(g,()->{
        if(status!=0){close("Revisa la vinculació i torna-ho a provar.");return;}
        waitForBond(g);
      });
    }
    @Override public void onCharacteristicWrite(BluetoothGatt g,BluetoothGattCharacteristic c,int status){
      current(g,()->{
        writing=false;
        byte[] sent=currentWrite;currentWrite=null;
        if(sent!=null && sent[0]=='@'){
          if(sent==studioFrame)studioComplete(status==BluetoothGatt.GATT_SUCCESS);
          drain();return;
        }
        if(authenticating && sent!=null && sent.length==2 && sent[0]=='^' && sent[1]=='L'){
          if(status!=BluetoothGatt.GATT_SUCCESS){clockProbe();return;}
          main.removeCallbacks(timeout);authenticating=false;archiveOnly=true;
          authenticated=g.getDevice().getAddress();
          note("Mica bloquejada · Només còpies autoritzades");
          drain();return;
        }
        if(status!=BluetoothGatt.GATT_SUCCESS){
          if(sent!=null && sent[0]=='^'){drain();return;}
          if(sent!=null && sent[0]=='U'){
            ui.wake.failed("Revisa el bloqueig del rellotge i la versió de micaOS.");drain();return;
          }
          if(authenticating){lost(g,8,"Desbloqueja la Mica i revisa la vinculació.");return;}
          if(sent!=null && calendarFrame(sent)){calendarTimeout.run();drain();return;}
          if(sent!=null && (sent[0]=='N'||sent[0]=='R')){
            if(sent[0]=='N' && sent.length==2){close("S’han retirat els avisos i s’ha tancat l’enllaç.");return;}
            drain();return;
          }
          if(rejected!=null)calendarTimeout.run();
          outgoing.clear();studioComplete(false);note("La Mica ha rebutjat la petició. Revisa els permisos i el bloqueig.");
          return;
        }
        if(authenticating && sent!=null && sent[0]=='T'){
          archiveOnly=false;authenticating=false;connected=true;main.removeCallbacks(timeout);reconnectUntil=handoverUntil=0;wifiHandover=false;attempts=0;
          authenticated=g.getDevice().getAddress();
          ui.prefs.edit().putString("paired",authenticated).apply();
          g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH);
          note("Mica connectada · Hora sincronitzada");
          send("^H");send("H?");
          ui.connectedPhone();
        }else if(sent!=null && sent==endCalendar){
          Runnable success=done;flushCalendar(false);
          if(success!=null)success.run();
        }
        drain();
      });
    }
    @Override public void onCharacteristicChanged(BluetoothGatt g,BluetoothGattCharacteristic c,byte[] data){
      current(g,()->{
        if(connected || (archiveOnly && data.length>0 && data[0]=='^'))receive(data);
        else if(archiveOnly && !authenticating && data.length==2 && data[0]=='C' && data[1]=='?'){
          // The watch sends the agenda refresh only after unlocking. Finish
          // the usual clock handshake before allowing any general traffic.
          authenticating=true;main.postDelayed(timeout,14000);clockProbe();
        }
      });
    }
  };
  private void waitForBond(BluetoothGatt g){
    if(g!=gatt)return;
    if(g.getDevice().getBondState()!=BluetoothDevice.BOND_BONDED){
      main.postDelayed(()->waitForBond(g),350);return;
    }
    if(connected||authenticating)return;
    authenticating=true;
    note("Comprovant l’enllaç…");
    if(WristService.keeping(this) && g.getDevice().getAddress().equals(ui.prefs.getString("paired","")))
      enqueue("^L".getBytes(UTF_8));
    else clockProbe();
  }
  private void clockProbe(){
    enqueue(("T"+System.currentTimeMillis()/1000).getBytes(UTF_8));
  }
  void wake(String text){
    if(!connected || text.length()>40 || !text.startsWith("U"))return;
    if(text.startsWith("U-"))outgoing.removeIf(item->item[0]=='U');
    if(text.startsWith("U%"))outgoing.removeIf(item->item.length>1&&item[0]=='U'&&item[1]=='%');
    outgoing.addFirst(text.getBytes(UTF_8));drain();
  }
  void send(String s){
    if(!connected){note("Primer connecta la Mica.");return;}
    byte[] data=s.getBytes(UTF_8);
    if(data.length>172){
      int n=172;
      while(n>0 && (data[n]&192)==128)n--;
      data=Arrays.copyOf(data,n);
    }
    enqueue(data);
  }
  void preview(String words) {
    if(turn==null || failed)return;
    outgoing.removeIf(d->d[0]=='Q');
    send("Q"+words);
  }
  void reply(String text) {
    for(String packet:Voice.answer(text))send(packet);
    send("A"+Alerts.clean(text,110));
  }
  void speak(short[] samples,String words){
    if(!connected)return;
    Voice encoder=new Voice();
    java.util.ArrayDeque<Voice.Page> pages=Voice.pages(words,samples.length);
    if(pages.size()<2)pages.clear();
    for(int i=0;i<samples.length && i<16000*60;i+=320){
      if(!pages.isEmpty()&&i>=pages.peek().offset)send("A"+pages.remove().text);
      enqueue(encoder.pack(samples,i));
    }
    send("D");
  }
  private void enqueue(byte[] data){
    if(outgoing.size()>=3200){close("La cua d’enviament és plena.");return;}
    outgoing.add(data);drain();
  }
  private void drain(){
    if((!connected&&!archiveOnly&&!authenticating)||gatt==null||writing)return;
    java.util.Deque<byte[]> queue=outgoing.isEmpty()?calendarFrames:outgoing;
    if(queue.isEmpty())return;
    byte[] data=queue.peek();
    boolean audio=data[0]=='P';
    long now=SystemClock.uptimeMillis();
    if(audio && now<nextAudio){main.removeCallbacks(next);main.postAtTime(next,nextAudio);return;}
    boolean queued;
    try{
      queued=gatt.writeCharacteristic(input,data,audio?BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE:
        BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)==BluetoothStatusCodes.SUCCESS;
    }catch(SecurityException e){close("Revisa el permís de dispositius propers.");return;}
    if(queued){
      currentWrite=queue.remove();writing=true;
      if(audio)nextAudio=now+20;
    }else main.postDelayed(next,30);
  }
  private final Runnable next=this::drain;
  private void discard(){
    try{if(stream!=null)stream.close();}catch(IOException ignored){}
    if(pending!=null)pending.delete();
    pending=null;stream=null;
  }
  private void receive(byte[] raw) {
    if(raw.length==0)return;
    if(raw[0]=='^'){
      if(raw.length==2&&raw[1]=='W'){
        if(WristService.keeping(this))handoverUntil=SystemClock.elapsedRealtime()+5000;
        note("La Mica pausa el Bluetooth per copiar a WebDAV.");
      }else copies.receive(raw);
      return;
    }
    String payload=raw[0]=='V'||raw[0]=='O'?"":new String(raw,1,raw.length-1,UTF_8);
    try {
      switch(raw[0]){
        case '@':if(ui.workshop!=null&&raw.length<=143)ui.workshop.line("@"+payload);break;
        case 'U':ui.wake.packet(payload);break;
        case 'C':
          if(payload.equals(":96")&&!fullCalendar){fullCalendar=true;ui.schedule.unlocked();}
          else if(payload.equals("?"))ui.schedule.unlocked();
          break;
        case 'H':
          Appearance value=Appearance.parse("H"+payload);
          if(value!=null)ui.profile(value);
          break;
        case 'B':
          outgoing.removeIf(d->d[0]=='P'||d[0]=='D'||d[0]=='A'||d[0]=='Q'||d[0]=='Z');
          if(!payload.matches("(ca|it|en|es)T?"))throw new IOException();
          lang=payload.substring(0,2);
          ui.startListening(lang,payload.length()==3);
          turn=new ByteArrayOutputStream();codec=new Voice();failed=false;note("Escoltant…");break;
        case 'V':
          ByteArrayOutputStream part=new ByteArrayOutputStream(640);
          if(failed||turn==null||turn.size()>=15*32000 || !codec.unpack(raw,part))failed=true;
          else {byte[] block=part.toByteArray();turn.write(block);ui.listen(block);}
          break;
        case 'F':
          outgoing.removeIf(d->d[0]=='Q');
          if(!failed && turn!=null && turn.size()>3200)ui.recognize(turn.toByteArray(),lang,true);
          else {ui.cancelSpeech();send("AXarxa inestable o àudio massa curt");send("D");}
          turn=null;break;
        case 'L':ui.remoteNote(payload);break;
        case 'G':
          if(!payload.equals("wav")&&!payload.equals("ogg"))throw new IOException();
          discard();ext=payload;seq=0;bytes=0;crc.reset();marks.setLength(0);
          pending=File.createTempFile("audio-",".part",ui.getCacheDir());
          stream=new FileOutputStream(pending);note("Transferint la nota…");break;
        case 'M':case 'O':
          if(raw.length<2||stream==null||raw[1]!=(byte)seq++)throw new IOException();
          if(raw[0]=='M'){
            if(marks.length()>500000)throw new IOException();
            marks.append(new String(raw,2,raw.length-2,UTF_8));
          }else{
            if((bytes+=raw.length-2)>18000000)throw new IOException();
            stream.write(raw,2,raw.length-2);crc.update(raw,2,raw.length-2);
          }
          break;
        case 'Z':
          if(stream==null || !payload.equals(bytes+","+String.format(Locale.ROOT,"%08x",crc.getValue())))throw new IOException();
          stream.close();stream=null;
          ui.importNote(pending,ext,marks.toString());pending=null;
          break;
        case 'W':ui.forecast(payload);break;
        case 'J':ui.decision(payload,true);break;
        case 'K':ui.reading(payload);break;
        case 'R':Alerts.reject(payload);break;
        case 'I':
          outgoing.removeIf(d->d[0]=='P'||d[0]=='D'||d[0]=='A'||d[0]=='Q'||d[0]=='Z');
          turn=null;ui.cancelSpeech();note("Conversa aturada");break;
        case 'X':
          if(payload.equals("voice")){turn=null;ui.cancelSpeech();note("Error d’àudio a la Mica.");break;}
          throw new IOException();
      }
    }catch(IOException e){discard();note("Transferència interrompuda. Torna-ho a provar.");}
  }
}
