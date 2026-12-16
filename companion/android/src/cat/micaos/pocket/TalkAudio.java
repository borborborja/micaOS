package cat.micaos.pocket;

import android.media.*;
import android.os.SystemClock;
import java.io.IOException;
import java.io.InterruptedIOException;
import java.util.Arrays;

// Short, foreground questions only. PCM never touches disk or a second speech service.
final class TalkAudio {
  static final int RATE=16000,SECONDS=25;
  volatile boolean submit;
  private AudioTrack output;

  byte[] record()throws Exception{
    int mask=AudioFormat.CHANNEL_IN_MONO,fmt=AudioFormat.ENCODING_PCM_16BIT;
    int min=AudioRecord.getMinBufferSize(RATE,mask,fmt);
    if(min<1)throw new IOException();
    AudioRecord mic=new AudioRecord(MediaRecorder.AudioSource.VOICE_RECOGNITION,RATE,mask,fmt,Math.max(8192,min*2));
    byte[] data=new byte[RATE*2*SECONDS];
    try{
      if(mic.getState()!=AudioRecord.STATE_INITIALIZED)throw new IOException();
      mic.startRecording();
      long deadline=SystemClock.elapsedRealtime()+SECONDS*1000L;
      int used=0;
      while(!submit&&used<data.length&&SystemClock.elapsedRealtime()<deadline){
        if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
        int n=mic.read(data,used,Math.min(4096,data.length-used),AudioRecord.READ_NON_BLOCKING);
        if(n<0)throw new IOException();
        if(n==0)Thread.sleep(12);
        used+=n;
      }
      if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
      if(used<3200)throw new PocketRelay.Failure("Pregunta massa curta. Torna a parlar.");
      return Arrays.copyOf(data,used);
    }finally{
      Arrays.fill(data,(byte)0);
      if(mic.getRecordingState()==AudioRecord.RECORDSTATE_RECORDING)mic.stop();
      mic.release();
    }
  }

  void play(short[] sound,Runnable end){
    stop();
    if(sound.length==0)return;
    try{
      output=new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder()
        .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
        .setAudioFormat(new AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_16BIT)
          .setSampleRate(RATE).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
        .setTransferMode(AudioTrack.MODE_STATIC).setBufferSizeInBytes(sound.length*2).build();
      if(output.write(sound,0,sound.length)!=sound.length)throw new IllegalStateException();
      output.setPlaybackPositionUpdateListener(new AudioTrack.OnPlaybackPositionUpdateListener(){
        public void onPeriodicNotification(AudioTrack track){}
        public void onMarkerReached(AudioTrack track){if(track==output){stop();end.run();}}
      });
      if(output.setNotificationMarkerPosition(sound.length-1)!=AudioTrack.SUCCESS)throw new IllegalStateException();
      output.play();
    }catch(RuntimeException failure){stop();throw failure;}
  }
  void stop(){
    AudioTrack track=output;output=null;
    if(track!=null)track.release();
  }
}
