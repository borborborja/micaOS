package cat.micaos.pocket;

import android.os.Handler;
import org.java_websocket.client.WebSocketClient;
import org.java_websocket.drafts.Draft_6455;
import org.java_websocket.handshake.ServerHandshake;
import org.json.*;
import java.net.URI;
import java.util.Collections;
import java.util.UUID;
import java.util.ArrayList;
import cat.micaos.pocket.AgentProfiles.Directory;
import java.util.function.Consumer;

// One TLS session. Each challenge goes to the watch; a signed connect can
// only be returned to the socket, role and nonce that requested it.
final class NodeGateway extends WebSocketClient {
  interface Listener {
    void challenge(NodeGateway socket,String nonce,long ts);
    void grant(NodeGateway socket,JSONObject auth);
    void down(NodeGateway socket,String why);
    void accepted(NodeGateway socket,String run);
    default void activity(NodeGateway socket,AgentActivity.Event event){}
    void answer(NodeGateway socket,String run,String text,NodeDictation.Result voice);
    void liveAnswer(NodeGateway socket,String run,PocketRelay.Reply reply,String problem);
  }
  static final String SESSION="agent:main:mica";
  final boolean chat;
  final long request;
  final String device;
  private final Handler main;
  private final Listener listener;
  private String nonce;
  String approvalId="";
  private long ts;
  private boolean sent,hello,closed;
  private String active="";
  private String destination=SESSION,listing="";
  private final ArrayList<Consumer<Directory>> listed=new ArrayList<>();
  String session(){return destination;}
  void target(AgentProfiles profiles){
    if(!chat||!active.isEmpty())throw new IllegalStateException();
    destination=profiles.session();
  }
  void listAgents(Consumer<Directory> callback){
    if(!chat||closed||!hello){callback.accept(Directory.offline());return;}
    if(listed.size()>=8){callback.accept(new Directory("Espera que acabi la consulta."));return;}
    listed.add(callback);
    if(!listing.isEmpty())return;
    String id="agents-"+UUID.randomUUID();
    listing=id;
    try{send(request(id,"agents.list",new JSONObject()).toString());}
    catch(Exception e){deliverAgents(Directory.offline());return;}
    main.postDelayed(()->{
      if(listing.equals(id))deliverAgents(new Directory("OpenClaw triga massa a respondre."));
    },8000);
  }
  private void deliverAgents(Directory result){
    ArrayList<Consumer<Directory>> callbacks=new ArrayList<>(listed);
    listed.clear();listing="";
    for(Consumer<Directory> cb:callbacks)cb.accept(result);
  }
  private NodeDictation speech;
  private NodeRealtime live;
  NodeGateway(Handler handler,Listener owner,String url,String id,boolean role,long rid){
    super(URI.create(SetupCode.endpoint(url)),new Draft_6455(Collections.emptyList(),2*1024*1024),null,10000);
    main=handler;listener=owner;device=id;chat=role;request=rid;
    setConnectionLostTimeout(38);
    setTcpNoDelay(true);
    setDaemon(true);
  }

  @Override public void onOpen(ServerHandshake handshake){}
  @Override public void onClose(int code,String reason,boolean remote){main.post(()->fail("lost"));}
  @Override public void onError(Exception e){main.post(()->fail(e instanceof javax.net.ssl.SSLException?"tls":"lost"));}
  @Override public void onMessage(java.nio.ByteBuffer bytes){main.post(()->fail("wire"));}
  @Override public void onMessage(String data){
    try{
      JSONObject msg=new JSONObject(data);
      String type=msg.optString("type"),event=msg.optString("event");
      // The gateway can broadcast many unrelated events. Never persist,
      // display or forward them, including its initial snapshot.
      JSONObject p=msg.optJSONObject("payload");
      if(chat&&"event".equals(type)&&("agent".equals(event)||
          "chat".equals(event)&&p!=null&&"status".equals(p.opt("state")))){
        // Drop the payload on the reader thread, including all reasoning deltas.
        AgentActivity.Event step="agent".equals(event)?AgentActivity.Event.read(p):AgentActivity.Event.status(p);
        if(step!=null)main.post(()->{
          if(hello&&!closed&&speech==null&&live==null&&active.equals(step.run)&&
              (step.session==null||destination.equals(step.session)))listener.activity(this,step);
        });
        return;
      }
      if("event".equals(type)&&!("connect.challenge".equals(event)||
          chat&&"talk.event".equals(event)||(chat?"chat":"node.invoke.request").equals(event)))return;
      if("res".equals(type)&&!("connect".equals(msg.optString("id"))||
          chat&&(msg.optString("id").startsWith("agents-")||msg.optString("id").startsWith("ask-")||
                 msg.optString("id").startsWith("mic-"))))return;
      main.post(()->receive(msg));
    }catch(JSONException|StackOverflowError e){main.post(()->fail("wire"));}
  }

  void end(){
    if(closed)return;
    closed=true;active="";stopSpeech();
    if(!listing.isEmpty())main.post(()->deliverAgents(Directory.offline()));
    close();
    // When TLS stalls before upgrade, close() alone can leave a reader.
    main.postDelayed(()->{
      try{if(!isClosed()&&getSocket()!=null)getSocket().close();}catch(Exception ignored){}
    },1600);
  }
  private void fail(String why){
    if(closed)return;
    end();listener.down(this,why);
  }
  void signed(JSONObject frame){
    if(closed || sent || nonce==null)return;
    try{
      JSONObject params=frame.getJSONObject("params"),identity=params.getJSONObject("device");
      if(!"req".equals(frame.getString("type"))||!"connect".equals(frame.getString("id"))||
         !"connect".equals(frame.getString("method"))||!device.equals(identity.getString("id"))||
         !nonce.equals(identity.getString("nonce"))||ts!=identity.getLong("signedAt")||
         !(chat?"operator":"node").equals(params.getString("role"))){fail("wire");return;}
      sent=true;
      send(frame.toString());
    }catch(Exception e){fail("wire");}
  }
  static String reason(JSONObject error){
    if(error==null)return "denied";
    JSONObject details=error.optJSONObject("details");
    String code=details==null?"":details.optString("code");
    if("PAIRING_REQUIRED".equals(code)||"NOT_PAIRED".equals(error.optString("code"))||
       "PAIRING_REQUIRED".equals(error.optString("code")))return "approval";
    return "UNAVAILABLE".equals(error.optString("code"))?"lost":"denied";
  }
  // Never display arbitrary gateway error text or a server-supplied command.
  static String requestId(JSONObject error){
    if(!"approval".equals(reason(error)))return "";
    JSONObject details=error.optJSONObject("details");
    String id=details==null?"":details.optString("requestId");
    return id.matches("(?i)[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}")?id:"";
  }
  private void receive(JSONObject msg){
    if(closed)return;
    try{
      JSONObject p=msg.optJSONObject("payload");
      String type=msg.optString("type"),event=msg.optString("event");
      if("event".equals(type)&&"connect.challenge".equals(event)&&nonce==null){
        nonce=p.getString("nonce");ts=p.getLong("ts");
        if(!nonce.matches("[A-Za-z0-9_.-]{1,128}")||ts<1600000000000L||ts>4200000000000L){fail("wire");return;}
        listener.challenge(this,nonce,ts);return;
      }
      if(sent&&!hello&&"res".equals(type)&&"connect".equals(msg.optString("id"))){
        if(!msg.optBoolean("ok")){
          JSONObject error=msg.optJSONObject("error");
          approvalId=requestId(error);
          fail(reason(error));return;
        }
        if(!"hello-ok".equals(p.getString("type"))||p.getInt("protocol")<3||p.getInt("protocol")>4){
          fail("wire");return;
        }
        JSONObject auth=p.getJSONObject("auth");
        if(!(chat?"operator":"node").equals(auth.getString("role"))){fail("denied");return;}
        hello=true;
        listener.grant(this,grants(auth));return;
      }
      if(!hello)return;
      if(chat&&"res".equals(type)&&!listing.isEmpty()&&listing.equals(msg.optString("id"))){
        if(msg.optBoolean("ok"))deliverAgents(Directory.read(p));
        else{
          JSONObject error=msg.optJSONObject("error");
          String code=error==null?"":error.optString("code");
          deliverAgents(new Directory("UNAVAILABLE".equals(code)?"OpenClaw no està disponible.":
            "El servidor ha rebutjat la consulta d’agents. Revisa els permisos del xat."));
        }
        return;
      }
      if(!chat&&"event".equals(type)&&"node.invoke.request".equals(event)){
        JSONObject response=info(p,device);
        if(response!=null)send(response.toString());
      }else if(chat&&!active.isEmpty()){
        if(live!=null){
          if(live.receive(msg)){
            String run=active;
            PocketRelay.Reply result=live.result();
            String problem=live.problem;
            active="";stopSpeech();
            listener.liveAnswer(this,run,result,problem);
          }
          return;
        }
        if(speech!=null){
          String transcript=speech.receive(msg);
          if(transcript!=null)finish(transcript);
          return;
        }
        if("res".equals(type)&&("ask-"+active).equals(msg.optString("id"))){
          if(!msg.optBoolean("ok")||p!=null&&("rejected".equals(p.optString("status"))||
             "error".equals(p.optString("status"))||p.has("runId")&&!active.equals(p.optString("runId"))))finish("");
          else listener.accepted(this,active);
        }else if("event".equals(type)&&"chat".equals(event)&&p!=null&&
                 active.equals(p.optString("runId"))&&destination.equals(p.optString("sessionKey"))){
          switch(p.optString("state")){
            case "error":case "aborted":finish("");break;
            case "final":finish(text(p.optJSONObject("message")));break;
          }
        }
      }
    }catch(Exception e){fail("wire");}
  }
  private static JSONObject request(String id,String method,JSONObject params)throws JSONException{
    return new JSONObject().put("type","req").put("id",id).put("method",method).put("params",params);
  }
  static JSONObject info(JSONObject p,String device)throws JSONException{
    if(p==null||!device.equals(p.optString("nodeId"))||!p.optString("id").matches("[A-Za-z0-9._-]{1,127}"))return null;
    String id=p.getString("id");
    JSONObject params=new JSONObject().put("id",id).put("nodeId",device);
    if("device.info".equals(p.optString("command"))){
      JSONObject info=new JSONObject().put("platform","esp32").put("deviceFamily","esp32")
        .put("modelIdentifier","Mica").put("systemName","micaOS");
      params.put("ok",true).put("payloadJSON",info.toString());
    }else params.put("ok",false).put("error",new JSONObject().put("code","UNAVAILABLE").put("message","Unsupported command"));
    return request("info-"+id,"node.invoke.result",params);
  }
  static JSONObject grants(JSONObject auth)throws JSONException{
    JSONObject shortGrant=new JSONObject().put("role",auth.getString("role"));
    if(auth.has("deviceToken"))shortGrant.put("deviceToken",auth.getString("deviceToken"));
    if(auth.has("scopes"))shortGrant.put("scopes",auth.getJSONArray("scopes"));
    JSONArray more=auth.optJSONArray("deviceTokens");
    if(more!=null)for(int i=0;i<more.length();i++){
      JSONObject grant=more.getJSONObject(i);
      if("operator".equals(grant.optString("role"))){
        shortGrant.put("deviceTokens",new JSONArray().put(new JSONObject()
          .put("role","operator").put("deviceToken",grant.getString("deviceToken"))
          .put("scopes",grant.getJSONArray("scopes"))));
        break;
      }
    }
    return shortGrant;
  }
  static String text(JSONObject message){
    if(message==null||!"assistant".equals(message.optString("role")))return "";
    Object content=message.opt("content");
    StringBuilder result=new StringBuilder();
    if(content instanceof String)result.append(content);
    if(content instanceof JSONArray){
      JSONArray parts=(JSONArray)content;
      for(int i=0;i<parts.length();i++){
        JSONObject part=parts.optJSONObject(i);
        if(part!=null&&"text".equals(part.optString("type"))&&part.opt("text") instanceof String){
          if(result.length()>0)result.append('\n');
          result.append(part.optString("text"));
        }
      }
    }
    return result.length()>64000?"":result.toString().trim();
  }
  static String question(String run,String question,JSONArray attachments)throws JSONException{
    return question(run,question,attachments,SESSION);
  }
  static String question(String run,String question,JSONArray attachments,String session)throws JSONException{
    JSONObject params=new JSONObject().put("sessionKey",session).put("message",question).put("deliver",false)
        .put("idempotencyKey",run).put("timeoutMs",80000);
    if(attachments!=null)params.put("attachments",attachments);
    return request("ask-"+run,"chat.send",params).toString();
  }
  void ask(String run,String question)throws Exception{submit(run,question(run,question,null,destination));}
  void submit(String run,String frame){
    if(!chat||!hello||closed||!active.isEmpty()||!isOpen())throw new IllegalStateException();
    active=run;
    try{send(frame);}catch(RuntimeException e){active="";throw e;}
  }
  void realtime(String run,byte[] pcm,boolean spoken,SpeechLanguages languages)throws Exception{
    if(!chat||!hello||closed||!active.isEmpty()||!isOpen())throw new IllegalStateException();
    active=run;
    live=new NodeRealtime(this::send,run,pcm,spoken,destination);
    try{live.start(languages);}catch(Exception e){active="";stopSpeech();throw e;}
  }
  void dictate(String run,byte[] audio,SpeechLanguages languages)throws Exception{
    if(!chat||!hello||closed||!active.isEmpty()||!isOpen())throw new IllegalStateException();
    active=run;
    speech=new NodeDictation(this,run,audio);
    try{speech.start(languages);}catch(Exception e){active="";stopSpeech();throw e;}
  }
  private void stopSpeech(){
    if(speech!=null){speech.clear();speech=null;}
    if(live!=null){live.clear();live=null;}
  }
  private void finish(String text){
    NodeDictation.Result result=speech==null?null:speech.result;
    String run=active;active="";stopSpeech();
    listener.answer(this,run,text,result);
  }
  void abort(String run){
    if(!active.equals(run)||active.isEmpty())return;
    active="";
    if(speech!=null||live!=null){stopSpeech();return;}
    try{send(request("abort-"+run,"chat.abort",new JSONObject().put("sessionKey",destination).put("runId",run)).toString());}
    catch(Exception ignored){}
  }
}
