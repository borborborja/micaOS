package cat.micaos.pocket;

import android.util.JsonReader;
import android.util.JsonToken;
import java.io.*;
import java.nio.charset.*;
import java.nio.file.Files;
import java.security.*;
import java.util.*;
import java.util.zip.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.BackupWire.*;

/** A JSON profile, or the same document plus individually hashed user files.
 * All imports are private snapshots. Archive paths are identifiers, never
 * used to resolve a local destination, even after validation. */
final class BackupArchive {
  static final long TOTAL=4L<<30,FREE=8L<<20;
  static final int MAX_FILES=8192,MAX_JSON=4<<20;
  static final String MANIFEST="config.json",FORMAT="mica-backup";
  final File work;
  final LinkedHashMap<String,Entry> files=new LinkedHashMap<>();
  final JSONObject watch=new JSONObject(),pocket=new JSONObject();
  long created=System.currentTimeMillis(),bytes;
  boolean full,encrypted;
  private int counter;
  BackupArchive(File work){this.work=work;}
  File temp(){return new File(work,"item-"+(++counter));}
  static final class Entry {
    final String name;
    final File file;
    final long size;
    final int crc;
    final String sha;
    Entry(String name,File file,String sha,long size,int crc){
      this.name=name;this.file=file;this.sha=sha;this.size=size;this.crc=crc;
    }
    boolean watch(){return name.startsWith("mica/");}
    String leaf(){return name.substring(name.lastIndexOf('/')+1);}
    String group(){
      return name.startsWith("pocket/notes/")?name.replaceFirst("\\.(marks|origin|name|summary|tags|txt)$",""):name;
    }
  }
  static void space(File folder,long incoming)throws IOException{
    if(incoming<0||incoming>TOTAL||folder.getUsableSpace()<incoming+FREE)
      throw new Problem("No hi ha prou espai lliure al mòbil per preparar la còpia.");
  }
  static int limit(String name)throws IOException{
    if(name.matches("mica/slot-(08|14|15)\\.mw"))return PetFormat.LIMIT+24;
    if(name.matches("mica/slot-(0[0-9]|1[0-3])\\.mw"))return 51400;
    if(name.matches("mica/R[0-9]{3,10}\\.(mca|pcm)"))return 0xfe0000;
    if(name.equals("mica/music.hwm"))return 0x700000;
    if(name.matches("pocket/notes/[0-9]{1,18}\\.(ogg|wav)"))return 1024<<20;
    if(name.matches("pocket/notes/[0-9]{1,18}\\.(ogg|wav)\\.(marks|origin|name|summary|tags|txt)"))return 8<<20;
    if(name.matches("pocket/pets/[0-9a-f]{8}\\.json"))return PetFormat.JSON_LIMIT;
    if(name.matches("pocket/repos/[0-9a-f]{64}\\.repo"))return Repositories.INDEX_LIMIT+193;
    throw new Problem("La còpia conté un nom o un tipus de fitxer no admès.");
  }
  static long pipe(InputStream input,OutputStream output,long limit)throws IOException{
    byte[] buf=new byte[32768];long count=0;
    for(int n;(n=input.read(buf))!=-1;){
      if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
      if(n<=0||(count+=n)>limit)throw new Problem("El fitxer supera la mida permesa.");
      output.write(buf,0,n);
    }
    return count;
  }
  static byte[] read(File file,int limit)throws IOException{
    try(InputStream in=new FileInputStream(file);ByteArrayOutputStream data=new ByteArrayOutputStream()){
      pipe(in,data,limit);return data.toByteArray();
    }
  }
  private static Object value(JsonReader reader,int depth)throws Exception{
    if(depth>10)throw invalid();
    switch(reader.peek()){
      case BEGIN_OBJECT:{
        JSONObject obj=new JSONObject();
        reader.beginObject();
        while(reader.hasNext()){
          String key=reader.nextName();
          if(key.length()>200||key.indexOf('\0')>=0||obj.has(key)||obj.length()>=MAX_FILES)throw invalid();
          obj.put(key,value(reader,depth+1));
        }
        reader.endObject();return obj;
      }
      case BEGIN_ARRAY:{
        JSONArray array=new JSONArray();
        reader.beginArray();
        while(reader.hasNext()){
          if(array.length()>=MAX_FILES)throw invalid();
          array.put(value(reader,depth+1));
        }
        reader.endArray();return array;
      }
      case STRING:{
        String s=reader.nextString();
        if(s.indexOf('\0')>=0||!UTF_8.newEncoder().canEncode(s))throw invalid();
        return s;
      }
      case NUMBER:{
        String n=reader.nextString();
        if(!n.matches("-?[0-9]{1,18}"))throw invalid();
        return Long.parseLong(n);
      }
      case BOOLEAN:return reader.nextBoolean();
      case NULL:reader.nextNull();return JSONObject.NULL;
      default:throw invalid();
    }
  }
  static JSONObject parse(byte[] raw)throws Exception{
    try(JsonReader in=new JsonReader(new InputStreamReader(new ByteArrayInputStream(raw),
        UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT)))){
      in.setLenient(false);
      Object root=value(in,0);
      if(in.peek()!=JsonToken.END_DOCUMENT||!(root instanceof JSONObject))throw invalid();
      return (JSONObject)root;
    }
  }
  static void merge(JSONObject dest,JSONObject source)throws Exception{
    for(Iterator<String> it=source.keys();it.hasNext();){
      String name=it.next();
      if(dest.has(name))throw invalid();
      dest.put(name,source.get(name));
    }
  }
  private static Entry measure(String name,File file)throws IOException{
    CRC32 crc=new CRC32();
    MessageDigest digest=UsbFirmware.digest("SHA-256");
    long size=file.length();
    if(!file.isFile()||size>limit(name))throw invalid();
    try(InputStream in=new FileInputStream(file)){
      byte[] buf=new byte[32768];long count=0;
      for(int n;(n=in.read(buf))!=-1;){
        if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
        if(n==0||(count+=n)>size)throw invalid();
        digest.update(buf,0,n);crc.update(buf,0,n);
      }
      if(count!=size)throw invalid();
    }
    return new Entry(name,file,UsbFirmware.hex(digest.digest()),size,(int)crc.getValue());
  }
  void add(String name,File file)throws IOException{
    if(!full||files.size()>=MAX_FILES||files.containsKey(name))throw invalid();
    Entry e=measure(name,file);
    if((bytes+=e.size)>TOTAL)throw new Problem("La còpia supera els 4 GiB. Desa les gravacions més grans per separat.");
    files.put(name,e);
  }
  void fromWatch(BackupWire wire,boolean secrets)throws Exception{
    Map<String,File> staged=new LinkedHashMap<>();
    wire.start(false,(full?FILES:0)|(secrets?PRIVATE:0));
    wire.collect((leaf,size)->{
      boolean prefs=leaf.equals("settings.json")||secrets&&leaf.equals("private.json");
      if((!prefs&&!full)||size>(prefs?4096:limit("mica/"+leaf))||staged.containsKey(leaf))throw invalid();
      space(work,size);
      File file=temp();staged.put(leaf,file);
      return new FileOutputStream(file);
    });
    wire.finish();
    for(Map.Entry<String,File> item:staged.entrySet()){
      if(item.getKey().endsWith(".json")){
        merge(watch,parse(read(item.getValue(),4096)));
        item.getValue().delete();
      }else add("mica/"+item.getKey(),item.getValue());
    }
  }
  private byte[] manifest()throws Exception{
    JSONArray list=new JSONArray();
    for(Entry item:files.values())list.put(new JSONObject().put("path",item.name)
      .put("size",item.size).put("sha256",item.sha));
    byte[] data=new JSONObject().put("format",FORMAT).put("version",1).put("created",created)
      .put("watch",watch).put("pocket",pocket).put("files",list).toString(2).getBytes(UTF_8);
    if(data.length>MAX_JSON)throw new Problem("El perfil és massa gran per exportar-lo.");
    return data;
  }
  File write(char[] password,Progress progress)throws Exception{
    encrypted=password!=null;
    BackupPlan.validate(this);
    byte[] json=manifest();
    space(work,(bytes+json.length)*(encrypted?2:1));
    File plain=temp(),result=temp();
    try{
      if(!full)Files.write(plain.toPath(),json);
      else try(ZipOutputStream zip=new ZipOutputStream(new BufferedOutputStream(new FileOutputStream(plain)))){
        zip.setLevel(1);
        zip.putNextEntry(new ZipEntry(MANIFEST));zip.write(json);zip.closeEntry();
        int at=0;
        for(Entry item:files.values()){
          progress.update("Desant el fitxer "+(++at)+" de "+files.size(),at*100/files.size());
          zip.putNextEntry(new ZipEntry(item.name));
          MessageDigest digest=UsbFirmware.digest("SHA-256");
          try(InputStream in=new DigestInputStream(new FileInputStream(item.file),digest)){
            if(pipe(in,zip,item.size)!=item.size||!item.sha.equals(UsbFirmware.hex(digest.digest())))
              throw new Problem("Un fitxer ha canviat durant la còpia. Torna-ho a provar.");
          }
          zip.closeEntry();
        }
      }
      if(!encrypted)return plain;
      progress.update("Protegint la còpia…",-1);
      BackupCipher.transform(plain,result,password,true,TOTAL);
      return result;
    }finally{if(encrypted)plain.delete();}
  }
  void open(File selected,char[] password,Progress progress)throws Exception{
    if(watch.length()>0||pocket.length()>0||!files.isEmpty())throw invalid();
    encrypted=BackupCipher.protectedFile(selected);
    File plain=selected;
    if(encrypted){
      progress.update("Verificant la contrasenya i la còpia…",-1);
      space(work,selected.length());
      plain=temp();
      BackupCipher.transform(selected,plain,password,false,TOTAL);
    }
    try{
      try(FileInputStream in=new FileInputStream(plain)){full=in.read()=='P'&&in.read()=='K';}
      if(full){
        try(ZipFile zip=new ZipFile(plain)){
          if(zip.size()>MAX_FILES+1)throw invalid();
          Set<String> names=new HashSet<>();
          for(Enumeration<? extends ZipEntry> it=zip.entries();it.hasMoreElements();){
            ZipEntry entry=it.nextElement();
            String path=entry.getName();
            if(path.length()>128||entry.isDirectory()||!names.add(path)||entry.getSize()<0||
               entry.getSize()>(path.equals(MANIFEST)?MAX_JSON:limit(path)))throw invalid();
          }
          if(!names.contains(MANIFEST))throw invalid();
          ByteArrayOutputStream data=new ByteArrayOutputStream();
          try(InputStream input=zip.getInputStream(zip.getEntry(MANIFEST))){pipe(input,data,MAX_JSON);}
          decode(parse(data.toByteArray()),zip,progress);
        }
      }else decode(parse(read(plain,MAX_JSON)),null,progress);
      BackupPlan.validate(this);
    }finally{if(encrypted)plain.delete();}
  }
  private void decode(JSONObject doc,ZipFile zip,Progress progress)throws Exception{
    if(!FORMAT.equals(doc.opt("format"))||!(doc.opt("version") instanceof Number)||doc.getLong("version")!=1)
      throw new Problem("El format o la versió d’aquesta còpia no és compatible.");
    if(doc.length()!=6||!(doc.get("created") instanceof Number))throw invalid();
    created=doc.getLong("created");
    if(created<0||created>32503680000000L)throw invalid();
    merge(watch,doc.getJSONObject("watch"));merge(pocket,doc.getJSONObject("pocket"));
    JSONArray list=doc.getJSONArray("files");
    if(list.length()!=(zip==null?0:zip.size()-1))throw invalid();
    long total=0;
    for(int i=0;i<list.length();i++){
      JSONObject info=list.getJSONObject(i);
      if(!(info.get("path") instanceof String)||!(info.get("size") instanceof Number)||
          !(info.get("sha256") instanceof String)||info.length()!=3)throw invalid();
      String name=info.getString("path");
      ZipEntry entry=zip.getEntry(name);
      long size=info.getLong("size");
      if(entry==null||size!=entry.getSize()||size>limit(name)||(total+=size)>TOTAL||
         !info.getString("sha256").matches("[0-9a-f]{64}"))throw invalid();
    }
    space(work,total);
    for(int i=0;i<list.length();i++){
      JSONObject info=list.getJSONObject(i);
      String name=info.getString("path");
      if(files.containsKey(name))throw invalid();
      progress.update("Verificant el fitxer "+(i+1)+" de "+list.length(),(i+1)*100/list.length());
      File local=temp();
      try(InputStream input=zip.getInputStream(zip.getEntry(name));OutputStream out=new FileOutputStream(local)){
        if(pipe(input,out,info.getLong("size"))!=info.getLong("size"))throw invalid();
      }
      add(name,local);
      if(!files.get(name).sha.equals(info.getString("sha256")))throw invalid();
    }
  }
  void dispose(){
    File[] items=work.listFiles();
    if(items!=null)for(File f:items)if(f.isFile())f.delete();
    work.delete();
  }
}
