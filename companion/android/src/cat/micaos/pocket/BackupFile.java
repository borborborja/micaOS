package cat.micaos.pocket;

import android.content.*;
import android.database.*;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.*;
import java.util.*;

/** One read-only, time-limited URI for each finished export. No settings,
 * staged import, original note or other app-private file can be addressed. */
public final class BackupFile extends ContentProvider {
  static final String AUTHORITY="cat.micaos.android.backup";
  private static final long TTL=3600000;
  static File root(Context c){return new File(c.getCacheDir(),"copies");}
  private static Uri uri(String leaf){return new Uri.Builder().scheme("content").authority(AUTHORITY).appendPath(leaf).build();}
  private static boolean current(File f){
    long age=System.currentTimeMillis()-f.lastModified();
    return f.isFile()&&age>=0&&age<TTL;
  }
  static synchronized void clean(Context c){
    File[] files=root(c).listFiles();
    if(files==null)return;
    for(File f:files){
      if(f.isDirectory()&&f.getName().startsWith("work-")){
        if(System.currentTimeMillis()-f.lastModified()>TTL)new BackupArchive(f).dispose();
      }else if(!current(f)){
        c.revokeUriPermission(uri(f.getName()),Intent.FLAG_GRANT_READ_URI_PERMISSION);
        f.delete();
      }
    }
  }
  static File work(Context c)throws IOException{
    clean(c);
    File folder=new File(root(c),"work-"+UUID.randomUUID());
    if(!folder.mkdirs())throw new IOException();
    return folder;
  }
  static synchronized Uri freeze(Context c,File result,boolean full,boolean encrypted)throws IOException{
    if(!result.getParentFile().getParentFile().equals(root(c))||
       !result.getParentFile().getName().startsWith("work-")||!result.isFile())throw new IOException();
    String ext=encrypted?".micabackup":full?".zip":".json";
    File dest=new File(root(c),UUID.randomUUID()+ext);
    if(!result.renameTo(dest))throw new IOException();
    dest.setLastModified(System.currentTimeMillis());
    return uri(dest.getName());
  }
  static File file(Context c,Uri id)throws FileNotFoundException{
    String leaf=id==null?null:id.getLastPathSegment();
    if(leaf==null||!leaf.matches("[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}\\.(json|zip|micabackup)")||
       !uri(leaf).equals(id))throw new FileNotFoundException();
    File f=new File(root(c),leaf);
    if(!current(f))throw new FileNotFoundException();
    return f;
  }
  static String title(File file){
    String leaf=file.getName();
    return "mica-"+new java.text.SimpleDateFormat("yyyyMMdd-HHmmss",Locale.ROOT)
      .format(new Date(file.lastModified()))+leaf.substring(leaf.lastIndexOf('.'));
  }
  static String type(Uri id){
    String name=id.getLastPathSegment();
    return name!=null&&name.endsWith(".zip")?"application/zip":name!=null&&name.endsWith(".json")?
      "application/json":"application/octet-stream";
  }
  static void save(Context c,Uri from,Uri to)throws IOException{
    checkExternal(to);
    File f=file(c,from);
    try(InputStream in=new FileInputStream(f);OutputStream out=c.getContentResolver().openOutputStream(to,"wt")){
      if(out==null||BackupArchive.pipe(in,out,f.length())!=f.length())throw new IOException();
    }
  }
  static void checkExternal(Uri id)throws IOException{
    if(id==null||!"content".equals(id.getScheme())||AUTHORITY.equals(id.getAuthority())||
       DiagnosticFile.AUTHORITY.equals(id.getAuthority()))throw new IOException();
  }
  static Intent send(Context context,Uri id)throws IOException{
    file(context,id);
    Intent intent=new Intent(Intent.ACTION_SEND).setType(type(id)).putExtra(Intent.EXTRA_STREAM,id)
      .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
    intent.setClipData(ClipData.newRawUri("Mica · Còpia",id));
    return Intent.createChooser(intent,"Comparteix la còpia");
  }
  @Override public boolean onCreate(){return true;}
  @Override public String getType(Uri id){return type(id);}
  @Override public ParcelFileDescriptor openFile(Uri id,String mode)throws FileNotFoundException{
    if(!"r".equals(mode))throw new FileNotFoundException();
    return ParcelFileDescriptor.open(file(getContext(),id),ParcelFileDescriptor.MODE_READ_ONLY);
  }
  @Override public Cursor query(Uri id,String[] columns,String selection,String[] args,String order){
    if(columns==null)columns=new String[]{OpenableColumns.DISPLAY_NAME,OpenableColumns.SIZE};
    MatrixCursor result=new MatrixCursor(columns);
    try{
      File f=file(getContext(),id);
      MatrixCursor.RowBuilder row=result.newRow();
      for(String key:columns)row.add(OpenableColumns.SIZE.equals(key)?Long.valueOf(f.length()):
        OpenableColumns.DISPLAY_NAME.equals(key)?title(f):null);
    }catch(FileNotFoundException ignored){}
    return result;
  }
  @Override public Uri insert(Uri uri,ContentValues v){throw new UnsupportedOperationException();}
  @Override public int update(Uri uri,ContentValues v,String filter,String[] args){throw new UnsupportedOperationException();}
  @Override public int delete(Uri uri,String filter,String[] args){throw new UnsupportedOperationException();}
}
