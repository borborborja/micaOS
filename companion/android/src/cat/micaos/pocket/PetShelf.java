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

/** At most eight 4-bit animations and their optional, editable design. */
final class PetShelf {
  final File dir;
  PetShelf(Context context){dir=new File(context.getNoBackupFilesDir(),"mascotes");}
  static byte[] pet(String id,String payload)throws IOException {
    if(!id.matches("[0-9a-f]{8}")||payload.length()>69000)throw new IOException();
    byte[] b=Base64.decode(payload,Base64.NO_WRAP);
    if((b.length!=40094 && b.length!=51326)||b[0]!='M'||b[1]!='P'||b[2]!='X'||b[3]!='1'||
       80+702*b[4]!=b.length||b[5]<0||b[5]>3||b[6]<1||b[6]>24||b[7]!=0)throw new IOException();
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
  private String active(){
    File file=new File(dir,"active");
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
    if(!file.isFile()||file.length()>75000)throw new IOException();
    return new JSONObject(new String(new AtomicFile(file).readFully(),UTF_8));
  }
  byte[] selected(){
    synchronized(PetShelf.class){
      String id=active();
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
      if(op.equals("selected"))return active();
      AtomicFile marker=new AtomicFile(new File(dir,"active"));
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
        if(id.equals(active()))marker.delete();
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
      if(bytes.length>75000||(!file.exists()&&files.length>=8))throw new IOException();
      if(file.exists()&&!value.getString("payload").equals(read(id).getString("payload")))throw new IOException();
      write(slot,bytes);
      return true;
    }
  }
}
