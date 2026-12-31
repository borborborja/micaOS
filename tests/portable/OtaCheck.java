package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import java.util.zip.ZipFile;
import java.net.*;
import java.nio.channels.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.UsbFirmware.*;

public final class OtaCheck {
  static byte[] read(ZipFile apk,String name)throws IOException{
    try(InputStream in=apk.getInputStream(apk.getEntry("assets/"+name))){return in.readAllBytes();}
  }
  static UpdateWire packageFor(String path)throws Exception{
    try(ZipFile apk=new ZipFile(path)){
      Properties p=new Properties();
      p.load(new ByteArrayInputStream(read(apk,"pocket.properties")));
      UsbFirmware data=UsbFirmware.bundled(read(apk,"pocket.bin"),read(apk,"bootloader.bin"),read(apk,"partitions.bin"),p);
      byte[] proof=read(apk,"pocket.header"),key=read(apk,"mica-release.der");
      for(int index:new int[]{0,12,16,48,52,56,61,131}){
        byte[] bad=proof.clone();bad[index]^=1;
        try{UpdateWire.bundled(data,bad,key);throw new AssertionError("Invalid proof");}catch(IOException expected){}
      }
      assert apk.getEntry("assets/mica-pocket.der")==null;
      byte[] badKey=key.clone();badKey[badKey.length-1]^=1;
      try{UpdateWire.bundled(data,proof,badKey);throw new AssertionError("Wrong trust anchor");}catch(IOException expected){}
      byte[] legacy=proof.clone();System.arraycopy("MPKT-S3-175C".getBytes(UTF_8),0,legacy,0,12);
      try{UpdateWire.bundled(data,legacy,key);throw new AssertionError("Legacy channel");}catch(IOException expected){}
      UpdateWire offer=UpdateWire.bundled(data,proof,key);
      assert !offer.newer(offer.version);
      assert offer.version.base==CURRENT && offer.version.beta==0;
      assert !offer.newer(new UpdateWire.Version(CURRENT+1000,0,true));
      assert offer.newer(new UpdateWire.Version(RC15,20,true));
      assert offer.newer(new UpdateWire.Version(RC15,8,true));
      return offer;
    }
  }
  static void check(PortableCheck.Peer peer,UpdateWire candidate)throws Exception{
    peer.write("bond\n".getBytes(UTF_8));assert peer.line().equals("A0");
    UpdateWire.Version v;
    try(BackupWire w=new BackupWire(peer,(message,n)->{})){
      v=UpdateWire.installed(w);
      assert v.charged && v.base==RC15 && v.beta==20:v.title();
      byte[] damage=candidate.header.clone();damage[61]^=1;
      try{w.command('U',damage,damage.length);throw new AssertionError("Wrist accepted a modified signature");}
      catch(BackupWire.Problem e){assert e.getMessage().contains("signatura"):e;}
    }
    try(BackupWire w=new BackupWire(peer,(message,n)->{
      if(n==1)throw new InterruptedIOException("Simulated interruption");
    })){
      try{candidate.send(w,v);throw new AssertionError("Interruption missed");}
      catch(InterruptedIOException expected){}
    }
    System.out.println("MICA POCKET OTA signature rejection, interrupted during first percent, starting again");
    peer.drop=true;
    try(BackupWire w=new BackupWire(peer,(message,n)->{
      if(n<0)System.out.println(message);
      else if(n%5==0)System.out.println("Pocket OTA "+n+" %");
    })){
      candidate.send(w,v);
    }
    assert !peer.drop;
    System.out.println("MICA POCKET OTA PASS");
  }
  public static void main(String[] args)throws Exception{
    UpdateWire candidate=packageFor(args[0]);
    try(ServerSocketChannel server=ServerSocketChannel.open(StandardProtocolFamily.UNIX)){
      server.bind(UnixDomainSocketAddress.of(args[1]));
      System.out.println("READY");
      try(SocketChannel channel=server.accept()){
        new BufferedReader(new InputStreamReader(System.in)).readLine();
        check(new PortableCheck.Peer(channel,true),candidate);
      }
    }
  }
}
