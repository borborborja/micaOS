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

final class Link {
  static final UUID SERVICE=id(0),WRITE=id(1),NOTIFY=id(2);
  static final UUID CCC=UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
  static UUID id(int last){return UUID.fromString("818fc000-7191-4918-b703-491a2a69010"+last);}
  private final Handler main=new Handler(Looper.getMainLooper());
  final Main ui;
  private BluetoothGatt gatt;
  private BluetoothGattCharacteristic input;
  private BluetoothLeScanner scanner;
  private final ArrayDeque<byte[]> outgoing=new ArrayDeque<>();
  private boolean writing,requesting,authenticating;
  private int generation;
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
  private final Runnable timeout=()->{if(!connected)close("Sense resposta. Obre Bluetooth a la Mica i torna-hi.");};

  Link(Main ui){this.ui=ui;}
  private void note(String s){ui.status(s);}
  void close(String reason){
    generation++;
    ui.resetPhone();
    main.removeCallbacksAndMessages(null);
    if(connected)ui.cancelSpeech();
    connected=writing=requesting=authenticating=false;
    outgoing.clear();
    nextAudio=0;
    try{
      if(scanner!=null)scanner.stopScan(scan);
      if(gatt!=null){gatt.disconnect();gatt.close();}
    }catch(SecurityException ignored){}
    gatt=null;input=null;scanner=null;turn=null;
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
  private void current(BluetoothGatt g,Runnable task){main.post(()->{if(gatt==g)task.run();});}
  final BluetoothGattCallback callback=new BluetoothGattCallback(){
    @Override public void onConnectionStateChange(BluetoothGatt g,int status,int state){
      current(g,()->{
        if(state==BluetoothProfile.STATE_DISCONNECTED||status!=0)close("Connexió tancada · "+status);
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
        if(status!=BluetoothGatt.GATT_SUCCESS){
          if(authenticating){close("Desbloqueja la Mica i revisa la vinculació.");return;}
          outgoing.clear();note("La Mica ha rebutjat la petició. Revisa els permisos i el bloqueig.");
          return;
        }
        if(authenticating){
          authenticating=false;connected=true;main.removeCallbacks(timeout);
          ui.prefs.edit().putString("paired",g.getDevice().getAddress()).apply();
          g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH);
          note("Mica connectada · Hora sincronitzada");
        }
        drain();
      });
    }
    @Override public void onCharacteristicChanged(BluetoothGatt g,BluetoothGattCharacteristic c,byte[] data){
      current(g,()->{if(connected)receive(data);});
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
    enqueue(("T"+System.currentTimeMillis()/1000).getBytes(UTF_8));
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
    if((!connected&&!authenticating)||gatt==null||writing||outgoing.isEmpty())return;
    byte[] data=outgoing.peek();
    boolean audio=data[0]=='P';
    long now=SystemClock.uptimeMillis();
    if(audio && now<nextAudio){main.removeCallbacks(next);main.postAtTime(next,nextAudio);return;}
    boolean queued=gatt.writeCharacteristic(input,data,audio?BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE:
      BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)==BluetoothStatusCodes.SUCCESS;
    if(queued){
      outgoing.remove();writing=true;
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
    String payload=raw[0]=='V'||raw[0]=='O'?"":new String(raw,1,raw.length-1,UTF_8);
    try {
      switch(raw[0]){
        case 'H':
          Appearance value=Appearance.parse("H"+payload);
          if(value!=null)ui.profile(value);
          break;
        case 'B':
          outgoing.removeIf(d->d[0]=='P'||d[0]=='D'||d[0]=='A'||d[0]=='Q'||d[0]=='Z');
          ui.startListening(payload);
          turn=new ByteArrayOutputStream();codec=new Voice();lang=payload;failed=false;note("Escoltant…");break;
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
