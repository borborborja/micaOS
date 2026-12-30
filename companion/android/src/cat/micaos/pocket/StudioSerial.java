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
  private int next,available,window;
  private boolean pending;
  StudioSerial(EspUsb.Port port){this.port=port;}

  private String exchange(String command)throws IOException{
    if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
    port.write(command.getBytes(US_ASCII));
    return response(command.equals("mica wv\n"));
  }
  private String response(boolean probe)throws IOException{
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
      if(probe && s.equals("MICA ERR web"))return "1";
      if(s.startsWith("MICA ERR locked"))throw new IOException("Desbloqueja la Mica. Amb firmware anterior a la beta 15, desconnecta el Bluetooth de la Mica abans de fer servir el cable.");
      if(s.equals("MICA ERR busy"))throw new IOException("Acaba la gravació, la còpia o la transferència i torna-hi.");
      if(s.startsWith("MICA ERR"))throw new IOException("La Mica ha rebutjat el paquet. Tanca les altres transferències.");
    }
    throw new IOException("La Mica no respon per USB. Comprova el cable de dades i que estigui encesa.");
  }
  void open()throws IOException{
    if(!"1".equals(exchange("mica w\n")))throw new IOException("Actualitza el rellotge per utilitzar el catàleg per USB.");
  }
  private static void encode(StringBuilder packet,byte[] frame)throws IOException{
    if(frame.length<10||frame.length>172||frame[0]!='@'||"?DKS+:=-X".indexOf(frame[1])<0||
       (frame[1]=='+'&&(frame.length<11||"PUVAF".indexOf(frame[10])<0)))
      throw new IOException("Aquesta opció necessita Bluetooth o Wi-Fi.");
    for(int i=0;i<frame.length;i+=36){
      int end=Math.min(frame.length,i+36);
      packet.append("mica w").append(i/36).append(end==frame.length?'=':'+')
          .append(Base64.getEncoder().encodeToString(Arrays.copyOfRange(frame,i,end))).append('\n');
    }
  }
  void send(byte[] frame)throws IOException{
    StringBuilder packet=new StringBuilder();
    encode(packet,frame);
    // Only the read-only extended inventory can fall back. An old watch
    // explicitly rejects @?…3; never replay a write or an ambiguous timeout.
    if(frame.length==11&&frame[1]=='?'&&frame[10]=='3'){
      port.write(packet.toString().getBytes(US_ASCII));
      String result=response(true);
      if("1".equals(result)){send(Arrays.copyOf(frame,10));return;}
      if(!"OK".equals(result))throw new IOException("Falta la confirmació de la llista USB.");
    }else if(!"OK".equals(exchange(packet.toString())))throw new IOException("Falta la confirmació del paquet USB.");
    pending=frame[1]!='X';
  }
  // Only @: data frames may be grouped. Keep the start, commit, approval
  // and inventory handshakes separate. Older watches reply ERR web to wv.
  int chunks(byte[][] frames,int start)throws IOException{
    if(window==0){
      String size=exchange("mica wv\n");
      if(!"4".equals(size)&&!"1".equals(size))throw new IOException("Resposta USB inesperada.");
      window="4".equals(size)?4:1;
    }
    int end=Math.min(frames.length,start+window);
    StringBuilder packet=new StringBuilder(277*(end-start));
    for(int i=start;i<end;i++){
      byte[] f=frames[i];
      if(f.length<15||f[1]!=':')throw new IOException("Bloc USB incorrecte.");
      for(int k=2;k<10;k++)if(f[k]!=frames[start][k])throw new IOException("El contingut ha canviat.");
      encode(packet,f);
    }
    if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
    port.write(packet.toString().getBytes(US_ASCII));
    for(int i=start;i<end;i++)if(!"OK".equals(response(false)))
      throw new IOException("Falta la confirmació del paquet USB.");
    pending=true;
    return end;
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
