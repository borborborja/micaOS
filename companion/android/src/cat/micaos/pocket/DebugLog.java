package cat.micaos.pocket;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.util.Base64;
import java.io.*;
import java.util.*;

// A bounded, opt-in technical journal. No String/Throwable/payload logging API.
// Keep the two sources separate so a reconnect loop cannot evict the other one.
final class DebugLog {
  enum Step {
    ENABLE,MARK,FOREGROUND,BACKGROUND,LINK_START,SCAN_FAILED,PAIR,BOND,MTU,SERVICES,SUBSCRIBE,
    CONNECTED,LOST,RETRY,DISCONNECT,LOCK,WRITE_ERROR,DIAG_FAILURE,DIAG_RESUME,WATCH_GAP,
    VOICE_START,VOICE_CONFIG,BLOCKED,FIRST_AUDIO,BAD_FRAME,VOICE_MS,VOICE_END,CANCEL,RECOGNIZE,
    ENGINE,READY,SOUND,ASR_ERROR,ASR_DONE,ASR_FALLBACK,DICTATE,TRANSCRIPT,DICTATE_ERROR,
    REALTIME,LOCAL,ASK,ANSWER,ASK_ERROR,TTS,REPLY,SPEECH_END,NODE,USB,STUDIO,TRANSFER,
    APP_SETTINGS,VOICE_FLAGS,FRAME_COUNT,PCM_PEAK,NO_ENGINE,ASR_TIMEOUT,PIPE_FAILED,
    DECODE_FAILED,BOOT,PAIR_FAILED,VOICE_MISSED,VOICE_UI,VOICE_DISABLED,HTTP_STATUS,
    USB_FAILURE,STUDIO_ERROR,RECORDING,CALENDAR,WATCH_STOP,NOTE_PLAYER,NOTE_ERROR,NOTE_ROUTE,
    TALK_CHECK,TALK_RESULT,CHANNEL,LAN_STATE,NODE_VOICE,NOTE_SENT,NOTE_RESULT,NOTE_ACCEPTED,SERVICE_VOICE,
    PHONE_POWER,LINK_RESTORE,NODE_RETRY,NOTE_WHISPER
  }
  static final class Row {
    final long time;
    final int id,value;
    final boolean watch;
    Row(long at,boolean w,int code,int v){time=at;watch=w;id=code;value=v;}
    boolean is(Step s){return !watch&&id==s.ordinal();}
  }
  static final int CAP=384, HEADER=20, STATE=40, PAGE=12;
  static final class State {
    final ArrayList<Row> rows=new ArrayList<>(phone);
    final byte[] config=status==null?null:status.clone();
    final long last=lastSync, remoteTime=uptime, since=started;
    final int droppedPhone=lostPhone,droppedWatch=lostWatch;
    final boolean collecting=enabled, watchOff=off, other=changed;
    State(){
      rows.addAll(wrist);
      rows.sort(Comparator.comparingLong(r->r.time));
    }
  }
  private static final ArrayDeque<Row> phone=new ArrayDeque<>(),wrist=new ArrayDeque<>();
  private static SharedPreferences prefs;
  private static Handler handler;
  private static boolean dirty,off,changed;
  static volatile boolean enabled;
  private static int lostPhone,lostWatch;
  private static long stream,cursor,lastSync,uptime,started,cutoff,erasedStream,erasedCursor;
  private static byte[] status;
  private static final Runnable save=DebugLog::flush;
  private static final SharedPreferences.OnSharedPreferenceChangeListener observe=(p,name)->{
    if(!enabled||name==null)return;
    switch(name){
      case "provider":record(Step.APP_SETTINGS,p.getInt(name,0));break;
      case "lang":record(Step.RECOGNIZE,4+p.getInt(name,0));break;
      case "nodeSpeech":case "relaySpeech":case "read":case "remember":
        record(Step.VOICE_FLAGS,options(p));break;
    }
  };
  static int options(SharedPreferences p){
    return (p.getBoolean("nodeSpeech",false)?1:0)|(p.getBoolean("relaySpeech",false)?2:0)|
      (p.getBoolean("read",true)?4:0)|(p.getBoolean("remember",false)?8:0);
  }

  static synchronized void init(Context c){
    if(prefs!=null)return;
    prefs=c.getApplicationContext().getSharedPreferences("diagnosis_v1",Context.MODE_PRIVATE);
    handler=new Handler(Looper.getMainLooper());
    c.getApplicationContext().getSharedPreferences("private",Context.MODE_PRIVATE)
      .registerOnSharedPreferenceChangeListener(observe);
    cutoff=prefs.getLong("cutoff",0);
    erasedStream=prefs.getLong("erasedStream",0);erasedCursor=prefs.getLong("erasedCursor",0);
    String encoded=prefs.getString("journal","");
    if(encoded.isEmpty())return;
    try{
      DataInputStream d=new DataInputStream(new ByteArrayInputStream(Base64.decode(encoded,Base64.NO_WRAP)));
      if(d.readInt()!=1)throw new IOException();
      boolean on=d.readBoolean();
      changed=d.readBoolean();off=d.readBoolean();started=d.readLong();lastSync=d.readLong();
      stream=d.readLong();cursor=d.readLong();uptime=d.readLong();
      if(lastSync!=0){status=new byte[STATE];d.readFully(status);}
      lostPhone=d.readInt();lostWatch=d.readInt();
      read(d,phone,false);read(d,wrist,true);
      if(d.available()!=0)throw new IOException();
      enabled=on&&!changed;
      record(Step.BOOT);
    }catch(IOException|IllegalArgumentException corrupt){wipe();}
  }
  private static void read(DataInputStream d,ArrayDeque<Row> q,boolean watch)throws IOException{
    int n=d.readUnsignedShort();
    if(n>CAP)throw new IOException();
    for(int i=0;i<n;++i){
      long at=d.readLong();int id=d.readUnsignedByte(),v=d.readInt();
      if(!watch&&id>=Step.values().length)throw new IOException();
      q.add(new Row(at,watch,id,v));
    }
  }
  private static void write(DataOutputStream d,ArrayDeque<Row> q)throws IOException{
    d.writeShort(q.size());
    for(Row row:q){d.writeLong(row.time);d.writeByte(row.id);d.writeInt(row.value);}
  }
  private static void schedule(){
    if(!dirty){dirty=true;handler.postDelayed(save,350);}
  }
  static synchronized void flush(){
    if(!dirty)return;
    handler.removeCallbacks(save);dirty=false;
    try{
      ByteArrayOutputStream data=new ByteArrayOutputStream();
      DataOutputStream d=new DataOutputStream(data);
      d.writeInt(1);d.writeBoolean(enabled);d.writeBoolean(changed);d.writeBoolean(off);
      d.writeLong(started);d.writeLong(lastSync);d.writeLong(stream);d.writeLong(cursor);d.writeLong(uptime);
      if(status!=null)d.write(status);
      d.writeInt(lostPhone);d.writeInt(lostWatch);
      write(d,phone);write(d,wrist);
      prefs.edit().putString("journal",Base64.encodeToString(data.toByteArray(),Base64.NO_WRAP)).apply();
    }catch(IOException impossible){throw new AssertionError(impossible);}
  }
  static synchronized void set(boolean on){
    if(on==enabled||changed)return;
    if(on){
      enabled=true;
      if(started==0)started=System.currentTimeMillis();
      record(Step.ENABLE,1);
    }else{
      record(Step.ENABLE,0);
      enabled=false;
    }
    flush();
  }
  static synchronized void replaced(){
    if(started!=0){set(false);changed=true;schedule();flush();}
  }
  static synchronized void wipe(){
    handler.removeCallbacks(save);
    enabled=changed=dirty=off=false;
    phone.clear();wrist.clear();status=null;
    if(stream!=0){erasedStream=stream;erasedCursor=cursor;}
    stream=cursor=lastSync=uptime=started=lostPhone=lostWatch=0;
    // Do not re-import rows still held by the watch after clearing Pocket.
    cutoff=System.currentTimeMillis();
    prefs.edit().clear().putLong("cutoff",cutoff).putLong("erasedStream",erasedStream)
      .putLong("erasedCursor",erasedCursor).apply();
  }
  static synchronized State state(){return new State();}
  static synchronized int phoneSize(){return phone.size();}
  static synchronized int wristSize(){return wrist.size();}
  static synchronized long last(){return lastSync;}
  static synchronized boolean other(){return changed;}
  static synchronized boolean watchOff(){return off;}
  static void record(Step step){record(step,0);}
  static synchronized void record(Step step,int measurement){
    if(!enabled)return;
    if(phone.size()==CAP){phone.remove();lostPhone++;}
    phone.add(new Row(System.currentTimeMillis(),false,step.ordinal(),measurement));
    schedule();
  }
  static int error(Throwable e){
    if(e instanceof java.net.UnknownHostException)return 1;
    if(e instanceof java.net.SocketTimeoutException || e instanceof java.util.concurrent.TimeoutException)return 2;
    if(e instanceof javax.net.ssl.SSLException)return 3;
    if(e instanceof SecurityException)return 4;
    if(e instanceof ClawNode.Failure)return 5;
    if(e instanceof PocketRelay.Failure)return 6;
    if(e instanceof IOException)return 7;
    if(e instanceof IllegalArgumentException)return 8;
    if(e instanceof InterruptedException || e instanceof java.util.concurrent.CancellationException)return 9;
    return 0;
  }
  static long u32(byte[] in,int at){
    return (in[at]&255L)|((in[at+1]&255L)<<8)|((in[at+2]&255L)<<16)|((in[at+3]&255L)<<24);
  }
  static void put(byte[] out,int at,long v){
    for(int i=0;i<4;i++)out[at+i]=(byte)(v>>>(8*i));
  }
  static synchronized byte[] request(int nonce){
    if(!enabled||nonce==0)return null;
    byte[] b=new byte[14];b[0]='%';b[1]=1;put(b,2,nonce);
    put(b,6,stream==0?erasedStream:stream);put(b,10,stream==0?erasedCursor:cursor);
    return b;
  }
  enum Result { INVALID,OFF,MORE,DONE }
  static synchronized Result receive(byte[] b,int nonce,long now){
    if(!enabled||nonce==0||b.length<HEADER||b[0]!='%'||b[1]!=1||(int)u32(b,2)!=nonce)return Result.INVALID;
    long id=u32(b,6),at=u32(b,10),start=u32(b,14);
    int flags=b[18]&255,n=b[19]&255;
    if(flags==0 && b.length==HEADER && n==0 && (id|at|start)==0){
      if(!off){off=true;record(Step.WATCH_STOP);}
      return Result.OFF;
    }
    if(id==0||(flags!=1&&flags!=3)||n>PAGE||(flags==3&&n!=PAGE)||
       b.length!=HEADER+STATE+n*9||start+n>0xffffffffL||b[HEADER]==0)return Result.INVALID;
    long expected=id==stream?cursor:id==erasedStream?erasedCursor:0;
    if(start<expected)return Result.INVALID;
    if(start>expected)record(Step.WATCH_GAP,(int)Math.min(start-expected,Integer.MAX_VALUE));
    if(off||id!=stream)record(Step.DIAG_RESUME);
    for(int i=0;i<n;i++){
      int p=HEADER+STATE+9*i;
      // Wrap-safe; Android supplies the wall clock, even without Wi-Fi time.
      long when=now-((at-u32(b,p))&0xffffffffL);
      if(when<=cutoff)continue;
      if(stream==id&&!wrist.isEmpty()&&wrist.peekLast().time<=now)
        when=Math.max(when,wrist.peekLast().time);
      if(wrist.size()==CAP){wrist.remove();lostWatch++;}
      wrist.add(new Row(when,true,b[p+4]&255,(int)u32(b,p+5)));
    }
    status=Arrays.copyOfRange(b,HEADER,HEADER+STATE);
    lastSync=now;uptime=at;stream=id;cursor=start+n;off=false;
    schedule();
    return flags==3?Result.MORE:Result.DONE;
  }
}
