package cat.micaos.pocket;

import android.content.*;
import java.io.*;
import java.util.*;
import java.nio.file.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.BackupWire.*;
import static cat.micaos.pocket.BackupArchive.*;

/** Deliberately excludes Bluetooth identities, Android permissions, tokens
 * tied to one device, notification/agenda grants and private node keys. */
final class BackupPhone {
  static final String[] PETS={"activePet","activePet2","activePet3"};
  static final String[] FLAGS={"read","chatLastOnly","nodeSpeech","relaySpeech","remember","details","calls",AgendaSync.PLACE,
      AlertMirror.PICTURES,AlertMirror.ANSWER,AlertMirror.DELETE};
  static boolean notificationSetting(String name){
    return name.equals("allowed")||name.equals("details")||name.equals("calls")||
      name.equals(AlertMirror.ANSWER)||name.equals(AlertMirror.PICTURES)||name.equals(AlertMirror.DELETE);
  }
  static final String[] LISTS={"shopping","reminders","diary","memory"};
  private final Context app;
  private final SharedPreferences prefs;
  private final File notes;
  private final Brain brain;
  BackupPhone(Context c){
    app=c.getApplicationContext();
    prefs=app.getSharedPreferences("private",Context.MODE_PRIVATE);
    notes=new File(app.getFilesDir(),"notes");
    brain=new Brain(prefs);
  }
  static String text(JSONObject obj,String key,int max)throws Exception{
    if(!(obj.get(key) instanceof String)||obj.getString(key).length()>max)throw invalid();
    return obj.getString(key);
  }
  static int integer(JSONObject obj,String key,int lo,int hi)throws Exception{
    Object v=obj.get(key);
    if(!(v instanceof Integer||v instanceof Long)||obj.getLong(key)<lo||obj.getLong(key)>hi)throw invalid();
    return obj.getInt(key);
  }
  void collect(BackupArchive a,boolean secrets)throws Exception{
    JSONObject output=a.pocket;
    SpeechLanguages spoken=SpeechLanguages.read(prefs);
    output.put("lang",spoken.first).put(SpeechLanguages.SECOND,spoken.second);
    for(String key:FLAGS)output.put(key,prefs.getBoolean(key,key.equals("read")));
    output.put(AgendaSync.LEAD,prefs.getInt(AgendaSync.LEAD,0));
    List<String> packages=new ArrayList<>(prefs.getStringSet("allowed",Collections.emptySet()));
    Collections.sort(packages);output.put("allowed",new JSONArray(packages));
    int which=brain.alternative();
    if(which>=0&&which<PocketRelay.INDEX){
      String url=Brain.endpoint(which,prefs.getString("url",""));
      JSONObject ai=new JSONObject().put("provider",which).put("url",url)
        .put("model",which==0?"":prefs.getString("model",""));
      output.put("assistant",ai);
      if(secrets&&which!=0&&prefs.contains("key"))output.put("apiKey",brain.unseal(which+url));
    }else if(which==PocketRelay.INDEX&&secrets){
      PocketRelay relay=new PocketRelay(prefs.getString("relay",""),false);
      output.put("relay",new JSONObject().put("profile",relay.configuration())
        .put("key",brain.unseal(PocketRelay.INDEX+relay.identity)));
    }
    if(secrets){
      String raw=new Brain(app.getSharedPreferences(CalendarPage.STORE,Context.MODE_PRIVATE)).unseal(CalendarPage.IDENTITY);
      if(!raw.isEmpty()){
        JSONArray list=new JSONArray(raw);
        for(int i=0;i<list.length();i++)output.put("calendar"+i,list.getJSONObject(i));
      }
    }
    if(!a.full)return;
    for(String key:LISTS)if(!prefs.getString(key,"").isEmpty())output.put(key,prefs.getString(key,""));
    if(Capture.active)throw new Problem("Acaba la gravació del mòbil abans de crear la còpia completa.");
    if(notes.isDirectory()){
      File[] contains=notes.listFiles((d,n)->n.matches("[0-9]{1,18}\\.(ogg|wav)"));
      if(contains==null)throw new IOException();
      Arrays.sort(contains,Comparator.comparing(File::getName));
      for(File file:contains){
        a.add("pocket/notes/"+file.getName(),file);
        for(String suffix:new String[]{".marks",".txt",".name",".summary",".tags",".origin"}){
          File side=new File(notes,file.getName()+suffix);
          if(side.isFile())a.add("pocket/notes/"+side.getName(),side);
        }
      }
    }
    PetShelf shelf=new PetShelf(app);
    synchronized(PetShelf.class){
      JSONArray pets=(JSONArray)shelf.run(new JSONObject().put("op","list"));
      for(int i=0;i<pets.length();i++){
        String id=pets.getString(i);
        a.add("pocket/pets/"+id+".json",new File(shelf.dir,id));
      }
      for(int i=0;i<PETS.length;i++){
        String active=(String)shelf.run(new JSONObject().put("op","selected").put("profile",i));
        if(!active.isEmpty())output.put(PETS[i],active);
      }
    }
    File repo=new File(app.getNoBackupFilesDir(),"cataleg-v1");
    if(repo.isDirectory()){
      File[] saved=repo.listFiles((d,n)->n.matches("[a-f0-9]{64}\\.repo"));
      if(saved==null)throw new IOException();
      Arrays.sort(saved,Comparator.comparing(File::getName));
      for(File file:saved)if(!file.getName().equals(UsbFirmware.hash(Repositories.BUILTIN.getBytes(UTF_8))+".repo"))
        a.add("pocket/repos/"+file.getName(),file);
    }
  }
  static void validate(JSONObject values,String name,boolean full,boolean encrypted)throws Exception{
    Object value=values.get(name);
    if(Arrays.asList(FLAGS).contains(name)){
      if(!(value instanceof Boolean))throw invalid();
    }else if(Arrays.asList(LISTS).contains(name)){
      if(!full)throw invalid();text(values,name,1<<20);
    }else if(name.equals("lang"))integer(values,name,0,Main.languages.length-1);
    else if(name.equals(SpeechLanguages.SECOND)){
      int other=integer(values,name,-1,Main.languages.length-1);
      if(!values.has("lang")||other>=0&&other==values.optInt("lang",-1))throw invalid();
    }else if(name.equals(AgendaSync.LEAD)){
      if(!Agenda.LEADS.contains(integer(values,name,0,30)))throw invalid();
    }else if(name.equals("allowed")){
      JSONArray packages=values.getJSONArray(name);
      if(packages.length()>2048)throw invalid();
      for(int i=0;i<packages.length();i++)
        if(!(packages.get(i) instanceof String)||!packages.getString(i).matches("[a-zA-Z0-9_.]{1,255}"))throw invalid();
    }else if(Arrays.asList(PETS).contains(name)){
      if(!full||!text(values,name,8).matches("[a-f0-9]{8}"))throw invalid();
    }else if(name.equals("assistant")){
      JSONObject ai=values.getJSONObject(name);
      int which=integer(ai,"provider",0,PocketRelay.INDEX-1);
      String url=text(ai,"url",2048),model=text(ai,"model",160);
      if(ai.length()!=3||!url.equals(Brain.endpoint(which,url))||which!=0&&model.trim().isEmpty()||
         model.indexOf('\n')>=0||model.indexOf('\r')>=0)throw invalid();
    }else if(!encrypted)throw invalid();
    else if(name.equals("apiKey")){
      if(values.getJSONObject("assistant").getInt("provider")==0||text(values,name,4096).matches("(?s).*[\\r\\n].*"))throw invalid();
    }else if(name.equals("relay")){
      JSONObject relay=values.getJSONObject(name);
      if(values.has("assistant")||relay.length()!=2||text(relay,"key",4096).isEmpty())throw invalid();
      new PocketRelay(text(relay,"profile",4096),false);
    }else if(name.matches("calendar[0-7]")){
      JSONObject item=values.getJSONObject(name);
      CalendarHTTP.address(text(item,"url",2048));
      String login=text(item,"login",320),secret=text(item,"password",512);
      if(item.length()!=8||!text(item,"id",16).matches("[0-9a-f]{16}")||
          !text(item,"kind",3).matches("dav|ics")||text(item,"name",120).trim().isEmpty()||
          !(item.get("enabled") instanceof Boolean)||login.isEmpty()!=secret.isEmpty()||
          login.matches("(?s).*[:\\p{Cntrl}].*")||secret.matches("(?s).*[\\p{Cntrl}].*"))throw invalid();
      integer(item,"color",0,7);
    }else throw invalid();
  }
  static String inspectRepo(Entry item)throws Exception{
    byte[] data=read(item.file,Repositories.INDEX_LIMIT+193);
    int end=0;
    while(end<data.length&&data[end]!='\n')end++;
    if(end>192||end>=data.length)throw invalid();
    String url=Repositories.address(new String(data,0,end,UTF_8));
    if(!item.leaf().equals(UsbFirmware.hash(url.getBytes(UTF_8))+".repo")||url.equals(Repositories.BUILTIN))throw invalid();
    return Repositories.parse(url,Arrays.copyOfRange(data,end+1,data.length)).getString("name");
  }
  static JSONObject pet(Entry item)throws Exception{
    JSONObject obj=new JSONObject(new String(read(item.file,PetFormat.JSON_LIMIT),UTF_8));
    PetShelf.pet(item.leaf().substring(0,8),obj.getString("payload"));
    return obj;
  }
  static void validate(Entry item)throws Exception{
    String leaf=item.leaf();
    if(item.name.startsWith("pocket/repos/")){inspectRepo(item);return;}
    if(item.name.startsWith("pocket/pets/")){pet(item);return;}
    if(leaf.endsWith(".origin")){
      if(!new String(read(item.file,64),UTF_8).matches("[0-9a-f]{64}"))throw invalid();
    }else if(leaf.endsWith(".marks")){
      String s=new String(read(item.file,1<<20),UTF_8);
      for(String n:s.split("\n",-1))if(!n.isEmpty()&&!n.matches("[0-9]{1,8}"))throw invalid();
    }else if(leaf.endsWith(".ogg")||leaf.endsWith(".wav")){
      try(DataInputStream data=new DataInputStream(new FileInputStream(item.file))){
        if(item.size<44||data.readInt()!=(leaf.endsWith(".ogg")?0x4f676753:0x52494646))throw invalid();
      }
    }else UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(read(item.file,8<<20)));
  }
  private void importCalendars(List<JSONObject> sources)throws Exception{
    if(sources.isEmpty())return;
    SharedPreferences store=app.getSharedPreferences(CalendarPage.STORE,Context.MODE_PRIVATE);
    Brain vault=new Brain(store);
    String raw=vault.unseal(CalendarPage.IDENTITY);
    JSONArray list=raw.isEmpty()?new JSONArray():new JSONArray(raw);
    for(JSONObject item:sources){
      int n=0;
      while(n<list.length()&&!list.getJSONObject(n).getString("id").equals(item.getString("id")))n++;
      if(n<list.length()&&!list.getJSONObject(n).getString("url").equals(item.getString("url")))
        throw new Problem("Una subscripció del mòbil utilitza el mateix identificador. S’ha conservat l’original.");
      list.put(n,item);
    }
    if(list.length()>8||list.toString().length()>64000)throw new Problem("No hi caben més calendaris a Pocket.");
    boolean enabled=false;
    for(int i=0;i<list.length();i++)enabled|=list.getJSONObject(i).getBoolean("enabled");
    SharedPreferences.Editor change=store.edit();
    vault.protect(change,CalendarPage.IDENTITY,list.toString());
    if(!change.putBoolean("enabled",enabled).commit())throw new IOException();
  }
  void preferences(JSONObject p)throws Exception{
    if(p.length()==0)return;
    SharedPreferences.Editor change=prefs.edit();
    if(p.has("lang")&&!p.has(SpeechLanguages.SECOND))change.remove(SpeechLanguages.SECOND);
    ArrayList<JSONObject> calendars=new ArrayList<>();
    for(Iterator<String> it=p.keys();it.hasNext();){
      String name=it.next();
      if(Arrays.asList(FLAGS).contains(name))change.putBoolean(name,p.getBoolean(name));
      else if(Arrays.asList(LISTS).contains(name))change.putString(name,p.getString(name));
      else if(name.equals("lang")||name.equals(SpeechLanguages.SECOND)||name.equals(AgendaSync.LEAD))change.putInt(name,p.getInt(name));
      else if(name.equals("allowed")){
        JSONArray pkg=p.getJSONArray(name);
        Set<String> allowed=new HashSet<>();
        for(int i=0;i<pkg.length();i++)allowed.add(pkg.getString(i));
        change.putStringSet(name,allowed);
      }else if(name.matches("calendar[0-7]"))calendars.add(p.getJSONObject(name));
    }
    // Keep an active node and its device-bound identity. A portable
    // provider only updates the alternative in that case.
    String selection=prefs.getInt("provider",0)==ClawNode.INDEX?"otherProvider":"provider";
    if(p.has("assistant")){
      JSONObject ai=p.getJSONObject("assistant");
      int index=ai.getInt("provider");
      String url=ai.getString("url");
      boolean same=index==brain.alternative()&&url.equals(prefs.getString("url",""));
      change.putInt(selection,index).putString("url",url).putString("model",ai.getString("model")).remove("relay");
      if(!same||index==0)change.remove("key").remove("iv");
      if(p.has("apiKey"))brain.protect(change,index+url,p.getString("apiKey"));
    }else if(p.has("relay")){
      JSONObject value=p.getJSONObject("relay");
      PocketRelay relay=new PocketRelay(value.getString("profile"),false);
      brain.protect(change,PocketRelay.INDEX+relay.identity,value.getString("key"));
      change.putInt(selection,PocketRelay.INDEX).putString("url",relay.address)
        .putString("model",relay.target).putString("relay",relay.configuration());
    }
    // A profile may change data destinations. Never transfer an access grant
    // or apply the old provider's consent to a new one.
    if(p.has("assistant")||p.has("relay")||p.has("apiKey")||p.has("memory")||
       p.has("remember")||p.has("relaySpeech")||p.has("nodeSpeech")){
      change.remove(Main.VOICE_PEER);
      if(!p.has("remember")&&(p.has("assistant")||p.has("relay")||p.has("memory")))change.putBoolean("remember",false);
    }
    boolean notificationSettings=false;
    for(Iterator<String> it=p.keys();it.hasNext();)if(notificationSetting(it.next()))notificationSettings=true;
    if(notificationSettings)change.remove(Alerts.PEER);
    if(!calendars.isEmpty()||p.has(AgendaSync.PLACE))change.remove(AgendaSync.AUTO);
    if(!change.commit())throw new IOException();
    if(notificationSettings)Alerts.restored(prefs);
    importCalendars(calendars);
    for(int i=0;i<PETS.length;i++)if(p.has(PETS[i]))new PetShelf(app).run(
      new JSONObject().put("op","select").put("profile",i).put("id",p.getString(PETS[i])));
  }
  private static boolean same(File file,Entry item)throws IOException{
    if(!file.isFile()||file.length()!=item.size)return false;
    java.security.MessageDigest hash=UsbFirmware.digest("SHA-256");
    try(InputStream input=new FileInputStream(file)){
      byte[] b=new byte[32768];
      for(int n;(n=input.read(b))!=-1;)hash.update(b,0,n);
    }
    return item.sha.equals(UsbFirmware.hex(hash.digest()));
  }
  private static final Object disk=new Object();
  boolean restore(List<Entry> group)throws Exception{
    Entry first=group.get(0);
    if(first.name.startsWith("pocket/pets/")){
      String id=first.leaf().substring(0,8);
      PetShelf shelf=new PetShelf(app);
      if(same(new File(shelf.dir,id),first))return false;
      shelf.run(new JSONObject().put("op","put").put("id",id).put("value",pet(first)));
      return true;
    }
    if(first.name.startsWith("pocket/repos/")){
      new Repositories(app).importSaved(read(first.file,Repositories.INDEX_LIMIT+193));
      return true;
    }
    if(Capture.active)throw new Problem("Acaba la gravació del mòbil per restaurar les notes.");
    synchronized(disk){
      if(!notes.isDirectory()&&!notes.mkdirs())throw new IOException();
      String original=first.group().substring("pocket/notes/".length());
      int dot=original.indexOf('.');
      long when=Long.parseLong(original.substring(0,dot));
      String ext=original.substring(dot);
      for(int i=0;i<10000;i++){
        String name=Long.toString(when+i)+ext;
        List<Entry> missing=new ArrayList<>();
        boolean conflict=false;
        for(Entry item:group){
          File target=new File(notes,name+item.leaf().substring(original.length()));
          if(!target.exists())missing.add(item);
          else if(!same(target,item)){conflict=true;break;}
        }
        if(conflict)continue;
        if(missing.isEmpty())return false;
        // Android restricts hard links. Stage each note beside its destination
        // and publish the audio last, without replacing existing recordings.
        missing.sort(Comparator.comparingInt(e->e.leaf().equals(original)?1:0));
        ArrayList<Path> created=new ArrayList<>();
        try{
          for(Entry item:missing){
            Path file=new File(notes,name+item.leaf().substring(original.length())).toPath();
            Path stage=Files.createTempFile(notes.toPath(),".restore-",".tmp");
            try{
              Files.copy(item.file.toPath(),stage,StandardCopyOption.REPLACE_EXISTING);
              if(!same(stage.toFile(),item))throw new IOException();
              Files.move(stage,file);
              created.add(file);
            }finally{Files.deleteIfExists(stage);}
            file.toFile().setLastModified(when);
          }
          return true;
        }catch(Exception e){
          for(Path path:created)Files.deleteIfExists(path);
          throw e;
        }
      }
      throw new Problem("No s’ha trobat cap nom lliure per a la nota.");
    }
  }
}
