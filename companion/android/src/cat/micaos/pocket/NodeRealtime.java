package cat.micaos.pocket;

import android.util.Base64;
import org.json.*;
import java.util.Arrays;
import java.util.LinkedHashSet;
import java.util.function.Consumer;

/** One push-to-talk turn using the paired Gateway's Realtime provider.
 * Never resend it to chat.send, even when only a partial reply arrived. */
final class NodeRealtime {
  private static final String CHECK="Revisa Realtime al VPS. Pots triar Nota de veu per rebre text sense Realtime.";
  private final Consumer<String> send;
  private final String run;
  private final byte[] audio;
  private final short[] sound;
  private final LinkedHashSet<String> seen=new LinkedHashSet<>();
  private final LinkedHashSet<String> marks=new LinkedHashSet<>();
  private String sid="",relay="",early="",pending="",question="",answer="",partial="";
  private boolean ready,done,clipped;
  private int offset,seq,phase,a,b,samples;
  String problem=CHECK;

  // ADPCM from the watch decodes to 16 kHz PCM16LE. The relay uses 24 kHz.
  // End the user's push-to-talk turn with silence for provider-side VAD.
  static byte[] encode(byte[] pcm)throws ClawNode.Failure{
    NodeVoice.check(pcm);
    byte[] out=new byte[pcm.length/4*6+57600];
    for(int i=0,j=0;i+3<pcm.length;i+=4,j+=6){
      int first=(pcm[i]&255)+(pcm[i+1]<<8),last=(pcm[i+2]&255)+(pcm[i+3]<<8);
      int mid=(first+last)/2;
      out[j]=pcm[i];out[j+1]=pcm[i+1];out[j+2]=(byte)mid;out[j+3]=(byte)(mid>>8);
      out[j+4]=pcm[i+2];out[j+5]=pcm[i+3];
    }
    return out;
  }
  private final String session;
  NodeRealtime(Consumer<String> send,String id,byte[] pcm,boolean spoken){
    this(send,id,pcm,spoken,NodeGateway.SESSION);
  }
  NodeRealtime(Consumer<String> send,String id,byte[] pcm,boolean spoken,String destination){
    session=destination;
    this.send=send;run=id;audio=pcm;sound=new short[spoken?16000*32:0];
  }
  private String rpc(String method,JSONObject params)throws JSONException{
    String id="mic-"+run+"-"+(++seq);
    send.accept(new JSONObject().put("type","req").put("id",id)
      .put("method","talk.session."+method).put("params",params).toString());
    return id;
  }
  void start(SpeechLanguages languages)throws JSONException{
    pending=rpc("create",new JSONObject().put("mode","realtime").put("transport","gateway-relay")
      .put("brain","agent-consult").put("sessionKey",session).put("language",languages.code()));
  }
  private void next()throws JSONException{
    if(!ready||sid.isEmpty()||!pending.isEmpty()||offset==audio.length||done)return;
    int count=Math.min(12000,audio.length-offset);
    String content=Base64.encodeToString(audio,offset,count,Base64.NO_WRAP);
    Arrays.fill(audio,offset,offset+count,(byte)0);offset+=count;
    pending=rpc("appendAudio",new JSONObject().put("sessionId",sid).put("audioBase64",content));
  }
  private static boolean valid(String value){return value.matches("[a-zA-Z0-9._-]{1,127}");}
  private boolean packet(String data){
    if(data.length()==0||data.length()>64000)return false;
    if(sound.length==0)return true;
    byte[] chunk=Base64.decode(data,Base64.NO_WRAP);
    try{
      if(chunk.length==0||chunk.length%2!=0||chunk.length>48000)return false;
      for(int i=0;i<chunk.length;i+=2){
        int x=(chunk[i]&255)+(chunk[i+1]<<8);
        if(phase==0){a=x;phase=1;}
        else if(phase==1){b=x;phase=2;}
        else{
          if(samples+2>sound.length){clipped=true;break;}
          sound[samples++]=(short)((2*a+b)/3);
          sound[samples++]=(short)((2*x+b)/3);
          phase=0;
        }
      }
      return true;
    }finally{Arrays.fill(chunk,(byte)0);}
  }
  boolean receive(JSONObject msg){
    try{
      JSONObject p=msg.optJSONObject("payload");
      if("res".equals(msg.optString("type"))){
        String response=msg.optString("id");
        if(marks.remove(response))return done&&marks.isEmpty()&&pending.isEmpty();
        if(pending.isEmpty()||!pending.equals(response))return false;
        pending="";
        if(done)return marks.isEmpty();
        if(!msg.optBoolean("ok")){
          if(NodeDictation.Result.error(msg.optJSONObject("error"))==NodeDictation.Result.PERMISSION)
            problem="OpenClaw ha denegat Talk. Revisa els permisos o tria Nota de veu.";
          return true;
        }
        if(sid.isEmpty()){
          if(p==null)return true;
          String session=p.optString("sessionId"),event=p.optString("relaySessionId",session);
          if(!valid(session)||!valid(event))return true;
          sid=session;relay=event;
          JSONObject format=p.optJSONObject("audio");
          if(format==null||!"pcm16".equals(format.optString("inputEncoding"))||format.optInt("inputSampleRateHz")!=24000||
             !"pcm16".equals(format.optString("outputEncoding"))||format.optInt("outputSampleRateHz")!=24000){
            problem="Realtime necessita PCM de 24 kHz. Prova Nota de veu.";return true;
          }
          ready=relay.equals(early);
        }
      }else if(p!=null&&"talk.event".equals(msg.optString("event"))){
        String id=p.optString("relaySessionId");
        JSONObject info=p.optJSONObject("talkEvent");
        String kind=p.optString("type"),tag=info!=null?info.optString("id"):"";
        String event=info!=null?info.optString("type"):"";
        boolean start="ready".equals(kind)||"session.ready".equals(event);
        if(sid.isEmpty()){
          if(start&&valid(id))early=id;
          return false;
        }
        if(!relay.equals(id))return false;
        if(!tag.isEmpty()){
          if(tag.length()>200)return true;
          if(!seen.add(tag))return false;
          if(seen.size()>256)seen.remove(seen.iterator().next());
        }
        if(start)ready=true;
        if("close".equals(kind)||"session.closed".equals(event)){sid=relay="";return true;}
        if("error".equals(kind)||"session.error".equals(event))return true;
        if(done)return false;
        if("clear".equals(kind)){
          Arrays.fill(sound,0,samples,(short)0);phase=samples=0;clipped=false;answer=question=partial="";
        }else if("transcript".equals(kind)){
          String text=p.optString("text",""),role=p.optString("role");
          if(text.length()>32000)return true;
          if("user".equals(role)&&p.optBoolean("final")&&text.length()<=6000)question=text.trim();
          if("assistant".equals(role)){
            if(p.optBoolean("final")){answer=text.trim();partial="";}
            else{partial=text.startsWith(partial)?text:partial+text;if(partial.length()>32000)return true;}
          }
        }else if("audio".equals(kind)){
          if(!packet(p.optString("audioBase64")))return true;
        }else if("mark".equals(kind)){
          String name=p.optString("markName");
          if(!name.isEmpty()&&name.length()<=256){
            if(marks.size()>=8)return true;
            marks.add(rpc("acknowledgeMark",new JSONObject().put("sessionId",sid).put("markName",name)));
          }
        }
        if("audioDone".equals(kind)||"turn.ended".equals(event)){
          // A fast provider can finish while the last append is still
          // queued. Closing now would race the Gateway on that same session.
          done=true;return pending.isEmpty()&&marks.isEmpty();
        }
      }
      next();
      return false;
    }catch(JSONException|RuntimeException invalid){return true;}
  }
  PocketRelay.Reply result(){
    if(!done)return null;
    String text=Readable.visible(answer.isEmpty()?partial:answer).trim();
    if(text.isEmpty()&&samples==0){
      problem="Realtime no ha retornat cap resposta llegible. Prova Nota de veu.";return null;
    }
    return new PocketRelay.Reply(question,text,Arrays.copyOf(sound,samples),clipped);
  }
  void clear(){
    Arrays.fill(audio,(byte)0);Arrays.fill(sound,(short)0);answer=question=partial="";seen.clear();marks.clear();
    if(!sid.isEmpty()){
      try{rpc("close",new JSONObject().put("sessionId",sid));}catch(Exception ignored){}
      sid=relay="";
    }
  }
}
