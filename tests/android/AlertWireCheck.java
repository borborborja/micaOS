package cat.micaos.pocket;

import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.zip.CRC32;
import static cat.micaos.pocket.AlertWire.*;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Host-JVM tests for the exact parser and packet encoder in the APK. */
public final class AlertWireCheck {
  private static void check(boolean ok){if(!ok)throw new AssertionError();}
  private static byte[] reply(String s){
    byte[] text=s.getBytes(UTF_8),packet=frame('R',7,6+text.length);
    System.arraycopy(text,0,packet,6,text.length);return packet;
  }
  public static void main(String[] args)throws Exception{
    final int handle=0x789abcde;
    String sample="🌳La Júlia · D’acord! ";
    while(sample.length()<220)sample+=sample;
    for(int i=1;i<=128;i++){
      String field=sample.substring(0,sample.offsetByCodePoints(0,i));
      byte[] p=post(handle,1780000000,7,field,field,sample);
      int a=p[11]&255,b=p[12]&255,c=p.length-13-a-b;
      check(p.length<=MAX&&p[0]==':'&&p[1]=='N'&&number(p,2)==handle&&number(p,6)==1780000000);
      check(a>0&&a<=30&&b>0&&b<=54&&c>0&&p[10]==7);
      int at=13;
      for(int size:new int[]{a,b,c}){
        String part=UTF_8.newDecoder().decode(ByteBuffer.wrap(p,at,size)).toString();
        check(sample.startsWith(part));at+=size;
      }
    }
    check("Gràcies!".equals(message(reply("Gràcies!"))));
    check(message(reply(" \t "))==null&&message(reply("Hola\u0000"))==null);
    check(message(reply("a\nb"))==null&&message(reply(""))==null&&message(new byte[]{':','R',1,0,0,0,(byte)0xff})==null);
    char[] max=new char[REPLY_BYTES/2];Arrays.fill(max,'à');
    check(message(reply(new String(max)))!=null&&message(reply(new String(max)+"a"))==null);
    byte[] all=frame('D',1,2+CAP*4);
    for(int i=0;i<CAP;i++)put(all,2+i*4,i+1);
    check(targets(all).length==CAP&&targets(Arrays.copyOf(all,all.length-1))==null);
    put(all,6,0);check(targets(all)==null);put(all,6,1);check(targets(all)==null);
    int[] rgb=new int[SIDE*SIDE];Arrays.fill(rgb,0xff00ff00);rgb[0]=0xffff0000;
    Photo image=new Photo(handle,SIDE,SIDE,rgb);
    byte[] header=image.next();
    check(header.length==12&&header[1]=='I'&&(header[6]&255)==SIDE&&(header[7]&255)==SIDE);
    int offset=0;
    CRC32 crc=new CRC32();
    for(byte[] packet;(packet=image.next())!=null;){
      check(packet.length<=MAX&&packet[1]=='i'&&number(packet,2)==handle&&(number(packet,6)&0xffff)==offset);
      if(offset==0)check((packet[8]&255)==248&&packet[9]==0&&packet[10]==7&&(packet[11]&255)==224);
      crc.update(packet,8,packet.length-8);offset+=packet.length-8;
    }
    check(offset==SIDE*SIDE*2&&(int)crc.getValue()==number(header,8));
    Photo stopped=new Photo(handle,1,1,new int[]{-1});
    stopped.next();stopped.clear();check(stopped.next()==null);
    System.out.println("Notification wire · bounded UTF-8, direct reply, unique handles and 128 × 128 RGB565 CRC OK");
  }
}
