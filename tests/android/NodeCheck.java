package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.speech.RecognizerIntent;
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
  // In the connected-device service the watch is still recording at B.
  // Wait for F to return a useful reason and terminate exactly one turn.
  @SuppressWarnings("unchecked")
  private static void rejectedVoice(Context app){
    Link link=new Link(app);link.connected=true;
    try{
      java.lang.reflect.Method receive=Link.class.getDeclaredMethod("receive",byte[].class);
      receive.setAccessible(true);
      java.lang.reflect.Field queue=Link.class.getDeclaredField("outgoing");queue.setAccessible(true);
      java.util.Deque<byte[]> out=(java.util.Deque<byte[]>)queue.get(link);
      require(!link.languageControl&&!link.acceptsLanguages(),"Older watch has no language control");
      receive.invoke(link,"S511".getBytes(UTF_8));
      require(!link.languageControl,"Reject duplicate speech languages");
      receive.invoke(link,"S500".getBytes(UTF_8));
      require(link.languageControl,"Watch supports voice languages");
      receive.invoke(link,"S512".getBytes(UTF_8));
      require("ca+es".equals(link.spokenLanguages().codes()),"Read watch preference");
      receive.invoke(link,"BenT".getBytes(UTF_8));
      receive.invoke(link,"S521".getBytes(UTF_8));
      require(link.turnLanguages().wire().equals("12")&&link.spokenLanguages().wire().equals("21"),
        "Freeze the pair until this turn ends");
      receive.invoke(link,"I".getBytes(UTF_8));
      receive.invoke(link,"S500".getBytes(UTF_8));
      for(String header:new String[]{"BcaT","BesT1","BcaV0"}){
        receive.invoke(link,header.getBytes(UTF_8));
        require(link.voiceProgress==VoiceProgress.START && link.voiceMillis==0,"Reset voice status at each start");
        receive.invoke(link,new byte[]{'V',0});
        require(out.isEmpty(),"The watch cannot read a rejection while recording");
        receive.invoke(link,new byte[]{'F'});
        require(link.voiceProgress==VoiceProgress.BLOCKED && link.voiceMillis==0,"Rejected audio has no duration");
        String text=new String(out.removeFirst(),UTF_8);
        require(text.startsWith(header.equals("BcaT")?"AObre Mica":header.equals("BesT1")?"ARevisa el mode":"AInici")&&
          out.removeFirst()[0]=='D'&&out.isEmpty(),"Blocked turn must end with A and D");
      }
      for(String frame:new String[]{"BcaT","I","BcaT","Xvoice"})receive.invoke(link,frame.getBytes(UTF_8));
      require(link.voiceProgress==VoiceProgress.WATCH && link.voiceMillis==0,"Capture error stays visible");
      link.watchLocked=true;
      for(String frame:new String[]{"BcaT1","V","F"})receive.invoke(link,frame.getBytes(UTF_8));
      require(out.isEmpty(),"No reply after cancel or lock");
      link.close("Test");
      require(!link.languageControl,"Language capability belongs to a connection");
      require(link.voiceProgress==null && link.voiceTime==0,"Do not carry voice status to the next watch");
    }catch(ReflectiveOperationException error){throw new AssertionError(error);}
  }
  static void enrollment(Instrumentation runner){
    SharedPreferences p=runner.getTargetContext().getSharedPreferences("temp-pair-check",Context.MODE_PRIVATE);
    p.edit().clear().commit();
    runner.runOnMainSync(()->{
      rejectedVoice(runner.getTargetContext());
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
      chatCopies(p,n);
    });
  }
  private static void chatCopies(SharedPreferences prefs,ClawNode node){
    try{
      Brain brain=new Brain(prefs);brain.node=node;
      prefs.edit().putInt("provider",ClawNode.INDEX).putString(ClawNode.ID,"test")
        .putString(ClawNode.URL,"wss://server.example.test/").apply();
      PocketChats book=new PocketChats();
      node.profiles=new AgentProfiles("main","gala",0,0,0,1);
      String a=PocketChats.key(prefs,node);
      book.page(a).draft="només main";
      for(int i=0;i<30;i++)book.page(a).append(new String[]{"hello","turn "+i});
      node.profiles=new AgentProfiles("main","gala",0,0,1,2);
      String b=PocketChats.key(prefs,node);
      require(!a.equals(b)&&book.page(b).draft.isEmpty()&&book.page(b).turns.isEmpty(),"Draft or replies leaked into agent B");
      book.page(b).draft="només gala";
      node.profiles=new AgentProfiles("main","gala",0,0,0,3);
      require(PocketChats.key(prefs,node).equals(a)&&book.page(a).turns.size()==24&&
        book.page(a).turns.get(0)[1].equals("turn 6")&&book.page(a).draft.equals("només main"),"Return to agent A");
      brain.save(5,"https://other.example.test/api","test","",true);
      long other=prefs.getLong(AgentProfiles.OTHER_ID,0);
      brain.save(5,"https://other.example.test/api","test","",true);
      require(other!=0&&other==prefs.getLong(AgentProfiles.OTHER_ID,0),"Saving the same provider must preserve the identity");
      node.profiles=new AgentProfiles("main","gala",5,other,2,4);
      String c=PocketChats.key(prefs,node);
      require(!c.equals(a)&&!c.equals(b)&&book.page(c).turns.isEmpty(),"Third profile isolated");
      for(String key:new String[]{a,b,c}){
        book.page(key).append(new String[]{"Local","First note","lookup","123.wav"});
        book.page(key).append(new String[]{"Local","Other note","lookup","456.wav"});
      }
      book.forgetLookup("123.wav");
      for(String key:new String[]{a,b,c}){
        require(book.page(key).turns.stream().noneMatch(turn->turn[1].equals("First note"))&&
          book.page(key).turns.stream().anyMatch(turn->turn[1].equals("Other note")),
          "Revoking one note must remove only its excerpts across all profiles");
      }
      prefs.edit().putInt("provider",5).apply();
      String local=PocketChats.key(prefs,node);
      require(!local.equals(c)&&book.page(local).turns.isEmpty(),"Pausing node must isolate the standalone assistant");
      book.page(local).draft="only this provider";
      brain.save(5,"https://other.example.test/api","new-model","");
      require(!PocketChats.key(prefs,node).equals(local)&&book.page(PocketChats.key(prefs,node)).draft.isEmpty(),
        "New model must never reuse the previous destination");
      book.clear();
      require(book.page(a).draft.isEmpty()&&book.page(a).turns.isEmpty(),"Erasing the in-memory book");
    }catch(Exception e){throw new AssertionError(e);}
    finally{prefs.edit().clear().apply();node.profiles=AgentProfiles.SINGLE;}
  }
  private static JSONObject live(String session,String tag,String kind)throws Exception{
    return new JSONObject().put("type","event").put("event","talk.event")
      .put("payload",new JSONObject().put("relaySessionId",session).put("type",kind)
        .put("talkEvent",new JSONObject().put("id",tag)));
  }
  private static void realtime()throws Exception{
    java.util.Deque<String> wire=new java.util.ArrayDeque<>();
    NodeRealtime call=new NodeRealtime(wire::add,"test",new byte[12000],true);
    call.start(new SpeechLanguages(1,0));
    JSONObject create=new JSONObject(wire.removeFirst());
    require("es".equals(create.getJSONObject("params").getString("language")),"Talk takes the primary language");
    String id=create.getString("id");
    require(!call.receive(live("mine","first","ready"))&&wire.isEmpty(),"Early ready must wait for session ID");
    JSONObject audio=new JSONObject().put("inputEncoding","pcm16").put("outputEncoding","pcm16")
      .put("inputSampleRateHz",24000).put("outputSampleRateHz",24000);
    JSONObject session=new JSONObject().put("sessionId","session").put("relaySessionId","mine").put("audio",audio);
    require(!call.receive(new JSONObject().put("type","res").put("id",id).put("ok",true).put("payload",session)),
      "Realtime negotiation");
    JSONObject sent=new JSONObject(wire.removeFirst());
    require("talk.session.appendAudio".equals(sent.getString("method")),"Start the requested turn once");
    require(!call.receive(live("other","bad","error")),"Another relay must not interrupt this session");
    JSONObject fragment=live("mine","a","transcript");
    fragment.getJSONObject("payload").put("role","assistant").put("text","discard");
    require(!call.receive(fragment)&&!call.receive(live("mine","b","clear")),"Clear partial reply");
    fragment=live("mine","c","transcript");
    fragment.getJSONObject("payload").put("role","assistant").put("text","Hola");
    require(!call.receive(fragment),"First partial");
    fragment=live("mine","d","transcript");
    fragment.getJSONObject("payload").put("role","assistant").put("text","!");
    require(!call.receive(fragment)&&!call.receive(fragment),"Ignore duplicate partial");
    JSONObject mark=live("mine","e","mark");mark.getJSONObject("payload").put("markName","played");
    require(!call.receive(mark),"Mark received");
    String ack=new JSONObject(wire.removeFirst()).getString("id");
    require(!call.receive(live("mine","f","audioDone")),"Finish after outstanding requests");
    require(!call.receive(new JSONObject().put("type","res").put("id",ack).put("ok",true)),"Mark confirmed");
    require(call.receive(new JSONObject().put("type","res").put("id",sent.getString("id")).put("ok",true))&&
      "Hola!".equals(call.result().answer),"Partial transcript after last append");
    call.clear();call.clear();
    require("talk.session.close".equals(new JSONObject(wire.removeFirst()).getString("method"))&&wire.isEmpty(),
      "One close per session");
    call=new NodeRealtime(wire::add,"missing",new byte[12000],false);call.start(new SpeechLanguages(0,-1));
    id=new JSONObject(wire.removeFirst()).getString("id");
    require(call.receive(new JSONObject().put("type","res").put("id",id).put("ok",false)
      .put("error",new JSONObject().put("message","private-fixture")))&&call.result()==null&&
      call.problem.contains("Nota de veu")&&!call.problem.contains("private-fixture"),"Offer a voice note without leaking server text");
    call.clear();require(wire.isEmpty(),"Never retry automatically via another provider");
  }
  private static void activityTests()throws Exception{
    AgentActivity a=new AgentActivity();
    JSONObject d=new JSONObject().put("name","web_search").put("phase","start").put("toolCallId","a")
      .put("args","private").put("result","private");
    JSONObject p=new JSONObject().put("stream","tool").put("runId","run").put("data",d);
    require(a.apply(AgentActivity.Event.read(p))&&a.current()==AgentActivity.Task.SEARCH&&
      !a.display().contains("private")&&!a.apply(AgentActivity.Event.read(p)),"Single activity");
    d.put("toolCallId","b").put("name","private");
    require(a.apply(AgentActivity.Event.read(p))&&a.current()==AgentActivity.Task.TOOL&&!a.display().contains("private"),
      "Only safe names");
    d.put("phase","result");
    require(a.apply(AgentActivity.Event.read(p))&&a.current()==AgentActivity.Task.SEARCH,"Concurrent tools");
    d.put("toolCallId","a").put("isError",true);
    require(a.apply(AgentActivity.Event.read(p))&&a.current()==AgentActivity.Task.ERROR,"Failed tool");
    require(a.summary().equals("Cerca web\nÚs d’una eina\nHa fallat una eina"),"Only safe labels in a summary");
    PocketChats.Page page=new PocketChats.Page();
    String[] first={"question","reply"};
    page.append(first,a.summary());
    for(int i=1;i<=24;i++)page.append(new String[]{"q","a"});
    require(page.summary(first)==null,"Activity removed together with the oldest message");
    require(AgentActivity.Event.read(p.put("stream","reasoning"))==null,"Reasoning ignored");
    JSONObject row=new JSONObject().put("id","nova").put("name","Nova").put("workspace","private");
    AgentProfiles.Directory dir=AgentProfiles.Directory.read(new JSONObject().put("agents",new JSONArray().put(row)
      .put(new JSONObject().put("id","system").put("kind","system")).put(row).put(new JSONObject().put("id","bad:agent"))));
    require(dir.problem.isEmpty()&&dir.names.size()==1&&"Nova".equals(dir.names.get("nova")),"Only selectable agents");
  }
  private static void languages(){
    SpeechLanguages ca=new SpeechLanguages(0,-1),pair=new SpeechLanguages(0,1);
    require(ca.wire().equals("10")&&pair.wire().equals("12")&&"es+ca".equals(pair.swap().codes()),"Speech preference order");
    require("ca-ES".equals(pair.intent(33).getStringExtra(RecognizerIntent.EXTRA_LANGUAGE))&&
      pair.intent(33).getBooleanExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE,false)&&
      !pair.intent(33).hasExtra(RecognizerIntent.EXTRA_ENABLE_LANGUAGE_SWITCH)&&
      !ca.intent(35).hasExtra(RecognizerIntent.EXTRA_ENABLE_LANGUAGE_DETECTION),"Primary on older or single-language Android");
    android.content.Intent dual=pair.intent(34);
    require(dual.getBooleanExtra(RecognizerIntent.EXTRA_ENABLE_LANGUAGE_DETECTION,false)&&
      RecognizerIntent.LANGUAGE_SWITCH_BALANCED.equals(dual.getStringExtra(RecognizerIntent.EXTRA_ENABLE_LANGUAGE_SWITCH))&&
      java.util.Arrays.asList("ca-ES","es-ES").equals(dual.getStringArrayListExtra(RecognizerIntent.EXTRA_LANGUAGE_DETECTION_ALLOWED_LANGUAGES))&&
      java.util.Arrays.asList("ca-ES","es-ES").equals(dual.getStringArrayListExtra(RecognizerIntent.EXTRA_LANGUAGE_SWITCH_ALLOWED_LANGUAGES)),
      "Do not offer unselected languages to Android");
    for(String invalid:new String[]{"","00","10x","01","11","21 ","x2","45","30/","52","-1","1/"})
      require(SpeechLanguages.parse(invalid)==null,"Invalid language packet");
    for(int a=0;a<4;a++)for(int b=-1;b<4;b++){
      SpeechLanguages l=new SpeechLanguages(a,b),copy=SpeechLanguages.parse(l.wire());
      require(copy!=null&&copy.first==a&&copy.second==(b==a?-1:b),"Speech preference round trip");
      String request=copy.quoteRequest();
      require(request.contains(copy.name()+" ("+copy.code()+")")&&request.contains("[[q]]")&&request.contains("[[/q]]")&&
        (copy.second<0||request.contains(copy.swap().name())),"Keep language and transcription markers");
    }
  }
  static void basic()throws Exception{
    languages();
    realtime();activityTests();
    JSONObject info=new JSONObject().put("a","main").put("b","gala").put("current",1)
      .put("provider",2).put("alternate",98765).put("revision",4294967295L);
    AgentProfiles selected=AgentProfiles.read(info);
    require(selected.multiple()&&selected.session().equals("agent:gala:mica")&&
      selected.voiceTag().equals("/1/4294967295")&&!selected.external(),"Separate agent chat");
    for(Object invalid:new Object[]{"main","/bad","bad:session","Mixed","a b",JSONObject.NULL,78}){
      try{AgentProfiles.read(new JSONObject(info.toString()).put("b",invalid));throw new AssertionError("Invalid id");}
      catch(JSONException expected){}
    }
    for(Object invalid:new Object[]{"1",1.01,0,-1,4294967296L}){
      try{AgentProfiles.read(new JSONObject(info.toString()).put("revision",invalid));throw new AssertionError("Invalid revision");}
      catch(JSONException expected){}
    }
    JSONObject three=new JSONObject(info.toString()).put("current",2).put("c","nova").put("provider",0).put("alternate",0);
    AgentProfiles third=AgentProfiles.read(three);
    require(third.session().equals("agent:nova:mica")&&third.select(1).select(2).same(third),"Third agent");
    for(String invalid:new String[]{"gala","main","/bad"}){
      try{AgentProfiles.read(three.put("c",invalid));throw new AssertionError("Invalid third ID");}
      catch(JSONException expected){}
    }
    AgentProfiles other=AgentProfiles.read(info.put("current",2));
    try{other.session();throw new AssertionError("Pocket-only provider leaked to Node");}
    catch(IllegalStateException expected){}
    require(AgentProfiles.read(null).voiceTag().isEmpty(),"Compatibility with older watches");
    PocketRelay.Reply quoted=NodeVoice.quoted("[[q]]  Com estàs? [[/q]]\n Molt bé.");
    require(quoted.question.equals("Com estàs?")&&quoted.answer.equals("Molt bé.")&&
      NodeVoice.quoted("No hi ha transcripció.").question.isEmpty(),"Question and reply");
    byte[] clip=new byte[480000];
    for(int i=0;i<clip.length;i++)clip[i]=(byte)i;
    JSONObject note=new JSONObject(NodeVoice.note("test",clip));
    JSONObject params=note.getJSONObject("params"),file=params.getJSONArray("attachments").getJSONObject(0);
    byte[] wave=Base64.decode(file.getString("content"),Base64.NO_WRAP);
    require("chat.send".equals(note.getString("method"))&&"audio/wav".equals(file.getString("mimeType"))&&
      "file".equals(file.getString("type"))&&params.getString("message").contains("Català (ca)")&&
      params.getString("message").contains("sense traduir")&&!params.has("language")&&!params.getBoolean("deliver")&&
      "agent:main:mica".equals(params.getString("sessionKey"))&&wave.length==480044&&
      new String(wave,0,4,UTF_8).equals("RIFF")&&java.util.Arrays.equals(clip,java.util.Arrays.copyOfRange(wave,44,wave.length)),
      "Full size PCM16 note on the chat socket");
    try{NodeVoice.note("test",new byte[480002]);throw new AssertionError("Voice note over 15 s");}
    catch(ClawNode.Failure expected){}
    try{NodeRealtime.encode(new byte[9999]);throw new AssertionError("Odd PCM input");}
    catch(ClawNode.Failure expected){}
    require(NodeRealtime.encode(clip).length==720000+57600,"Live PCM 24 kHz with bounded VAD tail");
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

  private static void choose(Instrumentation runner,ClawNode n,int mode)throws Exception{
    runner.runOnMainSync(()->require(n.chooseVoice(mode),"Cannot select voice"));
    for(int i=0;i<80&&n.voiceMode()!=mode;i++)Thread.sleep(100);
    runner.runOnMainSync(()->require(n.voiceMode()==mode&&n.acceptsVoice(mode)&&!n.acceptsVoice(0)&&
      !n.acceptsVoice(mode==1?2:1),"Watch and mobile mode disagree"));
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
      java.util.List<AgentActivity.Task> observed=new CopyOnWriteArrayList<>();
      ClawNode n=new ClawNode(p,new ClawNode.Transport(){
        public void activity(AgentActivity step){observed.add(step.current());}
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
          try{n.dictate(fixture,()->false);throw new AssertionError("Voice permission revoked before dictation");}
          catch(ClawNode.Failure expected){}
          try{n.ask("stale",n.profiles,()->false);throw new AssertionError("Voice permission revoked before chat");}
          catch(ClawNode.Failure expected){}
          question=n.dictate(fixture);
          require(question.equals("node-fixture"),"Dictation for this device");
          require(n.voiceOnWatch(),"No voice selector advertised");
          choose(runner,n,NodeVoice.NOTE);
          try{n.dictate(fixture);throw new AssertionError("Wrong audio mode");}catch(ClawNode.Failure expected){}
          try{n.note(fixture,null,()->false);throw new AssertionError("Service stopped before submission");}
          catch(ClawNode.Failure expected){}
          require(n.note(fixture,null,null,new SpeechLanguages(0,1)).equals("node-ok"),"Voice note should be sent once as a WAV");
          choose(runner,n,NodeVoice.REALTIME);
          try{n.realtime(fixture,true,()->false);throw new AssertionError("Stale Realtime turn");}
          catch(ClawNode.Failure expected){}
          PocketRelay.Reply result=n.realtime(fixture,true);
          require(result.answer.equals("node-ok")&&result.sound.length==6400&&result.sound[0]==0x1234,
            "Realtime transport and 24 kHz playback conversion");
          choose(runner,n,NodeVoice.ANDROID);
          try{n.note(fixture);throw new AssertionError("Local audio escaped");}catch(ClawNode.Failure expected){}
          // A network callback must resume a pending connection only once.
          // The gateway's final turn count also detects replay of a question.
          java.lang.reflect.Field chat=ClawNode.class.getDeclaredField("chat");chat.setAccessible(true);
          runner.runOnMainSync(()->{
            require(!n.networkBack(),"Replaced a healthy transport");
            try{n.down((NodeGateway)chat.get(n),"lost");}catch(IllegalAccessException e){throw new AssertionError(e);}
            require(!n.chatReady()&&n.networkBack()&&!n.networkBack(),"Missing or duplicated network retry");
          });
          for(int i=0;i<80&&!n.chatReady();i++)Thread.sleep(100);
          runner.runOnMainSync(()->require(n.chatReady(),"Could not recover the operator session"));
          choose(runner,n,NodeVoice.NOTE);
          p.edit().remove("nodeSpeech").remove(Main.VOICE_PEER).apply();
        }else require(n.voiceMode()==NodeVoice.NOTE&&n.voiceOnWatch(),"Remembered mode after reconnect");
        boolean testSwitch=false;
        if(!first){
          BlockingQueue<java.util.ArrayList<String>> found=new LinkedBlockingQueue<>();
          runner.runOnMainSync(()->n.discover(found::add));
          java.util.ArrayList<String> ids=found.poll(7,TimeUnit.SECONDS);
          require(ids!=null&&ids.contains("main")&&!ids.contains("bad/agent"),"Agent discovery");
          testSwitch=ids.contains("pocket_lab_gala");
          if(testSwitch){
            Brain.Destination queued=brain.target();
            switchAgent(runner,n,1);
            require(n.acceptsTarget(n.profiles.voiceTag())&&!n.acceptsTarget(""),"Guard the selected agent");
            try{
              brain.ask(queued,"private","memo",new JSONArray(),"ca",false);
              throw new AssertionError("Stale assistant selection");
            }catch(InterruptedIOException expected){}
          }
        }
        observed.clear();
        String answer=brain.ask(question,"",new JSONArray(),"ca");
        require(n.chatReady()&&answer.equals("node-ok"),"Wrong conversation or agent unavailable");
        if(testSwitch){
          require(observed.equals(java.util.Arrays.asList(AgentActivity.Task.WORKSPACE,AgentActivity.Task.CONTEXT,
            AgentActivity.Task.MODEL,AgentActivity.Task.SEARCH,AgentActivity.Task.WAIT))
            &&n.activity()==null,"Show only this run's tools and clear them on completion");
          switchAgent(runner,n,0);
        }
        runner.runOnMainSync(n::reset);
        p.edit().commit();
        if(!first)p.edit().clear().commit();
        out.writeShort(0);out.flush();
      }finally{
        writer.interrupt();reader.interrupt();runner.runOnMainSync(n::reset);
      }
    }finally{SSLContext.setDefault(original);}
  }
  private static void switchAgent(Instrumentation runner,ClawNode n,int slot)throws Exception{
    AgentProfiles previous=n.profiles;
    AgentProfiles next=new AgentProfiles("main",slot==1?"pocket_lab_gala":"",0,0,slot,previous.revision);
    runner.runOnMainSync(()->require(n.chooseAgent(next)&&!n.acceptsTarget(previous.voiceTag()),"Profile pending"));
    for(int i=0;i<80&&n.profiles==previous;i++)Thread.sleep(100);
    runner.runOnMainSync(()->require(n.profiles.same(next)&&n.profiles.revision!=previous.revision&&
        !n.selectingAgent()&&!n.chooseAgent(previous),"Authenticated agent selection, stale edit denied"));
  }
}
