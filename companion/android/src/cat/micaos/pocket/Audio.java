package cat.micaos.pocket;

import android.media.*;
import java.util.concurrent.TimeUnit;
import java.io.*;
import java.nio.*;

final class Audio {
  interface Sink { void accept(byte[] samples)throws Exception; }
  // Constant memory even when transcribing a long recording. PCM16LE, 16 kHz, mono.
  static void decode(File file,Sink sink,int limitSeconds)throws Exception{
    if(file.getName().endsWith(".wav")){
      try(RandomAccessFile r=new RandomAccessFile(file,"r")){
        if(r.readInt()!=0x52494646)throw new IOException();
        r.seek(8);
        if(r.readInt()!=0x57415645)throw new IOException();
        int channels=0,rate=0;
        while(r.getFilePointer()+8<=r.length()){
          int kind=r.readInt();
          long size=(Integer.reverseBytes(r.readInt())&0xffffffffL);
          long next=r.getFilePointer()+size+(size&1);
          if(kind==0x666d7420 && size>=16){
            if(Short.reverseBytes(r.readShort())!=1)throw new IOException();
            channels=Short.reverseBytes(r.readShort());
            rate=Integer.reverseBytes(r.readInt());
            r.skipBytes(6);
            if(Short.reverseBytes(r.readShort())!=16)throw new IOException();
          }else if(kind==0x64617461){
            Pcm pcm=new Pcm(sink,limitSeconds);
            byte[] buf=new byte[8192];
            while(size>0&&!pcm.full()){
              int n=r.read(buf,0,(int)Math.min(size,buf.length));
              if(n<=0)break;
              pcm.add(ByteBuffer.wrap(buf,0,n),rate,channels);
              size-=n;
            }
            pcm.flush();
            return;
          }
          r.seek(next);
        }
        throw new IOException();
      }
    }
    MediaExtractor extractor=new MediaExtractor();
    MediaCodec codec=null;
    try{
      extractor.setDataSource(file.getAbsolutePath());
      MediaFormat format=extractor.getTrackFormat(0);
      String mime=format.getString(MediaFormat.KEY_MIME);
      if(!"audio/opus".equals(mime))throw new IOException();
      extractor.selectTrack(0);
      codec=MediaCodec.createDecoderByType(mime);
      codec.configure(format,null,null,0);
      codec.start();
      MediaCodec.BufferInfo info=new MediaCodec.BufferInfo();
      Pcm pcm=new Pcm(sink,limitSeconds);
      boolean eos=false;
      int loops=0;
      while(!pcm.full()){
        if(loops++>600||Thread.currentThread().isInterrupted())throw new IOException();
        if(!eos){
          int idx=codec.dequeueInputBuffer(5000);
          if(idx>=0){
            ByteBuffer in=codec.getInputBuffer(idx);
            int size=extractor.readSampleData(in,0);
            eos=size<0;
            codec.queueInputBuffer(idx,0,Math.max(size,0),eos?0:extractor.getSampleTime(),eos?MediaCodec.BUFFER_FLAG_END_OF_STREAM:0);
            if(!eos)extractor.advance();
          }
        }
        int index=codec.dequeueOutputBuffer(info,5000);
        if(index==MediaCodec.INFO_OUTPUT_FORMAT_CHANGED)format=codec.getOutputFormat();
        if(index>=0){
          loops=0;
          if(info.size>0){
            ByteBuffer out=codec.getOutputBuffer(index);
            out.position(info.offset).limit(info.offset+info.size);
            pcm.add(out,format.getInteger(MediaFormat.KEY_SAMPLE_RATE),format.getInteger(MediaFormat.KEY_CHANNEL_COUNT));
          }
          codec.releaseOutputBuffer(index,false);
          if((info.flags&MediaCodec.BUFFER_FLAG_END_OF_STREAM)!=0)break;
        }
      }
      pcm.flush();
    }finally{
      if(codec!=null)codec.release();
      extractor.release();
    }
  }
  static final class Pcm {
    private final ByteArrayOutputStream data=new ByteArrayOutputStream();
    private final Sink sink;
    private int phase,total,remaining,sourceRate,delay,head;
    private float[][] coefficients;
    private int[] history;
    Pcm(Sink sink,int max){this.sink=sink;remaining=max*16000;}
    boolean full(){return remaining<=0;}
    // Low-pass before decimating Opus or imported WAV. Keep the fractional
    // position and delay line across codec buffers and recognition chunks.
    private void configure(int rate){
      sourceRate=rate;
      if(rate==16000)return;
      double scale=Math.max(1.0,rate/16000.0),cutoff=0.94/scale;
      delay=(int)Math.ceil(16*scale);
      int taps=2*delay+1;
      history=new int[2*taps];
      coefficients=new float[129][taps];
      for(int p=0;p<=128;p++){
        double sum=0;
        for(int i=0;i<taps;i++){
          double x=i-delay-p/128.0,w=Math.PI*x/delay;
          // Blackman-windowed sinc, normalized for unity DC gain.
          double window=Math.abs(x)>=delay?0:0.42+0.5*Math.cos(w)+0.08*Math.cos(2*w);
          double v=x==0?cutoff:Math.sin(Math.PI*x*cutoff)/(Math.PI*x);
          sum+=(coefficients[p][i]=(float)(v*window));
        }
        for(int i=0;i<taps;i++)coefficients[p][i]/=sum;
      }
    }
    private void sample(int value)throws Exception{
      if(sourceRate==16000){write(value);return;}
      int taps=history.length/2;
      if(--head<0)head=taps-1;
      history[head]=history[head+taps]=value;
      if(delay>0){delay--;return;}
      phase+=16000;
      while(phase>=sourceRate&&!full()){
        phase-=sourceRate;
        float[] weights=coefficients[(phase*128+8000)/16000];
        float sum=0;
        for(int i=0;i<taps;i++)sum+=weights[i]*history[head+i];
        write(Math.max(-32768,Math.min(32767,Math.round(sum))));
      }
    }
    private void write(int value)throws Exception{
      if(data.size()>=32000*14)emit(false);
      data.write(value&255);data.write((value>>8)&255);
      total++;remaining--;
    }
    void add(ByteBuffer samples,int rate,int channels)throws Exception{
      if(rate<8000||rate>192000||channels<1||channels>2||samples.remaining()%(channels*2)!=0)throw new IOException();
      if(sourceRate==0)configure(rate);
      if(sourceRate!=rate)throw new IOException();
      samples.order(ByteOrder.LITTLE_ENDIAN);
      while(!full()&&samples.hasRemaining()){
        int value=samples.getShort();
        if(channels==2)value=(value+samples.getShort())/2;
        sample(value);
      }
    }
    void flush()throws Exception{
      if(history!=null)for(int i=history.length/4;i>0&&!full();i--)sample(0);
      if(total==0)throw new IOException();
      emit(true);
    }
    // Avoid cutting through a word at the 14 s limit. Prefer the middle
    // of a quiet 120 ms window in the final 3 s. Keep the entire suffix,
    // including the pause, for the next language decision.
    private void emit(boolean last)throws Exception{
      if(data.size()==0)return;
      byte[] samples=data.toByteArray();
      int end=samples.length;
      if(!last){
        final int window=3840;
        for(int p=samples.length-window;p>=11*32000;p-=window/2){
          int level=0;
          for(int i=p;i<p+window;i+=2)
            level+=Math.abs((samples[i]&255)|(samples[i+1]<<8));
          if(level<180*(window/2)){end=p+window/2;break;}
        }
      }
      data.reset();
      if(end<samples.length)data.write(samples,end,samples.length-end);
      sink.accept(end==samples.length?samples:java.util.Arrays.copyOf(samples,end));
    }
  }
}
