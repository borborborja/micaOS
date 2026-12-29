package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import java.util.zip.CRC32;
import java.net.*;
import java.nio.channels.*;
import static java.nio.charset.StandardCharsets.UTF_8;

// Only a disposable QEMU guest connects to this local UNIX socket. Android's
// production BackupWire and BackupSerial run without a mock response parser.
public final class PortableCheck {
  static class Peer implements EspUsb.Port,BackupWire.Port {
    final InputStream in;
    final OutputStream out;
    final BackupSerial usb;
    final boolean ble;
    boolean drop;
    Peer(SocketChannel channel,boolean ble){
      in=new BufferedInputStream(Channels.newInputStream(channel));
      out=Channels.newOutputStream(channel);this.ble=ble;usb=new BackupSerial(this);
    }
    public void lines(int bits){throw new AssertionError("Unexpected bootloader request");}
    public void pause(int ms){throw new AssertionError();}
    public void write(byte[] packet)throws IOException{out.write(packet);out.flush();}
    public int read(byte[] dst,int timeout)throws IOException{
      int used=in.read(dst);
      if(used<0)throw new EOFException();
      return used;
    }
    String line()throws IOException{
      StringBuilder s=new StringBuilder();
      for(int c;(c=in.read())!='\n';){
        if(c<0)throw new EOFException();
        if(c!='\r')s.append((char)c);
        if(s.length()>1600)throw new IOException();
      }
      return s.toString();
    }
    public boolean cable(){return !ble;}
    public void close(){}
    public byte[] exchange(byte[] request,int timeout)throws IOException{
      byte[] raw;
      if(ble){
        write(("W"+HexFormat.of().formatHex(request)+"\n").getBytes(UTF_8));
        if(!line().equals("A0"))throw new IOException("GATT rejected");
        raw=HexFormat.of().parseHex(line().substring(1));
      }else raw=usb.exchange(request,timeout);
      if(drop&&request[1]=='D'){drop=false;return null;}
      return raw;
    }
    BackupWire wire(boolean write,int flags)throws IOException{
      BackupWire w=new BackupWire(this,(message,n)->{});
      w.start(write,flags);return w;
    }
    Map<String,byte[]> get(int flags)throws IOException{
      Map<String,ByteArrayOutputStream> builders=new LinkedHashMap<>();
      try(BackupWire w=wire(false,flags)){
        w.collect((leaf,size)->{
          ByteArrayOutputStream bytes=new ByteArrayOutputStream();
          if(builders.put(leaf,bytes)!=null)throw new IOException("Duplicate record");
          return bytes;
        });
        w.finish();
      }
      Map<String,byte[]> result=new LinkedHashMap<>();
      builders.forEach((key,value)->result.put(key,value.toByteArray()));
      return result;
    }
    void reject()throws Exception{
      byte[] p=new byte[11];p[0]='~';p[1]='G';BackupWire.put(p,2,999);p[10]=3;
      assert exchange(p,2200)[10]==1;
      p=Arrays.copyOf(p,10);p[1]='?';
      for(int n=1;n<40;n++){
        Thread.sleep(150);BackupWire.put(p,6,n);byte[] r=exchange(p,2400);
        if(r[10]==2)return;
        assert r[10]==1 && r.length==11;
      }
      throw new AssertionError("Refusal not respected");
    }
  }
  static String json(Map<String,byte[]> m,String key){return new String(m.get(key),UTF_8);}
  static void put32(byte[] p,int i,int value){BackupWire.put(p,i,value);}
  static void checksum(byte[] bytes,int from,int end,int pos){
    CRC32 c=new CRC32();c.update(bytes,from,end-from);put32(bytes,pos,(int)c.getValue());
  }
  static void check(Peer peer,boolean reboot)throws Exception{
    if(peer.ble){
      peer.write("bond\n".getBytes(UTF_8));assert peer.line().equals("A0");
    }
    peer.reject();
    String key="only-a-fixture";
    byte[] note=new byte[2064];new Random(137).nextBytes(note);
    if(!reboot){
      var before=peer.get(0);
      assert before.size()==1 && json(before,"settings.json").contains("\"brightness\"");
      try(BackupWire w=peer.wire(true,3)){
        peer.drop=true;
        w.send("private.json",("{\"wifi0\":{\"ssid\":\"Synthetic\",\"password\":\""+key+"\"}}").getBytes(UTF_8));
        w.send("settings.json","{\"name\":\"Prova\",\"volume\":39,\"raise\":0,\"cover\":1,\"lockMinutes\":10}".getBytes(UTF_8));
        w.send("R001.pcm",note);
        byte[] menu=new byte[26];
        menu[0]='M';menu[1]='W';menu[2]='1';menu[3]=9;menu[4]=2;
        checksum(menu,24,26,16);checksum(menu,0,20,20);
        w.send("slot-09.mw",menu);
        w.finish();
      }
      assert !peer.drop;
      try(BackupWire w=peer.wire(true,0)){
        w.send("settings.json","{\"volume\":41}".getBytes(UTF_8));w.finish();
      }
      // A broken stream must not add another recording, and a malicious
      // payload cannot reach a clock, identity, debug option or flash path.
      try(BackupWire w=peer.wire(true,1)){
        w.send("R002.pcm",4096,0,new ByteArrayInputStream(note));throw new AssertionError();
      }catch(BackupWire.Problem expected){}
      for(String invalid:new String[]{"{\"volume\":0,\"utc\":1800000000}","{\"bridge\":null}",
          "{\"order\":4}","{\"lockMinutes\":3}","{\"cover\":2}","{\"lang\":55}"}){
        try(BackupWire w=peer.wire(true,0)){
          w.send("settings.json",invalid.getBytes(UTF_8));throw new AssertionError(invalid);
        }catch(BackupWire.Problem expected){}
      }
      try(BackupWire w=peer.wire(true,1)){
        assert !w.send("R001.pcm",note);
        w.finish();
      }
    }
    var data=peer.get(1);
    var settings=json(data,"settings.json");
    for(String field:new String[]{"\"name\":\"Prova\"","\"volume\":41","\"raise\":0","\"cover\":1","\"lockMinutes\":10"})
      assert settings.contains(field):field;
    assert !settings.contains(key) && !data.containsKey("private.json");
    assert data.containsKey("slot-09.mw") && Arrays.equals(note,data.get("R001.pcm")) && data.size()==3:data.keySet();
    assert json(peer.get(2),"private.json").contains(key);
    System.out.println("MICA PORTABLE PASS "+(peer.ble?"BLE":"USB")+" "+(reboot?"cold boot":"consent, interruption, replay, recordings, selective settings"));
  }
  public static void main(String[] args)throws Exception{
    try(ServerSocketChannel server=ServerSocketChannel.open(StandardProtocolFamily.UNIX)){
      server.bind(UnixDomainSocketAddress.of(args[0]));
      System.out.println("READY");
      try(SocketChannel channel=server.accept()){
        new BufferedReader(new InputStreamReader(System.in)).readLine();
        check(new Peer(channel,args[1].equals("ble")),args[2].equals("1"));
      }
    }
  }
}
