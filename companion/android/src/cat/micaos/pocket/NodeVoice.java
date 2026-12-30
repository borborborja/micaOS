package cat.micaos.pocket;

import android.util.Base64;
import org.json.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;

/** Shared with Mica::Node::VoiceMode. A zero on the wire preserves the pre-13 choice. */
final class NodeVoice {
  static final int NOTE=1, DICTATION=2, ANDROID=3, REALTIME=4;
  static boolean valid(int value){return value>=NOTE&&value<=REALTIME;}
  static String name(int mode){
    switch(mode){
      case NOTE:return "Nota de veu";
      case REALTIME:return "Realtime";
      case DICTATION:return "Dictat Talk";
      case ANDROID:return "Dictat d’Android";
      default:return "Sense selecció";
    }
  }
  static String progress(String language,boolean accepted){
    switch(language){
      case "es":return accepted?"Nota recibida · esperando texto":"Enviando nota a OpenClaw…";
      case "it":return accepted?"Nota ricevuta · attendo testo":"Invio nota a OpenClaw…";
      case "en":return accepted?"Note received · awaiting text":"Sending note to OpenClaw…";
      default:return accepted?"Nota rebuda · esperant text":"Enviant nota a OpenClaw…";
    }
  }
  static String detail(int mode){
    switch(mode){
      case NOTE:return "Envia un àudio al xat d’OpenClaw quan deixes anar la mascota. Reps text sense Realtime. El servidor ha de poder transcriure notes de veu.";
      case REALTIME:return "Envia la pregunta al proveïdor Realtime del VPS. Pot consultar l’agent. Reps la seva veu i el text disponible.";
      case DICTATION:return "Talk transcriu l’àudio al VPS. El text va al teu agent i Pocket pot llegir la resposta.";
      case ANDROID:return "El mòbil transcriu la veu en local. Només s’envia el text. Sense mòbil cal canviar de mode.";
      default:return "";
    }
  }
  static void check(byte[] pcm)throws ClawNode.Failure{
    if(pcm==null||pcm.length<8000||pcm.length>480000||pcm.length%2!=0)
      throw new ClawNode.Failure("Mantén premuda la mascota mentre parles. Màxim 15 segons.");
  }
  // The Gateway's regular attachment path supports transcription with
  // tools.media, including text-only agents. Never request native-audio.
  static String note(String run,byte[] pcm)throws Exception{
    return note(run,pcm,NodeGateway.SESSION);
  }
  static final String QUOTE="For this voice note only, start the reply with the verbatim transcript in its original language between [[q]] and [[/q]]. Then answer the spoken request in writing. If the transcript is missing, omit those tags. Do not invent words.";
  static PocketRelay.Reply quoted(String text){
    String question="",answer=text.trim();
    if(answer.startsWith("[[q]]")){
      int at=answer.indexOf("[[/q]]",5);
      if(at>5){
        String q=answer.substring(5,at).trim(),a=answer.substring(at+6).trim();
        if(!a.isEmpty()&&!q.isEmpty()&&q.getBytes(java.nio.charset.StandardCharsets.UTF_8).length<=1024){
          question=q;answer=a;
        }
      }
    }
    return new PocketRelay.Reply(question,Readable.plain(answer),new short[0],false);
  }
  static String note(String run,byte[] pcm,String session)throws Exception{
    check(pcm);
    byte[] wav=new byte[44+pcm.length];
    try{
      ByteBuffer b=ByteBuffer.wrap(wav).order(ByteOrder.LITTLE_ENDIAN);
      b.putInt(0x46464952).putInt(36+pcm.length).putInt(0x45564157).putInt(0x20746d66);
      b.putInt(16).putShort((short)1).putShort((short)1).putInt(16000).putInt(32000);
      b.putShort((short)2).putShort((short)16).putInt(0x61746164).putInt(pcm.length).put(pcm);
      JSONObject file=new JSONObject().put("type","file").put("fileName","mica.wav").put("mimeType","audio/wav")
        .put("content",Base64.encodeToString(wav,Base64.NO_WRAP));
      return NodeGateway.question(run,QUOTE,new JSONArray().put(file),session);
    }finally{Arrays.fill(wav,(byte)0);}
  }
}
