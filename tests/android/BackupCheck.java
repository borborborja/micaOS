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
import java.nio.file.Files;
import java.util.concurrent.*;
import java.util.zip.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.CalendarCheck.require;

/** All fixtures live in the private storage of a disposable emulator. */
final class BackupCheck {
  private final Instrumentation test;
  private final Context target;
  private final List<BackupArchive> temp=new ArrayList<>();
  private static final BackupWire.Progress progress=(s,n)->{};
  BackupCheck(Instrumentation test){this.test=test;target=test.getTargetContext();}
  private BackupArchive archive()throws Exception{
    BackupArchive a=new BackupArchive(BackupFile.work(target));temp.add(a);return a;
  }
  private static final class Fixture extends ContextWrapper {
    final File base;
    Fixture(Context c,File base){super(c);this.base=base;}
    @Override public Context getApplicationContext(){return this;}
    @Override public File getFilesDir(){return base;}
    @Override public File getNoBackupFilesDir(){return base;}
    @Override public SharedPreferences getSharedPreferences(String k,int mode){
      return super.getSharedPreferences("portable-test-"+k,mode);
    }
  }
  private static char[] password(){return "prova.portable.Δ".toCharArray();}
  interface Task {void run()throws Exception;}
  static void rejects(Task action)throws Exception{
    try{action.run();throw new AssertionError("Rejected backup was accepted");}catch(IOException|JSONException|IllegalArgumentException expected){}
  }
  private static void remove(File root){
    File[] children=root.listFiles();
    if(children!=null)for(File f:children)remove(f);
    root.delete();
  }
  private void fromWeb()throws Exception{
    android.content.res.AssetManager assets=test.getContext().getAssets();
    if(!Arrays.asList(assets.list("")).contains("from-web.zip"))return;
    for(String suffix:new String[]{"json","zip"}){
      BackupArchive data=archive();File input=data.temp();
      try(InputStream in=assets.open("from-web."+suffix);OutputStream out=new FileOutputStream(input)){
        BackupArchive.pipe(in,out,1<<20);
      }
      data.open(input,null,progress);
      BackupPlan plan=new BackupPlan(data);
      require(plan.choices.size()>4&&data.pocket.length()==0&&!data.encrypted&&
        data.watch.has("brightness")&&!data.watch.has("lockMinutes")&&!data.watch.has("wifi0"),"Web profile");
      if(suffix.equals("zip")){
        require(data.full&&data.files.size()==2&&data.files.get("mica/R001.pcm").size==6412&&
          data.files.get("mica/slot-09.mw").size==26&&data.watch.getString("city").equals("Puigcerdà"),"Web ZIP");
      }else require(!data.full&&data.files.isEmpty(),"Web JSON");
    }
    for(String name:new String[]{"Xispa","Sol"}){
      BackupArchive data=archive();File input=data.temp();
      try(InputStream in=assets.open("from-"+name+".zip");OutputStream out=new FileOutputStream(input)){
        BackupArchive.pipe(in,out,1<<20);
      }
      data.open(input,null,progress);
      boolean found=false;
      for(BackupPlan.Choice item:new BackupPlan(data).choices)
        if(item.mica&&item.title.equals("Mascota · "+name))found=true;
      require(found,"Web ZIP pet "+name);
    }
    android.os.Bundle result=new android.os.Bundle();
    result.putString("stream","Mica Web JSON, ZIP, MPX1 and MPX2 verified by Pocket\n");test.sendStatus(0,result);
  }
  private void roundtrip()throws Exception{
    fromWeb();
    require(BackupSerial.encode(new byte[BackupWire.HEADER+BackupWire.USB_WRITE]).length<=512,"CDC queue");
    require(UpdateWire.announcement("3900015.7").pocketAvailable()&&
      !UpdateWire.announcement("3900015.7").pocketOtaAvailable()&&
      UpdateWire.announcement("3900015.8").pocketOtaAvailable()&&
      UpdateWire.announcement("3900015.20").pocketOtaAvailable()&&
      !UpdateWire.announcement("3900015.19").supports(20)&&
      !UpdateWire.announcement("3"+UsbFirmware.CURRENT+".0").pocketAvailable()&&
      UpdateWire.announcement("310000999.0").supports(20)&&
      UpdateWire.announcement("310000999.0").title().equals("1.0.0")&&
      !UpdateWire.announcement("3900015.0").pocketAvailable()&&UpdateWire.announcement("3900015.-1")==null,
      "OTA availability");
    Fixture c=new Fixture(target,BackupFile.work(target));
    SharedPreferences p=c.getSharedPreferences("private",0);
    File note=new File(c.base,"notes/1798000000100.ogg"),side=new File(note+".txt");
    try{
      p.edit().clear().putInt("lang",2).putInt("lang2",0).putBoolean("read",false).putString("paired","isolated-device")
        .putString(Alerts.PEER,"not-portable").putBoolean(AlertMirror.DELETE,true)
        .putString("shopping","Llet i pa").putString("voicePeer","not-portable").putString("debugSecret","hidden").commit();
      c.getSharedPreferences(CalendarPage.STORE,0).edit().clear().commit();
      new Brain(p).save(1,"https://fixture.invalid/v1/chat/completions","openclaw:main","synthetic-key");
      BackupPhone phone=new BackupPhone(c);
      BackupArchive plain=archive();phone.collect(plain,false);
      plain.watch.put("name","Mica").put("volume",34).put("order",1);
      File json=plain.write(null,progress);
      String text=new String(BackupArchive.read(json,65536),UTF_8);
      for(String word:new String[]{"Llet i pa","synthetic-key","hidden","isolated-device","not-portable","debugSecret","voicePeer"})
        require(!text.contains(word),"Private data in profile");
      BackupArchive imported=archive();imported.open(json,null,progress);
      BackupPlan selection=new BackupPlan(imported);
      require(imported.pocket.getBoolean(AlertMirror.DELETE)&&!imported.pocket.has(Alerts.PEER),"No notification grant in backup");
      for(BackupPlan.Choice item:selection.choices)if(item.keys.contains(AlertMirror.DELETE))
        require(!item.selected,"Notification actions must be opt-in");
      phone.preferences(new JSONObject().put(AlertMirror.DELETE,false));
      require(!p.contains(Alerts.PEER)&&!p.getBoolean(AlertMirror.DELETE,true),"Reset authority after changing notifications");
      for(BackupPlan.Choice item:selection.choices)item.selected=item.keys.contains("lang")&&!item.mica;
      require(!selection.watch()&&selection.count()==1,"Select both languages as one setting");
      p.edit().putInt("provider",ClawNode.INDEX).putInt("otherProvider",1).commit();
      phone.preferences(new JSONObject().put("assistant",imported.pocket.getJSONObject("assistant")));
      require(p.getInt("provider",-1)==ClawNode.INDEX&&new Brain(p).alternative()==1,"Keep the active node");
      p.edit().putInt("provider",1).commit();
      p.edit().putInt("lang",1).putInt("lang2",-1).putBoolean("read",true).commit();
      selection.check();selection.restorePhone(phone,progress);
      require(p.getInt("lang",-1)==2&&p.getInt("lang2",-1)==0&&p.getBoolean("read",false)&&
        p.getString("paired","").equals("isolated-device"),"Selective restore of two speech languages");
      phone.preferences(new JSONObject().put("lang",2));
      require(SpeechLanguages.read(p).second==-1,"A previous backup restores just the primary");
      for(JSONObject bad:new JSONObject[]{new JSONObject().put("lang2",3),new JSONObject().put("lang",0).put("lang2",0),
        new JSONObject().put("lang",1).put("lang2",4)}){
        try{BackupPhone.validate(bad,"lang2",true,false);throw new AssertionError("Invalid secondary language");}
        catch(IOException expected){}
      }
      require(note.getParentFile().mkdirs(),"New notes directory");
      try(InputStream ogg=test.getContext().getAssets().open("test.ogg")){
        Files.copy(ogg,note.toPath());
      }
      byte[] blob=new byte[165000];Arrays.fill(blob,(byte)'a');
      Files.write(side.toPath(),blob);
      BackupArchive data=archive();data.full=true;phone.collect(data,true);
      data.watch.put("wifi0",new JSONObject().put("ssid","Fixture").put("password","only-fixture"));
      rejects(()->data.write(null,progress));
      File protectedCopy=data.write(password(),progress);
      require(BackupCipher.protectedFile(protectedCopy),"Encrypted file missing");
      rejects(()->archive().open(protectedCopy,"passwordIncorrect".toCharArray(),progress));
      byte[] encrypted=Files.readAllBytes(protectedCopy.toPath());
      File changed=archive().temp();
      encrypted[55]^=1;Files.write(changed.toPath(),encrypted);
      rejects(()->archive().open(changed,password(),progress));
      BackupArchive opened=archive();opened.open(protectedCopy,password(),progress);
      require(opened.files.size()==2&&opened.pocket.getString("apiKey").equals("synthetic-key")&&
        opened.watch.getJSONObject("wifi0").getString("password").equals("only-fixture"),"Private backup");
      require(note.delete()&&side.delete(),"Remove fixture");
      BackupPlan plan=new BackupPlan(opened);
      require(!plan.personal(),"Default secrets");
      for(BackupPlan.Choice item:plan.choices)item.selected=!item.mica&&(!item.entries.isEmpty()||item.keys.contains("shopping"));
      p.edit().remove("shopping").commit();
      plan.restorePhone(phone,progress);
      require(note.isFile()&&Arrays.equals(blob,Files.readAllBytes(side.toPath()))&&
        p.getString("shopping","").equals("Llet i pa"),"Audio and metadata restore");
      plan.restorePhone(phone,progress);
      require(plan.unchanged==1&&note.getParentFile().list().length==2,"Repeated restore duplicated an audio file");
      Files.write(side.toPath(),"Una versió més nova".getBytes(UTF_8));
      plan.restorePhone(phone,progress);
      require(new String(Files.readAllBytes(side.toPath()),UTF_8).equals("Una versió més nova")&&
        note.getParentFile().list().length==4,"Name conflict lost existing data");
      BackupArchive zip=archive();zip.full=true;phone.collect(zip,false);
      File contents=zip.write(null,progress);
      BackupArchive z=archive();z.open(contents,null,progress);
      require(z.files.size()==4&&z.full&&!z.encrypted&&!z.pocket.has("apiKey"),"ZIP restore");
      Uri uri=BackupFile.freeze(target,contents,true,false);
      Intent chooser=BackupFile.send(target,uri);
      Intent targetIntent=chooser.getParcelableExtra(Intent.EXTRA_INTENT,Intent.class);
      require(Intent.ACTION_CHOOSER.equals(chooser.getAction())&&targetIntent!=null&&
        Intent.ACTION_SEND.equals(targetIntent.getAction())&&"application/zip".equals(targetIntent.getType())&&
        targetIntent.getFlags()==Intent.FLAG_GRANT_READ_URI_PERMISSION&&
        uri.equals(targetIntent.getClipData().getItemAt(0).getUri())&&
        uri.equals(targetIntent.getParcelableExtra(Intent.EXTRA_STREAM,Uri.class)),"Android sharesheet");
      try(Cursor row=target.getContentResolver().query(uri,null,null,null)){
        require(row!=null&&row.moveToFirst()&&row.getString(row.getColumnIndexOrThrow(OpenableColumns.DISPLAY_NAME)).endsWith(".zip")&&
          row.getLong(row.getColumnIndexOrThrow(OpenableColumns.SIZE))>100,"ZIP provider metadata");
      }
      try(InputStream read=target.getContentResolver().openInputStream(uri)){require(read!=null&&read.read()=='P',"Shared stream");}
      rejects(()->target.getContentResolver().openFileDescriptor(uri,"rw"));
      rejects(()->BackupFile.file(target,uri.buildUpon().appendPath("config.json").build()));
      File old=BackupFile.file(target,uri);require(old.setLastModified(1),"Simulate expiry");
      rejects(()->BackupFile.file(target,uri));BackupFile.clean(target);
      require(!old.exists(),"Expiry sweep");
      File large=archive().temp(),secret=archive().temp(),check=archive().temp();
      new Random(115).nextBytes(blob);Files.write(large.toPath(),blob);
      BackupCipher.transform(large,secret,password(),true,200000);
      BackupCipher.transform(secret,check,password(),false,200000);
      require(Arrays.equals(Files.readAllBytes(check.toPath()),blob),"Multi-chunk ciphertext");
      byte[] altered=Files.readAllBytes(secret.toPath());altered[altered.length-1]^=1;Files.write(secret.toPath(),altered);
      rejects(()->BackupCipher.transform(secret,check,password(),false,200000));
      require(!check.exists(),"Unauthenticated output kept");
      for(String bad:new String[]{"../private","pocket/pets/../../keys","/config.json","mica/R021.pcm/","mica/app.bin","pocket/notes/2.wav.tmp"})
        rejects(()->BackupArchive.limit(bad));
      rejects(()->BackupArchive.parse("{\"duplicate\":1,\"duplicate\":2}".getBytes(UTF_8)));
      plain.watch.put("bridge",JSONObject.NULL);
      rejects(()->BackupPlan.validate(plain));plain.watch.remove("bridge");
      plain.pocket.put("voicePeer","unauthorized");
      rejects(()->BackupPlan.validate(plain));
      File tamper=archive().temp();
      try(ZipFile original=new ZipFile(BackupFile.file(target,BackupFile.freeze(target,zip.write(null,progress),true,false)));
          ZipOutputStream changedZip=new ZipOutputStream(new FileOutputStream(tamper))){
        Enumeration<? extends ZipEntry> list=original.entries();
        while(list.hasMoreElements()){
          ZipEntry item=list.nextElement();changedZip.putNextEntry(new ZipEntry(item.getName()));
          try(InputStream input=original.getInputStream(item)){
            if(item.getName().endsWith(".ogg")){input.read();changedZip.write('x');}
            BackupArchive.pipe(input,changedZip,1<<20);
          }
          changedZip.closeEntry();
        }
      }
      rejects(()->archive().open(tamper,null,progress));
    }finally{
      remove(c.base);p.edit().clear().commit();
      for(BackupArchive a:temp)a.dispose();
    }
  }
  void run()throws Exception{roundtrip();}
}
