package cat.micaos.pocket;

import android.os.Handler;
import android.os.Looper;
import java.util.Arrays;
import org.json.JSONArray;
import static cat.micaos.pocket.DebugLog.Step;

/** The connected-device service owns a remote wrist request from B to D,
 * regardless of activity creation or destruction. Never open the phone mic
 * or switch voice providers to work around a background restriction. */
final class WristVoice {
  private final Handler main=new Handler(Looper.getMainLooper());
  private final Link link;
  private Turn turn;
  WristVoice(Link owner){link=owner;}
  boolean active(){return turn!=null&&turn.capturing;}
  boolean busy(){return turn!=null;}
  String question(String key){
    return turn!=null&&turn.key.equals(key)&&turn.pending!=null&&turn.allowed()?turn.pending:null;
  }
  boolean progress(AgentActivity activity){
    if(turn==null||!turn.node||turn.pending==null||!turn.allowed())return false;
    turn.steps=activity.summary();
    return true;
  }

  private boolean authorized(){
    return WristService.keeping(link)&&link.permanent()&&link.authorized(Link.ALWAYS)&&
      !link.watchLocked&&!Capture.active&&link.authorized(Main.VOICE_PEER);
  }
  private Brain assistant(){
    Brain brain=new Brain(link.prefs);brain.node=link.node;return brain;
  }
  private boolean supports(Brain brain){
    if(link.node.usesNode())return link.node.chatReady()&&link.node.remoteVoice();
    return brain.realtime()||brain.relaySpeech();
  }
  void refresh(){
    if(!WristService.keeping(link))return;
    ClawNode node=link.node;
    if(node.active()&&!node.chatReady())link.voiceGate(node.chatApproval()?3:node.chatRecovery()?7:2);
    else if(!link.authorized(Main.VOICE_PEER))link.voiceGate(5);
    else if(node.selectingVoice()||node.selectingAgent())link.voiceGate(2);
    else if(link.missingVoiceModel())link.voiceGate(4);
    else link.voiceGate(authorized()&&supports(assistant())?1:8);
  }
  boolean begin(int wire,boolean silent){
    if(!authorized()||!link.node.acceptsVoice(wire))return false;
    Brain brain=assistant();
    if(!supports(brain))return false;
    turn=new Turn(brain,wire,!silent&&link.prefs.getBoolean("read",true));
    if(turn.node)DebugLog.record(Step.NODE_VOICE,turn.mode);
    return true;
  }
  void cancel(){
    Turn old=turn;turn=null;
    if(old!=null){
      old.stop();
      if(old.pending!=null&&link.ui!=null)link.ui.wristProgress(old.key);
    }
  }
  void send(byte[] pcm,String language){turn.send(pcm,language);}

  private final class Turn {
    final Brain brain;
    final Brain.Destination route;
    final String key=PocketChats.key(link.prefs,link.node);
    final boolean play,node;
    final WhisperNotes local;
    final AgentProfiles target=link.node.profiles;
    final int wire,mode;
    boolean capturing=true;
    String pending,steps="";
    void pending(String caption){
      pending=caption;
      if(link.ui!=null)link.ui.wristProgress(key);
    }
    Thread worker;
    SpeechOutput reader;
    final Runnable timeout=()->{
      if(turn!=this)return;
      cancel();
      if(link.connected&&!link.watchLocked){
        link.voiceHelp("Sense resposta","Revisa el xat abans de repetir la pregunta.");
        link.send("D");
      }
    };
    Turn(Brain brain,int wire,boolean play){
      this.brain=brain;this.wire=wire;this.play=play;route=brain.target();
      node=route.index==ClawNode.INDEX;
      mode=node?link.node.voiceMode():brain.realtime()?NodeVoice.REALTIME:NodeVoice.DICTATION;
      local=node&&mode==NodeVoice.NOTE&&link.turnLocal()?new WhisperNotes():null;
    }
    // Called on the main thread at the start of each node request and on
    // completion. A changed agent, mode, owner or permission ends this turn.
    boolean allowed(){
      if(turn!=this||!authorized()||!link.node.acceptsVoice(wire)||!supports(brain)||
          !key.equals(PocketChats.key(link.prefs,link.node)))return false;
      if(node?link.node.voiceMode()!=mode:brain.realtime()!=(mode==NodeVoice.REALTIME))return false;
      if(node&&mode==NodeVoice.NOTE&&(local!=null)!=link.localNote())return false;
      try{route.check();return true;}catch(java.io.InterruptedIOException stale){return false;}
    }
    void stop(){
      main.removeCallbacks(timeout);
      if(local!=null)local.cancel();
      if(worker!=null){worker.interrupt();brain.cancelNetwork();worker=null;}
      if(reader!=null){reader.close();reader=null;}
    }
    void done(){
      if(turn!=this)return;
      cancel();
      if(link.connected&&!link.watchLocked)link.send("D");
      else link.power.release();
    }
    void send(byte[] pcm,String language){
      capturing=false;
      final SpeechLanguages input=link.turnLanguages();
      if(!allowed()){
        Arrays.fill(pcm,(byte)0);
        link.send("ARevisa el mode i el permís de veu a Pocket");done();return;
      }
      DebugLog.record(Step.SERVICE_VOICE,node?mode:0);
      if(node)pending(mode==NodeVoice.NOTE?"Nota de veu · Mica":"Pregunta de veu · Mica");
      link.send(local!=null?"AWhisper · "+input.codes()+"…":mode==NodeVoice.NOTE?"A"+NodeVoice.progress(language,false):
        mode==NodeVoice.REALTIME?"AOpenClaw Realtime…":node?"ADictant a OpenClaw…":"ADictant al pont…");
      main.postDelayed(timeout,87500);
      worker=new Thread(()->{
        try{
          route.check();
          if(mode==NodeVoice.DICTATION){
            DebugLog.record(Step.DICTATE,node?1:0);
            String words=node?link.node.dictate(pcm,this::allowed,input):brain.dictate(pcm,language);
            main.post(()->transcript(words,language));
            return;
          }
          PocketRelay.Reply result;
          if(local!=null){
            DebugLog.record(Step.NOTE_WHISPER,6);
            result=local.ask(link,target,pcm,input,this::allowed);
          }else if(mode==NodeVoice.NOTE){
            String text=link.node.note(pcm,()->{
              if(allowed()){
                DebugLog.record(Step.NOTE_ACCEPTED);
                link.send("A"+NodeVoice.progress(language,true));
              }
            },this::allowed,input);
            result=NodeVoice.quoted(text);
          }else result=node?link.node.realtime(pcm,play,this::allowed,input):brain.talk(pcm,language,play);
          main.post(()->complete(result,language));
        }catch(LinkageError e){main.post(()->failed(new WhisperNotes.Problem("No s’ha pogut obrir Whisper al mòbil.")));}
        catch(Exception e){main.post(()->failed(e));}
        finally{Arrays.fill(pcm,(byte)0);}
      },"mica-wrist-voice");
      worker.start();
    }
    void transcript(String question,String language){
      if(turn!=this)return;
      worker=null;
      if(!allowed()){done();return;}
      if(question==null||question.trim().isEmpty()){failed(new ClawNode.Failure("No s’ha reconegut la veu."));return;}
      DebugLog.record(Step.TRANSCRIPT);
      // A local command must not be forwarded to the agent or run behind
      // keyguard. Keep the existing confirmation UI when Pocket is visible.
      if(LocalAction.parse(question)!=null){
        cancel();
        if(link.visible())link.ui.wristAction(question,language,!play);
        else{link.send("AObre Pocket per confirmar l’ordre local");link.send("D");}
        return;
      }
      if(node)pending(question);
      link.send("A"+Alerts.clean(question,110));link.send("APensant…");
      String memory=brain.reference();
      JSONArray history=link.chats.page(key).history();
      DebugLog.record(Step.ASK,route.index);
      worker=new Thread(()->{
        try{
          String text=brain.ask(route,question,memory,history,language,true,this::allowed);
          PocketRelay.Reply result=new PocketRelay.Reply(question,Readable.plain(text),new short[0],false);
          main.post(()->complete(result,language));
        }catch(Exception e){main.post(()->failed(e));}
      },"mica-wrist-text");
      worker.start();
    }
    void failed(Exception e){
      if(turn!=this)return;
      worker=null;
      DebugLog.record(Step.ASK_ERROR,DebugLog.error(e));
      if(link.connected&&!link.watchLocked&&link.authorized(Main.VOICE_PEER)){
        String reason=e instanceof ClawNode.Failure||e instanceof PocketRelay.Failure||e instanceof WhisperNotes.Problem?
          e.getMessage():"Revisa el xat abans de repetir la pregunta.";
        link.voiceHelp(node?"Revisa OpenClaw a Pocket":"Revisa Mica Pont",reason);
      }
      done();
    }
    void complete(PocketRelay.Reply result,String language){
      try{
        if(turn!=this)return;
        worker=null;
        if(!allowed()){done();return;}
        DebugLog.record(Step.ANSWER,route.index);
        String text=result.answer.isEmpty()?"Resposta de veu":result.answer;
        String caption=result.question.isEmpty()?(mode==NodeVoice.NOTE?"Nota de veu · Mica":"Pregunta de veu"):result.question;
        pending=null;
        link.chats.page(key).append(new String[]{caption,text},steps);
        if(link.ui!=null)link.ui.backgroundAnswer(key);
        link.reply(result.question,text);
        if(!play||!link.prefs.getBoolean("read",true)){done();return;}
        if(result.sound.length>0){
          cancel();link.speak(result.sound,text);
        }else if(mode==NodeVoice.DICTATION){
          reader=new SpeechOutput(link.app,(pcm,words)->{
            if(pcm==null||!allowed()||!link.prefs.getBoolean("read",true)){done();return;}
            cancel();link.speak(pcm,words);
          });
          reader.toWatch(text,language);
        }else done();
      }finally{Arrays.fill(result.sound,(short)0);}
    }
  }
}
