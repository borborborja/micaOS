package cat.micaos.pocket;
import java.io.ByteArrayOutputStream;
import java.util.ArrayDeque;

final class Voice {
  static java.util.List<String> answer(String raw) {
    byte[] data=raw.replaceAll("[\\s\\p{Cntrl}]+"," ").trim().getBytes(java.nio.charset.StandardCharsets.UTF_8);
    if(data.length>1840){
      int n=1837;
      while((data[n]&192)==128)n--;
      data=(new String(data,0,n,java.nio.charset.StandardCharsets.UTF_8)+"…").getBytes(java.nio.charset.StandardCharsets.UTF_8);
    }
    java.util.List<String> chunks=new java.util.ArrayList<>();
    for(int start=0;start<data.length;){
      int end=Math.min(start+156,data.length);
      while(end<data.length&&(data[end]&192)==128)end--;
      String prefix=start==0?(end==data.length?"Z=":"Z+"):(end==data.length?"Z.":"Z-");
      chunks.add(prefix+new String(data,start,end-start,java.nio.charset.StandardCharsets.UTF_8));
      start=end;
    }
    return chunks;
  }
  static final class Page {
    final int offset;
    final String text;
    Page(int offset,String text){this.offset=offset;this.text=text;}
  }
  // Estimate timing from the portion of the spoken text in each caption.
  static ArrayDeque<Page> pages(String words,int samples){
    ArrayDeque<Page> out=new ArrayDeque<>();
    String line=words.trim().replaceAll("\\s+"," ");
    int start=0;
    while(start<line.length()){
      int end=Math.min(start+42,line.length());
      if(end<line.length()){
        int space=line.lastIndexOf(' ',end);
        if(space>=start+18)end=space;
        if(Character.isLowSurrogate(line.charAt(end)))end--;
      }
      out.add(new Page((int)((long)start*samples/line.length()),line.substring(start,end)));
      start=end+(end<line.length()&&line.charAt(end)==' '?1:0);
    }
    return out;
  }
  static final int[] STEP={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,
    97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,
    724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,
    4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,
    18500,20350,22385,24623,27086,29794,32767};
  static final int[] ADJUST={-1,-1,-1,-1,2,4,6,8};
  int value,index,seq;
  int decode(int code) {
    int step=STEP[index],d=step>>3;
    if((code&4)!=0)d+=step;
    if((code&2)!=0)d+=step>>1;
    if((code&1)!=0)d+=step>>2;
    value=Math.min(32767,Math.max(-32768,value+((code&8)==0?d:-d)));
    index=Math.min(88,Math.max(0,index+ADJUST[code&7]));
    return value;
  }
  int encode(int sample) {
    int delta=sample-value,code=delta<0?8:0,step=STEP[index];
    delta=Math.abs(delta);
    for(int bit=4;bit>0;bit>>=1,step>>=1)if(delta>=step){code|=bit;delta-=step;}
    decode(code);
    return code;
  }
  byte[] pack(short[] samples,int offset) {
    byte[] data=new byte[165];
    data[0]='P';data[1]=(byte)seq++;data[2]=(byte)value;data[3]=(byte)(value>>8);data[4]=(byte)index;
    for(int i=0;i<320;i++) {
      int pos=i+offset;
      data[5+i/2]|=encode(pos<samples.length?samples[pos]:0)<<((i&1)*4);
    }
    return data;
  }
  boolean unpack(byte[] packet, ByteArrayOutputStream pcm) {
    if(packet.length!=165 || packet[1]!=(byte)seq++ || (packet[4]&255)>88)return false;
    value=(packet[2]&255)|(packet[3]<<8);index=packet[4];
    for(int i=0;i<320;i++) {
      int sample=decode((packet[5+i/2]>>((i&1)*4))&15);
      pcm.write(sample&255);
      pcm.write((sample>>8)&255);
    }
    return true;
  }
}
