package cat.micaos.pocket;

import java.io.*;
import java.nio.*;
import java.nio.file.Files;
import java.nio.charset.StandardCharsets;

// A .take never appears in the library. It can become a playable WAV even
// if Android stopped the process in the middle of writing the next sample.
final class Take implements Closeable {
  private final File temporary;
  private final RandomAccessFile output;
  private long bytes,synced;
  private int count;
  static final long LIMIT=32000L*7200;

  Take(File folder,long timestamp)throws IOException {
    temporary=new File(folder,timestamp+".take");
    if(!temporary.createNewFile())throw new IOException();
    output=new RandomAccessFile(temporary,"rw");
    output.write(new byte[44]);
  }
  long millis(){return bytes/32;}
  void append(byte[] pcm,int size)throws IOException {
    if(size<0 || size>pcm.length || (size&1)!=0 || bytes+size>LIMIT)throw new IOException();
    output.write(pcm,0,size);bytes+=size;
    if(bytes-synced>=64000){output.getFD().sync();synced=bytes;}
  }
  int mark()throws IOException {
    if(count<256 && bytes>0){
      String marker=millis()+"\n";
      try(FileOutputStream file=new FileOutputStream(temporary+".marks",true)){
        file.write(marker.getBytes(StandardCharsets.US_ASCII));
        file.getFD().sync();
        count++;
      }
    }
    return count;
  }
  public void close()throws IOException {output.close();}
  File finish()throws IOException {close();return recover(temporary);}
  static File recover(File pending)throws IOException {
    if(!pending.getName().matches("[0-9]+\\.take"))throw new IOException();
    File marks=new File(pending+".marks");
    if(pending.length()<44+3200){
      Files.deleteIfExists(marks.toPath());Files.deleteIfExists(pending.toPath());
      return null;
    }
    int length=(int)(Math.min(LIMIT,pending.length()-44)&~1L);
    try(RandomAccessFile r=new RandomAccessFile(pending,"rw")){
      ByteBuffer b=ByteBuffer.allocate(44).order(ByteOrder.LITTLE_ENDIAN);
      b.putInt(0x46464952).putInt(length+36).putInt(0x45564157).putInt(0x20746d66)
       .putInt(16).putShort((short)1).putShort((short)1).putInt(16000).putInt(32000)
       .putShort((short)2).putShort((short)16).putInt(0x61746164).putInt(length);
      r.setLength(length+44L);r.write(b.array());r.getFD().sync();
    }
    File target=new File(pending.getPath().replaceFirst("\\.take$",".wav"));
    if(target.exists())throw new IOException();
    if(marks.isFile()){
      File complete=new File(target+".marks");
      try(BufferedReader r=new BufferedReader(new FileReader(marks));
          BufferedWriter w=new BufferedWriter(new FileWriter(complete))){
        String line;
        while((line=r.readLine())!=null)if(line.matches("[0-9]{1,8}")&&Long.parseLong(line)<=length/32){
          w.write(line);w.write('\n');
        }
      }
    }
    Files.move(pending.toPath(),target.toPath());
    marks.delete();
    return target;
  }
}
