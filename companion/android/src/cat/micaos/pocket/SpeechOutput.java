package cat.micaos.pocket;

import android.content.Context;
import android.os.*;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import android.speech.tts.Voice;
import java.io.*;
import java.nio.*;
import java.util.Arrays;
import java.util.function.BiConsumer;
import static cat.micaos.pocket.DebugLog.Step;

/** Offline synthesis. Service callers use only toWatch(), which never
 * plays audio on the phone and keeps no Activity or microphone reference. */
final class SpeechOutput {
  private final Handler main=new Handler(Looper.getMainLooper());
  private final Context app;
  private final BiConsumer<short[],String> output;
  private final TextToSpeech tts;
  private boolean ready,initialized,closed;
  private int generation;
  private Runnable prepared;
  private File pending;
  private String text="";
  private Thread decoder;
  private final Runnable timeout=()->finish(null);

  SpeechOutput(Context context,BiConsumer<short[],String> sink){
    app=context.getApplicationContext();output=sink;
    tts=new TextToSpeech(app,status->main.post(()->{
      if(closed)return;
      initialized=true;ready=status==TextToSpeech.SUCCESS;
      Runnable next=prepared;prepared=null;
      if(next!=null)next.run();
    }));
    tts.setOnUtteranceProgressListener(new UtteranceProgressListener(){
      public void onStart(String s){}
      public void onDone(String id){main.post(()->rendered(id,true));}
      public void onError(String id){main.post(()->rendered(id,false));}
    });
  }
  boolean ready(){return ready;}
  void cancel(){
    generation++;
    prepared=null;text="";
    main.removeCallbacks(timeout);
    if(decoder!=null){decoder.interrupt();decoder=null;}
    if(pending!=null){pending.delete();pending=null;}
    if(!closed)tts.stop();
  }
  void close(){
    if(closed)return;
    cancel();closed=true;
    tts.shutdown();
  }
  void toWatch(String answer,String lang){play(answer,lang,false);}
  void onPhone(String answer,String lang){play(answer,lang,true);}
  private void play(String answer,String lang,boolean phone){
    cancel();
    DebugLog.record(Step.TTS,phone?1:0);
    text=Alerts.clean(answer,720);
    main.postDelayed(timeout,20000);
    if(initialized)render(lang,phone);
    else prepared=()->render(lang,phone);
  }
  private void render(String lang,boolean phone){
    try{
      if(!ready||tts.getVoices()==null)throw new IOException();
      Voice chosen=null;
      for(Voice voice:tts.getVoices()){
        if(!voice.isNetworkConnectionRequired()&&voice.getLocale().getLanguage().equals(Spoken.locale(lang).getLanguage())&&
          !voice.getFeatures().contains(TextToSpeech.Engine.KEY_FEATURE_NOT_INSTALLED)){
          chosen=voice;
          if(voice.getLocale().equals(Spoken.locale(lang)))break;
        }
      }
      if(chosen==null||tts.setVoice(chosen)!=TextToSpeech.SUCCESS)throw new IOException();
      if(phone){
        if(tts.speak(text,TextToSpeech.QUEUE_FLUSH,null,"local-"+generation)!=TextToSpeech.SUCCESS)throw new IOException();
        main.removeCallbacks(timeout);text="";
        return;
      }
      pending=File.createTempFile("mica-say-",".wav",app.getCacheDir());
      if(tts.synthesizeToFile(text,new Bundle(),pending,Integer.toString(generation))!=TextToSpeech.SUCCESS)
        throw new IOException();
    }catch(Exception e){finish(null);}
  }
  private void rendered(String id,boolean ok){
    if(closed||pending==null||!id.equals(Integer.toString(generation)))return;
    if(!ok){finish(null);return;}
    File file=pending;pending=null;
    int now=generation;
    decoder=new Thread(()->{
      try{
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        Audio.decode(file,data::write,60);
        short[] mono=new short[data.size()/2];
        ByteBuffer.wrap(data.toByteArray()).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(mono);
        main.post(()->{
          try{if(generation==now)finish(mono.length==0?null:mono);}
          finally{Arrays.fill(mono,(short)0);}
        });
      }catch(Exception e){main.post(()->{if(generation==now)finish(null);});}
      finally{file.delete();}
    },"mica-read-watch");
    decoder.start();
  }
  private void finish(short[] pcm){
    String words=text;
    cancel();
    DebugLog.record(Step.TTS,pcm==null?3:2);
    output.accept(pcm,words);
  }
}
