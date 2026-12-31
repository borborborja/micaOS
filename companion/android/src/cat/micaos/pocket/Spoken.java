package cat.micaos.pocket;

import android.content.Intent;
import android.media.AudioFormat;
import android.os.*;
import android.speech.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.function.Consumer;
import java.io.*;
import static cat.micaos.pocket.DebugLog.Step;

final class Spoken {
  final Main ui;
  final Handler main=new Handler(Looper.getMainLooper());
  final ExecutorService worker=Executors.newSingleThreadExecutor();
  private final SpeechOutput output;
  boolean ready(){return output.ready();}
  private SpeechRecognizer recognizer;
  private ParcelFileDescriptor[] input;
  private int generation;
  private Future<?> job;
  private WhisperNotes offline;
  private android.app.AlertDialog progress;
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
  void begin(SpeechLanguages language,Consumer<String> report){
    cancel();
    live=new Live(report);
    listen(generation,live.result,null,language,live);
  }
  void audio(byte[] block){if(live!=null)live.frame(block);}
  void finish(byte[] full,SpeechLanguages language,Consumer<String> done){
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
    output=new SpeechOutput(ui,(samples,text)->{
      if(samples==null)ui.endSpeech("Resposta en text. Comprova les veus locals.");
      else ui.link.speak(samples,text);
    });
  }
  private void clearInput(){
    if(recognizer!=null){recognizer.destroy();recognizer=null;}
    if(input!=null)for(ParcelFileDescriptor side:input)try{side.close();}catch(IOException ignored){}
    input=null;
  }
  void cancel(){
    generation++;
    if(offline!=null){offline.cancel();offline=null;DebugLog.record(Step.NOTE_WHISPER,4);}
    if(progress!=null){progress.dismiss();progress=null;}
    if(live!=null){live.cancel();live=null;}
    if(job!=null)job.cancel(true);
    if(request!=null)request.cancel(true);
    request=null;job=null;
    clearInput();
    output.cancel();
  }
  void destroy(){cancel();output.close();worker.shutdownNow();}
  void whisper(File file,SpeechLanguages languages,boolean download,Consumer<String> done){
    cancel();
    int id=generation;
    WhisperNotes local=offline=new WhisperNotes();
    DebugLog.record(Step.NOTE_WHISPER,download?1:0);
    progress=new android.app.AlertDialog.Builder(ui).setTitle(file==null?"Whisper al mòbil":"Whisper · "+languages.label())
      .setMessage(download?"Preparant la descàrrega…":"Comprovant el model al mòbil…")
      .setNegativeButton("Cancel·la",(d,i)->{if(id==generation)cancel();})
      .setOnCancelListener(d->{if(id==generation)cancel();}).show();
    progress.setCanceledOnTouchOutside(false);
    job=worker.submit(()->{
      try{
        Consumer<String> update=state->main.post(()->{if(id==generation&&progress!=null)progress.setMessage(state);});
        if(file==null)local.install(ui.getApplicationContext(),update);
        String text=file==null?"":local.transcribe(ui.getApplicationContext(),file,languages,download,update);
        main.post(()->{
          if(id!=generation)return;
          finishWhisper(file==null?5:2);
          done.accept(text);
        });
      }catch(Exception|LinkageError failure){
        main.post(()->{
          if(id!=generation)return;
          finishWhisper(3);
          ui.guide("Transcripció amb Whisper",failure instanceof WhisperNotes.Problem?
            failure.getMessage():"No s’ha pogut transcriure al mòbil. Prova el dictat d’Android o torna-ho a intentar.");
        });
      }
    });
  }
  private void finishWhisper(int result){
    offline=null;progress.dismiss();progress=null;job=null;
    DebugLog.record(Step.NOTE_WHISPER,result);
  }
  void recognize(byte[] audio,SpeechLanguages lang,Consumer<String> done){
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
  void transcribe(File file,SpeechLanguages lang,Consumer<String> done){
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
          if(text.length()==0)noteError(lang,null);else done.accept(text.toString().trim());
        }});
      }catch(Exception e){main.post(()->{if(generation==id){clearInput();noteError(lang,e.getCause());}});}
    });
  }
  private static final class MissingLanguage extends IOException {}
  private void noteError(SpeechLanguages lang,Throwable cause){
    DebugLog.record(Step.DECODE_FAILED);
    ui.guide("Transcripció amb Android",
      (cause instanceof MissingLanguage?"El reconeixedor d’Android no té disponible algun dels idiomes triats.":
        "Android no ha pogut transcriure la gravació.")+
      " Obre «Transcripció · "+lang.label()+"» i comprova els idiomes d’Android. "+
      "També pots triar «Transcriu amb Whisper». Es conserva l’àudio i el text anterior.");
  }
  private void listen(int id,CompletableFuture<String> part,byte[] pcm,SpeechLanguages lang){
    listen(id,part,pcm,lang,null);
  }
  private void listen(int id,CompletableFuture<String> part,byte[] pcm,SpeechLanguages lang,Live stream){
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
          completeRecognition(code==SpeechRecognizer.ERROR_NO_MATCH||code==SpeechRecognizer.ERROR_SPEECH_TIMEOUT?null:
            code==SpeechRecognizer.ERROR_LANGUAGE_NOT_SUPPORTED||code==SpeechRecognizer.ERROR_LANGUAGE_UNAVAILABLE?
              new MissingLanguage():new IOException());
        }
        public void onSegmentResults(Bundle results){
          ArrayList<String> r=results.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION);
          if(r!=null&&!r.isEmpty())words.append(r.get(0)).append(' ');
          if(stream!=null&&live==stream&&id==generation)stream.words(words.toString(),SystemClock.elapsedRealtime());
        }
        public void onEndOfSegmentedSession(){completeRecognition(null);}
        public void onResults(Bundle results){if(words.length()==0)onSegmentResults(results);completeRecognition(null);}
      });
      Intent intent=lang.intent();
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
  void readHere(String answer,String lang){cancel();output.onPhone(answer,lang);}
  void read(String answer,String lang){cancel();output.toWatch(answer,lang);}
}
