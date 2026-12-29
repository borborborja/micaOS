package cat.micaos.pocket;

import android.os.Handler;
import java.io.*;
import java.net.*;
import java.util.concurrent.*;
import javax.net.ssl.SSLSocket;

/** One authenticated stream. Link remains the only owner of the command
 * queue. A lost ACK fails the session and is never replayed on Bluetooth. */
final class LanSession implements Runnable {
  final LanClient owner;
  final Handler main;
  final String address;
  final byte[] pin;
  private final CountDownLatch choice=new CountDownLatch(1);
  private final ArrayBlockingQueue<byte[]> queue=new ArrayBlockingQueue<>(1);
  private volatile Socket raw;
  private volatile boolean closed,accepted;
  private volatile Thread writer;
  LanSession(LanClient client,String peer,byte[] server){
    owner=client;main=client.main;address=peer;pin=server;
  }
  void accept(){accepted=true;choice.countDown();}
  void close(){
    if(closed)return;
    closed=true;choice.countDown();
    Thread out=writer;
    if(out!=null)out.interrupt();
    Socket s=raw;
    if(s!=null)new Thread(()->quiet(s),"mica-lan-close").start();
  }
  private static void quiet(Socket s){try{s.close();}catch(IOException ignored){}}
  boolean write(byte[] packet){
    return !closed && accepted && packet.length>0 && packet.length<=247 && queue.offer(packet);
  }
  // Only a bounded phase code can reach diagnostics. Never forward a
  // socket exception, IP address, SSID, packet or certificate to the log.
  private int phase;
  @Override public void run(){
    try{
      LanNetwork net=LanNetwork.wifi(owner.link.app);
      if(net==null)return;
      phase=1;
      int ip=net.find(owner.link.app,()->closed);
      if(ip==0 || closed)return;
      phase=2;
      try(Socket channel=net.connect(ip)){
        phase=3;
        raw=channel;
        if(closed)return;
        try(SSLSocket tls=LanTls.connect(channel,LanKey.get(false),pin)){
          exchange(tls);
        }
      }finally{raw=null;}
    }catch(SecurityException denied){phase=5;}
    catch(Exception unavailable){
      // A filtered broadcast, roaming, a rejected certificate, or no
      // local-network permission must leave the Bluetooth path intact.
    }finally{
      close();
      main.post(()->owner.ended(this,phase));
    }
  }
  private void exchange(SSLSocket tls) throws Exception {
    DataInputStream in=new DataInputStream(tls.getInputStream());
    OutputStream out=tls.getOutputStream();
    byte[] hello=LanTls.read(in);
    if(hello[0]!='R')throw new IOException();
    phase=6;
    main.post(()->owner.offer(this,hello[1]!=0));
    if(!choice.await(4,TimeUnit.SECONDS) || closed || !accepted)return;
    out.write(new byte[]{'G',0});
    byte[] start=LanTls.read(in);
    if(start[0]!='G')throw new IOException();
    phase=4;
    tls.setSoTimeout(16500);
    writer=new Thread(()->pump(out),"mica-lan-tx");writer.start();
    main.post(()->owner.granted(this,start[1]!=0));
    while(!closed){
      byte[] frame=LanTls.read(in);
      if(frame[0]!='A' && frame[0]!='N' && frame[0]!='P')throw new IOException();
      main.post(()->owner.incoming(this,frame));
    }
  }
  private void pump(OutputStream out){
    try{
      while(!closed){
        byte[] next=queue.poll(6,TimeUnit.SECONDS);
        if(!closed)out.write(next==null?new byte[]{'P',0}:LanTls.frame('W',next));
      }
    }catch(IOException|InterruptedException e){close();}
  }
}
