package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.net.Uri;
import android.util.Base64;
import android.view.*;
import android.webkit.*;
import android.widget.*;
import java.io.*;
import java.util.concurrent.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.Main.*;

/** Local document with an origin-bound message port and no general app or network access. */
final class Workshop {
  static final int OPEN=14,SAVE=15;
  private static final String ORIGIN="https://mica.invalid",URL=ORIGIN+"/Taller.html";
  private final Main ui;
  private final Dialog dialog;
  final WebView web;
  private final ExecutorService worker=Executors.newSingleThreadExecutor();
  private final PetShelf shelf;
  private final Brain designer;
  private WebMessagePort port;
  private String transaction="",peer="",previousPeer="";
  private StudioCable cable;
  private boolean reliable;
  private boolean wired(){return cable!=null && cable.wired();}
  private boolean connected(){return wired()?cable.active():ui.link.connected;}
  private String target(){return wired()?cable.active()?"usb":"":ui.link.peer();}
  private volatile boolean closed;
  private ValueCallback<Uri[]> picker;
  private int exportKey;
  private byte[] document;
  private AlertDialog authorization,discard;
  private boolean imagining,homePending,tasksPending,backupPending;

  private final String initialTab;
  private final Repositories repositories;
  private TextView title;
  private String heading;
  private final int requestedPet;
  Workshop(Main ui,String tab){this(ui,tab,-1);}
  Workshop(Main ui,String tab,int slot){
    requestedPet=slot;
    initialTab=tab;
    repositories=new Repositories(ui);
    this.ui=ui;shelf=new PetShelf(ui);designer=new Brain(ui.prefs);designer.node=ui.link.node;
    dialog=new Dialog(ui,android.R.style.Theme_Material_NoActionBar){
      @Override public void cancel(){requestClose();}
    };
    web=new WebView(ui);
  }
  private int dp(int value){return Math.round(value*ui.getResources().getDisplayMetrics().density);}
  void show()throws IOException {
    dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
    Window window=dialog.getWindow();
    window.setDecorFitsSystemWindows(false);
    window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
    LinearLayout root=new LinearLayout(ui),top=new LinearLayout(ui);
    root.setBackgroundColor(0xff101617);root.setOrientation(LinearLayout.VERTICAL);
    root.setOnApplyWindowInsetsListener((v,i)->{
      Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
      v.setPadding(in.left,in.top,in.right,in.bottom);return i;
    });
    top.setGravity(Gravity.CENTER_VERTICAL);top.setPadding(dp(18),dp(4),dp(8),0);
    title=new TextView(ui);
    switch(initialTab){
      case "store":heading="Catàleg";break;
      case "arrange":case "menu":case "apps":heading="Configura la Mica";break;
      case "wifi":heading="Wi-Fi";break;
      case "backup":heading="Còpies d’àudio";break;
      default:heading="Taller de la Mica";
    }
    title.setText(heading);title.setTextColor(INK);title.setTextSize(21);
    title.setTypeface(Typeface.DEFAULT_BOLD);
    top.addView(title,new LinearLayout.LayoutParams(0,-2,1));
    if("store".equals(initialTab)||"pets".equals(initialTab)||"designs".equals(initialTab)||"apps".equals(initialTab)){
      Button usb=new Button(ui,null,android.R.attr.borderlessButtonStyle);
      usb.setTextColor(MINT);usb.setTextSize(15);usb.setAllCaps(false);usb.setMinWidth(dp(60));
      cable=new StudioCable(ui,usb,this::routeChanged);
      usb.setOnClickListener(v->{
        if(!transaction.isEmpty()||homePending||tasksPending||backupPending){
          Toast.makeText(ui,"Acaba l’operació o desa els canvis abans de canviar de canal.",Toast.LENGTH_LONG).show();
        }else cable.choose();
      });
      top.addView(usb);
    }
    Button done=new Button(ui,null,android.R.attr.borderlessButtonStyle);
    done.setText("Fet");done.setAllCaps(false);done.setTextColor(MINT);done.setTextSize(16);
    done.setOnClickListener(v->requestClose());
    top.addView(done);
    root.addView(top,-1,-2);root.addView(web,new LinearLayout.LayoutParams(-1,0,1));
    dialog.setContentView(root);dialog.setOnDismissListener(d->close());
    web.setBackgroundColor(0xff101617);
    WebSettings settings=web.getSettings();
    settings.setAllowFileAccess(false);settings.setAllowContentAccess(false);
    settings.setBlockNetworkLoads(true);settings.setGeolocationEnabled(false);
    settings.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
    settings.setJavaScriptEnabled(true);
    web.setWebViewClient(new WebViewClient(){
      @Override public boolean shouldOverrideUrlLoading(WebView w,WebResourceRequest r){return true;}
      @Override public WebResourceResponse shouldInterceptRequest(WebView w,WebResourceRequest r){
        return new WebResourceResponse("text/plain","utf-8",new ByteArrayInputStream(new byte[0]));
      }
      @Override public boolean onRenderProcessGone(WebView view,RenderProcessGoneDetail detail){
        close();ui.status("El taller s’ha tancat. Torna’l a obrir.");return true;
      }
      @Override public void onPageFinished(WebView view,String url){
        if(closed||port!=null||!url.equals(URL))return;
        WebMessagePort[] pair=view.createWebMessageChannel();
        port=pair[0];
        port.setWebMessageCallback(new WebMessagePort.WebMessageCallback(){
          @Override public void onMessage(WebMessagePort source,WebMessage message){
            if(!closed&&source==port)handle(message.getData());
          }
        });
        view.postWebMessage(new WebMessage("MicaPocket",new WebMessagePort[]{pair[1]}),Uri.parse(ORIGIN));
      }
    });
    web.setWebChromeClient(new WebChromeClient(){
      @Override public boolean onShowFileChooser(WebView view,ValueCallback<Uri[]> target,FileChooserParams options){
        if(closed||picker!=null||options.getMode()!=FileChooserParams.MODE_OPEN||view!=web||port==null)return false;
        picker=target;
        try{
          Intent open=new Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
          java.util.ArrayList<String> images=new java.util.ArrayList<>();
          for(String type:options.getAcceptTypes())for(String mime:type.split(",")){
            String t=mime.trim();
            if(t.equals("image/jpeg")||t.equals("image/png")||t.equals("image/webp"))images.add(t);
          }
          if(!images.isEmpty())open.setType("image/*").putExtra(Intent.EXTRA_MIME_TYPES,images.toArray(new String[0]));
          ui.startActivityForResult(open,OPEN);
        }catch(ActivityNotFoundException ex){picker=null;target.onReceiveValue(null);}
        return true;
      }
    });
    String html;
    try(InputStream input=ui.getAssets().open("Taller.html")){
      ByteArrayOutputStream bytes=new ByteArrayOutputStream();
      byte[] buffer=new byte[8192];
      int n;while((n=input.read(buffer))>0)bytes.write(buffer,0,n);
      html=new String(bytes.toByteArray(),UTF_8);
    }
    dialog.show();
    window.setLayout(-1,-1);
    web.loadDataWithBaseURL(URL,html,"text/html","UTF-8",URL);
  }
  void chooseCable(){
    if(!closed&&cable!=null&&!wired()&&transaction.isEmpty())cable.choose();
  }
  void requestClose(){
    if(closed)return;
    if(!homePending&&!tasksPending&&!backupPending){close();return;}
    if(discard!=null && discard.isShowing())return;
    discard=new AlertDialog.Builder(ui)
      .setTitle("Descarta els canvis?")
      .setMessage("Es perdran els canvis que encara no hagis desat al rellotge.")
      .setNegativeButton("Continua editant",null)
      .setPositiveButton("Descarta",(d,w)->close()).show();
  }
  void close(){
    if(closed)return;
    closed=true;
    if(ui.workshop==this){ui.workshop=null;ui.refreshPet();}
    if(port!=null){port.close();port=null;}
    if(picker!=null){picker.onReceiveValue(null);picker=null;}
    if(discard!=null)discard.dismiss();
    if(authorization!=null)authorization.dismiss();
    if(!wired()&&!transaction.isEmpty()&&ui.link.peer().equals(peer))ui.link.cancelStudio(transaction);
    if(cable!=null)cable.close();
    repositories.cancel();
    document=null;if(imagining)designer.cancel();worker.shutdownNow();
    if(dialog.isShowing())dialog.dismiss();
    if(web.getParent() instanceof ViewGroup)((ViewGroup)web.getParent()).removeView(web);
    web.destroy();
  }
  private void post(String a,Object one,String b,Object two){
    ui.runOnUiThread(()->{
      if(closed||port==null)return;
      try{port.postMessage(new WebMessage(new JSONObject().put(a,one).put(b,two).toString()));}
      catch(IllegalStateException|JSONException ignored){}
    });
  }
  private void ok(int key,Object result){post("key",key,"value",result);}
  private void error(int key,String message){post("key",key,"error",message);}
  private JSONObject pets()throws JSONException{
    AgentProfiles p=ui.link.node.profiles;
    // Do not attribute a cable to a paired wireless watch. Refer to
    // physical profile numbers when the owner cannot be established.
    boolean known=!wired()&&ui.link.node.offersProfiles();
    JSONArray names=new JSONArray();
    for(int i=0;i<3;i++)names.put(known&&p.enabled(i)?p.label(i):"");
    return new JSONObject().put("profiles",names).put("wired",wired())
      .put("selected",requestedPet>=0?requestedPet:known?p.current:0)
      .put("assign",requestedPet>=0)
      .put("extended",wired()||known&&p.supportsThird||ui.link.installed!=null&&ui.link.installed.supports(18));
  }
  void connection(){
    if(!wired())routeChanged();
  }
  private void routeChanged(){
    peer=target();transaction="";
    final boolean connected=connected();
    final boolean same=!connected || (!wired()&&!peer.isEmpty() && peer.equals(previousPeer));
    if(connected)previousPeer=peer;
    ui.runOnUiThread(()->{
      if(closed || port==null)return;
      try{port.postMessage(new WebMessage(new JSONObject().put("type","link").put("connected",connected)
          .put("sameWatch",same).put("pets",pets()).toString()));}
      catch(IllegalStateException|JSONException ignored){}
    });
  }
  void line(String line){
    if(wired()||!ui.link.peer().equals(peer)||!line.startsWith("@"+transaction)||transaction.isEmpty())return;
    if(line.length()>9&&"!+=".indexOf(line.charAt(9))>=0)transaction="";
    post("type","line","line",line);
  }
  private int provider(){
    int index=ui.prefs.getInt("provider",0);
    return index>0&&index<Brain.providers.length?index:0;
  }
  private void handle(String raw){
    if(raw==null||raw.length()>PetFormat.JSON_LIMIT+1024||closed)return;
    int id;
    JSONObject message;
    try{message=new JSONObject(raw);id=message.getInt("key");if(id<=0)return;}
    catch(JSONException e){return;}
    try{
      String action=message.getString("action");
      if(raw.length()>90000&&!action.equals("library")&&!action.equals("export"))throw new IOException();
      switch(action){
        case "ready":
          previousPeer=peer=target();
          ok(id,new JSONObject().put("connected",connected()).put("tab",initialTab).put("catalogue",true).put("androidBackup",true)
              .put("batch",true).put("cable",cable!=null).put("pets",pets())
              .put("ai",provider()!=0).put("provider",Brain.providers[provider()]));
          return;
        case "pendingHome":case "pendingTasks":case "pendingBackup":
          if("pendingHome".equals(message.getString("action")))homePending=message.getBoolean("value");
          else if("pendingBackup".equals(message.getString("action")))backupPending=message.getBoolean("value");
          else tasksPending=message.getBoolean("value");
          if(!homePending && !tasksPending && !backupPending && discard!=null)discard.dismiss();
          ok(id,true);
          return;
        case "read":{
          if(!wired()){ok(id,new JSONArray());return;}
          if(!connected()||transaction.isEmpty())throw new IOException();
          cable.exchange(transaction,null,result->{
            JSONArray lines=(JSONArray)result;
            String last=lines.optString(lines.length()-1);
            if(last.length()>9&&"!+=".indexOf(last.charAt(9))>=0)transaction="";
            ok(id,result);
          },reason->error(id,reason));
          return;
        }
        case "batch":
        case "send":{
          if(!connected()||!target().equals(peer))throw new IOException();
          boolean batch=action.equals("batch");
          JSONArray values=batch?message.getJSONArray("frames"):new JSONArray().put(message.getString("frame"));
          if(values.length()<1||values.length()>16)throw new IOException();
          byte[][] frames=new byte[values.length()][];
          for(int i=0;i<frames.length;i++){
            byte[] part=frames[i]=Base64.decode(values.getString(i),Base64.NO_WRAP);
            if(part.length<10||part.length>172||part[0]!='@'||"?DIKSNJQ+:=-MX".indexOf(part[1])<0||
               (batch&&(part[1]!=':'||part.length<15)))throw new IOException();
            String nonce=new String(part,2,8,UTF_8);
            if(!nonce.matches("[a-f0-9]{8}")||nonce.equals("00000000"))throw new IOException();
            if(part[1]==':'||part[1]=='='||part[1]=='X'){
              if(!nonce.equals(transaction))throw new IOException();
            }else transaction=nonce;
          }
          byte[] bytes=frames[0];
          if(bytes[1]=='X')transaction="";
          if(bytes[1]!=':')DebugLog.record(DebugLog.Step.STUDIO,"?DIKSNJQ+=-MX".indexOf(bytes[1]));
          if(wired()){
            cable.exchange(transaction,frames,result->ok(id,result),reason->error(id,reason));
            return;
          }
          ui.link.studioBatch(frames,0,batch&&!reliable,accepted->{
            if(!accepted)DebugLog.record(DebugLog.Step.STUDIO_ERROR);
            if(accepted)ok(id,true);
            else if(batch&&!reliable){
              reliable=true;
              error(id,"S’ha interromput l’enviament ràpid. Torna-ho a provar amb confirmació de cada paquet o toca USB.");
            }
            else error(id,"La Mica no ha acceptat el paquet. Comprova l’enllaç i torna-hi.");
          });
          return;
        }
        case "backupKey":{
          final String owner=peer;
          if(owner.isEmpty()||!ui.link.peer().equals(owner))throw new IOException();
          worker.submit(()->{
            try{
              String key=AutoCopies.key(ui,owner,true);
              ui.runOnUiThread(()->{
                if(!closed&&owner.equals(ui.link.peer())&&owner.equals(peer))ok(id,key);
                else error(id,"Ha canviat l’enllaç. Torna a connectar la Mica.");
              });
            }catch(Exception e){error(id,"No es pot vincular la biblioteca d’aquest Android.");}
          });
          return;
        }
        case "taskDigest":{
          byte[] bytes=message.getString("value").getBytes(UTF_8);
          if(bytes.length>4096)throw new IOException();
          byte[] digest=java.security.MessageDigest.getInstance("SHA-256").digest(bytes);
          StringBuilder value=new StringBuilder();
          for(int i=0;i<8;i++)value.append(String.format(java.util.Locale.ROOT,"%02x",digest[i]&255));
          ok(id,value.toString());
          return;
        }
        case "taskSources":
        case "taskRequest":{
          final boolean sources="taskSources".equals(message.getString("action"));
          final String owner=peer;
          worker.submit(()->{
            try{
              if(closed||owner.isEmpty()||!owner.equals(ui.link.peer()))throw new IOException();
              if(sources){ok(id,CalendarPage.savedForTasks(ui,null));return;}
              JSONObject data=message.getJSONObject("request");
              if(data.has("saved"))CalendarPage.savedForTasks(ui,data);
              ok(id,CalendarHTTP.read(data,true));
            }catch(Exception e){error(id,"No s’ha pogut accedir a les tasques. Revisa la connexió i els permisos de CalDAV.");}
          });
          return;
        }
        case "catalogue":{
          if("section".equals(message.optString("op"))){
            title.setText(message.getBoolean("catalogue")?"Catàleg":heading);
            ok(id,true);return;
          }
          if("connect".equals(message.optString("op"))){
            ok(id,true);ui.connect();return;
          }
          worker.submit(()->{
            try{ok(id,repositories.run(message));}
            catch(Repositories.Problem e){error(id,e.getMessage());}
            catch(Exception e){error(id,"No es pot llegir el repositori. Comprova l’adreça i la connexió.");}
          });
          return;
        }
        case "library":
          worker.submit(()->{
            try{ok(id,shelf.run(message));}
            catch(Exception e){error(id,"No s’ha pogut accedir a la col·lecció. Comprova l’espai del telèfon.");}
          });return;
        case "imagine":imagine(id,message.getString("prompt"));return;
        case "design":
        case "export":{
          String name=message.getString("name"),body=message.getString("content");
          if(document!=null)throw new IOException();
          if("design".equals(message.getString("action"))){
            if(!name.matches("[a-z][a-z0-9_]{0,11}\\.mica(face|app)"))throw new IOException();
            byte[] data=Base64.decode(body,Base64.NO_WRAP);
            if(data.length>65536)throw new IOException();
            JSONObject src=new JSONObject(new String(data,UTF_8));
            if(!"MICA2".equals(src.getString("format"))||!name.equals(src.getString("id")+".mica"+src.getString("kind")))
              throw new IOException();
            document=data;
          }else{
            if(!name.matches("mica-[0-9a-f]{8}\\.micapet"))throw new IOException();
            document=PetShelf.pet(name.substring(5,13),body);
          }
          exportKey=id;
          try{
            ui.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("application/octet-stream")
                .putExtra(Intent.EXTRA_TITLE,name),SAVE);
          }catch(ActivityNotFoundException e){document=null;throw e;}
          return;
        }
        default:throw new IOException();
      }
    }catch(Exception e){error(id,"Revisa el format o la connexió amb el rellotge.");}
  }
  void result(int request,Uri uri){
    if(closed)return;
    if(uri!=null&&(!"content".equals(uri.getScheme())||uri.getAuthority()==null))uri=null;
    if(request==OPEN && picker!=null){
      ValueCallback<Uri[]> selected=picker;picker=null;
      selected.onReceiveValue(uri==null?null:new Uri[]{uri});
    }else if(request==SAVE && document!=null){
      byte[] saved=document;document=null;
      int key=exportKey;
      final Uri dest=uri;
      if(dest==null){error(key,"Exportació cancel·lada.");return;}
      worker.submit(()->{
        try(OutputStream out=ui.getContentResolver().openOutputStream(dest,"wt")){
          if(out==null)throw new IOException();
          out.write(saved);
        }catch(IOException|RuntimeException e){error(key,"No s’ha pogut exportar el fitxer.");return;}
        ok(key,true);
      });
    }
  }
  private void imagine(int key,String text)throws IOException {
    int selected=provider();
    if(selected==0||text.isEmpty()||text.length()>3600||authorization!=null||imagining)throw new IOException();
    authorization=new AlertDialog.Builder(ui)
      .setTitle("Crea una proposta amb IA?")
      .setMessage("Envia la descripció i les opcions de disseny a "+Brain.providers[selected]+
        ". Pocket no hi afegeix fotos, converses ni notes. Un agent remot pot tenir historial o eines propis.")
      .setNegativeButton("Cancel·la",(d,w)->error(key,"Creació cancel·lada."))
      .setOnCancelListener(d->error(key,"Creació cancel·lada."))
      .setPositiveButton("Envia",(d,w)->{
        if(closed||provider()!=selected){error(key,"El model ha canviat.");return;}
        imagining=true;
        worker.submit(()->{
          try{if(!closed)ok(key,designer.ask(text,"",new JSONArray(),"ca"));}
          catch(Exception e){error(key,"La IA no ha respost. Pots continuar en local.");}
          finally{ui.runOnUiThread(()->imagining=false);}
        });
      }).create();
    authorization.setOnDismissListener(d->authorization=null);
    authorization.show();
  }
}
