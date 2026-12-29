package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.view.*;
import android.widget.*;
import java.util.*;
import java.io.*;
import java.util.concurrent.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.CalendarCheck.require;
import static cat.micaos.pocket.DebugLog.*;

final class DiagnosticCheck {
  private final Instrumentation test;
  DiagnosticCheck(Instrumentation runner){test=runner;}
  private <T> T ui(Callable<T> code)throws Exception{
    FutureTask<T> call=new FutureTask<>(code);test.runOnMainSync(call);return call.get(10,TimeUnit.SECONDS);
  }
  static TextView find(View v,String label){
    if(v instanceof TextView && label.contentEquals(((TextView)v).getText()))return (TextView)v;
    if(v instanceof ViewGroup){
      ViewGroup g=(ViewGroup)v;
      for(int i=0;i<g.getChildCount();i++){TextView result=find(g.getChildAt(i),label);if(result!=null)return result;}
    }
    return null;
  }
  private static byte[] page(int nonce,int id,int start,int records,boolean more){
    byte[] b=new byte[60+9*records];b[0]='%';b[1]=1;
    put(b,2,nonce);put(b,6,id);put(b,10,19);put(b,14,start);
    b[18]=(byte)(more?3:1);b[19]=(byte)records;b[20]=7;b[21]=2;b[22]=4;b[27]=3;b[30]=70;
    int[] codes={51,21,22,25,24,27,28,29,30,31,32,33};
    int[] values={0,0,1,1,1300,31200,1203,1909,1100,65,1,1};
    for(int n=0;n<records;n++){
      int at=60+9*n;
      put(b,at,-30+2*n);b[at+4]=(byte)codes[n%12];put(b,at+5,values[n%12]);
    }
    return b;
  }
  // A wiped session remembers the last stream so repeated test runs need a fresh boot id.
  private static final int boot=1+new java.util.Random().nextInt(Integer.MAX_VALUE-2);
  private static void pages(){
    long now=System.currentTimeMillis()+1000;
    int nonce=0xfebad811;
    byte[] a=page(nonce,boot,7,12,true);
    require(request(0)==null,"No zero nonce");
    require(receive(a,nonce+1,now)==Result.INVALID,"Wrong nonce");
    for(int n=0;n<a.length;n++)require(receive(Arrays.copyOf(a,n),nonce,now)==Result.INVALID,"Truncation");
    require(receive(page(nonce,boot,0,13,false),nonce,now)==Result.INVALID,"Oversize");
    require(receive(page(nonce,boot,0,4,true),nonce,now)==Result.INVALID,"Short continuation");
    require(receive(page(nonce,boot,-1,1,false),nonce,now)==Result.INVALID,"Cursor overflow");
    require(wristSize()==0,"No changes after invalid messages");
    require(receive(a,nonce,now)==Result.MORE,"First page");
    require(receive(a,nonce,now)==Result.INVALID,"Old page");
    require(wristSize()==12&&u32(request(1),10)==19&&u32(request(1),6)==boot,"Resume after overwrite");
    require(state().rows.stream().anyMatch(r->r.watch&&r.time==now-49),"32-bit time wrap");
    require(state().rows.stream().anyMatch(r->r.is(Step.WATCH_GAP)&&r.value==7),"Missing page count");
    require(receive(page(nonce,boot,19,0,false),nonce,now)==Result.DONE,"End page");
    byte[] stop=Arrays.copyOf(request(3),20);
    Arrays.fill(stop,6,20,(byte)0);
    require(receive(stop,3,now)==Result.OFF&&watchOff()&&wristSize()==12,"Preserve last local copy");
    require(receive(page(nonce,boot+1,0,1,false),nonce,now)==Result.DONE,"Fresh boot");
    require(!watchOff()&&u32(request(1),10)==1,"New cursor");
  }
  private static byte[] read(Context c,Uri uri)throws Exception{
    try(InputStream in=c.getContentResolver().openInputStream(uri)){
      ByteArrayOutputStream out=new ByteArrayOutputStream();byte[] b=new byte[2048];
      for(int n;(n=in.read(b))>0;)out.write(b,0,n);
      return out.toByteArray();
    }
  }
  private static void denied(Context c,Uri uri,String mode)throws Exception{
    try(android.os.ParcelFileDescriptor ignored=c.getContentResolver().openFileDescriptor(uri,mode)){
      throw new AssertionError("Unexpected provider access");
    }catch(FileNotFoundException|SecurityException expected){}
  }
  void run()throws Exception{
    Context app=test.getTargetContext();
    Main m=(Main)test.startActivitySync(new Intent(app,Main.class).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    test.waitForIdleSync();
    SharedPreferences p=m.prefs;
    String[] keys={"key","url","model","relay","memory",ClawNode.URL,ClawNode.ID,Main.VOICE_PEER,"paired"};
    Map<String,String> old=new HashMap<>();
    for(String k:keys)old.put(k,p.getString(k,null));
    int provider=p.getInt("provider",0);
    try{
      // Reproduce a new Pocket profile with no provider and no consent.
      // Opening the setup screen or selecting the node must not grant either.
      ui(()->{
        p.edit().putInt("provider",0).remove(Main.VOICE_PEER).apply();
        m.openVoiceSetup();
        View root=m.getWindow().getDecorView();
        require(find(root,"1  ·  Assistent")!=null&&find(root,"2  ·  Dictat")!=null&&
          find(root,"3  ·  Permís del rellotge")!=null,"Missing voice checklist");
        require(find(root,"Activa la veu en aquesta Mica")==null,"Do not authorize an absent watch");
        find(root,"Configura OpenClaw com a node").performClick();
        return null;
      });
      test.waitForIdleSync();
      ui(()->{
        View root=m.getWindow().getDecorView();
        require(find(root,"Escaneja el QR").isShown()&&find(root,"Enganxa el codi").isShown()&&
          !find(root,"Vincula el pont").isShown(),"The shortcut must open node enrollment");
        require(p.getInt("provider",-1)==0&&!p.contains(Main.VOICE_PEER),"Setup must not enroll or grant access");
        m.openWatch();
        return null;
      });
      ui(()->{
        wipe();require(!enabled&&request(1)==null,"Opt in required");
        DebugLog.record(Step.MARK);require(phoneSize()==0,"Disabled logging");
        m.openDiagnostics(true);
        View root=m.getWindow().getDecorView();
        TextView toggle=find(root,"Recull registres");
        require(toggle instanceof Switch&&!((Switch)toggle).isChecked(),"Toggle initially off");
        toggle.performClick();require(enabled,"Enable");
        find(root,"Marca l’error").performClick();
        SharedPreferences.Editor e=p.edit();
        for(String k:keys)e.putString(k,"sensitive-do-not-export");
        e.putInt("provider",7).apply();
        pages();
        m.startListening("ca",false);
        return null;
      });
      String text=ui(()->DiagnosticReport.make(m));
      require(!text.contains("sensitive-do-not-export")&&text.contains("MARCA DE L’ERROR")&&
        text.contains("Pic mono · 1100")&&text.contains("USB beta 7")&&text.contains("Mica Pocket")&&
        text.contains("no autoritzada")&&text.contains("OpenClaw"),"Safe combined report");
      for(int i=1;i<=53;i++)require(!WatchDiagnostics.describe(i,1).contains("Esdeveniment desconegut"),"Watch decoder");
      for(Step step:Step.values())require(!DiagnosticReport.describe(new Row(0,false,step.ordinal(),1)).startsWith("Esdeveniment #"),"App decoder "+step);
      Uri uri=DiagnosticFile.freeze(app,text);
      byte[] expected=text.getBytes(UTF_8);
      DebugLog.record(Step.MARK);
      require(Arrays.equals(expected,read(app,uri)),"Shared report must match preview");
      try(Cursor c=app.getContentResolver().query(uri,null,null,null,null)){
        require(c.moveToFirst()&&c.getLong(c.getColumnIndexOrThrow(OpenableColumns.SIZE))==expected.length&&
          c.getString(c.getColumnIndexOrThrow(OpenableColumns.DISPLAY_NAME)).endsWith(".txt"),"Report file metadata");
      }
      denied(app,uri,"w");denied(app,uri.buildUpon().appendPath(uri.getLastPathSegment()).build(),"r");
      denied(app,uri.buildUpon().appendQueryParameter("a","b").build(),"r");
      for(int i=0;i<CAP+8;i++)DebugLog.record(Step.RETRY,i);
      require(phoneSize()==CAP&&wristSize()==13&&state().droppedPhone>0,"Separate caps");
      ui(()->{m.link.diagnostics.stop();set(false);return null;});
      require(request(2)==null&&receive(page(3,boot+1,1,1,false),3,System.currentTimeMillis())==Result.INVALID,"Stop rejects stale data");
      replaced();set(true);require(!enabled,"No mixing watches");
      wipe();DiagnosticFile.clean(app,true);denied(app,uri,"r");
      set(true);require(receive(page(1,boot+1,0,1,false),1,System.currentTimeMillis()+1000)==Result.INVALID,"Cannot replay erased data");
      set(true);receive(page(1,boot,0,1,false),1,System.currentTimeMillis()-10000);
      require(wristSize()==0,"Erased history must not be reimported");
    }finally{
      ui(()->{
        m.link.diagnostics.stop();wipe();DiagnosticFile.clean(app,true);
        SharedPreferences.Editor e=p.edit().putInt("provider",provider);
        for(String k:keys)e.putString(k,old.get(k));
        e.apply();m.finish();return null;
      });
      test.waitForIdleSync();
    }
  }
}
