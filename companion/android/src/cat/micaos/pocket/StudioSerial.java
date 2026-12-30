package cat.micaos.pocket;

import java.io.*;
import java.util.Arrays;
import java.util.Base64;
import java.util.concurrent.TimeUnit;
import static java.nio.charset.StandardCharsets.US_ASCII;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Android USB host for the same running-firmware protocol as the web manager.
 * There is no serial passthrough. No DTR/RTS changes, BOOT or ROM commands. */
final class StudioSerial implements Closeable {
  private final EspUsb.Port port;
  private final byte[] input=new byte[64],line=new byte[180];
  private int next,available;
  private boolean pending;
  StudioSerial(EspUsb.Port port){this.port=port;}

  private String exchange(String command)throws IOException{
    if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
    port.write(command.getBytes(US_ASCII));
    long until=System.nanoTime()+TimeUnit.SECONDS.toNanos(4);
    int used=0;
    while(System.nanoTime()<until){
      if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
      if(next>=available){
        available=port.read(input,200);next=0;
        if(available<=0)continue;
      }
      byte b=input[next++];
      if(b!='\n'&&b!='\r'){
        if(used<line.length)line[used++]=b;
        continue;
      }
      if(used==0)continue;
      String s=used<line.length?new String(line,0,used,UTF_8):"";
      used=0;
      if(s.startsWith("MICA WEB "))return s.substring(9);
      if(s.startsWith("MICA ERR locked"))throw new IOException("Desbloqueja la Mica i deixa-la a l’esfera.");
      if(s.startsWith("MICA ERR"))throw new IOException("La Mica ha rebutjat el paquet. Tanca les altres transferències.");
    }
    throw new IOException("La Mica no respon per USB. Comprova el cable de dades i que estigui encesa.");
  }
  void open()throws IOException{
    if(!"1".equals(exchange("mica w\n")))throw new IOException("Actualitza el rellotge per utilitzar el catàleg per USB.");
  }
  void send(byte[] frame)throws IOException{
    if(frame.length<10||frame.length>172||frame[0]!='@'||"?DIKS+:=-X".indexOf(frame[1])<0||
       (frame[1]=='+'&&(frame.length<11||"PAF".indexOf(frame[10])<0)))
      throw new IOException("Aquesta opció necessita Bluetooth o Wi-Fi.");
    StringBuilder packet=new StringBuilder();
    for(int i=0;i<frame.length;i+=36){
      int end=Math.min(frame.length,i+36);
      packet.append("mica w").append(i/36).append(end==frame.length?'=':'+')
          .append(Base64.getEncoder().encodeToString(Arrays.copyOfRange(frame,i,end))).append('\n');
    }
    if(!"OK".equals(exchange(packet.toString())))throw new IOException("Falta la confirmació del paquet USB.");
    pending=frame[1]!='X';
  }
  String read(String nonce)throws IOException{
    String s=exchange("mica w?\n");
    if(s.equals("-"))return "";
    if(s.length()<10||s.length()>143||!s.startsWith("@"+nonce))
      throw new IOException("Ha canviat l’operació de la Mica. Torna a connectar el cable.");
    if("!+=".indexOf(s.charAt(9))>=0)pending=false;
    return s;
  }
  @Override public void close()throws IOException{
    try{if(pending)port.write("mica w!\n".getBytes(US_ASCII));}
    finally{port.close();}
  }
}
