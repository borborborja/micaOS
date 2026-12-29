package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import java.util.zip.ZipFile;
import static cat.micaos.pocket.UsbFirmware.*;
import static cat.micaos.pocket.EspUsb.*;
import static cat.micaos.pocket.UsbRomCheck.*;

/** Fault injection below the SLIP transport. All addresses refer to this byte array. */
public final class UsbCheck {
  private static void require(boolean value){if(!value)throw new AssertionError();}
  interface Task {void run()throws IOException;}
  private static void reject(Task t)throws Exception{
    try{t.run();throw new AssertionError("Unexpected success");}catch(IOException expected){}
  }
  static final class Flash implements Port {
    static final int A=0x10000,B=0x490000,OTA=0xe000;
    final byte[] mem=new byte[0x920000];
    final ByteArrayOutputStream incoming=new ByteArrayOutputStream();
    int writeAt,sequence,chunks,id,security,chip,cut,flipped,transfers;
    final List<Integer> erases=new ArrayList<>();
    final List<Integer> signals=new ArrayList<>();
    int cursor,readCount;
    byte[] pending={};
    void init(UsbFirmware img,boolean blank){
      Arrays.fill(mem,(byte)255);
      id=0x19609d;chip=9;security=0;cut=flipped=-1;
      erases.clear();signals.clear();transfers=0;pending=new byte[0];cursor=0;incoming.reset();
      if(blank)return;
      copy(0,img.boot);copy(0x8000,img.partitions);copy(A,img.image);
      mem[A+500]^=42;mem[0x9200]=98;mem[0x911234]=13;
      copy(OTA,words(1));copy(OTA+28,words(0x4743989a));
    }
    void copy(int at,byte[] bytes){System.arraycopy(bytes,0,mem,at,bytes.length);}
    @Override public void lines(int bits){signals.add(bits);}
    @Override public void pause(int ms){}
    @Override public void close(){}
    private static void encode(ByteArrayOutputStream b,byte[] data){
      for(byte value:data){
        if(value==(byte)0xdb || value==(byte)0xc0){b.write(0xdb);b.write(value==(byte)0xdb?0xdd:0xdc);}
        else b.write(value);
      }
    }
    @Override public void write(byte[] packet)throws IOException{
      require(packet[0]==(byte)0xc0&&packet[packet.length-1]==(byte)0xc0);
      ByteArrayOutputStream bytes=new ByteArrayOutputStream();
      for(int i=1;i<packet.length-1;i++){
        int b=packet[i]&255;
        if(b==0xdb){
          b=packet[++i]&255;
          require(b==0xdd || b==0xdc);b=b==0xdd?0xdb:0xc0;
        }
        bytes.write(b);
      }
      byte[] p=bytes.toByteArray();
      require(p[0]==0&&p.length==8+(p[2]&255)+256*(p[3]&255));
      int op=p[1]&255,value=0;
      byte[] data={};
      switch(op){
        case 8:
          require(p.length==44&&le(p,8)==0x20120707);
          incoming.write("ROM ready\r\n".getBytes("US-ASCII"));
          break;
        case 0x14:data=words(security,0,0,chip,0);break;
        case 10:value=le(p,8)==0x60002058?id:le(p,8)==0x60004038?8:0;break;
        case 9:case 0xd:break;
        case 0xb:require(le(p,12)==32*1024*1024);break;
        case 0xe:
          int start=le(p,8);data=Arrays.copyOfRange(mem,start,start+64);
          require(le(p,12)<=64);break;
        case 2:
          writeAt=le(p,20);chunks=le(p,12);sequence=0;
          require(le(p,16)==1024 && le(p,8)==chunks*1024 && le(p,24)==0 && writeAt%4096==0);
          erases.add(writeAt);Arrays.fill(mem,writeAt,writeAt+((chunks+3)/4)*4096,(byte)255);break;
        case 3:
          require(le(p,8)==1024&&p.length==1048&&sequence==le(p,12)&&sequence<chunks);
          if(++transfers==cut)throw new IOException("USB cable removed");
          int check=0xef;
          for(int i=24;i<p.length;i++)check^=p[i]&255;
          require(le(p,4)==check);
          System.arraycopy(p,24,mem,writeAt+1024*sequence,1024);sequence++;
          if(transfers==flipped)mem[writeAt+30]^=1;
          break;
        case 0x13:
          int at=le(p,8);
          data=hex(digest("MD5").digest(Arrays.copyOfRange(mem,at,at+le(p,12)))).getBytes("US-ASCII");break;
        default:throw new AssertionError("Unexpected command "+op);
      }
      if(cursor<pending.length)incoming.write(pending,cursor,pending.length-cursor);
      for(int n=op==8?8:1;n>0;n--){
        incoming.write(0xc0);encode(incoming,words(1|(op<<8)|((data.length+4)<<16),value));
        encode(incoming,data);encode(incoming,words(0));incoming.write(0xc0);
      }
      pending=incoming.toByteArray();incoming.reset();cursor=0;
    }
    @Override public int read(byte[] dst,int timeout){
      int n=Math.min(1+(readCount++*7)%64,pending.length-cursor);
      System.arraycopy(pending,cursor,dst,0,n);cursor+=n;return n;
    }
  }
  public static void main(String[] args)throws Exception{
    require(otaCrc(1)==0x4743989a);
    WatchSettings s=WatchSettings.parse("S1110341123080");
    require(s!=null&&s.locked&&s.permanent&&s.matches("Sa0")&&s.matches("Si3")&&s.matches("Sv80"));
    require(!s.hasSleep && !s.matches("Sr0") && !s.matches("Sr1"));
    for(int i=0;i<6;i++){
      WatchSettings enabled=WatchSettings.parse("S1110341123080","S211"+i);
      require(enabled.matches("Sr1") && enabled.delay==i && !enabled.lockLabel().isEmpty());
    }
    require(WatchSettings.parse("S1110341123080","S201-").matches("Sr0"));
    require(!WatchSettings.parse("S1110341123080","S2116").hasSleep);
    require(!WatchSettings.parse("S1110341123080","S210-").matches("Sr1"));
    require(WatchSettings.parse("S1110341123080","S210-","S41").matches("Sc1"));
    require(WatchSettings.parse("S1110341123080","S210-","S40").matches("Sc0"));
    require(!WatchSettings.parse("S1110341123080","S210-","S42").hasCover);
    require(!WatchSettings.parse("S1110341123080","S210-").matches("Sc0"));
    require(WatchSettings.parse("S1110341123101")==null && WatchSettings.parse("S1110551123080")==null);
    try(ZipFile apk=new ZipFile(args[0])){
      UsbFirmware fw=bundled(apk);
      Properties props=new Properties();
      props.load(new ByteArrayInputStream(asset(apk,"pocket.properties")));
      props.remove("format");
      reject(()->UsbFirmware.bundled(fw.image,fw.boot,fw.partitions,props));
      props.setProperty("format",UsbFirmware.FORMAT);
      byte[] corrupt=fw.image.clone();corrupt[95]^=1;
      reject(()->UsbFirmware.bundled(corrupt,fw.boot,fw.partitions,props));
      props.setProperty("sha256",hash(corrupt));
      reject(()->UsbFirmware.bundled(corrupt,fw.boot,fw.partitions,props));
      byte[] key=asset(apk,"mica-release.der");
      reject(()->release(fw.image,key));
      if(args.length>1){
        byte[] file=read(new FileInputStream(args[1]),CAPACITY+HEADER);
        UsbFirmware external=release(file,key);
        require(external.boot==null);
        Flash f=new Flash();f.init(fw,false);
        reject(()->new EspUsb(f,(n,t)->{}).install(external,Mode.FORMAT));
        require(f.erases.isEmpty()&&f.signals.isEmpty());
        for(int p:new int[]{0,12,16,48,52,56,60,101,132,file.length-1}){
          file[p]^=1;reject(()->release(file,key));file[p]^=1;
        }
        key[15]^=1;reject(()->release(file,key));
      }
      System.out.println("USB · embedded image, signed release, tamper rejection and settings OK");
      Flash f=new Flash();
      Task update=()->new EspUsb(f,(n,t)->{}).install(fw,Mode.UPDATE);
      Task first=()->new EspUsb(f,(n,t)->{}).install(fw,Mode.BLANK);
      Task format=()->new EspUsb(f,(n,t)->{}).install(fw,Mode.FORMAT);
      for(int failure=0;failure<10;failure++){
        f.init(fw,false);
        switch(failure){
          case 0:f.chip=5;break;
          case 1:f.security=1;break;
          case 2:f.id=0x18609d;break;
          case 3:f.mem[0x80e0]^=1;break;
          case 4:f.mem[0x1e1]^=1;break;
          case 5:f.copy(Flash.OTA+24,words(1));break;
          case 6:f.mem[Flash.OTA+28]^=1;break;
          case 7:f.mem[Flash.A]=0;break;
          case 8:f.security=4;break;
          case 9:f.copy(0x910000,"micaOS/1.75C/format/data/v1\0".getBytes("US-ASCII"));break;
        }
        reject(update);require(f.erases.isEmpty());
        reject(format);require(f.erases.isEmpty());
      }
      f.init(fw,true);f.mem[0x70abcd]=1;reject(first);require(f.erases.isEmpty());
      f.init(fw,false);reject(first);require(f.erases.isEmpty());
      f.init(fw,true);reject(format);require(f.erases.isEmpty());
      System.out.println("USB · refused protected, wrong, unknown, unconfirmed and nonempty boards before writing");
      for(Task operation:new Task[]{update,format})for(int cut:new int[]{1,10,1122,((fw.image.length+1023)/1024)+1,-1}){
        f.init(fw,false);
        f.cut=cut;if(cut<0)f.flipped=2;
        String old=hash(Arrays.copyOfRange(f.mem,0,Flash.B));
        reject(operation);
        require(f.erases.contains(Flash.B)&&!f.erases.contains(Flash.A)&&!f.erases.contains(Flash.OTA));
        require(old.equals(hash(Arrays.copyOfRange(f.mem,0,Flash.B))));
        require(f.mem[0x911234]==13);
      }
      System.out.println("USB · cable cuts, damaged write and interrupted selector preserve active boot, NVS and files");
      f.init(fw,false);f.id=0x3940ef;update.run();
      require(f.erases.equals(Arrays.asList(Flash.B,0xf000)));check(f.mem,Flash.B,fw.image);
      for(int i=4;i<24;i++)require(f.mem[0xf000+i]==-1);
      require(f.signals.equals(Arrays.asList(0,1,3,2,0,0,2,0)));
      f.copy(0xf018,words(2));f.erases.clear();
      update.run();require(f.erases.isEmpty());
      f.mem[Flash.B+77]^=1;
      update.run();require(f.erases.equals(Arrays.asList(Flash.A,0xe000)));
      check(f.mem,Flash.A,fw.image);check(f.mem,0xe000,words(3));check(f.mem,0xe018,words(0,otaCrc(3)));
      f.init(fw,true);first.run();require(f.erases.equals(Arrays.asList(Flash.A,0x8000,0xe000,0)));
      check(f.mem,Flash.A,fw.image);check(f.mem,0,fw.boot);check(f.mem,0x8000,fw.partitions);
      System.out.println("USB · both directions, no-op, first install and flash verification OK");
      // Reinstalling the exact same version is meaningful only on explicit
      // format. The phone must leave NVS and media alone until health checks.
      f.init(fw,false);f.copy(Flash.A,fw.image);
      update.run();require(f.erases.isEmpty());
      for(int step=0;step<2;step++){
        f.erases.clear();
        int next=step==0?0xf000:0xe000,slot=step==0?Flash.B:Flash.A,seq=2+step;
        format.run();
        require(f.erases.equals(Arrays.asList(slot,next)));
        check(f.mem,slot,fw.image);
        check(f.mem,next,words(seq));
        check(f.mem,next+4,"MicaFR02".getBytes("US-ASCII"));
        check(f.mem,next+12,words(~seq));
        check(f.mem,next+16,Arrays.copyOfRange(fw.image,176,184));
        check(f.mem,next+24,words(0,otaCrc(seq)));
        require(f.mem[0x9200]==98 && f.mem[0x911234]==13);
        f.copy(next+24,words(2));
      }
      f.mem[Flash.A+444]^=2;update.run();
      for(int i=4;i<24;i++)require(f.mem[0xf000+i]==-1);
      System.out.println("USB · explicit reset only, bound to verified image and sequence, normal upgrade drops old request OK");
    }
  }
}
