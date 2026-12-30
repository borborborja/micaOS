package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import static java.nio.charset.StandardCharsets.*;

public final class StudioSerialCheck {
  static void check(boolean ok){if(!ok)throw new AssertionError();}
  static final class Watch implements EspUsb.Port {
    String response="MICA WEB 1",last="";
    boolean closed;
    byte[] sent;
    int pos;
    byte[] reply;
    public void write(byte[] packet)throws IOException{
      last=new String(packet,US_ASCII);
      check(last.endsWith("\n"));
      if(!last.equals("mica w\n")&&!last.equals("mica w?\n")&&!last.equals("mica w!\n")){
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        String[] parts=last.split("\n");
        check(parts.length<=5);
        for(int i=0;i<parts.length;i++){
          check(parts[i].length()<=63);
          check(parts[i].startsWith("mica w"+i+(i+1==parts.length?'=':'+')));
          data.write(Base64.getDecoder().decode(parts[i].substring(8)));
        }
        sent=data.toByteArray();
      }
      reply=("boot\r\nnoise: 960\n"+response+"\r\n").getBytes(UTF_8);
      pos=0;
    }
    public int read(byte[] dst,int timeout){
      int n=Math.min(5,reply.length-pos);
      System.arraycopy(reply,pos,dst,0,n);pos+=n;return n;
    }
    public void lines(int bits){throw new AssertionError("Unexpected reset");}
    public void pause(int ms){throw new AssertionError("Unexpected BOOT wait");}
    public void close(){closed=true;}
  }
  static void reject(RunnableIO fn)throws IOException {
    try{fn.run();throw new AssertionError("unexpected success");}catch(IOException expected){}
  }
  interface RunnableIO{void run()throws IOException;}
  public static void main(String[] args)throws Exception{
    Watch watch=new Watch();
    try(StudioSerial usb=new StudioSerial(watch)){
      usb.open();
      check(watch.last.equals("mica w\n"));
      watch.response="MICA WEB OK";
      for(String kind:new String[]{"P","A","F"}){
        usb.send(("@+12345678"+kind+"1000aabbccdd").getBytes(US_ASCII));
        for(int length=15;length<=172;length++){
          byte[] f=new byte[length];new Random(length).nextBytes(f);
          System.arraycopy("@:123456780000".getBytes(US_ASCII),0,f,0,14);
          usb.send(f);check(Arrays.equals(watch.sent,f));
        }
      }
      reject(()->usb.send("mica erase!".getBytes(US_ASCII)));
      reject(()->usb.send("@+12345678W".getBytes(US_ASCII)));
      reject(()->usb.send(Arrays.copyOf(watch.sent,173)));
      watch.response="MICA WEB -";check(usb.read("12345678").isEmpty());
      watch.response="MICA WEB @ffff1234+";reject(()->usb.read("12345678"));
      for(String suffix:new String[]{"?","P|15|abcd1234|1|L’Ós","+"}){
        watch.response="MICA WEB @12345678"+suffix;
        check(usb.read("12345678").equals("@12345678"+suffix));
      }
      watch.response="MICA ERR locked or busy";reject(()->usb.send("@?12345678".getBytes(US_ASCII)));
    }
    check(watch.closed&&!watch.last.equals("mica w!\n"));
    Watch interrupted=new Watch();
    try(StudioSerial usb=new StudioSerial(interrupted)){
      usb.open();
      interrupted.response="MICA WEB OK";
      usb.send("@+12345678P1000aabbccdd".getBytes(US_ASCII));
    }
    check(interrupted.closed&&interrupted.last.equals("mica w!\n"));
    System.out.println("Pocket Studio CDC · all 15–172 byte sizes, UTF-8, strict nonce, lock, cancellation and no reset OK");
  }
}
