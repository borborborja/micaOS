package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.Context;
import android.content.res.AssetManager;
import java.io.*;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Locale;
import static cat.micaos.pocket.CalendarCheck.require;

/** Optional real ASR check in a disposable emulator. No Internet or microphone. */
final class WhisperCheck {
  static String run(Instrumentation test)throws Exception{
    Context app=test.getTargetContext();
    AssetManager assets=test.getContext().getAssets();
    WhisperNotes local=new WhisperNotes();
    byte[] shortFile=new byte[512];
    try{
      local.copyVerified(new ByteArrayInputStream(shortFile),null,v->{});
      throw new AssertionError("Truncated model accepted");
    }catch(WhisperNotes.Problem expected){}
    WhisperNotes cancelled=new WhisperNotes();
    cancelled.cancel();
    try{
      cancelled.copyVerified(new ByteArrayInputStream(shortFile),null,v->{});
      throw new AssertionError("Cancelled verification");
    }catch(InterruptedException expected){}
    File model=WhisperNotes.model(app);
    if(!model.exists()){
      try{
        local.question(app,new byte[8000],new SpeechLanguages(0,1));
        throw new AssertionError("Missing model accepted");
      }catch(WhisperNotes.Problem expected){
        require(expected.getMessage().contains("Falta el model"),"No silent server fallback");
      }
    }
    if(!Arrays.asList(assets.list("")).contains(WhisperNotes.NAME))return "MICA MODEL GUARDS PASS";
    require(model.createNewFile(),"Only run the model test on a fresh emulator");
    try{
      try(InputStream in=assets.open(WhisperNotes.NAME);OutputStream out=new FileOutputStream(model)){
        local.copyVerified(in,out,v->{});
      }
      require(WhisperNotes.installed(app),"The verified model is available");
      ByteArrayOutputStream mixed=new ByteArrayOutputStream();
      for(int pass=0;pass<3;pass++){
        boolean es=pass==2;
        SpeechLanguages pair=new SpeechLanguages(0,pass==0?-1:1);
        File audio=File.createTempFile("speech",".wav",app.getCacheDir());
        try{
          try(InputStream input=assets.open(es?"speech-es.wav":"speech-ca.wav")){
            Files.copy(input,audio.toPath(),java.nio.file.StandardCopyOption.REPLACE_EXISTING);
          }
          if(pass==1)Audio.decode(audio,mixed::write,12);
          if(pass==2){
            mixed.write(new byte[13*32000+16000-mixed.size()]);
            Audio.decode(audio,mixed::write,12);
          }
          String words=local.transcribe(app,audio,pair,false,v->{}).toLowerCase(Locale.ROOT);
          require(es?words.contains("buenos días")&&words.contains("biblioteca"):
            words.contains("bon dia")&&words.contains("català"),"Wrong transcript for "+pair.codes()+" / "+pass+" (synthetic) "+words);
        }finally{audio.delete();}
      }
      File dialog;
      try(Take take=new Take(app.getCacheDir(),System.currentTimeMillis())){
        take.append(mixed.toByteArray(),mixed.size());
        dialog=take.finish();
      }
      try{
        String words=local.transcribe(app,dialog,new SpeechLanguages(0,1),false,v->{}).toLowerCase(Locale.ROOT);
        require(words.contains("bon dia")&&words.indexOf("buenos días")>words.indexOf("bon dia"),
          "Switch after a pause in one synthetic recording · "+words);
      }finally{dialog.delete();}
      return "MICA WHISPER PASS · ca, ca+es, català and castellano in one recording offline";
    }finally{model.delete();}
  }
}
