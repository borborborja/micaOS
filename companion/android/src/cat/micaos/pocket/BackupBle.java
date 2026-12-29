package cat.micaos.pocket;

import android.os.*;
import java.io.*;
import java.util.concurrent.*;

/** Only the Link's main thread writes GATT. The file worker waits for the
 * matching reply and never blocks BLE callbacks or the activity. */
final class BackupBle implements BackupWire.Port {
  private final Link link;
  private final Handler ui=new Handler(Looper.getMainLooper());
  private final ArrayBlockingQueue<byte[]> replies=new ArrayBlockingQueue<>(1);
  private static final byte[] STOP={},RETRY={0};
  private volatile byte[] waiting;
  private volatile boolean closed;
  BackupBle(Link owner){link=owner;}
  public boolean cable(){return false;}
  void receive(byte[] raw){if(!closed&&BackupWire.match(raw,waiting))replies.offer(raw);}
  void rejected(byte[] sent){if(!closed&&sent==waiting)replies.offer(RETRY);}
  void lost(){closed=true;replies.clear();replies.offer(STOP);}
  private static IOException offline(){
    return new BackupWire.Problem("Cal Bluetooth i la Mica desbloquejada. Torna a connectar-la i comprova que té la beta 8 o posterior.");
  }
  public byte[] exchange(byte[] request,int timeoutMs)throws IOException{
    replies.clear();
    if(closed)throw offline();
    waiting=request;
    ui.post(()->{if(!closed&&waiting==request&&!link.sendBackup(this,request))lost();});
    try{
      byte[] raw=replies.poll(timeoutMs,TimeUnit.MILLISECONDS);
      if(raw==STOP||closed)throw offline();
      if(raw==RETRY){Thread.sleep(150);return null;}
      return raw;
    }catch(InterruptedException e){throw new InterruptedIOException();}
    finally{waiting=null;}
  }
  public void close(){
    lost();
    ui.post(()->link.endBackup(this));
  }
}
