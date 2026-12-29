package cat.micaos.pocket;

import android.content.Intent;
import android.media.AudioFormat;
import android.os.*;
import android.speech.*;
import android.speech.tts.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.function.Consumer;
import java.io.*;
import java.nio.*;
import static cat.micaos.pocket.DebugLog.Step;

final class Spoken {
  final Main ui;
  final Handler main=new Handler(Looper.getMainLooper());
  final ExecutorService worker=Executors.newSingleThreadExecutor();
  private TextToSpeech tts;
  private boolean ready;
  boolean ready(){return ready;}
  private SpeechRecognizer recognizer;
  private File pending;
  private String spokenText="";
  private ParcelFileDescriptor[] input;
  private int generation;
  private Future<?> job;
  private CompletableFuture<String> request;
  // The GATT callback must not block on a recognizer's pipe. At 50 frames/s,
  // peak buffered PCM is bounded to 15 seconds, with room for an end sentinel.
  private Live live;
  static final class Live {
    final ArrayBlockingQueue<byte[]> queue=new ArrayBlockingQueue<>(752);
    final CompletableFuture<String> result=new CompletableFuture<>();
    final Consumer<String> preview;
    private static final byte[] END={};
    boolean closed=false,unsupported=false;
    long stamp=-1000;
    String last="";
    Live(Consumer<String> report){preview=report;}
    void frame(byte[] data){
      if(closed||result.isDone()||unsupported)return;
      if(data.length!=640 || !queue.offer(data))unsupported=true;
    }
    void close(){
      if(closed)return;
      closed=true;
      if(!queue.offer(END))unsupported=true;
    }
    void cancel(){
      closed=true;
      queue.clear();queue.offer(END);
      result.cancel(true);
    }
    void write(OutputStream out)throws IOException,InterruptedException{
      while(true){
        byte[] chunk=queue.poll(18,TimeUnit.SECONDS);
        if(chunk==null||chunk==END)return;
        out.write(chunk);
      }
    }
    void words(String value,long now){
      if(closed || unsupported || result.isDone() || now-stamp<175)return;
      String text=value.replaceAll("\\s+"," ").trim();
      if(text.isEmpty()||text.equals(last))return;
      stamp=now;last=text;
      if(text.codePointCount(0,text.length())>42)
        text=text.substring(text.offsetByCodePoints(text.length(),-42));
      preview.accept(text);
    }
  }
  boolean streaming(){return live!=null;}
  void begin(String language,Consumer<String> report){
    cancel();
    live=new Live(report);
    listen(generation,live.result,null,language,live);
  }
  void audio(byte[] block){if(live!=null)live.frame(block);}
  void finish(byte[] full,String language,Consumer<String> done){
    Live stream=live;live=null;
    // Some local engines finalize on the first pause or do not support
    // segmented sessions. Never send a truncated hypothesis as a command.
    if(stream==null || stream.unsupported || stream.result.isDone()){
      DebugLog.record(Step.ASR_FALLBACK,stream==null?1:stream.unsupported?2:3);
      if(stream!=null)stream.cancel();
      recognize(full,language,done);return;
    }
    int id=generation;
    stream.close();
    stream.result.whenComplete((text,error)->main.post(()->{
      if(generation!=id)return;
      if(error!=null || text==null || text.trim().isEmpty()){
        DebugLog.record(Step.ASR_FALLBACK,4);recognize(full,language,done);
      }
      else done.accept(text);
    }));
  }
  static Locale locale(String tag){
    switch(tag){case "es":return Locale.forLanguageTag("es-ES");case "it":return Locale.ITALY;
      case "en":return Locale.US;default:return Locale.forLanguageTag("ca-ES");}
  }
  Spoken(Main owner){
    ui=owner;
    tts=new TextToSpeech(ui,status->ready=status==TextToSpeech.SUCCESS);
    tts.setOnUtteranceProgressListener(new UtteranceProgressListener(){
      public void onStart(String s){}
      public void onDone(String id){main.post(()->complete(id,true));}
      public void onError(String id){main.post(()->complete(id,false));}
    });
  }
  private void clearInput(){
    if(recognizer!=null){recognizer.destroy();recognizer=null;}
    if(input!=null)for(ParcelFileDescriptor side:input)try{side.close();}catch(IOException ignored){}
    input=null;
  }
  void cancel(){
    generation++;
    if(live!=null){live.cancel();live=null;}
    if(job!=null)job.cancel(true);
    if(request!=null)request.cancel(true);
    request=null;job=null;
    clearInput();
    if(tts!=null)tts.stop();
    if(pending!=null)pending.delete();
    pending=null;
  }
  void destroy(){cancel();tts.shutdown();worker.shutdownNow();}
  void recognize(byte[] audio,String lang,Consumer<String> done){
    cancel();
    int id=generation;
    CompletableFuture<String> part=new CompletableFuture<>();
    listen(id,part,audio,lang);
    part.whenComplete((text,error)->main.post(()->{
      if(id!=generation)return;
      if(error!=null||text==null||text.trim().isEmpty())ui.speechError();
      else done.accept(text);
    }));
  }
  void transcribe(File file,String lang,Consumer<String> done){
    cancel();
    int id=generation;
    job=worker.submit(()->{
      StringBuilder text=new StringBuilder();
      try{
        Audio.decode(file,pcm->{
          if(Thread.currentThread().isInterrupted())throw new InterruptedException();
          if(pcm.length<1800)return;
          CompletableFuture<String> part=new CompletableFuture<>();
          main.post(()->listen(id,part,pcm,lang));
          String words=part.get(52,TimeUnit.SECONDS);
          if(!words.isEmpty())text.append(words).append('\n');
          if(text.length()>400000)throw new IOException();
        },3*3600);
        main.post(()->{if(generation==id){
          if(text.length()==0)ui.speechError();else done.accept(text.toString().trim());
        }});
      }catch(Exception e){main.post(()->{if(generation==id){clearInput();ui.speechError();}});}
    });
  }
  private void listen(int id,CompletableFuture<String> part,byte[] pcm,String lang){
    listen(id,part,pcm,lang,null);
  }
  private void listen(int id,CompletableFuture<String> part,byte[] pcm,String lang,Live stream){
    if(id!=generation){part.cancel(true);return;}
    request=part;
    try{
      DebugLog.record(Step.ENGINE,stream!=null?1:pcm!=null?2:0);
      if(!SpeechRecognizer.isOnDeviceRecognitionAvailable(ui)){DebugLog.record(Step.NO_ENGINE);throw new IOException();}
      clearInput();
      recognizer=SpeechRecognizer.createOnDeviceSpeechRecognizer(ui);
      recognizer.setRecognitionListener(new RecognitionListener(){
        private final StringBuilder words=new StringBuilder();
        public void onReadyForSpeech(Bundle p){if(id==generation&&part==request)DebugLog.record(Step.READY);}
        public void onBeginningOfSpeech(){if(id==generation&&part==request)DebugLog.record(Step.SOUND);}
        public void onEndOfSpeech(){}
        public void onRmsChanged(float rms){}
        public void onBufferReceived(byte[] buffer){}
        public void onEvent(int type,Bundle data){}
        public void onPartialResults(Bundle partial){
          if(stream==null||live!=stream||id!=generation||partial==null)return;
          ArrayList<String> r=partial.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION);
          if(r!=null&&!r.isEmpty())stream.words(words.toString()+r.get(0),SystemClock.elapsedRealtime());
        }
        void completeRecognition(Throwable failure){
          if(id!=generation||part!=request||part.isDone())return;
          DebugLog.record(Step.ASR_DONE,failure!=null?2:words.toString().trim().isEmpty()?0:1);
          clearInput();
          if(failure!=null)part.completeExceptionally(failure);else part.complete(words.toString().trim());
        }
        public void onError(int code){
          if(id==generation&&part==request&&!part.isDone())DebugLog.record(Step.ASR_ERROR,code);
          completeRecognition(code==SpeechRecognizer.ERROR_NO_MATCH||code==SpeechRecognizer.ERROR_SPEECH_TIMEOUT?null:new IOException());
        }
        public void onSegmentResults(Bundle results){
          ArrayList<String> r=results.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION);
          if(r!=null&&!r.isEmpty())words.append(r.get(0)).append(' ');
          if(stream!=null&&live==stream&&id==generation)stream.words(words.toString(),SystemClock.elapsedRealtime());
        }
        public void onEndOfSegmentedSession(){completeRecognition(null);}
        public void onResults(Bundle results){if(words.length()==0)onSegmentResults(results);completeRecognition(null);}
      });
      Intent intent=new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH)
        .putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL,RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
        .putExtra(RecognizerIntent.EXTRA_LANGUAGE,locale(lang).toLanguageTag())
        .putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE,true);
      if(stream!=null)intent.putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS,true);
      if(pcm!=null||stream!=null){
        input=ParcelFileDescriptor.createPipe();
        intent.putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE,input[0])
          .putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_CHANNEL_COUNT,1)
          .putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_ENCODING,AudioFormat.ENCODING_PCM_16BIT)
          .putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_SAMPLING_RATE,16000)
          .putExtra(RecognizerIntent.EXTRA_SEGMENTED_SESSION,RecognizerIntent.EXTRA_AUDIO_SOURCE);
        ParcelFileDescriptor out=input[1];
        new Thread(()->{
          try(OutputStream sink=new ParcelFileDescriptor.AutoCloseOutputStream(out)){
            if(stream!=null)stream.write(sink);else sink.write(pcm);
          }catch(IOException ignored){if(!part.isDone())DebugLog.record(Step.PIPE_FAILED);}
          catch(InterruptedException stopped){Thread.currentThread().interrupt();}
        },"mica-voice-input").start();
      }
      recognizer.startListening(intent);
      main.postDelayed(()->{if(id==generation&&part==request&&!part.isDone()){
        DebugLog.record(Step.ASR_TIMEOUT);
        clearInput();part.completeExceptionally(new IOException("timeout"));
      }},49000);
    }catch(Exception ex){DebugLog.record(Step.ASR_ERROR,-1-DebugLog.error(ex));clearInput();part.completeExceptionally(ex);}
  }
  void readHere(String answer,String lang){render(answer,lang,true);}
  void read(String answer,String lang){render(answer,lang,false);}
  private void render(String answer,String lang,boolean here){
    cancel();
    DebugLog.record(Step.TTS,here?1:0);
    try{
      if(!ready||tts.getVoices()==null)throw new IOException();
      android.speech.tts.Voice chosen=null;
      for(android.speech.tts.Voice voice:tts.getVoices()){
        if(!voice.isNetworkConnectionRequired()&&voice.getLocale().getLanguage().equals(locale(lang).getLanguage())&&
          !voice.getFeatures().contains(TextToSpeech.Engine.KEY_FEATURE_NOT_INSTALLED)){
          chosen=voice;
          if(voice.getLocale().equals(locale(lang)))break;
        }
      }
      if(chosen==null||tts.setVoice(chosen)!=TextToSpeech.SUCCESS)throw new IOException();
      if(here){
        if(tts.speak(Alerts.clean(answer,720),TextToSpeech.QUEUE_FLUSH,null,"local-"+generation)!=TextToSpeech.SUCCESS)
          throw new IOException();
        return;
      }
      pending=File.createTempFile("mica-say-",".wav",ui.getCacheDir());
      String id=Integer.toString(generation);
      String text=Alerts.clean(answer,720);
      spokenText=text;
      if(tts.synthesizeToFile(text,new Bundle(),pending,id)!=TextToSpeech.SUCCESS)throw new IOException();
      main.postDelayed(()->complete(id,false),20000);
    }catch(Exception e){complete(Integer.toString(generation),false);}
  }
  private void complete(String id,boolean ok){
    if(!id.equals(Integer.toString(generation)))return;
    DebugLog.record(Step.TTS,ok?2:3);
    if(!ok){cancel();ui.endSpeech("Resposta en text. Comprova les veus locals.");return;}
    File file=pending;
    String text=spokenText;
    if(file==null)return;
    pending=null;
    int now=++generation;
    job=worker.submit(()->{
      try{
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        Audio.decode(file,data::write,60);
        short[] mono=new short[data.size()/2];
        ByteBuffer.wrap(data.toByteArray()).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(mono);
        main.post(()->{if(generation==now)ui.link.speak(mono,text);});
      }catch(Exception e){main.post(()->{if(generation==now)ui.endSpeech("Resposta en text");});}
      finally{file.delete();}
    });
  }
}
