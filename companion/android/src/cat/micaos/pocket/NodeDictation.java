package cat.micaos.pocket;

import android.util.Base64;
import org.json.*;
import java.util.Arrays;
import static java.nio.charset.StandardCharsets.UTF_8;

// One opt-in push-to-talk session on the already authenticated operator
// socket. It can only produce a transcript. It never submits a chat turn.
final class NodeDictation {
  // Append only. Diagnostics record these local codes, never VPS messages.
  enum Result {
    AVAILABLE("El VPS ha obert el dictat i l’ha tancat sense rebre àudio."),
    TRANSCRIBED("Transcripció rebuda."),
    PROVIDER("Falta un proveïdor de transcripció a OpenClaw. Configura’l al VPS o tria el dictat local si està disponible."),
    UNAVAILABLE("El servei de transcripció del VPS no està disponible. Comprova el proveïdor de veu d’OpenClaw."),
    PERMISSION("El VPS ha denegat l’accés a Talk. Comprova els permisos del node."),
    FORMAT("El format de veu del VPS no és compatible. Cal G.711 μ-law a 8 kHz per gateway-relay."),
    EMPTY("No s’ha detectat veu. Mantén premuda la mascota mentre parles i deixa-la anar quan acabis."),
    FAILED("No s’ha pogut completar el dictat. Revisa Talk al VPS i torna a provar-ho."),
    TIMEOUT("El VPS no ha confirmat la sessió de dictat a temps. Comprova el servei de veu d’OpenClaw.");
    final String hint;
    Result(String s){hint=s;}
    static Result error(JSONObject error){
      if(error==null)return FAILED;
      String message=error.optString("message").toLowerCase(java.util.Locale.ROOT);
      if(message.contains("no realtime transcription provider")||message.contains("no transcription provider"))
        return PROVIDER;
      if(message.contains("missing scope")||"FORBIDDEN".equals(error.optString("code")))return PERMISSION;
      return "UNAVAILABLE".equals(error.optString("code"))?UNAVAILABLE:FAILED;
    }
  }
  Result result=Result.FAILED;
  private final NodeGateway socket;
  private final String run;
  private final byte[] clip;
  private int offset, seq;
  private String sid="",eventId="",early="",pending="",text="";
  private boolean ready,draining;

  static int mulaw(int value){
    int mask=value<0?127:255;
    value=Math.min(Math.abs(value),32635)+132;
    int exponent=7;
    while(exponent>0&&(value&(1<<(7+exponent)))==0)exponent--;
    return mask^((exponent<<4)|((value>>(exponent+3))&15));
  }
  static byte[] encode(byte[] pcm)throws ClawNode.Failure{
    // BLE decoding returns 16 kHz, mono, signed little-endian PCM.
    if(pcm==null||pcm.length<8000||pcm.length>480000||pcm.length%2!=0)
      throw new ClawNode.Failure("Parla entre un segon i quinze i deixa anar la Mica.");
    byte[] clip=new byte[pcm.length/4];
    for(int i=0;i<clip.length;i++){
      int j=i*4;
      int left=(pcm[j]&255)+(pcm[j+1]<<8),right=(pcm[j+2]&255)+(pcm[j+3]<<8);
      clip[i]=(byte)mulaw((left+right)/2);
    }
    return clip;
  }
  NodeDictation(NodeGateway owner,String id,byte[] audio){socket=owner;run=id;clip=audio;}
  private void send(String method,JSONObject params)throws JSONException{
    pending="mic-"+run+"-"+(++seq);
    socket.send(new JSONObject().put("type","req").put("id",pending)
      .put("method","talk.session."+method).put("params",params).toString());
  }
  void start(SpeechLanguages languages)throws JSONException{
    send("create",new JSONObject().put("mode","transcription").put("sessionKey",socket.session())
      .put("transport","gateway-relay").put("brain","none").put("language",languages.code()));
  }
  private void next()throws JSONException{
    if(!ready||sid.isEmpty()||!pending.isEmpty()||draining)return;
    JSONObject p=new JSONObject().put("sessionId",sid);
    if(offset==clip.length){
      draining=true;
      // Only the explicit, audio-free check can have a zero-length clip.
      if(clip.length==0)p.put("discard",true);
      send("close",p);
    }else{
      int count=Math.min(6000,clip.length-offset);
      p.put("audioBase64",Base64.encodeToString(clip,offset,count,Base64.NO_WRAP));
      Arrays.fill(clip,offset,offset+count,(byte)0);
      offset+=count;
      send("appendAudio",p);
    }
  }
  String receive(JSONObject msg)throws JSONException{
    JSONObject p=msg.optJSONObject("payload");
    if("res".equals(msg.optString("type"))){
      if(pending.isEmpty()||!pending.equals(msg.optString("id")))return null;
      pending="";
      if(!msg.optBoolean("ok")){result=Result.error(msg.optJSONObject("error"));return "";}
      if(sid.isEmpty()){
        if(p==null)return "";
        String id=p.optString("sessionId",p.optString("transcriptionSessionId"));
        eventId=p.optString("transcriptionSessionId",id);
        JSONObject format=p.optJSONObject("audio");
        if(!id.matches("[A-Za-z0-9._-]{1,127}")||!eventId.matches("[A-Za-z0-9._-]{1,127}"))return "";
        sid=id;
        if(format==null||!"g711_ulaw".equals(format.optString("inputEncoding"))||format.optInt("inputSampleRateHz")!=8000){
          result=Result.FORMAT;return "";
        }
        ready=eventId.equals(early);
      }else if(draining&&clip.length==0){
        result=Result.AVAILABLE;return "";
      }
    }else if(p!=null&&"talk.event".equals(msg.optString("event"))){
      String id=p.optString("transcriptionSessionId",p.optString("sessionId"));
      String kind=p.optString("type");
      if(sid.isEmpty()){
        if("ready".equals(kind)&&id.matches("[A-Za-z0-9._-]{1,127}"))early=id;
        return null;
      }
      if(!eventId.equals(id))return null;
      if("ready".equals(kind))ready=true;
      if("error".equals(kind)){result=Result.error(p);return "";}
      if("transcript".equals(kind)&&p.optBoolean("final")){
        String part=p.optString("text","").trim();
        if(part.length()>1024)return "";
        text=(text+" "+part).trim();
        if(text.getBytes(UTF_8).length>1024)return "";
      }
      if("close".equals(kind)){
        if(!draining||!"completed".equals(p.optString("reason")))return "";
        if(clip.length==0){result=Result.AVAILABLE;return "";}
        result=text.isEmpty()?Result.EMPTY:Result.TRANSCRIBED;
        return text;
      }
    }
    next();return null;
  }
  void clear(){
    Arrays.fill(clip,(byte)0);text="";
    if(draining||sid.isEmpty())return;
    try{send("close",new JSONObject().put("sessionId",sid).put("discard",true));}catch(Exception ignored){}
    draining=true;
  }
}
