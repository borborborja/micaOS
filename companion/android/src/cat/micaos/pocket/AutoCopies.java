package cat.micaos.pocket;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.system.Os;
import android.system.OsConstants;
import java.io.*;
import java.security.SecureRandom;
import java.util.concurrent.*;
import static java.nio.charset.StandardCharsets.UTF_8;

final class AutoCopies {
  // A different application secret for each authenticated watch, wrapped by
  // Android Keystore. Bluetooth bonding alone does not grant archive access.
  static synchronized String key(Context context,String peer,boolean create)throws Exception{
    if(peer.isEmpty())throw new IOException();
    String identity="mica-archive-v1-"+peer;
    SharedPreferences store=context.getSharedPreferences(identity,Context.MODE_PRIVATE);
    Brain vault=new Brain(store);
    String secret=vault.unseal(identity);
    if(secret.isEmpty()&&create){
      byte[] bytes=new byte[16];new SecureRandom().nextBytes(bytes);
      SharedPreferences.Editor change=store.edit();
      vault.protect(change,identity,NoteInbox.hex(bytes));
      if(!change.commit())throw new IOException();
      secret=vault.unseal(identity);
    }
    if(!secret.matches("[a-f0-9]{32}"))throw new IOException();
    return secret;
  }
  private final Link link;
  private final File root;
  private final Handler main=new Handler(Looper.getMainLooper());
  private final ThreadPoolExecutor io=new ThreadPoolExecutor(1,1,30,TimeUnit.SECONDS,
    new ArrayBlockingQueue<Runnable>(384),r->new Thread(r,"PocketAudio"));
  private volatile int session;
  private String nonce="";
  private NoteInbox note;
  private final Runnable timeout=this::reset;

  AutoCopies(Link link){
    this.link=link;root=new File(link.app.getFilesDir(),"notes");
    io.allowCoreThreadTimeOut(true);
    io.execute(()->{
      File[] old=root.listFiles((d,n)->n.startsWith(".mica-")&&n.endsWith(".part"));
      if(old!=null)for(File part:old)part.delete();
    });
  }
  private void discard(){
    if(note!=null)note.close();
    note=null;nonce="";
  }
  void reset(){
    session++;
    main.removeCallbacks(timeout);
    io.getQueue().clear();
    if(!io.isShutdown())io.execute(this::discard);
  }
  void close(){reset();io.shutdown();}
  private void send(int current,String peer,String payload,boolean saved){
    main.post(()->{
      if(current!=session||!link.archivePeer().equals(peer))return;
      link.archiveReply(payload);
      if(saved && link.ui!=null)link.ui.receivedBackup();
      else if(payload.startsWith("^!"))link.note("Còpia pendent. Comprova l’espai i l’enllaç amb Pocket.");
    });
  }
  private static void sync(File directory)throws Exception{
    FileDescriptor fd=Os.open(directory.getAbsolutePath(),OsConstants.O_RDONLY,0);
    try{Os.fsync(fd);}finally{Os.close(fd);}
  }
  void receive(byte[] raw){
    if(raw.length<2||raw.length>174||io.isShutdown())return;
    int current=session;
    String peer=link.archivePeer();
    if(peer.isEmpty())return;
    main.removeCallbacks(timeout);main.postDelayed(timeout,65000);
    try{io.execute(()->{
      if(current!=session)return;
      try{
        char op=(char)raw[1];
        if(op=='M'||op=='O'){
          if(note!=null)note.chunk(raw);
          return;
        }
        String row=new String(raw,2,raw.length-2,UTF_8);
        if(op=='?'&&row.matches("[0-9a-f]{32}")){
          discard();
          nonce=row;
          String signature=NoteInbox.challenge(key(link.app,peer,false),nonce);
          send(current,peer,"^+"+nonce+","+signature,false);
          return;
        }
        if(nonce.isEmpty())return;
        if(op=='X'&&row.equals(nonce)){discard();return;}
        if(!row.startsWith(nonce+","))throw new IOException();
        String data=row.substring(33);
        if(op=='B'&&note==null){
          note=new NoteInbox(root,peer,nonce,data);
          return;
        }
        if(op!='F'||note==null)throw new IOException();
        note.finish(data,AutoCopies::sync);
        send(current,peer,"^="+nonce+","+data.substring(data.indexOf(',')+1),true);
        discard();
      }catch(Exception e){
        if(!nonce.isEmpty())send(current,peer,"^!"+nonce,false);
        discard();
      }
    });}catch(RejectedExecutionException e){reset();}
  }
}
