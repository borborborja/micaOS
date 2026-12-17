package cat.micaos.pocket;

import java.io.*;
import java.nio.file.*;
import java.security.*;
import java.util.Arrays;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Portable fault-injection checks for the same private receiver used by Pocket. */
public final class InboxCheck {
  private static final String nonce="aa00bb11cc22dd33ee44ff5500667788";
  private static final String peer="test-local";
  private static final String meta="9,1700123456,ogg";
  private static final byte[] marks="5\n1110\n".getBytes(UTF_8);
  private static final byte[] none=new byte[0];
  private static File root;
  private static byte[] ogg;
  interface Job {void run()throws Exception;}
  private static void require(boolean valid){if(!valid)throw new AssertionError();}
  private static void fails(Job job)throws Exception{
    try{job.run();throw new AssertionError("Unexpected success");}
    catch(IOException expected){}
  }
  private static String summary(byte[] times,byte[] sound)throws Exception{
    MessageDigest sha=MessageDigest.getInstance("SHA-256");
    byte[] a=sha.digest(times),b=sha.digest(sound);
    sha.update(a);sha.update(b);
    return sound.length+","+NoteInbox.hex(sha.digest());
  }
  private static int send(NoteInbox to,char kind,int next,byte[] bytes)throws IOException{
    for(int i=0;i<bytes.length;i+=170){
      int n=Math.min(170,bytes.length-i);
      byte[] p=new byte[4+n];
      p[0]='^';p[1]=(byte)kind;p[2]=(byte)next;p[3]=(byte)(next>>8);
      System.arraycopy(bytes,i,p,4,n);to.chunk(p);next++;
    }
    return next;
  }
  private static void parts(NoteInbox to)throws IOException{
    int next=send(to,'M',0,marks);
    send(to,'O',next,ogg);
  }
  private static File deliver(String peer,NoteInbox.DirectorySync sync)throws Exception{
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      parts(to);
      return to.finish(summary(marks,ogg),sync);
    }
  }
  private static int count(String suffix){
    File[] saved=root.listFiles((d,n)->n.endsWith(suffix));
    require(saved!=null);return saved.length;
  }
  private static void check()throws Exception{
    fails(()->new NoteInbox(root,peer,nonce,"9,1700123456,../ogg"));
    fails(()->new NoteInbox(root,peer,nonce,"1,4294967296,wav"));
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      fails(()->send(to,'M',0,"123\nx\n".getBytes(UTF_8)));
    }
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      fails(()->send(to,'O',1,ogg)); // lost packet
    }
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      int n=send(to,'O',0,ogg);fails(()->send(to,'M',n,marks));
    }
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      parts(to);
      fails(()->to.finish(summary(none,ogg),dir->{})); // good audio, missing marks
    }
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      int n=send(to,'M',0,marks);
      send(to,'O',n,Arrays.copyOf(ogg,ogg.length-1));
      fails(()->to.finish(summary(marks,ogg),dir->{}));
    }
    try(NoteInbox to=new NoteInbox(root,peer,nonce,meta)){
      byte[] changed=ogg.clone();changed[changed.length-1]^=1;
      int n=send(to,'M',0,marks);send(to,'O',n,changed);
      fails(()->to.finish(summary(marks,ogg),dir->{}));
    }
    require(root.list().length==0);
    // Disk sync failed after rename. The sender must receive no receipt.
    // Retry must verify that same file again and resync its parent.
    fails(()->deliver(peer,d->{throw new IOException("sync error");}));
    require(count(".ogg")==1&&count(".part")==0);
    int[] calls={0};
    File first=deliver(peer,d->calls[0]++);
    require(calls[0]==1&&count(".ogg")==1&&count(".marks")==1);
    require(Arrays.equals(Files.readAllBytes(first.toPath()),ogg));
    require(Arrays.equals(Files.readAllBytes(new File(first+".marks").toPath()),marks));
    require(deliver(peer,d->{}).equals(first));
    require(!deliver("second-device",d->{}).equals(first));
    Files.write(first.toPath(),new byte[]{7});
    require(!deliver(peer,d->{}).equals(first)&&first.length()==1&&count(".ogg")==3);
    require(count(".part")==0&&count(".origin")==3);
    // A stereo note can cross 65535 BLE packets while remaining below the
    // normal LittleFS capacity. Check the sequence wraps without truncation.
    byte[] wav=new byte[170*65536+44];
    System.arraycopy("RIFF".getBytes(UTF_8),0,wav,0,4);
    for(int i=44;i<wav.length;i++)wav[i]=(byte)(i*31);
    try(NoteInbox to=new NoteInbox(root,peer,nonce,"42,0,wav")){
      require(send(to,'O',0,wav)==65537);
      File result=to.finish(summary(none,wav),d->{});
      require(result.length()==wav.length&&result.getName().endsWith(".wav"));
      require(!new File(result+".marks").exists());
    }
    require(count(".part")==0);
    System.out.println("Pocket archive · packet loss, metadata, corruption, sync failure, retransmission, device isolation and 65537 packets OK");
  }
  public static void main(String[] args)throws Exception{
    root=Files.createTempDirectory("mica-inbox").toFile();
    ogg=Files.readAllBytes(Paths.get(args[0]));
    try{check();}
    finally{
      File[] files=root.listFiles();
      if(files!=null)for(File f:files)Files.delete(f.toPath());
      Files.delete(root.toPath());
    }
  }
}
