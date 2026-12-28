package cat.micaos.pocket;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Arrays;
import static cat.micaos.pocket.UsbFirmware.*;

/** Small ESP32-S3 ROM client for native USB Serial/JTAG. No arbitrary
 * commands, erase-all, serial console, bootloader download or RAM stub.
 * https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/serial-protocol.html
 */
final class EspUsb {
  enum Mode { UPDATE, FORMAT, BLANK }
  interface Port extends Closeable {
    int read(byte[] dst,int timeout)throws IOException;
    void write(byte[] packet)throws IOException;
    void lines(int dtrRts)throws IOException;
    void pause(int ms)throws IOException;
  }
  interface Progress {void update(int percent,String stage);}
  private final Port port;
  private final Progress progress;
  private static final int CAP=32*1024*1024, SECTOR=4096, BLOCK=1024, TABLE_AT=0x8000, SELECT=0xe000;
  private static final int[] SLOT={0x10000,0x490000};
  private static final int SYNC=8, SECURITY=0x14, READ=0x0e, BEGIN=2, DATA=3, MD5=0x13;
  private static final int RTC=0x60008000, SPI=0x60002000;
  private final byte[] input=new byte[512];
  private int next,available;
  private boolean synchronizedRom,verified,wrote;
  EspUsb(Port port,Progress progress){this.port=port;this.progress=progress;}
  private static void put(byte[] data,int at,int v){
    for(int i=0;i<4;i++)data[at+i]=(byte)(v>>>(8*i));
  }
  static byte[] words(int... values){
    byte[] data=new byte[values.length*4];
    for(int i=0;i<values.length;i++)put(data,i*4,values[i]);
    return data;
  }
  private static byte[] encode(int op,int sum,byte[] data){
    byte[] packet=new byte[data.length+8];
    packet[1]=(byte)op;packet[2]=(byte)data.length;packet[3]=(byte)(data.length>>8);
    put(packet,4,sum);System.arraycopy(data,0,packet,8,data.length);
    ByteArrayOutputStream out=new ByteArrayOutputStream(packet.length+32);out.write(0xc0);
    for(byte b:packet){
      int x=b&255;
      if(x==0xc0||x==0xdb){out.write(0xdb);out.write(x==0xc0?0xdc:0xdd);}
      else out.write(x);
    }
    out.write(0xc0);return out.toByteArray();
  }
  private byte[] frame(long deadline)throws IOException{
    ByteArrayOutputStream packet=new ByteArrayOutputStream(96);
    boolean escape=false,started=false;
    while(System.nanoTime()<deadline){
      if(next>=available){
        int ms=(int)Math.max(1,(deadline-System.nanoTime())/1000000);
        available=port.read(input,Math.min(ms,800));next=0;
        if(available<=0)continue;
      }
      int x=input[next++]&255;
      if(!started){if(x==0xc0)started=true;continue;}
      if(escape){
        if(x==0xdc)x=0xc0;
        else if(x==0xdd)x=0xdb;
        else throw new IOException("Resposta USB incorrecta.");
        escape=false;
      }else if(x==0xdb){escape=true;continue;}
      else if(x==0xc0){
        if(packet.size()==0)continue;
        return packet.toByteArray();
      }
      if(packet.size()>256)throw new IOException("Resposta USB massa llarga.");
      packet.write(x);
    }
    throw new InterruptedIOException("La placa no respon. Comprova el cable de dades i el mode BOOT.");
  }
  private byte[] command(int op,byte[] payload,int checksum,int count,int timeout)throws IOException{
    port.write(encode(op,checksum,payload));
    long until=System.nanoTime()+timeout*1000000L;
    for(int tries=0;tries<24;tries++){
      byte[] p=frame(until);
      if(p.length<10||p[0]!=1)throw new IOException("Resposta del carregador incompleta.");
      if((p[1]&255)==SYNC && op!=SYNC)continue; // the ROM sends multiple SYNC replies
      int length=(p[2]&255)|((p[3]&255)<<8);
      if((p[1]&255)!=op||length!=p.length-8||length!=count+4||p[8+count]!=0)
        throw new IOException("El carregador USB ha rebutjat una ordre ("+Integer.toHexString(op)+").");
      return p;
    }
    throw new IOException("No s’ha pogut sincronitzar la placa.");
  }
  private byte[] cmd(int op,int count,int... args)throws IOException{
    return command(op,words(args),0,count,4000);
  }
  private int reg(int address)throws IOException{return le(cmd(10,0,address),4);}
  private void set(int address,int value)throws IOException{cmd(9,0,address,value,-1,0);}
  private void enter()throws IOException{
    // Native Espressif USB-JTAG reset. DTR is bit 0, RTS bit 1.
    port.lines(0);port.pause(100);port.lines(1);port.pause(100);
    port.lines(3);port.lines(2);port.pause(100);port.lines(0);port.pause(150);
    byte[] ping=new byte[36];ping[0]=7;ping[1]=7;ping[2]=0x12;ping[3]=0x20;
    Arrays.fill(ping,4,ping.length,(byte)0x55);
    for(int n=0;;n++)try{command(SYNC,ping,0,0,550);break;}
    catch(InterruptedIOException timeout){if(n==5)throw timeout;}
    byte[] info=cmd(SECURITY,20);
    if(le(info,20)!=9)throw new IOException("Cal un ESP32-S3.");
    if((le(info,8)&5)!=0 || info[12]!=0)
      throw new IOException("Placa protegida. Fes servir el seu instal·lador signat.");
    synchronizedRom=true;
    // The S3 USB reset does not clear both watchdogs. These volatile
    // controls last until reboot. No eFuse or other permanent register writes.
    set(RTC+0xb0,0x50d83aa1);set(RTC+0x98,0);set(RTC+0xb0,0);
    set(RTC+0xb8,0x8f1d312a);set(RTC+0xb4,reg(RTC+0xb4)|0x80000000);set(RTC+0xb8,0);
    cmd(0x0d,0,0,0);
    int id=flashId(),size=(id>>>16)&255;
    if((id&255)==0 || (id&255)==255 || (size!=0x19 && size!=0x39))
      throw new IOException("La placa ha de tenir 32 MB de memòria flaix.");
    cmd(0x0b,0,0,CAP,65536,SECTOR,256,65535);
  }
  private int flashId()throws IOException{
    // Standard JEDEC Read ID over the S3's SPI1 flash controller.
    int user=reg(SPI+0x18),instruction=reg(SPI+0x20),bits=reg(SPI+0x28);
    try{
      set(SPI+0x28,23);set(SPI+0x18,0x90000000);set(SPI+0x20,0x7000009f);
      set(SPI+0x58,0);set(SPI,1<<18);
      for(int i=0;i<12;i++)if((reg(SPI)&(1<<18))==0)return reg(SPI+0x58);
      throw new IOException("No es pot identificar la memòria.");
    }finally{set(SPI+0x18,user);set(SPI+0x20,instruction);set(SPI+0x28,bits);}
  }
  private byte[] readAt(int address,int n)throws IOException{
    byte[] target=new byte[n];
    for(int i=0;i<n;i+=64){
      int size=Math.min(n-i,64);
      byte[] p=cmd(READ,64,address+i,size);
      System.arraycopy(p,8,target,i,size);
    }
    return target;
  }
  private String checksum(int address,int n)throws IOException{
    // The ESP ROM provides MD5 for verifying serial transfer integrity.
    // Authenticity is verified separately, before opening the USB port.
    return new String(command(MD5,words(address,n,0,0),0,32,60000),8,32,StandardCharsets.US_ASCII);
  }
  private void writeAt(int address,byte[] bytes,int from,int to)throws IOException{
    int blocks=(bytes.length+BLOCK-1)/BLOCK;
    int length=blocks*BLOCK;
    if(address%SECTOR!=0||length<=0||
        !((address==SLOT[0]||address==SLOT[1])&&length<=CAPACITY ||
          (address==SELECT||address==SELECT+SECTOR)&&length==SECTOR ||
          address==TABLE_AT&&length==3072 || address==0&&length<=0x8000))
      throw new IOException("Regió d’escriptura no vàlida.");
    wrote=true;
    command(BEGIN,words(length,blocks,BLOCK,address,0),0,0,120000);
    byte[] block=new byte[BLOCK+16];put(block,0,BLOCK);
    int previous=-1;
    for(int i=0;i<blocks;i++){
      put(block,4,i);Arrays.fill(block,16,block.length,(byte)255);
      System.arraycopy(bytes,i*BLOCK,block,16,Math.min(BLOCK,bytes.length-i*BLOCK));
      int sum=0xef;
      for(int j=16;j<block.length;j++)sum^=block[j]&255;
      command(DATA,block,sum,0,8000);
      int current=from+(to-from)*(i+1)/blocks;
      if(current!=previous)progress.update(current,"Escrivint i verificant micaOS…");
      previous=current;
    }
    if(!checksum(address,bytes.length).equalsIgnoreCase(hex(digest("MD5").digest(bytes))))
      throw new IOException("La verificació de l’escriptura ha fallat.");
  }
  // ESP-IDF bootloader_common_ota_select_crc uses CRC32-LE with seed
  // 0xffffffff, covering only the four little-endian sequence bytes.
  static int otaCrc(int seq){
    int crc=0;
    for(int n=0;n<32;n++){
      int bit=(crc^seq)&1;
      crc=(crc>>>1)^(bit==0?0:0xedb88320);seq>>>=1;
    }
    return ~crc;
  }
  static int selection(byte[] record)throws IOException{
    int seq=le(record,0),state=le(record,24);
    if(seq==-1 || seq==0 || le(record,28)!=otaCrc(seq) || state==3 || state==4)return 0;
    if(seq<0 || (state!=2 && state!=-1))
      throw new IOException("Cal completar l’arrencada anterior abans d’actualitzar.");
    return seq;
  }
  private void select(int address,int sequence,UsbFirmware format)throws IOException{
    byte[] record=new byte[SECTOR];Arrays.fill(record,(byte)255);
    put(record,0,sequence);put(record,24,0);put(record,28,otaCrc(sequence));
    if(format!=null){
      // Only a freshly verified bundled image receives this one-shot request.
      // Leave both the active OTA record and all user partitions untouched.
      System.arraycopy(UsbFirmware.FORMAT.getBytes(StandardCharsets.US_ASCII),0,record,4,8);
      put(record,12,~sequence);
      System.arraycopy(format.image,UsbFirmware.ELF_DIGEST,record,16,8);
    }
    writeAt(address,record,95,98);
    if(!Arrays.equals(readAt(address,32),Arrays.copyOf(record,32)))
      throw new IOException("No s’ha pogut verificar l’arrencada.");
  }
  private static boolean empty(byte[] data){
    for(byte b:data)if((b&255)!=255)return false;
    return true;
  }
  private void program(UsbFirmware fw,Mode mode)throws IOException{
    progress.update(2,"Comprovant les particions…");
    byte[] table=readAt(TABLE_AT,3072),boot=readAt(0,19968);
    if(mode==Mode.BLANK){
      if(fw.boot==null || !empty(boot)||!empty(table))throw new IOException("No és una placa buida. Tria Actualitza.");
      // First install is deliberately limited to erased boards. Refuse an
      // unknown factory image, even on a matching S3, without erasing it.
      byte[] ff=new byte[SECTOR];Arrays.fill(ff,(byte)255);
      MessageDigest blank=digest("MD5");
      for(int at=0;at<0x910000;at+=SECTOR)blank.update(ff);
      if(!checksum(0,0x910000).equalsIgnoreCase(hex(blank.digest())))
        throw new IOException("La placa no està buida. Fes una còpia per USB a l’ordinador.");
      writeAt(SLOT[0],fw.image,4,91);
      writeAt(TABLE_AT,fw.partitions,91,94);
      select(SELECT,1,null);
      writeAt(0,fw.boot,98,99);
      return;
    }
    if(!hash(table).equals(TABLE)||!hash(boot).equals(BOOT))
      throw new IOException("No s’ha trobat una instal·lació compatible. Conserva una còpia amb l’instal·lador d’ordinador.");
    // The watch must finish an interrupted reset before we replace either app.
    byte[] journal="micaOS/1.75C/format/data/v1\0".getBytes(StandardCharsets.US_ASCII);
    if(Arrays.equals(readAt(0x910000,journal.length),journal))
      throw new IOException("Hi ha un format pendent. Engega la Mica i deixa que acabi abans d’instal·lar.");
    int first=selection(readAt(SELECT,32)),second=selection(readAt(SELECT+SECTOR,32));
    int current=Math.max(first,second);
    if(current<=0||first==second||current==Integer.MAX_VALUE)
      throw new IOException("No es pot determinar la partició activa. Utilitza l’instal·lador d’ordinador.");
    int active=SLOT[(current-1)%2];
    byte[] header=readAt(active,32);
    if((header[0]&255)!=0xe9 || header[12]!=9 || header[13]!=0 || (header[3]&0xf0)!=0x50)
      throw new IOException("La imatge activa no és compatible.");
    // The old application and its OTA record stay intact until the new
    // app has booted successfully. Losing USB before select is recoverable.
    if(mode==Mode.UPDATE && checksum(active,fw.image.length).equalsIgnoreCase(hex(digest("MD5").digest(fw.image)))){
      progress.update(99,"Aquesta versió ja està instal·lada.");return;
    }
    writeAt(SLOT[current%2],fw.image,4,94);
    select(first>second?SELECT+SECTOR:SELECT,current+1,mode==Mode.FORMAT?fw:null);
  }
  private void restart()throws IOException{
    boolean bootHeld=(reg(0x60004038)&8)==0;
    if((reg(RTC+0x12c)&1)!=0)cmd(9,0,RTC+0x12c,0,1,0);
    if(bootHeld){
      set(RTC+0xb0,0x50d83aa1);set(RTC+0x9c,2000);set(RTC+0x98,0xd0000102);
      set(RTC+0xb0,0);
    }else{
      port.lines(0);port.lines(2);port.pause(110);port.lines(0);
    }
  }
  void install(UsbFirmware fw,Mode mode)throws IOException{
    if(fw==null || mode==null || (mode!=Mode.UPDATE && fw.boot==null))
      throw new IOException("Per a aquesta operació, tria el sistema inclòs a Mica Pocket.");
    progress.update(0,"Identificant la Waveshare…");
    try{
      enter();program(fw,mode);verified=true;
    }finally{
      if(synchronizedRom)try{restart();}
      catch(IOException e){
        if(verified)throw new IOException("Escriptura verificada. Apaga la Mica i torna-la a encendre amb PWR.",e);
      }
    }
    progress.update(100,mode==Mode.FORMAT?"Escriptura verificada. El rellotge comprovarà el sistema abans de formatar.":
                    "Escriptura verificada. Espera que la Mica arrenqui.");
  }
  boolean wrote(){return wrote;}
  boolean verified(){return verified;}
}
