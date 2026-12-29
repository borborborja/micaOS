package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.util.Base64;
import com.google.zxing.BarcodeFormat;
import com.google.zxing.common.BitMatrix;
import com.google.zxing.qrcode.QRCodeWriter;
import org.json.*;
import java.io.*;
import java.net.*;
import java.security.KeyStore;
import java.security.cert.CertificateFactory;
import java.security.cert.Certificate;
import java.util.concurrent.*;
import javax.net.ssl.*;
import static java.nio.charset.StandardCharsets.UTF_8;

final class NodeCheck {
  private static void require(boolean ok,String message){if(!ok)throw new AssertionError(message);}
  private static String wrap(String raw){return Base64.encodeToString(raw.getBytes(UTF_8),Base64.URL_SAFE|Base64.NO_WRAP|Base64.NO_PADDING);}
  private static void reject(String raw){
    try{SetupCode.parse(raw,System.currentTimeMillis());throw new AssertionError("Invalid setup input was accepted");}
    catch(IllegalArgumentException expected){}
  }
  static String fixture(){
    return wrap("{\"url\":\"wss://server.example.test/\",\"bootstrapToken\":\"temporary_fixture_123456789\"}");
  }
  private static void deliver(ClawNode node,String text){
    byte[] data=("#\0"+text).getBytes(UTF_8);data[1]=(byte)128;node.receive(data);
  }
  static void enrollment(Instrumentation runner){
    SharedPreferences p=runner.getTargetContext().getSharedPreferences("temp-pair-check",Context.MODE_PRIVATE);
    p.edit().clear().commit();
    runner.runOnMainSync(()->{
      final int[] offers={0};
      ClawNode n=new ClawNode(p,new ClawNode.Transport(){
        public boolean available(){return true;}
        public String address(){return "EE:11:22:33:44:55";}
        public boolean send(byte[] data){
          if(new String(data,UTF_8).contains("\"pair\""))offers[0]++;
          return true;
        }
        public void status(String text,boolean refresh){
          require(!text.contains("temporary_fixture"),"Setup code in a status");
        }
      });
      SetupCode setup=SetupCode.parse(fixture(),System.currentTimeMillis());
      String empty="{\"op\":\"state\",\"phase\":\"empty\"}";
      String ack="{\"op\":\"state\",\"phase\":\"review\",\"setup\":true,\"url\":\"wss://server.example.test/\"}";
      n.probe();n.pair(setup);deliver(n,empty);
      require(n.status.equals(ClawNode.SENDING)&&n.confirming(),"An older probe answered the offer");
      n.pair(setup);require(offers[0]==1,"Code resent during pairing");
      deliver(n,ack);require(n.status.equals(ClawNode.REVIEW)&&!n.paired(),"No receipt or premature pairing");
      deliver(n,empty);require(n.status.equals(ClawNode.CANCELLED)&&!n.confirming(),"Legacy cancellation");
      n.pair(setup);deliver(n,ack);deliver(n,"{\"op\":\"cancelled\"}");deliver(n,empty);
      require(!n.confirming()&&n.status.equals(ClawNode.CANCELLED),"Lost cancellation");
      n.pair(setup);deliver(n,ack.replace("server.example","other.example"));
      require(!n.confirming()&&!n.status.equals(ClawNode.REVIEW),"Wrong server acknowledged");
      n.pair(setup);n.rejected();require(!n.confirming()&&n.status.contains("no ha confirmat"),"No receipt");
      n.pair(setup);deliver(n,ack);n.locked();
      require(!n.confirming()&&n.status.contains("bloquejat"),"Lock did not interrupt");
      n.pair(setup);n.reset();
      require(!n.confirming()&&p.getAll().isEmpty(),"Persisted aborted pairing");
      require(n.status.contains("perdut l’enllaç")&&n.status.contains("Torna a connectar"),
        "Missing transport-independent recovery instructions");
    });
  }
  static void basic()throws Exception{
    JSONObject noProvider=new JSONObject().put("code","UNAVAILABLE")
      .put("message","Error: No realtime transcription provider registered · private-fixture");
    require(NodeDictation.Result.error(noProvider)==NodeDictation.Result.PROVIDER&&
      !NodeDictation.Result.error(noProvider).hint.contains("private-fixture"),"Server text must not reach logs or the UI");
    require(NodeDictation.Result.error(new JSONObject().put("code","FORBIDDEN"))==NodeDictation.Result.PERMISSION,
      "Talk permissions and missing providers must be distinguishable");
    byte[] config=new byte[40];
    require(WatchDiagnostics.config(config,1).contains("Alimentació=sense dades"),"Older firmware has no charge flag");
    config[20]=(byte)(3<<5|16);
    require(WatchDiagnostics.config(config,1).contains("Alimentació=carregant")&&
      WatchDiagnostics.config(config,1).contains("tapa per apagar"),"PMU flags preserve screen settings");
    config[20]=(byte)(5<<5);
    require(WatchDiagnostics.config(config,1).contains("Alimentació=USB sense carregar"),"USB is not always charging");
    require(NodeDictation.mulaw(0)==255&&NodeDictation.mulaw(-32768)==0&&NodeDictation.mulaw(32767)==128,"Speech encoding");
    try{NodeDictation.encode(new byte[480004]);throw new AssertionError("Voice limit");}
    catch(ClawNode.Failure expected){}
    long now=System.currentTimeMillis();
    String pin="temporary_fixture_123456789",dest="wss://server.example.test/";
    JSONObject code=new JSONObject().put("url",dest).put("bootstrapToken",pin).put("expiresAtMs",now+50000);
    String encoded=wrap(code.toString());
    String qr="oc-pair://"+encoded;
    require(SetupCode.parse(qr,now).url.equals(dest),"QR target");
    require(SetupCode.parse(new JSONObject().put("setupCode",encoded).toString(),now).code.equals(pin),"CLI JSON");
    BitMatrix map=new QRCodeWriter().encode(qr,BarcodeFormat.QR_CODE,512,512);
    byte[] pixels=new byte[512*512];
    for(int y=0;y<512;y++)for(int x=0;x<512;x++)pixels[y*512+x]=(byte)(map.get(x,y)?0:255);
    require(qr.equals(ScanNode.decode(pixels,512,512)),"Local QR decoding");
    for(String url:new String[]{"ws://host/","http://host","wss://a@b/","wss://a?secret","wss://example.test/..",
      "wss://a:0","wss://a:65536","wss://example.test/%2f","wss://example.test/#oops","wss://a:.x"})
      reject(wrap(code.put("url",url).toString()));
    code.put("url",dest);
    reject(wrap(code.put("tlsFingerprint","abc").toString()));code.remove("tlsFingerprint");
    reject(wrap(code.put("token","admin").toString()));code.remove("token");
    reject(wrap(code.put("expiresAtMs",now-1000).toString()));
    reject("old invitation");reject(wrap("{\"token\":\"bad\"}"));
    SetupCode.Fragments f=new SetupCode.Fragments();
    require(f.receive(new byte[]{35,0,65},10)==null&&f.receive(new byte[]{35,-127,66},12).equals("AB"),"fragment join");
    require(f.receive(new byte[]{35,0,65},10)==null&&f.receive(new byte[]{35,-127,66},9000)==null,"fragment timeout");
    require(f.receive(new byte[]{35,0,65},20)==null&&f.receive(new byte[]{35,-126,66},25)==null,"fragment gap");
    require(!NodeGateway.info(new JSONObject().put("nodeId","self").put("id","r").put("command","other"),"self")
      .getJSONObject("params").getBoolean("ok"),"No arbitrary device commands");
    require("visible".equals(NodeGateway.text(new JSONObject("{\"role\":\"assistant\",\"content\":["+
      "{\"type\":\"thinking\",\"text\":\"internal\"},{\"type\":\"text\",\"text\":\"visible\"}]}"))),"Private reasoning");
  }

  // Optional integration. The host forwards opaque test GATT frames to
  // Xtensa via UART, and a loopback TLS server uses a temporary test CA.
  // This class and trust configuration exist only in the instrumentation APK.
  static void integration(Instrumentation runner,int port)throws Exception{
    SharedPreferences p=runner.getTargetContext().getSharedPreferences("node-test",Context.MODE_PRIVATE);
    Handler main=new Handler(Looper.getMainLooper());
    SSLContext original=SSLContext.getDefault();
    try(Socket pipe=new Socket("127.0.0.1",port)){
      DataInputStream in=new DataInputStream(pipe.getInputStream());
      DataOutputStream out=new DataOutputStream(pipe.getOutputStream());
      pipe.setSoTimeout(35000);
      byte[] cert=new byte[in.readUnsignedShort()];in.readFully(cert);
      String setup=in.readUTF(),recovery=in.readUTF();
      boolean first=!setup.isEmpty();
      if(first)p.edit().clear().commit();
      Certificate ca=CertificateFactory.getInstance("X.509").generateCertificate(new ByteArrayInputStream(cert));
      KeyStore store=KeyStore.getInstance(KeyStore.getDefaultType());
      store.load(null,null);store.setCertificateEntry("node",ca);
      TrustManagerFactory trust=TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
      trust.init(store);
      SSLContext client=SSLContext.getInstance("TLS");client.init(null,trust.getTrustManagers(),null);
      SSLContext.setDefault(client);
      CountDownLatch ready=new CountDownLatch(1),ack=new CountDownLatch(1),upgrade=new CountDownLatch(1);
      CountDownLatch partial=new CountDownLatch(2),dictation=new CountDownLatch(2);
      BlockingQueue<byte[]> queue=new LinkedBlockingQueue<>();
      ClawNode n=new ClawNode(p,new ClawNode.Transport(){
        public boolean available(){return true;}
        public String address(){return "EE:11:22:33:44:55";}
        public boolean send(byte[] data){
          for(int i=0;i<data.length;i+=170){
            int count=Math.min(data.length-i,170);
            byte[] frame=new byte[count+2];frame[0]=35;frame[1]=(byte)(i/170|(i+count==data.length?128:0));
            System.arraycopy(data,i,frame,2,count);
            queue.add(frame);
          }
          return true;
        }
        public void status(String text,boolean refresh){
          if(text.equals(ClawNode.REVIEW))ack.countDown();
          if(text.startsWith("Node registrat sense xat"))partial.countDown();
          if(text.contains("Node aprovat")&&text.contains("operator.read i operator.write")&&
             text.contains("openclaw devices approve b03364a2-7878-450b-917a-773ddf2d6470"))upgrade.countDown();
          if(text.contains("Xat disponible")){
            if(ready.getCount()==0)dictation.countDown();
            ready.countDown();
          }
        }
      });
      Thread reader=new Thread(()->{
        try{
          for(;;){
            int size=in.readUnsignedShort();
            if(size==0)return;
            if(size>172)throw new IOException();
            byte[] b=new byte[size];in.readFully(b);
            main.post(()->n.receive(b));
          }
        }catch(IOException ignored){}
      });
      Thread writer=new Thread(()->{
        try{
          for(;;){byte[] b=queue.take();out.writeShort(b.length);out.write(b);out.flush();}
        }catch(IOException|InterruptedException ignored){}
      });
      reader.start();writer.start();
      try{
        if(first){
          SetupCode parsed=SetupCode.parse(setup,System.currentTimeMillis());
          runner.runOnMainSync(()->{
            n.pair(parsed);
            require(n.status.equals(ClawNode.SENDING)&&!n.paired(),"Premature receipt");
          });
          require(ack.await(9,TimeUnit.SECONDS),"No confirmed wrist receipt. "+n.status);
          require(upgrade.await(14,TimeUnit.SECONDS)&&n.chatApproval()&&n.paired()&&!n.chatReady()&&!n.chatRecovery(),
            "Missing operator permission explained separately from node approval");
          require(partial.await(22,TimeUnit.SECONDS)&&n.chatRecovery()&&!n.chatApproval(),
            "Missing operator grant after reconnect. "+n.status);
          String same=p.getString(ClawNode.ID,"");
          require(same.length()==64&&n.sameRecovery(same,parsed.url)&&!n.sameRecovery(same,"wss://another.test/")&&
            !n.sameRecovery("wrong",parsed.url),"Recovery must match both the watch and the VPS");
          SetupCode fresh=SetupCode.parse(recovery,System.currentTimeMillis());
          runner.runOnMainSync(()->n.pair(fresh));
          require(!n.chatRecovery()&&n.confirming(),"No duplicate recovery while confirming");
        }else runner.runOnMainSync(n::linked);
        require(ready.await(32,TimeUnit.SECONDS)&&!n.chatApproval(),"No chat. "+n.status);
        require(p.getInt("provider",0)==ClawNode.INDEX&&n.paired(),"Not saved");
        for(String k:p.getAll().keySet())require(java.util.Arrays.asList("nodePeer","nodeDevice","nodeOrigin",
          "provider","otherProvider","remember").contains(k),"Unexpected persistent data");
        Brain brain=new Brain(p);brain.node=n;
        String question="node-fixture";
        if(first){
          require(!n.dictationEnabled()&&!p.contains(Main.VOICE_PEER),"No implicit voice permission");
          runner.runOnMainSync(()->{
            require(n.checkVoice()&&n.checkingVoice()&&!n.checkVoice(),"Hands-free Talk check is exclusive");
          });
          require(dictation.await(8,TimeUnit.SECONDS)&&n.lastVoiceCheck()==NodeDictation.Result.AVAILABLE&&
            !n.checkingVoice()&&!n.dictationEnabled()&&
            !p.contains(Main.VOICE_PEER),"Talk readiness without recording, permissions or a chat turn");
          byte[] fixture=new byte[32000];
          for(int i=1;i<fixture.length;i+=2)fixture[i]=(byte)(i%63-31);
          try{n.dictate(fixture);throw new AssertionError("Missing opt-in");}catch(ClawNode.Failure expected){}
          p.edit().putBoolean("nodeSpeech",true).apply();
          try{n.dictate(fixture);throw new AssertionError("Wrist permission");}catch(ClawNode.Failure expected){}
          p.edit().putString(Main.VOICE_PEER,"EE:11:22:33:44:55").apply();
          question=n.dictate(fixture);
          require(question.equals("node-fixture"),"Dictation for this device");
          p.edit().remove("nodeSpeech").remove(Main.VOICE_PEER).apply();
        }
        String answer=brain.ask(question,"",new JSONArray(),"ca");
        require(n.chatReady()&&answer.equals("node-ok"),"Wrong conversation or agent unavailable");
        runner.runOnMainSync(n::reset);
        p.edit().commit();
        if(!first)p.edit().clear().commit();
        out.writeShort(0);out.flush();
      }finally{
        writer.interrupt();reader.interrupt();runner.runOnMainSync(n::reset);
      }
    }finally{SSLContext.setDefault(original);}
  }
}
