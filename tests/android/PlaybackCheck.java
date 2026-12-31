package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.file.Files;
import java.util.concurrent.*;
import static cat.micaos.pocket.DiagnosticCheck.find;

final class PlaybackCheck {
  private final Instrumentation test;
  private Main m;
  PlaybackCheck(Instrumentation runner){test=runner;}
  private <T> T ui(Callable<T> code)throws Exception{
    FutureTask<T> call=new FutureTask<>(code);test.runOnMainSync(call);return call.get(10,TimeUnit.SECONDS);
  }
  private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
  private SeekBar bar(View v){
    if(v instanceof SeekBar&&"Posició de la gravació".contentEquals(v.getContentDescription()))return (SeekBar)v;
    if(v instanceof ViewGroup){
      ViewGroup g=(ViewGroup)v;
      for(int i=0;i<g.getChildCount();i++){SeekBar b=bar(g.getChildAt(i));if(b!=null)return b;}
    }
    return null;
  }
  private void waitFor(Callable<Boolean> ok,String reason)throws Exception{
    for(int i=0;i<100;i++){if(ui(ok))return;Thread.sleep(65);}
    throw new AssertionError(reason);
  }
  private View root(){return m.getWindow().getDecorView();}
  private void tap(String label)throws Exception{
    test.waitForIdleSync();
    ui(()->{
      for(View window:android.view.inspector.WindowInspector.getGlobalWindowViews()){
        TextView item=find(window,label);
        if(item==null||!item.isShown())continue;
        if(item.getParent() instanceof ListView){
          ListView list=(ListView)item.getParent();
          int index=list.getPositionForView(item);
          if(index>=0&&list.performItemClick(item,index,list.getItemIdAtPosition(index)))return null;
        }else if(item.performClick())return null;
      }
      throw new AssertionError("Missing language control "+label);
    });
  }
  private void languages()throws Exception{
    try{
      tap("Transcripció · Català  ›");
      tap("Cap · només Català  ▾");
      tap("Castellano");
      tap("Canvia l’ordre");
      tap("Desa");
      check(SpeechLanguages.read(m.prefs).wire().equals("21"),"Save two languages");
      tap("Transcripció · Castellano + Català  ›");
      tap("Català  ▾");
      tap("Cap · només Castellano");
      tap("Cancel·la");
      check(SpeechLanguages.read(m.prefs).wire().equals("21"),"Cancelled edit changed the pair");
      tap("Transcripció · Castellano + Català  ›");
      tap("Canvia l’ordre");
      tap("Castellano  ▾");
      tap("Cap · només Català");
      tap("Desa");
      check(SpeechLanguages.read(m.prefs).wire().equals("10"),"Only Catalan");
      tap("Transcriu amb Whisper");
      tap("Cancel·la");
      check(!WhisperNotes.installed(m),"No automatic model download");
    }finally{test.waitForIdleSync();}
  }
  void run()throws Exception{
    Context app=test.getTargetContext();
    m=(Main)test.startActivitySync(new Intent(app,Main.class).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    test.waitForIdleSync();
    File folder=Files.createTempDirectory(app.getCacheDir().toPath(),"play").toFile();
    java.util.ArrayList<File> created=new java.util.ArrayList<>();
    SpeechLanguages before=SpeechLanguages.read(m.prefs);
    try{
      File ogg=new File(folder,"note.ogg");
      try(InputStream asset=test.getContext().getAssets().open("test.ogg")){
        Files.copy(asset,ogg.toPath());
      }
      File wav;
      try(Take take=new Take(folder,101)){
        take.append(new byte[64000],64000);wav=take.finish();
      }
      ui(()->{((View)find(root(),"Notes").getParent()).performClick();return null;});
      new SpeechLanguages(0,-1).save(m.prefs);
      for(File file:new File[]{ogg,wav}){
        SeekBar b=ui(()->{
          created.add(m.importNote(file,file==ogg?"ogg":"wav","250\n"));
          SeekBar s=bar(root());
          check(s!=null&&!s.isEnabled()&&!find(root(),"Atura").isEnabled(),"No autoplay");
          find(root(),"Escolta").performClick();return s;
        });
        waitFor(()->b.getProgress()>0&&find(root(),"Pausa")!=null,"No playback progress "+file.getName());
        int paused=ui(()->{find(root(),"Pausa").performClick();return b.getProgress();});
        Thread.sleep(390);
        ui(()->{
          check(b.getProgress()==paused&&b.getMax()>=1900,"Pause and duration");
          b.setKeyProgressIncrement(200);
          b.onKeyDown(KeyEvent.KEYCODE_DPAD_RIGHT,new KeyEvent(KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_DPAD_RIGHT));
          check(b.getProgress()>paused,"Seek while paused");
          find(root(),"Reprèn").performClick();return null;
        });
        waitFor(()->find(root(),"Reproducció acabada")!=null,"Completion "+file.getName());
        ui(()->{find(root(),"Escolta").performClick();find(root(),"Atura").performClick();return null;});
        Thread.sleep(300);
        ui(()->{
          check(find(root(),"Aturat")!=null&&b.getProgress()==0&&!b.isEnabled(),"Cancelled while preparing");
          find(root(),"‹  Totes les notes").performClick();return null;
        });
      }
      File empty=new File(folder,"empty.wav");
      check(empty.createNewFile(),"Empty fixture");
      ui(()->{
        created.add(m.importNote(empty,"wav",""));
        find(root(),"Escolta").performClick();
        check(find(root(),"Falta l’àudio o és buit. Torna a importar la nota.")!=null,"Empty file handling");
        return null;
      });
      languages();
    }finally{
      before.save(m.prefs);
      ui(()->{m.finish();return null;});test.waitForIdleSync();
      for(File file:created){new File(file+".marks").delete();file.delete();}
      for(File file:folder.listFiles())file.delete();
      folder.delete();
    }
  }
}
