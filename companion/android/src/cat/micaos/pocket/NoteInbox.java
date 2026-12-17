package cat.micaos.pocket;

import java.io.*;
import java.nio.file.Files;
import java.security.*;
import java.util.Arrays;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;
import static java.nio.charset.StandardCharsets.UTF_8;

/** One authenticated background transfer. All disk operations run on a serial
 * executor. No Activity, speech service or model has access to partial data. */
final class NoteInbox implements Closeable {
  interface DirectorySync {void sync(File folder)throws Exception;}
  private static final String HEX="0123456789abcdef";
  static String hex(byte[] value){
    StringBuilder s=new StringBuilder(2*value.length);
    for(byte b:value)s.append(HEX.charAt((b&255)>>>4)).append(HEX.charAt(b&15));
    return s.toString();
  }
  static String challenge(String key,String nonce)throws Exception{
    if(!key.matches("[a-f0-9]{32}")||!nonce.matches("[a-f0-9]{32}"))throw new IOException();
    Mac mac=Mac.getInstance("HmacSHA256");
    mac.init(new SecretKeySpec(key.getBytes(UTF_8),"HmacSHA256"));
    return hex(mac.doFinal(nonce.getBytes(UTF_8)));
  }
  private static MessageDigest hash()throws Exception{return MessageDigest.getInstance("SHA-256");}
  private static byte[] digest(File file,long length)throws Exception{
    if(!file.isFile()||file.length()!=length)throw new IOException();
    MessageDigest result=hash();
    int n;long count=0;
    try(InputStream input=new FileInputStream(file)){
      byte[] block=new byte[16384];
      while((n=input.read(block))!=-1){
        count+=n;if(count>length)throw new IOException();
        result.update(block,0,n);
      }
    }
    if(count!=length)throw new IOException();
    return result.digest();
  }
  private static final class Part implements Closeable {
    File file;
    FileOutputStream disk;
    BufferedOutputStream output;
    long size;
    Part(File root)throws IOException{
      file=File.createTempFile(".mica-",".part",root);
      try{disk=new FileOutputStream(file);output=new BufferedOutputStream(disk,8192);}
      catch(IOException e){file.delete();throw e;}
    }
    void write(byte[] raw)throws IOException{
      size+=raw.length-4;
      if(size>20000000)throw new IOException();
      output.write(raw,4,raw.length-4);
    }
    void seal()throws IOException{
      output.flush();disk.getFD().sync();output.close();output=null;
    }
    void move(File to)throws IOException{
      Files.move(file.toPath(),to.toPath());file=null;
    }
    public void close(){
      if(output!=null)try{output.close();}catch(IOException ignored){}
      if(file!=null)file.delete();
    }
  }
  private final File root;
  private final String peer,ext,id;
  final String nonce;
  private final long utc;
  private Part audio,marks;
  private int next,digits;
  private boolean sealed;
  NoteInbox(File root,String peer,String nonce,String meta)throws IOException{
    this.root=root;this.peer=peer;this.nonce=nonce;
    if(peer.isEmpty()||!nonce.matches("[a-f0-9]{32}")||
       !meta.matches("[1-9][0-9]{0,9},[0-9]{1,10},(ogg|wav)"))throw new IOException();
    String[] row=meta.split(",");
    id=row[0];utc=Long.parseLong(row[1]);ext=row[2];
    if(utc>4294967295L||Long.parseLong(id)>4294967295L)throw new IOException();
    try{audio=new Part(root);marks=new Part(root);}
    catch(IOException e){close();throw e;}
  }
  void chunk(byte[] raw)throws IOException{
    if(sealed||raw.length<5||raw.length>174||raw[0]!='^'||
        ((raw[2]&255)|((raw[3]&255)<<8))!=(next++&65535))throw new IOException();
    if(raw[1]=='M'){
      if(audio.size>0||!ext.equals("ogg")||marks.size>4000000)throw new IOException();
      for(int i=4;i<raw.length;i++){
        if(raw[i]=='\n'&&digits>0)digits=0;
        else if(raw[i]<'0'||raw[i]>'9'||++digits>8)throw new IOException();
      }
      marks.write(raw);
    }else if(raw[1]=='O'&&digits==0)audio.write(raw);
    else throw new IOException();
  }
  private String proof(File sound,File times)throws Exception{
    MessageDigest both=hash();
    if(marks.size>0)both.update(digest(times,marks.size));
    else{
      if(times.exists()&&times.length()!=0)throw new IOException();
      both.update(hash().digest());
    }
    both.update(digest(sound,audio.size));
    return hex(both.digest());
  }
  private File known(String fingerprint,String expected)throws Exception{
    File[] indexes=root.listFiles((dir,n)->n.endsWith("."+ext+".origin"));
    if(indexes==null)throw new IOException();
    for(File index:indexes){
      if(index.length()!=64||!Arrays.equals(Files.readAllBytes(index.toPath()),fingerprint.getBytes(UTF_8)))continue;
      File sound=new File(root,index.getName().substring(0,index.getName().length()-7));
      File times=new File(root,sound.getName()+".marks");
      try{if(proof(sound,times).equals(expected))return sound;}
      catch(IOException ignored){} // The older local copy was removed or damaged.
    }
    return null;
  }
  File finish(String summary,DirectorySync sync)throws Exception{
    if(sealed||audio.size<44||digits!=0||!summary.matches("[0-9]{1,8},[0-9a-f]{64}"))throw new IOException();
    sealed=true;
    String[] row=summary.split(",");
    if(Long.parseLong(row[0])!=audio.size)throw new IOException();
    audio.seal();marks.seal();
    try(DataInputStream data=new DataInputStream(new FileInputStream(audio.file))){
      if(data.readInt()!=(ext.equals("ogg")?0x4f676753:0x52494646))throw new IOException();
    }
    if(!row[1].equals(proof(audio.file,marks.file)))throw new IOException();
    String origin=hex(hash().digest((peer+"|"+id+"|"+utc+"|"+row[1]).getBytes(UTF_8)));
    File existing=known(origin,row[1]);
    if(existing!=null){sync.sync(root);return existing;}
    long stamp=utc>=1577836800L&&utc*1000<=System.currentTimeMillis()+86400000L?utc*1000:System.currentTimeMillis();
    for(int attempt=0;attempt<10000;attempt++){
      File sound=new File(root,(stamp+attempt)+"."+ext);
      File times=new File(root,sound.getName()+".marks"),index=new File(root,sound.getName()+".origin");
      if(sound.exists()||times.exists()||index.exists())continue;
      if(!index.createNewFile())continue;
      boolean moved=false;
      try{
        try(FileOutputStream file=new FileOutputStream(index)){
          file.write(origin.getBytes(UTF_8));file.getFD().sync();
        }
        if(marks.size>0)marks.move(times);
        audio.file.setLastModified(stamp);
        audio.move(sound);moved=true;
        sync.sync(root);
        if(!row[1].equals(proof(sound,times)))throw new IOException();
        return sound;
      }finally{
        if(!moved){index.delete();if(marks.file==null)times.delete();}
      }
    }
    throw new IOException();
  }
  @Override public void close(){
    if(audio!=null)audio.close();
    if(marks!=null)marks.close();
  }
}
