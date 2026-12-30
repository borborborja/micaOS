package cat.micaos.pocket;

import java.io.*;
import java.nio.file.*;
import java.util.Arrays;
import java.util.Locale;
import java.util.zip.CRC32;
import static java.nio.charset.StandardCharsets.US_ASCII;

/** Talk to the running Xtensa Studio service using Pocket's USB driver.
 * The QEMU harness supplies an already-connected socket on stdin/stdout.
 * There are deliberately no host USB APIs or reset controls here. */
public final class StudioGuest implements EspUsb.Port {
  public int read(byte[] dst,int timeout)throws IOException{
    long end=System.nanoTime()+timeout*1000000L;
    while(System.in.available()==0){
      if(System.nanoTime()>=end)return 0;
      pause(1);
    }
    return System.in.read(dst);
  }
  public void write(byte[] packet)throws IOException{
    System.out.write(packet);System.out.flush();
    if(System.out.checkError())throw new EOFException();
  }
  public void lines(int flags){throw new AssertionError("Unexpected attempt to reset the board");}
  public void pause(int ms)throws IOException{
    try{Thread.sleep(ms);}catch(InterruptedException e){throw new InterruptedIOException();}
  }
  public void close(){}
  private static String hex(long n,int digits){
    return String.format(Locale.ROOT,"%0"+digits+"x",n);
  }
  private static String receive(StudioSerial usb,String id)throws Exception{
    long end=System.nanoTime()+30000000000L;
    StringBuilder inventory=new StringBuilder();
    while(System.nanoTime()<end){
      String line=usb.read(id);
      if(!line.isEmpty()){
        String row=line.substring(9);
        if(row.equals("+")||row.equals("="))return inventory.toString();
        if(row.startsWith("!"))throw new AssertionError(row);
        if(!row.equals("?"))inventory.append(row).append('\n');
      }
      Thread.sleep(25);
    }
    throw new IOException("Missing confirmation");
  }
  public static void main(String[] args)throws Exception{
    int seq=1;
    try(StudioSerial usb=new StudioSerial(new StudioGuest())){
      usb.open();
      java.util.Map<Integer,String> pets=new java.util.LinkedHashMap<>();
      for(String entry:args){
        String[] parts=entry.split(",",3);
        String type=parts[0],crc=parts[1],id=hex(seq++,8);
        byte[] data=Files.readAllBytes(Paths.get(parts[2]));
        CRC32 check=new CRC32();check.update(data);
        if(!crc.equals(hex(check.getValue(),8)))throw new AssertionError("Invalid fixture");
        int digits=data.length>65535?6:4,chunk=162-digits;
        long start=System.nanoTime();
        usb.send(("@+"+id+type+hex(data.length,digits)+crc).getBytes(US_ASCII));
        byte[][] frames=new byte[(data.length+chunk-1)/chunk][];
        for(int pos=0;pos<data.length;pos+=chunk){
          byte[] header=("@:"+id+hex(pos,digits)).getBytes(US_ASCII);
          int n=Math.min(chunk,data.length-pos);
          byte[] frame=Arrays.copyOf(header,header.length+n);
          System.arraycopy(data,pos,frame,header.length,n);
          frames[pos/chunk]=frame;
        }
        int writes=0;
        for(int i=0;i<frames.length;writes++)i=usb.chunks(frames,i);
        System.err.println("USB "+frames.length+" blocks in "+writes+" writes");
        if(writes!=(frames.length+3)/4)throw new AssertionError("Unexpected USB window");
        usb.send(("@="+id).getBytes(US_ASCII));
        receive(usb,id);
        id=hex(seq++,8);
        int slot=type.equals("P")?8:type.equals("U")?14:type.equals("V")?15:0;
        if(slot!=0)pets.put(slot,crc);
        usb.send(("@?"+id+(slot!=0?"3":"")).getBytes(US_ASCII));
        String inventory=receive(usb,id);
        if(!inventory.contains(crc))throw new AssertionError("Missing "+type+" checksum");
        for(java.util.Map.Entry<Integer,String> pet:pets.entrySet()){
          boolean installed=false;
          for(String row:inventory.split("\n"))
            if(row.startsWith("P|")&&row.contains("|"+pet.getValue()+"|")&&row.endsWith("|"+pet.getKey()))installed=true;
          if(!installed)throw new AssertionError("Lost pet in "+pet.getKey());
        }
        System.err.println("USB "+type+" · "+data.length+" bytes · checked "+crc+
            " in "+(System.nanoTime()-start)/1000000+" ms");
      }
    }
  }
}
