package cat.micaos.pocket;

import java.io.*;
import java.util.*;
import java.util.zip.CRC32;
import java.text.DateFormat;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.BackupArchive.*;
import static cat.micaos.pocket.BackupWire.*;
import static cat.micaos.pocket.BackupPhone.integer;
import static cat.micaos.pocket.BackupPhone.text;

/** Review and apply exactly the items selected by the owner. Every setting has
 * a typed allowlist. Composite items (shortcut + target, note + sidecars) are
 * indivisible. Nothing here issues a delete, format, pair or activation. */
final class BackupPlan {
  static final class Choice {
    final String group,title,detail;
    final boolean mica,secret;
    final ArrayList<String> keys=new ArrayList<>();
    final ArrayList<Entry> entries=new ArrayList<>();
    boolean selected;
    Choice(boolean mica,boolean secret,String group,String title,String detail){
      this.mica=mica;this.secret=secret;this.group=group;this.title=title;this.detail=detail;
      selected=!secret;
    }
  }
  static final LinkedHashMap<String,String> labels=new LinkedHashMap<>();
  static final String[] ACTIONS={"Assistent","Gravadora","Avui","Rellotges","Veu","Temps","Música",
    "Òrbita","Bluetooth","Panell","Ajustos","Menú","Esfera","Silenci","Estalvi","Cap","App"};
  static {
    String fields="name=Nom|lang=Idioma|zone=Fus horari|order=Prioritat de connexió|wifiEnabled=Wi-Fi activa"+
      "|brightness=Brillantor|raise=Aixeca per activar|cover=Tapa per apagar|idle=Temps fins al repòs|dark=Apaga la pantalla|aod=Pantalla ambient"+
      "|lockMinutes=Bloqueig després del repòs|economy=Estalvi de bateria|volume=Volum|dnd=No molestis"+
      "|daily=Alarma diària|alarm=Hora de l’alarma|alarmSound=So de l’alarma|speech=Veu de l’assistent"+
      "|face=Esfera activa|color=Color|pixel=Personatge de píxels|pages=Ordre de l’inici|swipes=Gestos laterals"+
      "|shortcut=Doble pulsació|triple=Triple pulsació|hold=Pulsació llarga|lightTone=To de la llanterna"+
      "|lightLevel=Intensitat de la llanterna|weather=Previsió del temps|city=Ciutat|lat=Latitud|lon=Longitud";
    for(String field:fields.split("\\|")){String[] a=field.split("=");labels.put(a[0],a[1]);}
  }
  final BackupArchive data;
  final List<Choice> choices=new ArrayList<>();
  int applied,unchanged;
  static String size(long n){
    if(n>=1048576)return String.format(Locale.ROOT,"%.1f MiB",n/1048576.0);
    return n>=1024?String.format(Locale.ROOT,"%.1f KiB",n/1024.0):n+" B";
  }
  private static String target(String name){
    return name.equals("shortcut")?"doubleApp":name.equals("triple")?"tripleApp":name.equals("hold")?"holdApp":"";
  }
  private static String watchValue(JSONObject w,String name)throws Exception{
    if(name.matches("name|city|pages")){
      String s=text(w,name,name.equals("name")?24:name.equals("city")?32:20);
      if(s.getBytes(UTF_8).length>(name.equals("name")?24:name.equals("city")?32:20)||
         s.matches("(?s).*[\\p{Cntrl}].*")||name.equals("name")&&s.trim().isEmpty())throw invalid();
      if(name.equals("pages")&&!s.isEmpty()){
        if(!s.matches("[0-9DWALRBVHPT]*[0-9][0-9DWALRBVHPT]*")||s.chars().distinct().count()!=s.length())throw invalid();
      }
      return s.isEmpty()?"Per defecte":s;
    }
    if(!target(name).isEmpty()){
      int pos=integer(w,name,0,16);
      String id=text(w,target(name),12);
      if(pos==16?!id.matches("[a-z][a-z0-9_]{0,11}"):!id.isEmpty())throw invalid();
      return ACTIONS[pos]+(id.isEmpty()?"":" · "+id);
    }
    switch(name){
      case "lang":return new String[]{"English","Castellano","Català","Italiano"}[integer(w,name,0,3)];
      case "zone":return new String[]{"Madrid","UTC","Londres","Nova York","Los Angeles","Tòquio","Sydney","Chicago"}[integer(w,name,0,7)];
      case "order":return new String[]{"Quan calgui","Bluetooth → Wi-Fi","Wi-Fi → Bluetooth"}[integer(w,name,0,2)];
      case "idle":return WatchSettings.IDLE[integer(w,name,0,4)];
      case "dark":return WatchSettings.DARK[integer(w,name,0,4)];
      case "swipes":return WatchSettings.GESTURES[integer(w,name,0,2)];
      case "brightness":return integer(w,name,0,8)+" / 8";
      case "volume":return integer(w,name,0,100)+" %";
      case "alarm":int m=integer(w,name,0,1439);return String.format(Locale.ROOT,"%02d:%02d",m/60,m%60);
      case "lockMinutes":{
        int minutes=integer(w,name,0,30);
        if(!Arrays.asList(0,5,10,15,20,30).contains(minutes))throw invalid();
        return minutes==0?"Immediat":minutes+" min";
      }
      case "speech":return new String[]{"Veu","Text","Veu en prémer","Text en prémer"}[integer(w,name,0,3)];
      case "alarmSound":return "So "+(integer(w,name,0,3)+1);
      case "face":return "Esfera "+(integer(w,name,0,9)+1);
      case "color":return new String[]{"Menta","Préssec","Blau","Rosa","Lila"}[integer(w,name,0,4)];
      case "lightTone":return new String[]{"Blanca","Càlida","Vermella"}[integer(w,name,0,2)];
      case "lightLevel":return integer(w,name,1,3)+" / 3";
      case "lat":return Double.toString(integer(w,name,-900000,900000)/10000.0);
      case "lon":return Double.toString(integer(w,name,-1800000,1800000)/10000.0);
      default:if(labels.containsKey(name))return integer(w,name,0,1)==1?"Sí":"No";
    }
    throw invalid();
  }
  static String watchObject(JSONObject w,String key,boolean encrypted)throws Exception{
    JSONObject child=w.getJSONObject(key);
    if(key.matches("repo[0-3]")){
      String name=text(child,"name",36),url=text(child,"url",192);
      if(child.length()!=2||name.isEmpty()||!url.equals(Repositories.address(url)))throw invalid();
      return name+" · "+url;
    }
    if(key.matches("bell[0-5]")){
      String label=text(child,"label",78);
      integer(child,"alarm",0,1);
      Object stamp=child.get("utc");
      if(child.length()!=3||!(stamp instanceof Number)||child.getLong("utc")<1704067200L||
         child.getLong("utc")>=4102444800L||label.getBytes(UTF_8).length>78)throw invalid();
      return label+" · "+DateFormat.getDateTimeInstance(DateFormat.SHORT,DateFormat.SHORT)
        .format(new Date(child.getLong("utc")*1000));
    }
    if(encrypted&&key.matches("wifi[0-4]")){
      String ssid=text(child,"ssid",32),password=text(child,"password",64);
      int n=password.getBytes(UTF_8).length;
      if(child.length()!=2||ssid.isEmpty()||ssid.getBytes(UTF_8).length>32||
         n>64||n>0&&n<8||n==64&&!password.matches("[0-9a-fA-F]{64}"))throw invalid();
      return ssid;
    }
    throw invalid();
  }
  static int crc(byte[] data,int pos,int n){
    CRC32 c=new CRC32();c.update(data,pos,n);return (int)c.getValue();
  }
  private static String slot(Entry e,boolean encrypted)throws Exception{
    int slot=Integer.parseInt(e.leaf().substring(5,7));
    boolean pet=slot==8||slot==14||slot==15;
    byte[] b=read(e.file,pet?PetFormat.LIMIT+24:51400);
    if(b.length<26||b[0]!='M'||b[1]!='W'||b[3]!=slot||!(b[2]=='1'||b[2]=='2'&&slot<8||b[2]=='3'&&pet))throw invalid();
    int at=b[2]=='2'?36:24,n=b[2]=='3'?get(b,4):(b[4]&255)+256*(b[5]&255);
    if(b[2]=='3'&&n<=65535)throw invalid();
    if(n<1||b.length!=at+n||get(b,at-8)!=crc(b,at,n)||get(b,at-4)!=crc(b,0,at-4))throw invalid();
    if(slot==9){if(n!=2)throw invalid();return "Menú d’apps";}
    if(n<5)throw invalid();
    String magic=new String(b,at,4,UTF_8);
    if(pet){
      if(!PetFormat.valid(b,at))throw invalid();
      return (slot==8?"Mascota · ":"Mascota "+(slot-12)+" · ")+new String(b,at+8,b[at+6],UTF_8);
    }
    if(n>12288||slot>9&&!magic.equals("MIC2"))throw invalid();
    if(magic.equals("MHA1")){
      if(!encrypted)throw invalid();
      return "Casa · accés privat";
    }
    if(magic.equals("MTS1"))return "Tasques i llista";
    if(magic.equals("MPO1"))return "Pomodoro";
    if(magic.equals("MIC2")&&n>20){
      int title=at+18+(b[at+17]&255);
      if(title>=b.length||title+1+(b[title]&255)>b.length)throw invalid();
      return (slot>9?"Esfera · ":"App · ")+new String(b,title+1,b[title]&255,UTF_8);
    }
    String[] p=new String(b,at,n,UTF_8).split("\n",2)[0].split("\\|");
    if(p.length<5||!p[0].equals("MICA1"))throw invalid();
    return "App · "+p[4];
  }
  private static String phoneTitle(String name){
    switch(name){
      case "assistant":return "Assistent alternatiu i model";
      case "apiKey":return "Clau de l’assistent";
      case "relay":return "Mica Pont i clau d’accés";
      case "lang":return "Idiomes de veu";
      case "read":return "Resposta parlada";
      case "chatLastOnly":return "Mostra només l’última resposta";
      case "remember":return "Envia la memòria en cada consulta";
      case "nodeSpeech":return "Transcripció amb OpenClaw";
      case "relaySpeech":return "Transcripció amb Mica Pont";
      case "calls":return "Trucades";
      case AlertMirror.PICTURES:return "Veure imatges de les notificacions";
      case AlertMirror.ANSWER:return "Respondre des del rellotge";
      case AlertMirror.DELETE:return "Esborrar notificacions també al mòbil";
      case "details":return "Mostra el contingut de les notificacions";
      case "allowed":return "Aplicacions amb notificacions";
      case AgendaSync.LEAD:return "Avís abans de cada cita";
      case AgendaSync.PLACE:return "Inclou el lloc de les cites";
      case "activePet":return "Mascota del perfil 1";
      case "activePet2":return "Mascota del perfil 2";
      case "activePet3":return "Mascota del perfil 3";
      case "shopping":return "Llista de la compra";
      case "reminders":return "Recordatoris";
      case "memory":return "Memòria de l’assistent";
      case "diary":return "Diari";
      default:return "Subscripció de calendari";
    }
  }
  static String phoneValue(JSONObject p,String key)throws Exception{
    if(key.equals("assistant")){
      JSONObject a=p.getJSONObject(key);
      int which=a.getInt("provider");
      return Brain.providers[which]+(which==0?"":" · "+a.getString("model")+"\n"+a.getString("url"));
    }
    if(key.equals("apiKey")||key.equals("relay"))return "Credencial xifrada";
    if(key.startsWith("calendar"))return p.getJSONObject(key).getString("name");
    if(key.equals("lang"))return new SpeechLanguages(p.getInt(key),p.optInt(SpeechLanguages.SECOND,-1)).label();
    if(key.equals(AgendaSync.LEAD))return p.getInt(key)+" min";
    if(key.equals("allowed"))return p.getJSONArray(key).length()+" aplicacions";
    if(Arrays.asList(BackupPhone.LISTS).contains(key))return p.getString(key).length()+" caràcters";
    if(Arrays.asList(BackupPhone.PETS).contains(key))return p.getString(key);
    return p.getBoolean(key)?"Sí":"No";
  }
  static void validate(BackupArchive a)throws Exception{new BackupPlan(a);}
  BackupPlan(BackupArchive a)throws Exception{
    data=a;
    JSONObject w=a.watch,p=a.pocket;
    int seen=0;
    for(String key:labels.keySet())if(w.has(key)){
      String value=watchValue(w,key);
      Choice c=new Choice(true,false,"Mica · ajustos",labels.get(key),value);
      c.keys.add(key);seen++;
      if(!target(key).isEmpty()){c.keys.add(target(key));seen++;}
      if(key.equals("lockMinutes")&&w.getInt(key)>0)c.selected=false;
      choices.add(c);
    }
    for(Iterator<String> it=w.keys();it.hasNext();){
      String name=it.next();
      if(labels.containsKey(name)||name.matches("doubleApp|tripleApp|holdApp"))continue;
      boolean wifi=name.startsWith("wifi"),bell=name.startsWith("bell");
      String detail=watchObject(w,name,a.encrypted);
      Choice c=new Choice(true,wifi,"Mica · xarxes, repositoris i recordatoris",
          wifi?"Xarxa Wi-Fi":bell?"Recordatori":"Repositori",detail);
      if(bell&&w.getJSONObject(name).getLong("utc")*1000L<=System.currentTimeMillis())continue;
      c.keys.add(name);choices.add(c);
    }
    int scalars=0;
    for(Iterator<String> it=w.keys();it.hasNext();)if(!(w.get(it.next()) instanceof JSONObject))scalars++;
    if(scalars!=seen)throw invalid();
    for(Iterator<String> it=p.keys();it.hasNext();){
      String key=it.next();
      BackupPhone.validate(p,key,a.full,a.encrypted);
      if(key.equals(SpeechLanguages.SECOND))continue;
      boolean sensitive=key.startsWith("calendar")||key.equals("relay")||key.equals("apiKey");
      Choice c=new Choice(false,sensitive,Arrays.asList(BackupPhone.LISTS).contains(key)?
        "Pocket · llistes i diari":"Pocket · ajustos",phoneTitle(key),phoneValue(p,key));
      if(key.equals("remember")||BackupPhone.notificationSetting(key)&&!key.equals("allowed")||key.endsWith("Speech"))c.selected=false;
      if(key.equals("lang")&&p.has(SpeechLanguages.SECOND))c.keys.add(SpeechLanguages.SECOND);
      c.keys.add(key);choices.add(c);
    }
    Map<String,List<Entry>> groups=new LinkedHashMap<>();
    for(Entry item:a.files.values()){
      if(!item.watch())BackupPhone.validate(item);
      groups.computeIfAbsent(item.group(),k->new ArrayList<>()).add(item);
    }
    for(String group:groups.keySet()){
      Entry entry=a.files.get(group);
      if(entry==null)throw invalid();
      String name=entry.leaf(),label,detail="",section="Mica · fitxers";
      boolean key=false;
      if(name.endsWith(".mw")){
        label=slot(entry,a.encrypted);key=label.startsWith("Casa ·");
        detail=name.substring(5,7)+" · ";
      }else if(entry.watch()){
        if(name.equals("music.hwm")){
          if(entry.size<65792)throw invalid();
          label="Biblioteca de música";
        }else{
          if(entry.size==0||name.endsWith(".pcm")&&entry.size%4!=0)throw invalid();
          if(name.endsWith(".mca")){
            try(DataInputStream audio=new DataInputStream(new FileInputStream(entry.file))){
              if(entry.size<57||audio.readInt()!=0x4d494341||audio.readByte()!=1)throw invalid();
            }
          }
          label="Gravació "+name;
        }
      }else if(group.startsWith("pocket/notes/")){
        section="Pocket · notes";
        label=DateFormat.getDateTimeInstance(DateFormat.MEDIUM,DateFormat.SHORT)
          .format(new Date(Long.parseLong(name.substring(0,name.indexOf('.')))));
        Entry title=a.files.get(group+".name");
        if(title!=null&&title.size>0&&title.size<=2048)label=new String(read(title.file,2048),UTF_8);
        detail=(groups.get(group).size()>1?"Àudio i adjunts":"Àudio")+" · ";
      }else if(group.startsWith("pocket/pets/")){
        section="Pocket · mascotes";
        byte[] pet=PetShelf.pet(name.substring(0,8),BackupPhone.pet(entry).getString("payload"));
        label=new String(pet,8,pet[6],UTF_8);
      }else{
        section="Pocket · repositoris";label=BackupPhone.inspectRepo(entry);
      }
      Choice c=new Choice(entry.watch(),key,section,label,detail+size(entry.size));
      c.entries.addAll(groups.get(group));choices.add(c);
    }
    for(String k:BackupPhone.PETS)
      if(p.has(k)&&!groups.containsKey("pocket/pets/"+p.getString(k)+".json"))throw invalid();
    if(choices.isEmpty())throw new Problem("Aquesta còpia no conté cap element que es pugui restaurar.");
  }
  int count(){int n=0;for(Choice c:choices)if(c.selected)n++;return n;}
  boolean watch(){for(Choice c:choices)if(c.mica&&c.selected)return true;return false;}
  boolean personal(){for(Choice c:choices)if(c.selected&&c.secret)return true;return false;}
  private JSONObject values(boolean mica,boolean privateOnly)throws Exception{
    JSONObject output=new JSONObject(),source=mica?data.watch:data.pocket;
    for(Choice c:choices)if(c.mica==mica&&c.selected&&(!mica||c.secret==privateOnly)){
      for(String key:c.keys)output.put(key,source.get(key));
    }
    return output;
  }
  void check()throws Exception{
    if(count()==0)throw new Problem("Tria com a mínim un element.");
    JSONObject p=values(false,false);
    if(p.has("apiKey")&&!p.has("assistant"))throw new Problem("Per recuperar la clau, selecciona també l’assistent i el model.");
    for(String key:BackupPhone.PETS)if(p.has(key)){
      boolean found=false;
      for(Choice c:choices)if(c.selected&&!c.entries.isEmpty()&&c.entries.get(0).name.equals("pocket/pets/"+p.getString(key)+".json"))found=true;
      if(!found)throw new Problem("Selecciona la mascota "+p.getString(key)+" o desmarca l’assignació del perfil.");
    }
  }
  void restoreWatch(BackupWire wire)throws Exception{
    JSONObject configuration=values(true,false),keys=values(true,true);
    int flags=keys.length()>0?PRIVATE:0;
    for(Choice c:choices)if(c.selected&&c.mica&&!c.entries.isEmpty())flags|=FILES|(c.secret?PRIVATE:0);
    wire.start(true,flags);
    // Installed faces and widgets must exist before applying their layout.
    for(Choice c:choices)if(c.selected&&c.mica)for(Entry item:c.entries){
      try(InputStream input=new BufferedInputStream(new FileInputStream(item.file))){
        if(wire.send(item.leaf(),(int)item.size,item.crc,input))applied++;
        else unchanged++;
      }
    }
    if(keys.length()>0){wire.send("private.json",keys.toString().getBytes(UTF_8));applied+=keys.length();}
    if(configuration.length()>0){
      wire.send("settings.json",configuration.toString().getBytes(UTF_8));
      for(Choice c:choices)if(c.selected&&c.mica&&!c.secret&&!c.keys.isEmpty())applied++;
    }
    wire.finish();
  }
  void restorePhone(BackupPhone phone,Progress progress)throws Exception{
    int selected=0;
    for(Choice c:choices)if(c.selected&&!c.mica){
      if(c.entries.isEmpty()){selected++;continue;}
      progress.update("Restaurant els fitxers de Pocket…",-1);
      if(phone.restore(c.entries))applied++;
      else unchanged++;
    }
    if(selected>0){progress.update("Desant els ajustos de Pocket…",-1);phone.preferences(values(false,false));applied+=selected;}
  }
}
