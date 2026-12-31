package cat.micaos.pocket;

import java.io.*;
import java.security.SecureRandom;
import java.util.*;
import java.util.zip.CRC32;
import java.util.concurrent.TimeUnit;
import static java.nio.charset.StandardCharsets.US_ASCII;

/** One authenticated transfer per connection, independent of the boot ROM. */
final class BackupWire implements Closeable {
  interface Port extends Closeable {
    boolean cable();
    // Null when a notification was lost. The sender repeats that exact sequence.
    byte[] exchange(byte[] request,int timeoutMs)throws IOException;
  }
  interface Progress {
    void update(String message,int percent)throws IOException;
  }
  interface Destination {
    OutputStream begin(String leaf,int bytes)throws IOException;
  }
  static final class Problem extends IOException {
    Problem(String text){super(text);}
  }
  static final int FILES=1,PRIVATE=2,HEADER=10,REPLY=11;
  // Eight console lines, including base64 and framing, fit the 512-byte
  // hardware CDC receive queue even if the watch loop hasn't run yet.
  static final int USB_WRITE=256,BLE_WRITE=160;
  private static final String[] problems={"","","Has rebutjat la petició al rellotge.",
    "Desbloqueja la Mica i torna-hi.","La Mica està ocupada. Torna a l’esfera i espera que acabin els enviaments.",
    "La Mica no admet aquest contingut. Comprova els ajustos i les apps seleccionades.",
    "","No hi ha prou espai o posicions lliures a la Mica.","El fitxer està malmès.",
    "No s’ha pogut llegir o escriure la memòria de la Mica.","La sessió ha caducat o s’ha cancel·lat.",
    "Una altra app, esfera o biblioteca ocupa aquest espai. S’ha conservat l’original.",
    "Actualitza la Mica a Actualització i formatatge.","",
    "El rellotge ha rebutjat la signatura del firmware.",
    "El paquet no és més recent o és d’un altre canal. S’ha conservat la versió del rellotge.",
    "Connecta la Mica al carregador o carrega-la almenys fins al 35 %.",
    "La verificació del firmware ha fallat. Es manté la versió anterior."};
  final Port port;
  final Progress progress;
  private final int id;
  private int seq;
  private boolean started;
  private static long now(){return TimeUnit.NANOSECONDS.toMillis(System.nanoTime());}
  BackupWire(Port port,Progress progress){
    this.port=port;this.progress=progress;
    id=new SecureRandom().nextInt(Integer.MAX_VALUE-1)+1;
  }
  static int get(byte[] p,int i){
    return (p[i]&255)|((p[i+1]&255)<<8)|((p[i+2]&255)<<16)|(p[i+3]<<24);
  }
  static void put(byte[] p,int i,int value){
    for(int j=0;j<4;j++)p[i+j]=(byte)(value>>>(j*8));
  }
  static boolean match(byte[] reply,byte[] request){
    if(reply==null||reply.length<REPLY||request==null||request.length<HEADER)return false;
    for(int i=0;i<HEADER;i++)if(reply[i]!=request[i])return false;
    return true;
  }
  byte[] command(char op,byte[] bytes,int n)throws IOException{
    byte[] request=new byte[HEADER+n];
    request[0]='~';request[1]=(byte)op;put(request,2,id);put(request,6,seq);
    if(n>0)System.arraycopy(bytes,0,request,HEADER,n);
    for(int attempt=0;attempt<(op=='X'?1:3);attempt++){
      if(op!='X'&&Thread.currentThread().isInterrupted())throw new InterruptedIOException();
      int timeout=op=='X'?700:op=='F'||op=='W'?40000:op=='I'||op=='U'?7500:2400;
      byte[] raw=port.exchange(request,timeout);
      if(!match(raw,request))continue;
      int status=raw[HEADER]&255;
      if(op=='G'||op=='P'||op=='U')started=status==1||status==0;
      if(op!='V')seq++;
      if(raw.length>(port.cable()?1036:172))throw invalid();
      if(status==0||(status==1&&(op=='G'||op=='P'||op=='U'||op=='F'||op=='?'))||
        (status==6&&op=='I')||(status==13&&op=='W'))return raw;
      started=false;
      throw new Problem(status<problems.length&&!problems[status].isEmpty()?problems[status]:"Resposta desconeguda de la Mica.");
    }
    throw new Problem(seq==0?"Desbloqueja la Mica i deixa-la a l’esfera. Si encara tens la beta 7 o una versió anterior, actualitza-la una vegada per USB.":
      "S’ha interromput la transferència. Torna a connectar la Mica i repeteix-la.");
  }
  byte[] command(char op)throws IOException{return command(op,null,0);}
  String digits(){return String.format(Locale.ROOT,"%04d",id%10000);}
  void committed(){started=false;}
  void start(boolean restore,int flags)throws IOException{
    progress.update("Comprova el codi "+digits()+" a la Mica i toca "+
      (restore?"«Restaura».":"«Permet»."),-1);
    byte[] reply=command(restore?'P':'G',new byte[]{(byte)flags},1);
    consent(reply);
  }
  void consent(byte[] reply)throws IOException{
    long until=now()+46000;
    while(reply[HEADER]==1){
      if(now()>until)throw new Problem("Ha caducat la confirmació. Torna-ho a provar.");
      try{Thread.sleep(320);}catch(InterruptedException e){throw new InterruptedIOException();}
      reply=command('?');
    }
    if(reply.length!=REPLY||reply[HEADER]!=0)throw invalid();
  }
  static Problem invalid(){return new Problem("No quadren les dades de la còpia. Torna a crear-la.");}
  private void check(int crc)throws IOException{
    byte[] reply=command('F');
    if(reply.length!=REPLY+4||get(reply,REPLY)!=crc)throw invalid();
  }
  private void report(String text,long amount,long total)throws IOException{
    progress.update(text,(int)(amount*100/total));
  }
  void collect(Destination into)throws IOException{
    for(int count=0;count<=116;count++){
      byte[] info=command('I');
      if(info[HEADER]==6){if(count==0)throw invalid();return;}
      if(info.length<=REPLY+4||info.length>REPLY+40)throw invalid();
      int length=get(info,REPLY);
      String leaf=new String(info,REPLY+4,info.length-REPLY-4,US_ASCII);
      if(length<1||length>0xfe0000||count==0&&!leaf.equals("settings.json"))throw invalid();
      String label="Llegint "+describe(leaf);
      report(label,0,length);
      CRC32 crc=new CRC32();
      try(OutputStream out=new BufferedOutputStream(into.begin(leaf,length))){
        for(int at=0;at<length;){
          byte[] chunk=command('R');
          int size=chunk.length-REPLY;
          if(size<1||size>length-at)throw invalid();
          crc.update(chunk,REPLY,size);
          out.write(chunk,REPLY,size);
          report(label,at+=size,length);
        }
      }
      check((int)crc.getValue());
    }
    throw invalid();
  }
  static String describe(String leaf){
    if(leaf.equals("settings.json"))return "els ajustos de la Mica";
    if(leaf.equals("private.json"))return "les xarxes protegides";
    if(leaf.equals("music.hwm"))return "la biblioteca de música";
    if(leaf.matches("slot-(08|14|15)\\.mw"))return "la mascota";
    if(leaf.equals("slot-09.mw"))return "el menú";
    if(leaf.matches("slot-1[0-3]\\.mw"))return "l’esfera "+(Integer.parseInt(leaf.substring(5,7))-9);
    if(leaf.matches("slot-0[0-7]\\.mw"))return "l’app "+(Integer.parseInt(leaf.substring(5,7))+1);
    if(leaf.matches("R[0-9]{3,10}\\.(mca|pcm)"))return "la gravació "+leaf.substring(1,leaf.indexOf('.'));
    return "un fitxer de la Mica";
  }
  boolean send(String leaf,int size,int crc,InputStream input)throws IOException{
    String label="Restaurant "+describe(leaf);
    report(label,0,size);
    byte[] name=leaf.getBytes(US_ASCII),info=new byte[name.length+8];
    put(info,0,size);put(info,4,crc);System.arraycopy(name,0,info,8,name.length);
    if(command('W',info,info.length)[HEADER]==13)return false;
    byte[] piece=new byte[port.cable()?USB_WRITE:BLE_WRITE];
    for(int at=0;at<size;){
      int n=input.read(piece,0,Math.min(piece.length,size-at));
      if(n<=0)throw invalid();
      command('D',piece,n);
      report(label,at+=n,size);
    }
    if(input.read()!=-1)throw invalid();
    check(crc);
    return true;
  }
  boolean send(String leaf,byte[] bytes)throws IOException{
    CRC32 crc=new CRC32();crc.update(bytes);
    return send(leaf,bytes.length,(int)crc.getValue(),new ByteArrayInputStream(bytes));
  }
  void finish()throws IOException{command('E');started=false;}
  @Override public void close()throws IOException{
    // Do not wait for a long BLE timeout or attempt to resume after cancellation.
    boolean interrupted=Thread.interrupted();
    try{if(started)command('X');}catch(IOException ignored){}
    finally{port.close();if(interrupted)Thread.currentThread().interrupt();}
  }
}
