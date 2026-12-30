package cat.micaos.pocket;

import android.Manifest;
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.media.*;
import android.os.*;
import java.io.*;
import java.util.concurrent.atomic.AtomicBoolean;

// Started by the visible activity only. A stale notification action must not
// restart the microphone, even after a crash or a low-memory process kill.
public final class Capture extends Service {
  private static final String CHANNEL="mica-audio";
  private static final int NOTICE=23;
  static volatile boolean active;
  static volatile int marks;
  static volatile long duration;
  static volatile String receipt;
  private static volatile Capture owner;
  private final AtomicBoolean bookmark=new AtomicBoolean();
  private volatile boolean stopping;
  private Thread worker;
  private final Handler main=new Handler(Looper.getMainLooper());
  static void mark(){Capture c=owner;if(c!=null)c.bookmark.set(true);}
  static void finish(){Capture c=owner;if(c!=null)c.stopping=true;}

  private Notification indicator(){
    int flags=PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT;
    Intent open=new Intent(this,Main.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP|Intent.FLAG_ACTIVITY_CLEAR_TOP);
    Notification.Builder n=new Notification.Builder(this,CHANNEL)
      .setSmallIcon(android.R.drawable.ic_btn_speak_now).setContentTitle("Mica · Gravació en curs")
      .setUsesChronometer(true).setOngoing(true).setCategory(Notification.CATEGORY_SERVICE)
      .setVisibility(Notification.VISIBILITY_PRIVATE)
      .setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE)
      .setContentIntent(PendingIntent.getActivity(this,0,open,flags));
    for(String action:new String[]{"Marca","Desa i atura"}){
      Intent i=new Intent(this,Capture.class).setAction(action);
      n.addAction(new Notification.Action.Builder(null,action,PendingIntent.getService(this,0,i,flags)).build());
    }
    return n.build();
  }
  @Override public IBinder onBind(Intent intent){return null;}
  @Override public int onStartCommand(Intent intent,int flags,int startId){
    String action=intent==null?null:intent.getAction();
    if(worker!=null){
      if("Marca".equals(action))mark();
      if("Desa i atura".equals(action))finish();
      return START_NOT_STICKY;
    }
    if(!"Record".equals(action) || active || checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){
      stopSelf();return START_NOT_STICKY;
    }
    try{
      NotificationManager manager=getSystemService(NotificationManager.class);
      manager.createNotificationChannel(new NotificationChannel(CHANNEL,"Notes de veu",NotificationManager.IMPORTANCE_LOW));
      startForeground(NOTICE,indicator(),ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE);
      duration=0;marks=0;receipt=null;stopping=false;owner=this;active=true;
      DebugLog.record(DebugLog.Step.RECORDING,1);
      worker=new Thread(this::capture,"Mica-Pocket-PCM");
      worker.start();
    }catch(Exception e){done("No s’ha pogut obrir el micròfon.");}
    return START_NOT_STICKY;
  }
  private void capture(){
    String report="No hi ha prou àudio per crear una nota.";
    AudioRecord mic=null;
    Take clip=null;
    try{
      File dir=new File(getFilesDir(),"notes");dir.mkdirs();
      if(dir.getUsableSpace()<8*1024*1024)throw new IOException();
      int minimum=AudioRecord.getMinBufferSize(16000,AudioFormat.CHANNEL_IN_MONO,AudioFormat.ENCODING_PCM_16BIT);
      if(minimum<=0)throw new IOException();
      mic=new AudioRecord.Builder().setAudioSource(MediaRecorder.AudioSource.MIC)
        .setAudioFormat(new AudioFormat.Builder().setSampleRate(16000).setChannelMask(AudioFormat.CHANNEL_IN_MONO)
          .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()).setBufferSizeInBytes(Math.max(32000,minimum*2)).build();
      mic.startRecording();
      if(mic.getRecordingState()!=AudioRecord.RECORDSTATE_RECORDING)throw new IOException();
      clip=new Take(dir,System.currentTimeMillis());
      byte[] samples=new byte[3200];
      long check=0;
      while(!stopping && duration<7200000){
        int n=mic.read(samples,0,(int)Math.min(samples.length,Take.LIMIT-duration*32),AudioRecord.READ_BLOCKING);
        if(n<=0)throw new IOException();
        clip.append(samples,n);
        duration=clip.millis();
        if(bookmark.getAndSet(false))marks=clip.mark();
        if(duration>=check){if(dir.getUsableSpace()<4*1024*1024)throw new IOException();check=duration+5000;}
      }
      if(clip.finish()!=null)report="Nota desada al mòbil.";
      clip=null;
    }catch(Exception e){
      report="Gravació interrompuda. Revisa l’espai i el micròfon.";
      if(clip!=null)try{
        if(clip.finish()!=null)report="Gravació interrompuda. S’ha desat l’àudio disponible.";
      }catch(IOException ignored){}
    }finally{
      if(mic!=null){try{mic.stop();}catch(Exception ignored){}mic.release();}
      if(clip!=null)try{clip.close();}catch(Exception ignored){}
      String result=report;
      main.post(()->done(result));
    }
  }
  private void done(String message){
    receipt=message;owner=null;active=false;
    Link link=WristService.foreground();
    if(link!=null)link.recorderChanged();
    DebugLog.record(DebugLog.Step.RECORDING,0);
    stopForeground(STOP_FOREGROUND_REMOVE);
    stopSelf();
  }
  @Override public void onDestroy(){stopping=true;super.onDestroy();}
}
