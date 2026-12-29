package cat.micaos.pocket;

import static java.nio.charset.StandardCharsets.UTF_8;
import java.util.Arrays;

/** Bounded, seekable MPX1/MPX2 files. No system image decoder runs on a watch packet. */
final class PetFormat {
  private PetFormat(){}
  static final int LIMIT=768*1024,MIN=224+57*306,JSON_LIMIT=LIMIT/3*4+8192;
  static boolean smooth(byte[] b){return b[3]=='2';}
  static int unit(byte[] b){return smooth(b)?b[7]:3;}
  private static int u16(byte[] b,int at){return (b[at]&255)+256*(b[at+1]&255);}
  // Absolute end on success. A reference can only read indices already
  // written in this cell, including overlapping copies.
  private static int unpack(byte[] b,int at,int len,byte[] dst){
    if(len>b.length-at)return -1;
    int end=at+len,n=0;
    while(at<end){
      int tag=b[at++]&255,count=tag<128?tag+1:(tag&63)+3;
      if(count>dst.length-n)return -1;
      if(tag<128){
        if(count>end-at)return -1;
        System.arraycopy(b,at,dst,n,count);at+=count;
      }else if(tag<192){
        if(at==end)return -1;
        Arrays.fill(dst,n,n+count,b[at++]);
      }else{
        if(end-at<2)return -1;
        int distance=u16(b,at);at+=2;
        if(distance==0||distance>n)return -1;
        for(int i=0;i<count;i++)dst[n+i]=dst[n+i-distance];
      }
      n+=count;
    }
    return n==dst.length?end:-1;
  }
  static boolean valid(byte[] b,int p){
    if(p<0||b.length-p<MIN||b.length-p>LIMIT||b[p]!='M'||b[p+1]!='P'||b[p+2]!='X'||
       (b[p+4]!=57&&b[p+4]!=73)||b[p+5]<0||b[p+5]>3||b[p+6]<1||b[p+6]>24)return false;
    String name=new String(b,p+8,b[p+6],UTF_8);
    if(!name.equals(name.trim())||!name.matches("[ -~ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+")||name.contains("|"))return false;
    for(int i=8+b[p+6];i<32;i++)if(b[p+i]!=0)return false;
    int frames=b[p+4];
    if(b[p+3]=='1'){
      if(b[p+7]!=0||b.length-p!=80+frames*702)return false;
      for(int at=p+80;at<b.length;at+=702){
        int ink=0;
        for(int i=at;i<at+702;i++){
          if((b[i]&15)!=0)ink++;
          if((b[i]&240)!=0)ink++;
        }
        if(ink<8||ink==1404)return false;
      }
      return true;
    }
    if(b[p+3]!='2'||(b[p+7]!=8&&b[p+7]!=12))return false;
    byte[] indices=new byte[156*b[p+7]*b[p+7]];
    int at=p+224+2*frames;
    for(int i=0;i<frames;i++){
      at=unpack(b,at,u16(b,p+224+2*i),indices);
      if(at<0)return false;
      int ink=0;
      for(byte v:indices)if(v!=0){
        if((v&63)==0)return false;
        ink++;
      }
      if(ink<8||ink==indices.length)return false;
    }
    return at==b.length;
  }
  // PetShelf validates once before a PetView can access the animation.
  static void draw(byte[] b,int frame,byte[] indices,int[] palette,int[] pixels){
    if(smooth(b)){
      int at=224+2*b[4];
      for(int f=0;f<frame;f++)at+=u16(b,224+f*2);
      if(unpack(b,at,u16(b,224+frame*2),indices)<0){Arrays.fill(pixels,0);return;}
      for(int i=0;i<indices.length;i++)pixels[i]=palette[indices[i]&255];
    }else{
      int start=80+702*frame;
      for(int i=0;i<702;i++){
        int v=b[start+i]&255;
        pixels[i*2]=palette[v>>4];pixels[i*2+1]=palette[v&15];
      }
    }
  }
}
