package cat.micaos.pocket;

import java.io.*;
import java.util.Arrays;
import java.util.Base64;
import java.util.concurrent.TimeUnit;
import static java.nio.charset.StandardCharsets.US_ASCII;

/** Talks to the running firmware. Never toggles reset/BOOT or sends ROM commands. */
final class BackupSerial implements BackupWire.Port {
  private final EspUsb.Port serial;
  private final byte[] input=new byte[64],line=new byte[1440];
  private int used;
  BackupSerial(EspUsb.Port port){serial=port;}
  public boolean cable(){return true;}
  public void close()throws IOException{serial.close();}
  static byte[] encode(byte[] request){
    StringBuilder packet=new StringBuilder();
    for(int i=0,part=0;i<request.length;i+=36,part++){
      int end=Math.min(request.length,i+36);
      packet.append("mica b").append(part/10).append(part%10).append(end==request.length?'=':'+')
        .append(Base64.getEncoder().encodeToString(Arrays.copyOfRange(request,i,end))).append('\n');
    }
    return packet.toString().getBytes(US_ASCII);
  }
  public byte[] exchange(byte[] request,int timeoutMs)throws IOException{
    byte[] packet=encode(request);
    if(packet.length>512)throw new IOException("Paquet USB massa gran.");
    serial.write(packet);
    long end=System.nanoTime()+TimeUnit.MILLISECONDS.toNanos(timeoutMs);
    while(System.nanoTime()<end){
      if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
      int n=serial.read(input,200);
      for(int i=0;i<n;++i){
        byte b=input[i];
        if(b!='\n'&&b!='\r'){if(used<line.length)line[used++]=b;continue;}
        if(used==0)continue;
        String s=new String(line,0,used,US_ASCII);
        used=0;
        if(s.startsWith("MICA BK ")){
          try{
            byte[] raw=Base64.getDecoder().decode(s.substring(8));
            if(BackupWire.match(raw,request))return raw;
          }catch(IllegalArgumentException ignored){}
        }else if(s.startsWith("MICA ERR backup"))return null;
        else if(s.startsWith("MICA ERR locked"))
          throw new BackupWire.Problem("Desbloqueja la Mica i deixa-la a l’esfera. Cal la beta 8 o posterior.");
        else if(s.startsWith("MICA ERR"))
          throw new BackupWire.Problem("Cal actualitzar la Mica a la beta 8 o posterior. Tria «Actualitza i conserva les dades».");
      }
    }
    return null;
  }
}
