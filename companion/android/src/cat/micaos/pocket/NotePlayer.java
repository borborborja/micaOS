package cat.micaos.pocket;

import android.content.*;
import android.content.res.ColorStateList;
import android.media.*;
import android.os.SystemClock;
import android.view.Gravity;
import android.widget.*;
import java.io.*;
import java.util.Locale;
import static cat.micaos.pocket.DebugLog.Step;
import static cat.micaos.pocket.Main.*;

// Owns one visible note. All callbacks, including focus changes, run on the
// main thread. Opening a note never starts playback or changes system volume.
final class NotePlayer {
  private final Main ui;
  private final File file;
  private final AudioManager audio;
  private final AudioAttributes attributes=new AudioAttributes.Builder()
    .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build();
  private final TextView message,time;
  private final Button toggle,stop;
  private final SeekBar bar;
  private MediaPlayer current;
  private AudioFocusRequest focus;
  private boolean listening,prepared,running,dragging;
  private int duration,position,route=-1;
  private long started;
  private boolean progressed;
  private final BroadcastReceiver unplugged=new BroadcastReceiver(){
    @Override public void onReceive(Context c,Intent intent){pause();}
  };
  NotePlayer(Main ui,File file,LinearLayout pane) {
    this.ui=ui;this.file=file;
    audio=ui.getSystemService(AudioManager.class);
    ui.setVolumeControlStream(AudioManager.STREAM_MUSIC);
    message=ui.label(pane,"",15,MUTED);
    message.setAccessibilityLiveRegion(android.view.View.ACCESSIBILITY_LIVE_REGION_POLITE);
    bar=ui.put(pane,new SeekBar(ui),5);
    bar.setMinimumHeight(ui.dp(42));bar.setContentDescription("Posició de la gravació");
    bar.setProgressTintList(ColorStateList.valueOf(MINT));bar.setThumbTintList(ColorStateList.valueOf(MINT));
    time=ui.label(pane,"",14,INK);
    time.setGravity(Gravity.CENTER);
    LinearLayout buttons=ui.row(pane);
    toggle=ui.button(buttons,"Escolta",MINT,this::toggle);
    stop=ui.button(buttons,"Atura",INK,this::stop);
    bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
      public void onStartTrackingTouch(SeekBar s){dragging=true;}
      public void onProgressChanged(SeekBar s,int value,boolean user){
        if(!user)return;
        if(dragging)time.setText(stamp(value)+"   /   "+stamp(duration));
        else seek(value);
      }
      public void onStopTrackingTouch(SeekBar s){dragging=false;seek(s.getProgress());}
    });
    reset(muted()?"Volum multimèdia a zero. Puja’l amb els botons del mòbil.":"Escolta la nota al mòbil.",MUTED);
  }
  private boolean muted(){return audio!=null && (audio.isStreamMute(AudioManager.STREAM_MUSIC) ||
      audio.getStreamVolume(AudioManager.STREAM_MUSIC)==0);}
  private static String stamp(int ms){
    int seconds=ms/1000;
    return String.format(Locale.ROOT,"%02d:%02d",seconds/60,seconds%60);
  }
  private void updateTime(){
    if(dragging)return;
    bar.setProgress(position);
    time.setText(stamp(position)+"   /   "+(duration>0?stamp(duration):"--:--"));
  }
  private void info(String s,int color){
    if(!message.getText().toString().equals(s))message.setText(s);
    message.setTextColor(color);
  }
  private void reset(String text,int color) {
    ui.timer.removeCallbacks(poll);
    ui.timer.removeCallbacks(timeout);
    MediaPlayer p=current;current=null;
    if(p!=null)p.release();
    dropFocus();
    running=prepared=dragging=false;
    toggle.setText("Escolta");toggle.setEnabled(true);
    stop.setEnabled(false);bar.setEnabled(false);
    position=0;updateTime();info(text,color);
  }
  private void dropFocus(){
    if(focus!=null){audio.abandonAudioFocusRequest(focus);focus=null;}
    if(listening){ui.unregisterReceiver(unplugged);listening=false;}
  }
  private boolean focus(){
    if(focus!=null)return true;
    if(audio==null)return false;
    AudioFocusRequest request=new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
      .setAudioAttributes(attributes).setWillPauseWhenDucked(true)
      .setOnAudioFocusChangeListener(change->{if(change<0)pause();},ui.timer).build();
    if(audio.requestAudioFocus(request)!=AudioManager.AUDIOFOCUS_REQUEST_GRANTED)return false;
    focus=request;
    ui.registerReceiver(unplugged,new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY),Context.RECEIVER_NOT_EXPORTED);
    listening=true;
    return true;
  }
  private void fail(int code){
    DebugLog.record(Step.NOTE_ERROR,code);
    reset(code==1?"Falta l’àudio o és buit. Torna a importar la nota.":
      code==2?"Android no pot llegir aquest àudio. Comprova l’original o torna’l a importar.":
      code==3?"Sortida ocupada. Acaba la trucada o l’àudio i torna-ho a provar.":
      "L’àudio no avança. Comprova la sortida de so i torna-ho a provar.",RED);
  }
  private void toggle(){
    if(current==null)play(0);
    else if(running)pause();
    else if(prepared)start();
  }
  void stop(){
    if(current!=null)DebugLog.record(Step.NOTE_PLAYER,4);
    reset("Aturat",MUTED);
  }
  void close(){
    stop();
    ui.setVolumeControlStream(AudioManager.USE_DEFAULT_STREAM_TYPE);
  }
  void pause(){
    if(current==null)return;
    if(!prepared){stop();return;}
    if(!running)return;
    try{
      current.pause();
      position=current.getCurrentPosition();
      running=false;ui.timer.removeCallbacks(poll);dropFocus();
      DebugLog.record(Step.NOTE_PLAYER,2);
      toggle.setText("Reprèn");updateTime();info("En pausa",MUTED);
    }catch(RuntimeException e){fail(4);}
  }
  void play(int ms){
    if(current!=null && prepared){seek(ms);if(!running && prepared)start();return;}
    if(current!=null)stop();
    DebugLog.record(Step.NOTE_PLAYER,0);
    if(!file.isFile() || file.length()<=0){fail(1);return;}
    route=-1;progressed=false;
    info("Obrint l’àudio…",MUTED);toggle.setEnabled(false);stop.setEnabled(true);
    try(FileInputStream source=new FileInputStream(file)){
      MediaPlayer local=new MediaPlayer();current=local;
      local.setAudioAttributes(attributes);
      local.setOnErrorListener((p,what,extra)->{if(current==p)fail(2);return true;});
      local.setOnCompletionListener(p->{
        if(current!=p)return;
        DebugLog.record(Step.NOTE_PLAYER,5);
        reset("Reproducció acabada",MINT);
      });
      local.setOnPreparedListener(p->{
        if(current!=p)return;
        ui.timer.removeCallbacks(timeout);
        try{
          prepared=true;
          duration=Math.max(0,p.getDuration());
          bar.setMax(duration);bar.setEnabled(duration>0);
          toggle.setEnabled(true);
          if(ms>0)seek(ms);
          if(current==p)start();
        }catch(RuntimeException ex){fail(2);}
      });
      local.setDataSource(source.getFD());
      local.prepareAsync();
      ui.timer.postDelayed(timeout,10000);
    }catch(IOException|RuntimeException ex){fail(2);}
  }
  private void start(){
    try{
      if(!focus()){fail(3);return;}
      current.start();running=true;started=SystemClock.elapsedRealtime();
      DebugLog.record(Step.NOTE_PLAYER,1);
      toggle.setText("Pausa");ui.timer.post(poll);
    }catch(RuntimeException ex){fail(4);}
  }
  private void seek(int ms){
    if(!prepared || current==null)return;
    try{
      position=Math.min(Math.max(0,duration-1),Math.max(0,ms));
      current.seekTo(position,MediaPlayer.SEEK_CLOSEST);
      started=SystemClock.elapsedRealtime();
      updateTime();DebugLog.record(Step.NOTE_PLAYER,3);
    }catch(RuntimeException ex){fail(2);}
  }
  private final Runnable timeout=()->fail(4);
  private final Runnable poll=new Runnable(){
    public void run(){
      if(!running || current==null)return;
      try{
        int at=current.getCurrentPosition();
        if(at!=position){
          started=SystemClock.elapsedRealtime();
          if(!progressed && at>position){progressed=true;DebugLog.record(Step.NOTE_PLAYER,6);}
        }else if(SystemClock.elapsedRealtime()-started>6000){fail(4);return;}
        position=at;updateTime();
        AudioDeviceInfo d=current.getRoutedDevice();
        int output=muted()?1:d==null?0:d.getType()==AudioDeviceInfo.TYPE_BUILTIN_SPEAKER?2:3;
        if(output!=route){route=output;DebugLog.record(Step.NOTE_ROUTE,output);}
        info(output==1?"Volum multimèdia a zero. Puja’l amb els botons del mòbil.":
          output==2?"Reproduint · altaveu del mòbil":output==3?"Reproduint · sortida externa":"Reproduint…",output==1?PEACH:MINT);
        ui.timer.postDelayed(this,250);
      }catch(RuntimeException ex){fail(4);}
    }
  };
}
