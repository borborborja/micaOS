package cat.micaos.pocket;

import android.os.Handler;
import android.os.Looper;
import java.util.Arrays;
import static cat.micaos.pocket.DebugLog.Step;

/** A watch-initiated turn while the user-enabled connected-device service
 * owns the link and Android has disposed of the activity. No phone mic,
 * local recognition, tools, provider switching or unsolicited recording. */
final class WristVoice {
  private final Handler main=new Handler(Looper.getMainLooper());
  private final Link link;
  private int mode,generation;
  private boolean spoken;
  private Thread worker;
  WristVoice(Link owner){link=owner;}
  boolean active(){return mode!=0;}
  boolean busy(){return active()||worker!=null;}

  private boolean allowed(int choice){
    return (choice==NodeVoice.NOTE||choice==NodeVoice.REALTIME)&&
      WristService.keeping(link)&&link.permanent()&&link.authorized(Link.ALWAYS)&&
      !link.watchLocked&&!Capture.active&&link.authorized(Main.VOICE_PEER)&&
      link.node.chatReady()&&link.node.acceptsVoice(choice);
  }
  void refresh(){
    if(link.ui!=null||!WristService.keeping(link))return;
    ClawNode node=link.node;
    if(node.active()&&!node.chatReady()){
      link.voiceGate(node.chatApproval()?3:node.chatRecovery()?7:2);
    }else if(!link.authorized(Main.VOICE_PEER))link.voiceGate(5);
    else link.voiceGate(allowed(node.voiceMode())?1:8);
  }
  boolean begin(int choice,boolean silent){
    if(!allowed(choice))return false;
    mode=choice;
    spoken=!silent&&link.prefs.getBoolean("read",true);
    DebugLog.record(Step.NODE_VOICE,mode);
    return true;
  }
  void cancel(){
    mode=0;generation++;
    if(worker!=null){worker.interrupt();worker=null;}
  }
  void send(byte[] pcm,String language){
    final int choice=mode,token=++generation;
    final String key=PocketChats.key(link.prefs,link.node);
    final boolean play=spoken;
    mode=0;
    if(!allowed(choice)){
      Arrays.fill(pcm,(byte)0);
      link.send("ARevisa el mode i el permís de veu a Pocket");link.send("D");return;
    }
    boolean note=choice==NodeVoice.NOTE;
    link.send(note?"A"+NodeVoice.progress(language,false):"AOpenClaw Realtime…");
    DebugLog.record(Step.SERVICE_VOICE,choice);
    worker=new Thread(()->{
      try{
        if(Thread.currentThread().isInterrupted())return;
        PocketRelay.Reply result;
        if(note){
          String text=link.node.note(pcm,()->{
            if(token==generation&&allowed(choice)){
              DebugLog.record(Step.NOTE_ACCEPTED);
              link.send("A"+NodeVoice.progress(language,true));
            }
          },()->token==generation&&allowed(choice));
          result=NodeVoice.quoted(text);
        }else result=link.node.realtime(pcm,play,()->token==generation&&allowed(choice));
        main.post(()->complete(token,choice,key,result,null));
      }catch(Exception e){
        main.post(()->complete(token,choice,key,null,e));
      }finally{Arrays.fill(pcm,(byte)0);}
    },"mica-wrist-voice");
    worker.start();
  }
  private void complete(int token,int choice,String key,PocketRelay.Reply result,Exception error){
    try{
      if(token!=generation)return;
      worker=null;
      if(link.watchLocked||!link.connected)return;
      if(!allowed(choice)||!key.equals(PocketChats.key(link.prefs,link.node))){
        link.send("ATorn interromput · revisa Pocket");link.send("D");return;
      }
      if(error!=null){
        DebugLog.record(Step.ASK_ERROR,DebugLog.error(error));
        String reason=error instanceof ClawNode.Failure?error.getMessage():"Revisa el xat abans de repetir la pregunta.";
        link.voiceHelp("Revisa OpenClaw a Pocket",reason);
        link.send("D");return;
      }
      DebugLog.record(Step.ANSWER,ClawNode.INDEX);
      String text=result.answer.isEmpty()?"Resposta de veu":result.answer;
      link.chats.page(key).append(new String[]{result.question.isEmpty()?"Nota de veu · Mica":result.question,text});
      if(link.ui!=null)link.ui.backgroundAnswer(key);
      link.reply(result.question,text);
      if(result.sound.length>0&&link.prefs.getBoolean("read",true))link.speak(result.sound,text);
      else link.send("D");
    }finally{
      if(result!=null)Arrays.fill(result.sound,(short)0);
    }
  }
}
