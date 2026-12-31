package cat.micaos.pocket;

import android.content.Context;
import android.util.AtomicFile;
import android.util.Base64;
import java.io.*;
import java.net.URI;
import java.nio.ByteBuffer;
import java.security.MessageDigest;
import java.util.*;
import javax.net.ssl.HttpsURLConnection;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Static repositories. Only an explicit add/refresh or an item in a saved
 * index can request HTTPS. Packages and previews never provide URLs or code. */
final class Repositories {
  static final String BUILTIN="https://raw.githubusercontent.com/borborborja/micaOS/main/catalogue/index.micarepo";
  static final int INDEX_LIMIT=20480,MAX_REPOS=12,PICTURE_LIMIT=98304;
  private static final String INVALID="Índex no vàlid. Tria una adreça del catàleg micaOS.";
  private static final String NETWORK="No es pot contactar amb el repositori. Comprova l’adreça i la connexió.";
  private static final String ALTERED="El contingut no coincideix amb l’índex. Actualitza el repositori.";
  private final Context app;
  private final File folder;
  private volatile HttpsURLConnection request;
  private volatile boolean closed;
  private static final Object disk=new Object();
  // The workshop serialises all requests on its single worker.
  private LinkedHashMap<String,JSONObject> cached;

  static final class Problem extends IOException {
    Problem(String human){super(human);}
  }
  Repositories(Context app){
    this.app=app.getApplicationContext();
    folder=new File(this.app.getNoBackupFilesDir(),"cataleg-v1");
  }
  void cancel(){
    closed=true;
    HttpsURLConnection current=request;
    if(current!=null)current.disconnect();
  }
  static String address(String raw)throws Problem{
    String s=raw.trim();
    if(!s.contains("://"))s="https://"+s;
    try{
      URI uri=new URI(s);
      String host=uri.getHost(),path=uri.getRawPath();
      if(!"https".equals(uri.getScheme())||host==null||host.length()>80||
          !host.matches("[A-Za-z0-9.-]+")||host.endsWith(".")||host.contains("..")||
          uri.getUserInfo()!=null||uri.getRawQuery()!=null||uri.getRawFragment()!=null||
          uri.getPort()>65535||uri.getPort()==0||uri.getRawAuthority().endsWith(":")||
          !path.matches("[A-Za-z0-9._~/-]*")||path.contains("//")||path.contains("/../")||
          path.endsWith("/..")||path.endsWith("/.")||!uri.normalize().equals(uri)||
          s.length()>192)throw new IOException();
      if(!path.endsWith(".micarepo"))path+=(path.endsWith("/")?"":"/")+"index.micarepo";
      String canonical="https://"+host.toLowerCase(Locale.ROOT)+
        (uri.getPort()<0||uri.getPort()==443?"":":"+uri.getPort())+path;
      if(canonical.length()>192)throw new IOException();
      return canonical;
    }catch(Exception e){throw new Problem("Escriu una adreça HTTPS pública de fins a 192 caràcters, sense usuari, clau ni paràmetres.");}
  }
  private static String hash(byte[] bytes)throws Exception{
    byte[] digest=MessageDigest.getInstance("SHA-256").digest(bytes);
    StringBuilder s=new StringBuilder(64);
    for(byte b:digest)s.append(Character.forDigit((b&255)>>4,16)).append(Character.forDigit(b&15,16));
    return s.toString();
  }
  private static boolean label(String title,int n){
    return !title.isEmpty()&&title.equals(title.trim())&&title.getBytes(UTF_8).length<=n&&
      title.matches("[\\x20-\\x7eÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+");
  }
  private static int number(String value,int limit)throws Problem{
    if(!value.matches("[1-9][0-9]{0,5}")||Integer.parseInt(value)>limit)throw new Problem(INVALID);
    return Integer.parseInt(value);
  }
  static JSONObject parse(String url,byte[] buf)throws Problem{
    try{
      if(buf.length>INDEX_LIMIT)throw new Problem(INVALID);
      String raw=UTF_8.newDecoder().decode(ByteBuffer.wrap(buf)).toString().replace("\r\n","\n");
      if(raw.endsWith("\n"))raw=raw.substring(0,raw.length()-1);
      String[] lines=raw.split("\n",-1);
      String head="MICA-REPO|1|";
      if(lines.length<2||lines.length>65||!lines[0].startsWith(head))throw new Problem(INVALID);
      String name=lines[0].substring(head.length());
      if(!label(name,36)||name.contains("|"))throw new Problem(INVALID);
      Set<String> ids=new HashSet<>();
      JSONArray items=new JSONArray();
      for(int i=1;i<lines.length;i++){
        String[] x=lines[i].split("\\|",-1);
        boolean pet=x[0].equals("pet");
        if(x.length!=11||!(pet||x[0].equals("app")||x[0].equals("face"))||
          !x[1].matches("[a-z][a-z0-9_]{0,11}")||!ids.add(x[0]+":"+x[1])||
          !x[4].matches("[a-f0-9]{8}")||!x[5].matches("[a-f0-9]{64}")||!x[6].matches("[0-4]")||
          !label(x[7],pet?24:22)||(!x[8].isEmpty()&&!label(x[8],30))||
          !x[9].matches("-|[a-f0-9]{16}")||!x[10].matches("-|[a-f0-9]{64}"))throw new Problem(INVALID);
        int size=number(x[3],pet?PetFormat.LIMIT:12288);
        if(pet&&size<PetFormat.MIN)throw new Problem(INVALID);
        items.put(new JSONObject().put("kind",x[0]).put("id",x[1]).put("revision",number(x[2],65535))
          .put("size",size).put("crc",x[4]).put("digest",x[5]).put("tint",Integer.parseInt(x[6]))
          .put("title",x[7]).put("subtitle",x[8]).put("icon",x[9]).put("preview",x[10]));
      }
      return new JSONObject().put("name",name).put("url",url).put("items",items).put("builtin",BUILTIN.equals(url));
    }catch(Exception e){throw new Problem(INVALID);}
  }
  private static byte[] read(InputStream is,int limit,long deadline)throws IOException{
    try(InputStream input=is){
      byte[] block=new byte[4096];ByteArrayOutputStream data=new ByteArrayOutputStream();
      for(int n;(n=input.read(block))!=-1;){
        if(data.size()+n>limit)throw new Problem("El fitxer supera la mida admesa.");
        if(Thread.currentThread().isInterrupted()||System.nanoTime()>deadline)throw new IOException();
        data.write(block,0,n);
      }
      return data.toByteArray();
    }
  }
  private byte[] get(String url,int limit)throws Exception{
    if(closed)throw new IOException();
    HttpsURLConnection c=(HttpsURLConnection)new URI(url).toURL().openConnection();
    request=c;
    try{
      if(closed)throw new IOException();
      c.setUseCaches(false);c.setInstanceFollowRedirects(false);
      c.setConnectTimeout(6500);c.setReadTimeout(6500);
      c.setRequestProperty("Accept-Encoding","identity");
      c.setRequestProperty("User-Agent","Mica-Pocket/1");
      long until=System.nanoTime()+18000000000L;
      if(c.getResponseCode()!=200)throw new Problem(NETWORK);
      String enc=c.getContentEncoding();
      if(c.getHeaderField("Content-Range")!=null||(enc!=null&&!"identity".equalsIgnoreCase(enc))||c.getContentLengthLong()>limit)throw new Problem(INVALID);
      return read(c.getInputStream(),limit,until);
    }finally{request=null;c.disconnect();}
  }
  private AtomicFile saved(String url)throws Exception{
    return new AtomicFile(new File(folder,hash(url.getBytes(UTF_8))+".repo"));
  }
  private byte[] builtin(String path,int max)throws IOException{
    return read(app.getAssets().open("catalogue/"+path),max,Long.MAX_VALUE);
  }
  // Legacy snapshots are still on disk after an in-place update. Do not list
  // a second copy of the bundled catalogue as a user-added repository.
  private static final String OLD_BUILTIN=BUILTIN.replace("/main/","/codex/mica-pocket-usb/");
  private LinkedHashMap<String,JSONObject> list()throws Exception{
    if(cached!=null)return cached;
    LinkedHashMap<String,JSONObject> known=new LinkedHashMap<>();
    known.put(BUILTIN,parse(BUILTIN,builtin("index.micarepo",INDEX_LIMIT)));
    synchronized(disk){
      File[] local=folder.listFiles();
      if(local==null)return cached=known;
      Arrays.sort(local);
      for(File file:local){
        if(!file.getName().matches("[a-f0-9]{64}\\.repo"))continue;
        try{
          byte[] bytes=read(new AtomicFile(file).openRead(),INDEX_LIMIT+193,Long.MAX_VALUE);
          int n=0;while(n<bytes.length&&bytes[n]!='\n')n++;
          if(n>192||n>=bytes.length)continue;
          String url=address(new String(bytes,0,n,UTF_8));
          if(OLD_BUILTIN.equals(url)||!saved(url).getBaseFile().equals(file))continue;
          JSONObject repo=parse(url,Arrays.copyOfRange(bytes,n+1,bytes.length));
          if(known.size()<=MAX_REPOS||known.containsKey(url))known.put(url,repo);
        }catch(Exception ignored){/* Keep working repositories and the built-in snapshot. */}
      }
    }
    return cached=known;
  }
  void importSaved(byte[] record)throws Exception{
    int n=0;while(n<record.length&&record[n]!='\n')n++;
    if(n>192||n>=record.length)throw new Problem(INVALID);
    String url=address(new String(record,0,n,UTF_8));
    if(BUILTIN.equals(url))throw new Problem(INVALID);
    byte[] data=Arrays.copyOfRange(record,n+1,record.length);
    parse(url,data);
    synchronized(disk){
      LinkedHashMap<String,JSONObject> current=list();
      if(!current.containsKey(url)&&current.size()>=MAX_REPOS+1)
        throw new Problem("Ja tens el màxim de repositoris desats.");
      save(url,data);cached=null;
    }
  }
  private void save(String url,byte[] raw)throws Exception{
    AtomicFile file=saved(url);
    if(!folder.isDirectory()&&!folder.mkdirs())throw new IOException();
    FileOutputStream out=file.startWrite();
    try{
      out.write((url+"\n").getBytes(UTF_8));out.write(raw);
      file.finishWrite(out);
    }catch(Exception failure){file.failWrite(out);throw failure;}
  }
  private static JSONArray summary(LinkedHashMap<String,JSONObject> map)throws JSONException{
    JSONArray items=new JSONArray();
    for(JSONObject repo:map.values())items.put(new JSONObject().put("url",repo.getString("url"))
       .put("name",repo.getString("name")).put("count",repo.getJSONArray("items").length())
       .put("builtin",repo.getBoolean("builtin")));
    return items;
  }
  private byte[] packageData(JSONObject repo,String digest,boolean preview)throws Exception{
    JSONArray items=repo.getJSONArray("items");
    if(!digest.matches("[a-f0-9]{64}"))throw new Problem(INVALID);
    JSONObject item=null;
    for(int i=0;i<items.length();i++){
      JSONObject candidate=items.getJSONObject(i);
      if(digest.equals(candidate.getString(preview?"preview":"digest"))){item=candidate;break;}
    }
    if(item==null)throw new Problem(ALTERED);
    String file="data/"+digest+(preview?".png":".bin");
    int limit=preview?PICTURE_LIMIT:item.getInt("size");
    byte[] contents=null;
    if(repo.getBoolean("builtin")){
      try{contents=builtin(file,limit);}catch(FileNotFoundException ignored){}
    }
    if(contents==null){
      String url=repo.getString("url");
      contents=get(url.substring(0,url.lastIndexOf('/')+1)+file,limit);
    }
    if(!digest.equals(hash(contents))||(!preview&&contents.length!=limit))throw new Problem(ALTERED);
    if(preview){
      ByteBuffer b=ByteBuffer.wrap(contents);
      if(contents.length<33||b.getLong()!=0x89504e470d0a1a0aL||b.getInt(12)!=0x49484452||
          b.getInt(16)<1||b.getInt(20)<1||b.getInt(16)>466||b.getInt(20)>466)throw new Problem(ALTERED);
    }
    return contents;
  }
  Object run(JSONObject message)throws Exception{
    String op=message.getString("op");
    LinkedHashMap<String,JSONObject> known=list();
    if(op.equals("list"))return summary(known);
    String url=address(message.optString("url",BUILTIN));
    JSONObject repo=known.get(url);
    if(op.equals("add")||op.equals("refresh")){
      boolean add=op.equals("add");
      if(add&&repo!=null)throw new Problem("Aquest repositori ja és a la llista.");
      if(!add&&repo==null)throw new Problem(INVALID);
      if(add&&known.size()>MAX_REPOS)throw new Problem("Ja tens 12 repositoris afegits.");
      byte[] raw=get(url,INDEX_LIMIT);
      JSONObject fresh=parse(url,raw);
      synchronized(disk){
        if(closed||(!add&&!url.equals(BUILTIN)&&!saved(url).getBaseFile().isFile()))throw new IOException();
        save(url,raw);
        cached=null;
      }
      return fresh;
    }
    if(repo==null)throw new Problem(INVALID);
    if(op.equals("open"))return repo;
    if(op.equals("remove")||op.equals("reset")){
      if(repo.getBoolean("builtin")!=op.equals("reset"))throw new Problem(INVALID);
      synchronized(disk){
        AtomicFile file=saved(url);
        file.delete();
        if(file.getBaseFile().exists())throw new IOException();
        cached=null;
      }
      return summary(list());
    }
    if(op.equals("preview")||op.equals("read"))
      return Base64.encodeToString(packageData(repo,message.getString("digest"),op.equals("preview")),Base64.NO_WRAP);
    throw new Problem(INVALID);
  }
}
