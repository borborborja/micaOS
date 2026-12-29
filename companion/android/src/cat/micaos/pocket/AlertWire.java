package cat.micaos.pocket;

import java.nio.*;
import java.nio.charset.CharacterCodingException;
import java.util.*;
import java.util.zip.CRC32;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Wire format shared with wrist_alerts.h. Only per-post random handles
 * travel to the watch. Android notification keys and intents stay here. */
final class AlertWire {
  static final int CAP=10, MAX=172, SIDE=128, REPLY_BYTES=120;
  static final int DISMISS=1, REPLY=2, IMAGE=4, RECOVERED=8;
  static final int OK=0, GONE=1, FAILED=2, UNLOCK=3, UNSUPPORTED=4, PARTIAL=5;
  static int number(byte[] b,int at){
    return (b[at]&255)|((b[at+1]&255)<<8)|((b[at+2]&255)<<16)|(b[at+3]<<24);
  }
  static void put(byte[] b,int at,int v){
    for(int i=0;i<4;i++)b[at+i]=(byte)(v>>>(8*i));
  }
  static byte[] frame(char type,int token,int n){
    if(token==0||n<6||n>MAX)throw new IllegalArgumentException();
    byte[] b=new byte[n];b[0]=':';b[1]=(byte)type;put(b,2,token);return b;
  }
  static byte[] result(char action,int token,int status){
    byte[] b=frame('A',token,8);b[6]=(byte)action;b[7]=(byte)status;return b;
  }
  private static byte[] clip(String s,int max){
    byte[] data=s.getBytes(UTF_8);
    if(data.length<=max)return data;
    int n=max;
    while(n>0&&(data[n]&192)==128)n--;
    return Arrays.copyOf(data,n);
  }
  static byte[] post(int token,long utc,int flags,String app,String title,String body){
    byte[] name=clip(app,30),head=clip(title,54),text=clip(body,MAX-13-name.length-head.length);
    byte[] data=frame('N',token,13+name.length+head.length+text.length);
    put(data,6,(int)utc);data[10]=(byte)flags;data[11]=(byte)name.length;data[12]=(byte)head.length;
    int pos=13;
    for(byte[] block:new byte[][]{name,head,text}){
      System.arraycopy(block,0,data,pos,block.length);pos+=block.length;
    }
    return data;
  }
  static String message(byte[] b){
    if(b.length<=6||b.length>6+REPLY_BYTES)return null;
    try{
      String text=UTF_8.newDecoder().decode(ByteBuffer.wrap(b,6,b.length-6)).toString();
      if(text.trim().isEmpty()||text.matches("(?s).*\\p{Cntrl}.*"))return null;
      return text.trim();
    }catch(CharacterCodingException e){return null;}
  }
  static int[] targets(byte[] b){
    if(b.length<6||b.length>2+4*CAP||(b.length-2)%4!=0)return null;
    int[] ids=new int[(b.length-2)/4];
    for(int i=0;i<ids.length;i++){
      ids[i]=number(b,2+4*i);
      if(ids[i]==0)return null;
      for(int j=0;j<i;j++)if(ids[i]==ids[j])return null;
    }
    return ids;
  }
  /** One thumbnail at a time. The next block is issued only when the
   * preceding GATT write succeeded and the original post still exists. */
  static final class Photo {
    final int token,width,height;
    private final byte[] bytes;
    private int offset=-1;
    Photo(int id,int w,int h,int[] argb){
      if(w<1||h<1||w>SIDE||h>SIDE||w*h!=argb.length)throw new IllegalArgumentException();
      token=id;width=w;height=h;
      bytes=new byte[w*h*2];
      for(int i=0;i<argb.length;i++){
        int rgb=argb[i],c=((rgb>>8)&0xf800)|((rgb>>5)&0x7e0)|((rgb>>3)&31);
        bytes[2*i]=(byte)(c>>8);bytes[2*i+1]=(byte)c;
      }
    }
    byte[] next(){
      if(offset<0){
        CRC32 crc=new CRC32();crc.update(bytes);
        byte[] head=frame('I',token,12);head[6]=(byte)width;head[7]=(byte)height;
        put(head,8,(int)crc.getValue());offset=0;return head;
      }
      if(offset>=bytes.length)return null;
      int n=Math.min(MAX-8,bytes.length-offset);
      byte[] block=frame('i',token,8+n);
      block[6]=(byte)offset;block[7]=(byte)(offset>>>8);
      System.arraycopy(bytes,offset,block,8,n);
      offset+=n;return block;
    }
    void clear(){Arrays.fill(bytes,(byte)0);offset=bytes.length;}
  }
}
