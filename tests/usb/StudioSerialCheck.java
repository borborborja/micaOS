package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import static java.nio.charset.StandardCharsets.*;

public final class StudioSerialCheck {
  static void check(boolean ok){if(!ok)throw new AssertionError();}
  static final class Watch implements EspUsb.Port {
    String response="MICA WEB 1",last="";
    String capacity="MICA WEB 4";
    int probes,writes,acks;
    boolean closed;
    byte[] sent;
    int pos;
    byte[] reply;
    public void write(byte[] packet)throws IOException{
      last=new String(packet,US_ASCII);
      check(last.endsWith("\n"));
      int count=1;
      if(last.equals("mica wv\n"))probes++;
      else if(!last.equals("mica w\n")&&!last.equals("mica w?\n")&&!last.equals("mica w!\n")){
        check(packet.length<=("MICA WEB 4".equals(capacity)?1152:512));
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        String[] parts=last.split("\n");
        int n=0;count=0;writes++;
        for(String part:parts){
          check(n<5&&part.length()<=63&&part.startsWith("mica w"+n));
          check(part.charAt(7)=='='||part.charAt(7)=='+');
          data.write(Base64.getDecoder().decode(part.substring(8)));
          if(part.charAt(7)=='='){n=0;count++;}else n++;
        }
        check(n==0 && count>0 && count<=4);
        sent=data.toByteArray();
      }
      if(last.equals("mica wv\n"))reply=(capacity+"\r\n").getBytes(UTF_8);
      else{
        String s="boot\r\nnoise: 960\n";
        for(int i=0;i<count;i++)s+=(acks!=0&&i==acks?"MICA ERR web":response)+"\r\n";
        reply=s.getBytes(UTF_8);
      }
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
    for(String capacity:new String[]{"MICA WEB 4","MICA WEB 1","MICA ERR web"}){
      Watch bulk=new Watch();bulk.capacity=capacity;
      try(StudioSerial usb=new StudioSerial(bulk)){
        usb.open();
        bulk.response="MICA WEB OK";
        byte[][] frames=new byte[9][172];
        for(int j=0;j<frames.length;j++){
          new Random(55+j).nextBytes(frames[j]);
          System.arraycopy("@:123456780000".getBytes(US_ASCII),0,frames[j],0,14);
        }
        int window=capacity.endsWith("4")?4:1;
        for(int i=0;i<frames.length;){
          int end=usb.chunks(frames,i);
          check(end==Math.min(frames.length,i+window));
          ByteArrayOutputStream expected=new ByteArrayOutputStream();
          for(int k=i;k<end;k++)expected.write(frames[k]);
          check(Arrays.equals(expected.toByteArray(),bulk.sent));i=end;
        }
        check(bulk.probes==1 && bulk.writes==(frames.length+window-1)/window);
        frames[0][1]='=';
        reject(()->usb.chunks(frames,0));
        if(window>1){
          frames[0][1]=':';frames[1][2]='9';
          reject(()->usb.chunks(frames,0));
          frames[1][2]='1';bulk.acks=2;
          reject(()->usb.chunks(frames,0));
        }
      }
      check(bulk.closed&&bulk.last.equals("mica w!\n"));
    }
    Watch watch=new Watch();
    try(StudioSerial usb=new StudioSerial(watch)){
      usb.open();
      check(watch.last.equals("mica w\n"));
      watch.response="MICA WEB OK";
      for(String kind:new String[]{"P","U","V","A","F"}){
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
