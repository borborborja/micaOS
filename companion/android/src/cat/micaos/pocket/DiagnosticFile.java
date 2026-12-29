package cat.micaos.pocket;

import android.content.*;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.*;
import java.util.*;
import static java.nio.charset.StandardCharsets.UTF_8;

// Only a single, explicitly granted read-only report URI can be opened.
// This provider cannot expose arbitrary paths in the cache or files directory.
public final class DiagnosticFile extends ContentProvider {
  static final String AUTHORITY="cat.micaos.android.diagnostic";
  static final String TYPE="text/plain";
  private static final long TTL=3600000;
  static String name(long at){
    return "mica-diagnostic-"+new java.text.SimpleDateFormat("yyyyMMdd-HHmmss",Locale.ROOT).format(new Date(at))+".txt";
  }
  private static File dir(Context c){return new File(c.getCacheDir(),"diagnostic");}
  private static Uri uri(String file){return new Uri.Builder().scheme("content").authority(AUTHORITY).appendPath(file).build();}
  private static boolean current(File file){
    long age=System.currentTimeMillis()-file.lastModified();
    return file.isFile()&&age>=0&&age<TTL;
  }
  static synchronized void clean(Context c,boolean all){
    File[] files=dir(c).listFiles();
    if(files==null)return;
    Arrays.sort(files,(a,b)->Long.compare(b.lastModified(),a.lastModified()));
    int count=0;
    for(File f:files){
      if(all||!current(f)||++count>7){
        c.revokeUriPermission(uri(f.getName()),Intent.FLAG_GRANT_READ_URI_PERMISSION);
        f.delete();
      }
    }
  }
  static synchronized Uri freeze(Context c,String report)throws IOException{
    File folder=dir(c);
    if(!folder.isDirectory()&&!folder.mkdirs())throw new IOException();
    clean(c,false);
    File f=new File(folder,UUID.randomUUID()+".txt");
    if(!f.createNewFile())throw new IOException();
    try(FileOutputStream out=new FileOutputStream(f)){out.write(report.getBytes(UTF_8));}
    catch(IOException error){f.delete();throw error;}
    return uri(f.getName());
  }
  private static File file(Context c,Uri id)throws FileNotFoundException{
    String leaf=id==null?null:id.getLastPathSegment();
    if(leaf==null||!leaf.matches("[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}\\.txt")||!uri(leaf).equals(id))
      throw new FileNotFoundException();
    File f=new File(dir(c),leaf);
    if(!current(f))throw new FileNotFoundException();
    return f;
  }
  static void copy(Context c,Uri from,Uri to)throws IOException{
    if(to==null||!"content".equals(to.getScheme())||AUTHORITY.equals(to.getAuthority()))throw new IOException();
    try(InputStream in=new FileInputStream(file(c,from));OutputStream out=c.getContentResolver().openOutputStream(to,"wt")){
      if(out==null)throw new IOException();
      byte[] b=new byte[8192];
      for(int n;(n=in.read(b))>0;)out.write(b,0,n);
    }
  }
  @Override public boolean onCreate(){return true;}
  @Override public String getType(Uri id){return TYPE;}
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
      for(String key:columns){
        if(OpenableColumns.DISPLAY_NAME.equals(key))row.add(name(f.lastModified()));
        else if(OpenableColumns.SIZE.equals(key))row.add(f.length());
        else row.add(null);
      }
    }catch(FileNotFoundException expired){/* empty result */}
    return result;
  }
  @Override public Uri insert(Uri id,ContentValues values){throw new UnsupportedOperationException();}
  @Override public int delete(Uri id,String where,String[] args){throw new UnsupportedOperationException();}
  @Override public int update(Uri id,ContentValues v,String where,String[] args){throw new UnsupportedOperationException();}
}
