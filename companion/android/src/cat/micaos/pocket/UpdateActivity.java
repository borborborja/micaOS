package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.util.*;
import javax.net.ssl.HttpsURLConnection;
import static cat.micaos.pocket.Main.*;
import static cat.micaos.pocket.BackupWire.Problem;
import static cat.micaos.pocket.UsbFirmware.*;

/** Choose the task first. Checking and browsing never open the USB bootloader,
 * start a write, request a reset or select an erase mode. */
public final class UpdateActivity extends DevicePage {
  private static final String RELEASE="https://borborborja.github.io/micaOS/latest.mica";
  private static final int OPEN=17;
  private enum Screen{HOME,OTA,FORMAT,RESULT}
  private enum Source{POCKET,RELEASE,FILE}
  private Screen screen;
  private boolean bundled,signed;
  private volatile HttpsURLConnection download;
  @Override protected void onCreate(Bundle state){
    super.onCreate(state);
    cable=false;
    try{
      List<String> assets=Arrays.asList(getAssets().list(""));
      bundled=assets.contains("pocket.properties");
      signed=bundled&&assets.contains("pocket.header");
    }catch(Exception ignored){}
    home();
    // The dashboard shortcut only verifies the signed image and reads the
    // version. Sending and installing still require independent decisions.
    if(state==null&&signed&&getIntent().getBooleanExtra("checkIncluded",false)){
      ota();
      check(Source.POCKET,null);
    }
  }
  @Override void back(){
    if(working||screen==Screen.HOME){super.back();return;}
    if(screen==Screen.RESULT)ota();else home();
  }
  private void usb(boolean format){
    if(working)return;
    startActivity(new Intent(this,UsbInstall.class).putExtra("format",format));
  }
  private void backup(){startActivity(new Intent(this,BackupActivity.class));}
  private void home(){
    screen=Screen.HOME;
    page("Actualització i formatatge");
    UpdateWire.Version current=link==null?null:link.installed;
    label(body,"Waveshare 1.75C"+(current==null?" · micaOS":" · micaOS "+current.title()),14,MUTED);
    LinearLayout box=card();
    heading(box,"Sense cable · OTA",linked()&&link.wifi()?PocketArt.WIFI:PocketArt.BT,MINT);
    if(current!=null&&signed&&current.pocketOtaAvailable())label(box,"micaOS "+VERSION+" disponible a Pocket",16,MINT);
    label(box,"Envia una actualització signada des de Pocket. La Mica conserva les dades.",15,MUTED);
    button(box,"Actualitza per OTA",MINT,this::ota);
    button(box,"Per Wi-Fi des del rellotge",INK,this::wifi);
    box=card();
    heading(box,"Amb cable USB",PocketArt.USB,SKY);
    label(box,bundled?"Inclou "+VERSION+". Si tens la beta 7 o una versió anterior, instal·la-la una vegada per activar l’OTA de Pocket.":
      "Connecta la Mica amb un cable de dades. Pots triar un fitxer .mica signat.",15,MUTED);
    button(box,"Actualitza per USB",INK,()->usb(false));
    box=card();
    heading(box,"Formatatge",PocketArt.SETTINGS,RED);
    label(box,"Esborra les dades del rellotge. Abans pots desar-ne una còpia.",15,MUTED);
    button(box,"Opcions de formatatge",INK,this::format);
  }
  private void wifi(){
    new AlertDialog.Builder(this).setTitle("OTA per Wi-Fi")
      .setMessage("Al rellotge, desa una xarxa Wi-Fi i obre Ajustos → Sistema → Actualitzacions → Cerca.\n\nSi hi ha una versió oficial més recent, toca Baixa i confirma el reinici a la Mica. Si et demana alliberar la ràdio, desconnecta el Bluetooth.\n\nTambé pots enviar la versió inclosa a Pocket amb «Actualitza per OTA».")
      .setPositiveButton("Entesos",null).show();
  }
  private void format(){
    screen=Screen.FORMAT;page("Formata la Mica");
    LinearLayout box=card();
    heading(box,"Abans d’esborrar",PocketArt.NOTES,MINT);
    label(box,"El formatatge elimina els ajustos, els vincles i els fitxers del rellotge. No es pot desfer.",15,INK);
    button(box,"Crea una còpia",MINT,this::backup);
    box=card();
    heading(box,"Des del rellotge",PocketArt.WATCH,SKY);
    label(box,"Obre Ajustos → Formata i confirma-ho a la pantalla de la Mica. Es manté el firmware instal·lat.",15,MUTED);
    box=card();
    heading(box,"Reinstal·la i formata",PocketArt.USB,RED);
    label(box,"Amb un cable USB de dades pots instal·lar micaOS i esborrar el rellotge. Hauràs de confirmar-ho escrivint ESBORRA.",15,MUTED);
    button(box,"Obre el formatatge USB",INK,()->usb(true));
  }
  private boolean linked(){return link!=null&&link.connected&&!link.watchLocked&&!link.limited();}
  private void ota(){
    screen=Screen.OTA;page("Actualització OTA");
    LinearLayout box=card();
    heading(box,linked()?link.channel():"Bluetooth o Wi-Fi",linked()&&link.wifi()?PocketArt.WIFI:PocketArt.BT,MINT);
    label(box,linked()?"Mica connectada. Comprova la versió abans d’enviar res.":
      "Pots verificar un paquet ara. Per comparar-lo i enviar-lo, connecta la Mica a Pocket i desbloqueja-la.",15,MUTED);
    if(!linked())button(box,"Torna a Rellotge",INK,this::finish);
    if(signed)button(box,"Comprova la versió inclosa",MINT,()->check(Source.POCKET,null));
    label(box,"Amb la beta 7 o una versió anterior, actualitza una vegada per USB i conserva les dades.",14,MUTED);
    button(box,"Actualitza per USB",INK,()->usb(false));
    box=card();
    heading(box,"Canal oficial",PocketArt.WIFI,SKY);
    label(box,"Cerca la versió publicada de micaOS o obre un fitxer .mica signat. La Mica no necessita Wi-Fi.",15,MUTED);
    button(box,"Cerca a internet",signed?INK:MINT,()->check(Source.RELEASE,null));
    button(box,"Tria un fitxer .mica",INK,this::choose);
    label(body,"Només s’ofereixen versions més recents. L’OTA no permet formatar.",14,MUTED);
  }
  private void choose(){
    try{startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*")
      .addCategory(Intent.CATEGORY_OPENABLE),OPEN);}
    catch(ActivityNotFoundException e){error("No hi ha cap selector de fitxers disponible.");}
  }
  @Override protected void onActivityResult(int request,int result,Intent data){
    super.onActivityResult(request,result,data);
    if(request!=OPEN||result!=RESULT_OK||data==null||working)return;
    Uri uri=data.getData();
    try{BackupFile.checkExternal(uri);check(Source.FILE,uri);}
    catch(IOException e){error("Tria un fitxer .mica signat.");}
  }
  private byte[] asset(String name,int limit)throws IOException{
    return UsbFirmware.read(getAssets().open(name),limit);
  }
  private byte[] latest()throws IOException{
    HttpsURLConnection c=(HttpsURLConnection)new URL(RELEASE).openConnection();
    download=c;
    try{
      c.setInstanceFollowRedirects(false);c.setConnectTimeout(12000);c.setReadTimeout(18000);
      c.setUseCaches(false);c.setRequestProperty("Accept-Encoding","identity");
      if(c.getResponseCode()!=200||c.getContentLengthLong()>CAPACITY+HEADER)throw new IOException();
      return UsbFirmware.read(new FilterInputStream(c.getInputStream()){
        @Override public int read(byte[] b,int at,int count)throws IOException{
          if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
          return super.read(b,at,count);
        }
      },CAPACITY+HEADER);
    }finally{download=null;c.disconnect();}
  }
  private UpdateWire load(Source source,Uri uri)throws IOException{
    if(source==Source.POCKET){
      Properties p=new Properties();
      try(InputStream input=getAssets().open("pocket.properties")){p.load(input);}
      return UpdateWire.bundled(UsbFirmware.bundled(asset("pocket.bin",CAPACITY),
        asset("bootloader.bin",32768),asset("partitions.bin",4096),p),
        asset("pocket.header",HEADER),asset("mica-release.der",512));
    }
    byte[] blob;
    if(source==Source.RELEASE){
      try{blob=latest();}catch(IOException e){throw new Problem("No s’ha pogut descarregar la versió oficial. Comprova internet i torna-hi.");}
    }else blob=UsbFirmware.read(getContentResolver().openInputStream(uri),CAPACITY+HEADER);
    return UpdateWire.release(blob,asset("mica-release.der",512));
  }
  private void check(Source source,Uri uri){
    final boolean compare=linked();
    permit(compare,()->{
      final String owner=compare?link.peer():"";
      run("Comprova l’actualització",()->{
        UpdateWire.Version installed;
        if(compare){
          progress("Llegint la versió de la Mica…",-1);
          try(BackupWire wire=new BackupWire(port(),this::progress)){
            installed=UpdateWire.installed(wire);
          }
        }else installed=null;
        progress(source==Source.RELEASE?"Descarregant la versió oficial…":"Comprovant la signatura i el contingut…",-1);
        UpdateWire update;
        try{update=load(source,uri);}
        catch(Problem e){throw e;}
        catch(Exception e){throw new Problem("No s’ha pogut verificar el paquet. Tria una actualització signada per a la Waveshare 1.75C.");}
        return ()->review(owner,installed,update,source);
      });
    });
  }
  private void review(String owner,UpdateWire.Version installed,UpdateWire update,Source source){
    screen=Screen.RESULT;
    boolean newer=installed!=null&&update.newer(installed);
    page(installed==null?"Paquet verificat":newer?"Actualització disponible":"Comparació de versions");
    LinearLayout box=card();
    heading(box,installed==null?"Waveshare 1.75C":"Mica · "+installed.title(),PocketArt.WATCH,MINT);
    String origin=source==Source.POCKET?"Inclosa a Pocket":source==Source.FILE?"Fitxer signat":"Canal oficial";
    label(box,origin+" · "+update.version.title(),16,INK);
    label(box,"Signatura verificada · SHA-256 "+update.shortHash,14,MUTED);
    if(installed==null){
      label(box,"Falta comparar-lo amb la versió del rellotge. Connecta la Mica a Pocket i torna a comprovar-ho. Amb la beta 7 o anterior cal actualitzar per USB una vegada.",15,MUTED);
      button(box,"Torna a Rellotge",MINT,this::finish);
      button(body,"Actualitza per USB",INK,()->usb(false));
      return;
    }
    if(!newer){
      boolean same=update.version.base==installed.base&&update.version.beta==installed.beta;
      label(box,same?"Ja tens aquesta versió.":"Aquest paquet no és més recent per al canal del rellotge. Es manté la versió actual.",16,MINT);
      button(body,"Torna a les actualitzacions",INK,this::ota);return;
    }
    if(!installed.charged){
      label(box,"Cal un mínim del 35 % de bateria o connectar el carregador. Torna a comprovar-ho quan estigui a punt.",15,PEACH);
      button(body,"Torna-ho a comprovar",INK,this::ota);return;
    }
    label(box,"Mantén Pocket obert i la Mica a prop. Pot trigar uns minuts. Compara el codi i confirma a la Mica l’enviament i, després, el reinici.",15,INK);
    button(box,"Envia per "+(link==null?"Pocket":link.channel()),MINT,()->{
      if(!linked()||owner.isEmpty()||!owner.equals(link.peer())){failed("L’enllaç ha canviat. Torna a comprovar la Mica.");return;}
      permit(true,()->run("Actualitzant per OTA",()->{
        try(BackupWire wire=new BackupWire(port(),this::progress)){update.send(wire,installed);}
        return ()->done(update.version);
      }));
    });
    button(body,"Crea una còpia abans",INK,this::backup);
  }
  private void done(UpdateWire.Version version){
    page("Reinici autoritzat");
    label(card(),"La Mica ha verificat "+version.title()+". Quan aparegui l’esfera, reconnecta-la a Pocket i comprova la versió.",16,MINT);
    button(body,"Torna a Rellotge",MINT,this::finish);
  }
  @Override void failed(String reason){
    screen=Screen.RESULT;page("Actualització OTA");
    label(card(),reason,16,PEACH);
    button(body,"Torna a comprovar-ho",MINT,this::ota);
    button(body,"Actualitza per USB",INK,()->usb(false));
  }
  @Override protected void onDestroy(){
    HttpsURLConnection c=download;
    if(c!=null)workerShutdown(c);
    super.onDestroy();
  }
  private static void workerShutdown(HttpsURLConnection c){
    new Thread(c::disconnect,"ota-disconnect").start();
  }
}
