package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import java.util.concurrent.TimeUnit;
import java.util.zip.ZipFile;
import static cat.micaos.pocket.UsbFirmware.*;

/** Sends the exact Android commands to the S3 boot ROM in QEMU over UART.
 * Emulates the USB cable, not the response packets. Only a temporary image
 * initialized from the published firmware and the signed APK is writable. */
final class UsbRomCheck {
  static byte[] asset(ZipFile apk,String name)throws IOException{
    return read(apk.getInputStream(apk.getEntry("assets/"+name)),CAPACITY);
  }
  static UsbFirmware bundled(ZipFile apk)throws IOException{
    Properties props=new Properties();
    try(InputStream p=apk.getInputStream(apk.getEntry("assets/pocket.properties"))){props.load(p);}
    return UsbFirmware.bundled(asset(apk,"pocket.bin"),asset(apk,"bootloader.bin"),asset(apk,"partitions.bin"),props);
  }
  static class Uart implements EspUsb.Port {
    final Process vm;
    final InputStream in;
    final OutputStream out;
    Uart(File drive)throws IOException{
      vm=new ProcessBuilder("build/qemu/out/qemu-system-xtensa","-L","build/qemu/source/pc-bios",
        "-machine","esp32s3","-m","8M","-nographic","-monitor","none","-serial","stdio",
        "-drive","file="+drive+",if=mtd,format=raw","-nic","none",
        "-global","driver=ssi_psram,property=is_octal,value=on",
        "-global","driver=esp32s3.gpio,property=strap_mode,value=0")
        .redirectError(ProcessBuilder.Redirect.INHERIT).start();
      in=vm.getInputStream();out=vm.getOutputStream();
    }
    public void lines(int bits){}
    public void pause(int ms)throws IOException{
      try{Thread.sleep(ms);}catch(InterruptedException e){throw new InterruptedIOException();}
    }
    public void write(byte[] packet)throws IOException{
      out.write(packet);out.flush();
    }
    public int read(byte[] dst,int timeout)throws IOException{
      long until=System.nanoTime()+timeout*1000000L;
      while(in.available()==0){
        if(!vm.isAlive())throw new IOException("QEMU stopped");
        if(System.nanoTime()>=until)return 0;
        pause(1);
      }
      return in.read(dst,0,Math.min(64,dst.length));
    }
    public void close()throws IOException{
      vm.destroy();
      try{if(!vm.waitFor(5,TimeUnit.SECONDS))vm.destroyForcibly();}
      catch(InterruptedException e){vm.destroyForcibly();throw new InterruptedIOException();}
    }
  }
  static void check(byte[] flash,int at,byte[] expected){
    if(!Arrays.equals(Arrays.copyOfRange(flash,at,at+expected.length),expected))
      throw new AssertionError("Unexpected content at 0x"+Integer.toHexString(at));
  }
  public static void main(String[] args)throws Exception{
    boolean format=Boolean.getBoolean("mica.format");
    try(ZipFile apk=new ZipFile(args[0])){
      UsbFirmware updated=bundled(apk);
      UsbFirmware original=release(read(new FileInputStream(args[1]),HEADER+CAPACITY),asset(apk,"mica-release.der"));
      File drive=File.createTempFile("mica-s3-", ".bin",new File("build"));
      System.out.println("QEMU image "+drive+" · "+original.label+" -> "+updated.label);
      byte[] before=new byte[32<<20];Arrays.fill(before,(byte)255);
      System.arraycopy(updated.boot,0,before,0,updated.boot.length);
      System.arraycopy(updated.partitions,0,before,0x8000,updated.partitions.length);
      System.arraycopy(original.image,0,before,0x10000,original.image.length);
      before[0xe000]=1;before[0xe001]=before[0xe002]=before[0xe003]=0;
      System.arraycopy(EspUsb.words(0x4743989a),0,before,0xe01c,4);
      before[0x9444]=71;before[0x1002222]=89;
      try{
        java.nio.file.Files.write(drive.toPath(),before);
        try(Uart port=new Uart(drive)){
          new EspUsb(port,(n,s)->{if(n%10==0||n==2||n>=94)System.out.println(n+"% "+s);})
            .install(updated,format?EspUsb.Mode.FORMAT:EspUsb.Mode.UPDATE);
          port.pause(200);
        }
        byte[] after=java.nio.file.Files.readAllBytes(drive.toPath());
        // The bundled image and latest.mica are identical from 1.0 onwards.
        // A normal reinstall must not write a byte or switch OTA slots.
        if(!format&&Arrays.equals(original.image,updated.image)){
          check(after,0,before);
          System.out.println("MICA S3 ROM PASS · same release, entire flash unchanged");
          return;
        }
        check(after,0,Arrays.copyOf(before,0xf000));
        check(after,0x10000,Arrays.copyOfRange(before,0x10000,0x490000));
        check(after,0x490000,updated.image);
        check(after,0x910000,Arrays.copyOfRange(before,0x910000,before.length));
        check(after,0xf000,EspUsb.words(2));
        check(after,0xf018,EspUsb.words(0,EspUsb.otaCrc(2)));
        if(format){
          check(after,0xf004,"MicaFR02".getBytes("US-ASCII"));
          check(after,0xf00c,EspUsb.words(~2));
          check(after,0xf010,Arrays.copyOfRange(updated.image,176,184));
        }else for(int i=4;i<24;i++)if(after[0xf000+i]!=-1)throw new AssertionError("Unexpected reset request");
        System.out.println("MICA S3 ROM PASS · previous slot, NVS and files preserved");
      }finally{if(!Boolean.getBoolean("mica.keepFlash"))java.nio.file.Files.delete(drive.toPath());}
    }
  }
}
