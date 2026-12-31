package cat.micaos.pocket;

import android.app.ActivityManager;
import android.content.Context;
import java.io.*;
import java.net.*;
import java.security.MessageDigest;
import java.util.concurrent.atomic.AtomicLong;
import java.util.function.BooleanSupplier;
import java.util.function.Consumer;
import javax.net.ssl.HttpsURLConnection;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Optional, offline transcription of recordings. Only the fixed model
 * download uses the network. The decoder sees bounded, local PCM chunks. */
final class WhisperNotes {
  static final String FOR_WATCH="whisperOnPhone";
  // Same pinned multilingual Small Q5 model as Mica Pont (dictation.py).
  static final String NAME="ggml-small-q5_1.bin";
  static final String SOURCE="https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/"+NAME;
  static final String SHA256="ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb";
  static final long BYTES=190085487L;
  private static final AtomicLong next=new AtomicLong();
  private final long ticket=next.incrementAndGet();
  private volatile boolean cancelled,loaded;
  private static native boolean load(long id,String model);
  private static native byte[] decode(long id,byte[] pcm,int first,int second,int threads);
  private static native void stop(long id);
  private static native void release(long id);

  static File model(Context c){return new File(c.getNoBackupFilesDir(),NAME);}
  static boolean installed(Context c){return model(c).length()==BYTES;}
  static final class Problem extends IOException {Problem(String message){super(message);}}
  void cancel(){
    cancelled=true;
    if(loaded)stop(ticket);
  }
  private void check()throws InterruptedException{
    if(cancelled||Thread.currentThread().isInterrupted())throw new InterruptedException();
  }
  private InputStream source()throws Exception{
    URL url=new URL(SOURCE);
    for(int hop=0;hop<5;hop++){
      check();
      String host=url.getHost();
      if(!"https".equals(url.getProtocol())||url.getUserInfo()!=null||
         (url.getPort()!=-1&&url.getPort()!=443)||
         !(host.equals("huggingface.co")||host.endsWith(".huggingface.co")||host.endsWith(".hf.co")))break;
      HttpsURLConnection http=(HttpsURLConnection)url.openConnection();
      http.setInstanceFollowRedirects(false);
      http.setConnectTimeout(15000);http.setReadTimeout(30000);
      http.setUseCaches(false);http.setRequestProperty("Accept-Encoding","identity");
      boolean opened=false;
      try{
        int status=http.getResponseCode();
        if(status==200){
          long n=http.getContentLengthLong();
          if(n>=0&&n!=BYTES)break;
          InputStream body=http.getInputStream();
          opened=true;
          return new FilterInputStream(body){
            public void close()throws IOException{try{super.close();}finally{http.disconnect();}}
          };
        }
        String location=http.getHeaderField("Location");
        if(status<300||status>=400||location==null)break;
        url=new URL(url,location);
      }finally{if(!opened)http.disconnect();}
    }
    throw new IOException();
  }
  // Verify downloads before publishing the file and also verify existing
  // weights before passing them to native code. No user-provided model URLs.
  void copyVerified(InputStream in,OutputStream out,Consumer<String> update)throws Exception{
    MessageDigest digest=MessageDigest.getInstance("SHA-256");
    byte[] buf=new byte[65536];
    long count=0,last=-1;
    for(int n;(n=in.read(buf))!=-1;){
      check();
      if((count+=n)>BYTES)throw new IOException();
      digest.update(buf,0,n);
      if(out!=null){
        out.write(buf,0,n);
        long percentage=count*100/BYTES;
        if(last!=percentage)update.accept("Descarregant el model · "+(last=percentage)+" %");
      }
    }
    if(count!=BYTES||!SHA256.equals(UsbFirmware.hex(digest.digest())))
      throw new Problem("El model està incomplet o malmès. Torna’l a descarregar.");
    check();
  }
  private void prepare(File file,boolean download,Consumer<String> update)throws Exception{
    if(!download){
      try(InputStream in=new FileInputStream(file)){copyVerified(in,null,update);}
      return;
    }
    File part=new File(file.getParentFile(),NAME+".part");
    synchronized(WhisperNotes.class){
      check();
      part.delete();
      if(file.getParentFile().getUsableSpace()<BYTES+16000000)
        throw new Problem("Calen 207 MB lliures al mòbil per descarregar el model.");
      try{
        try(InputStream in=source();FileOutputStream out=new FileOutputStream(part)){
          copyVerified(in,out,update);out.getFD().sync();
        }
        check();
        if(!part.renameTo(file))throw new IOException();
      }catch(IOException e){
        throw new Problem("No s’ha pogut descarregar i verificar el model. Revisa la connexió i l’espai del mòbil.");
      }finally{part.delete();}
    }
  }
  void install(Context app,Consumer<String> update)throws Exception{
    prepare(model(app),true,update);
  }
  private void open(Context app,boolean download,Consumer<String> update)throws Exception{
    File file=model(app);
    System.loadLibrary("mica_speech");
    if(!download&&!installed(app))throw new Problem("Falta el model. Obre Assistent i veu i revisa la transcripció.");
    prepare(file,download,update);
    check();
    ActivityManager.MemoryInfo info=new ActivityManager.MemoryInfo();
    app.getSystemService(ActivityManager.class).getMemoryInfo(info);
    if(info.lowMemory||info.availMem<info.threshold+512L*1024*1024)
      throw new Problem("Falta memòria lliure. Tanca altres apps o prova el dictat d’Android.");
    update.accept("Obrint Whisper al mòbil…");
    if(!load(ticket,file.getAbsolutePath()))throw new Problem("No s’ha pogut obrir Whisper. Torna-ho a provar.");
    loaded=true;
  }
  private String words(byte[] pcm,SpeechLanguages languages)throws Exception{
    check();
    byte[] words=decode(ticket,pcm,languages.first,languages.second,Runtime.getRuntime().availableProcessors());
    check();
    if(words==null)throw new Problem("Whisper no ha pogut transcriure l’àudio al mòbil.");
    return new String(words,UTF_8).trim();
  }
  // The watch has already provided PCM16. No access to the phone microphone
  // or its recordings. Never resubmit the audio if local recognition fails.
  String question(Context app,byte[] pcm,SpeechLanguages languages)throws Exception{
    if(pcm==null||pcm.length<8000||pcm.length>480000||pcm.length%2!=0)
      throw new Problem("Mantén premuda la Mica mentre parles i deixa-la anar quan acabis.");
    open(app,false,v->{});
    try{
      String text=words(pcm,languages);
      if(text.isEmpty())throw new Problem("Whisper no ha detectat veu. Revisa els idiomes a Pocket.");
      return text;
    }finally{loaded=false;release(ticket);}
  }
  PocketRelay.Reply ask(Link link,AgentProfiles target,byte[] pcm,SpeechLanguages languages,BooleanSupplier allowed)throws Exception{
    String text;
    try{text=question(link.app,pcm,languages);}
    finally{java.util.Arrays.fill(pcm,(byte)0);}
    check();
    // ClawNode checks this on the main thread immediately before chat.send.
    String reply=link.node.ask(text,target,()->!cancelled&&allowed.getAsBoolean()&&
      link.localNote()&&link.authorized(Main.VOICE_PEER)&&!link.watchLocked);
    return new PocketRelay.Reply(text,Readable.plain(reply),new short[0],false);
  }
  String transcribe(Context app,File audio,SpeechLanguages languages,boolean download,Consumer<String> update)throws Exception{
    open(app,download,update);
    try{
      check();
      StringBuilder text=new StringBuilder();
      int[] chunks={0};
      Audio.decode(audio,pcm->{
        check();
        int chunk=++chunks[0];
        update.accept("Transcrivint al mòbil · "+languages.label()+" · tram "+chunk);
        String part=words(pcm,languages);
        if(!part.isEmpty())text.append(part).append('\n');
        if(text.length()>400000)throw new Problem("La transcripció és massa llarga per a una nota.");
      },3*3600);
      check();
      if(text.length()==0)throw new Problem("No s’ha detectat veu. Comprova l’àudio i els idiomes de la nota.");
      return text.toString().trim();
    }finally{loaded=false;release(ticket);}
  }
}
