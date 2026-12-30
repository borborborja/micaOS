package cat.micaos.pocket;

import android.content.Context;
import android.util.AtomicFile;
import android.util.Base64;
import org.json.*;
import java.io.*;
import java.util.Arrays;
import java.util.Locale;
import java.util.zip.CRC32;
import static java.nio.charset.StandardCharsets.UTF_8;

/** At most eight validated animations and their optional, editable design. */
final class PetShelf {
  final File dir;
  PetShelf(Context context){dir=new File(context.getNoBackupFilesDir(),"mascotes");}
  static byte[] pet(String id,String payload)throws IOException {
    if(!id.matches("[0-9a-f]{8}")||payload.length()>PetFormat.LIMIT/3*4)throw new IOException();
    byte[] b=Base64.decode(payload,Base64.NO_WRAP);
    if(!PetFormat.valid(b,0))throw new IOException();
    CRC32 crc=new CRC32();crc.update(b);
    if(!String.format(Locale.ROOT,"%08x",crc.getValue()).equals(id))throw new IOException();
    return b;
  }
  private File[] entries()throws IOException {
    if(!dir.isDirectory()&&!dir.mkdirs()&&!dir.isDirectory())throw new IOException();
    File[] files=dir.listFiles(f->f.getName().matches("[0-9a-f]{8}")&&f.isFile());
    if(files==null)throw new IOException();
    Arrays.sort(files,(a,b)->Long.compare(b.lastModified(),a.lastModified()));
    return files;
  }
  private static void write(AtomicFile slot,byte[] bytes)throws IOException {
    FileOutputStream out=slot.startWrite();
    try{out.write(bytes);slot.finishWrite(out);}
    catch(IOException e){slot.failWrite(out);throw e;}
    if(!Arrays.equals(bytes,slot.readFully()))throw new IOException();
  }
  private File marker(int profile){return new File(dir,profile==0?"active":"active-"+profile);}
  private String active(int profile){
    File file=marker(profile);
    if(file.length()!=8)return "";
    try{
      String id=new String(new AtomicFile(file).readFully(),UTF_8);
      if(id.matches("[0-9a-f]{8}")&&new File(dir,id).isFile())return id;
    }catch(IOException ignored){}
    return "";
  }
  private JSONObject read(String id)throws Exception{
    if(!id.matches("[0-9a-f]{8}"))throw new IOException();
    File file=new File(dir,id);
    if(!file.isFile()||file.length()>PetFormat.JSON_LIMIT)throw new IOException();
    return new JSONObject(new String(new AtomicFile(file).readFully(),UTF_8));
  }
  byte[] selected(){return selected(0);}
  byte[] selected(int profile){
    if(profile<0||profile>2)return null;
    synchronized(PetShelf.class){
      String id=active(profile);
      if(id.isEmpty())return null;
      try{return pet(id,read(id).getString("payload"));}
      catch(Exception e){return null;}
    }
  }
  Object run(JSONObject message)throws Exception {
    // A previous Activity may still be finishing an atomic write during rotation.
    synchronized(PetShelf.class){
      String op=message.getString("op"),id=message.optString("id","");
      File[] files=entries();
      if(op.equals("list")){
        JSONArray names=new JSONArray();
        for(File f:files)names.put(f.getName());
        return names;
      }
      int profile=message.has("profile")?message.getInt("profile"):0;
      if(profile<0||profile>2||message.has("profile")&&(!(message.opt("profile") instanceof Integer)))throw new IOException();
      if(op.equals("selected"))return active(profile);
      AtomicFile marker=new AtomicFile(marker(profile));
      if(op.equals("select")){
        if(!message.has("id"))throw new IOException();
        if(id.isEmpty()){
          marker.delete();if(marker.getBaseFile().exists())throw new IOException();
        }else{
          pet(id,read(id).getString("payload"));
          write(marker,id.getBytes(UTF_8));
        }
        return true;
      }
      if(!id.matches("[0-9a-f]{8}"))throw new IOException();
      File file=new File(dir,id);
      AtomicFile slot=new AtomicFile(file);
      if(op.equals("del")){
        for(int i=0;i<3;i++)if(id.equals(active(i)))new AtomicFile(marker(i)).delete();
        slot.delete();
        if(file.exists())throw new IOException();
        return true;
      }
      if(op.equals("read")){
        JSONObject value=read(id);
        pet(id,value.getString("payload"));
        return value;
      }
      if(!op.equals("put"))throw new IOException();
      JSONObject value=message.getJSONObject("value");
      pet(id,value.getString("payload"));
      byte[] bytes=value.toString().getBytes(UTF_8);
      if(bytes.length>PetFormat.JSON_LIMIT||(!file.exists()&&files.length>=8))throw new IOException();
      if(file.exists()&&!value.getString("payload").equals(read(id).getString("payload")))throw new IOException();
      write(slot,bytes);
      return true;
    }
  }
}
