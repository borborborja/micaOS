package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.util.Base64;
import android.view.*;
import android.webkit.*;
import android.widget.*;
import org.json.*;
import java.util.concurrent.*;
import java.util.function.Consumer;
import java.io.*;
import static java.nio.charset.StandardCharsets.UTF_8;

/** One offline page, shared with the foreground companion. No JS interface
 * is injected into pages. A single port is granted to the exact local origin. */
final class CalendarPage implements AgendaSync.Remote {
  private static final String ORIGIN="https://calendar.mica.invalid",PAGE=ORIGIN+"/Calendari.html";
  private static final String STORE="calendar-v1",IDENTITY="mica-calendar-v1";
  private final Main ui;
  private final Handler timer=new Handler(Looper.getMainLooper());
  private final SharedPreferences store;
  private final ExecutorService requests=Executors.newFixedThreadPool(2),vault=Executors.newSingleThreadExecutor();
  private WebMessagePort port;
  private Dialog dialog;
  private LinearLayout root;
  private Consumer<JSONObject> waiting;
  private boolean ready,failed,closed;
  private int serial;
  private String dialogPeer="";
  WebView web;
  CalendarPage(Main screen){
    ui=screen;
    store=ui.getSharedPreferences(STORE,Context.MODE_PRIVATE);
  }
  // Only a user-selected DAV subscription can lend its credentials to
  // Tasques, and only for that very collection.
  static JSONArray savedForTasks(Context owner,JSONObject request)throws Exception{
    String raw=new Brain(owner.getSharedPreferences(STORE,Context.MODE_PRIVATE)).unseal(IDENTITY);
    JSONArray list=raw.isEmpty()?new JSONArray():new JSONArray(raw),out=new JSONArray();
    for(int i=0;i<list.length();i++){
      JSONObject source=list.getJSONObject(i);
      if(!"dav".equals(source.optString("kind")))continue;
      if(request==null)out.put(new JSONObject().put("name",source.getString("name")).put("id",source.getString("id"))
          .put("url",source.getString("url")).put("login",source.getString("login")));
      else if(source.getString("id").equals(request.getString("saved"))&&source.getString("url").equals(request.getString("url"))&&
          source.getString("login").equals(request.getString("login"))){
        request.put("login",source.getString("login")).put("password",source.getString("password"));
        return out;
      }
    }
    if(request!=null)throw new IOException();
    return out;
  }
  public boolean enabled(){return store.getBoolean("enabled",false);}
  private void open()throws IOException{
    if(web!=null||closed)return;
    ready=failed=false;
    String html;
    try(InputStream input=ui.getAssets().open("Calendari.html")){
      ByteArrayOutputStream bytes=new ByteArrayOutputStream();
      byte[] buffer=new byte[8192];
      int n;while((n=input.read(buffer))>0)bytes.write(buffer,0,n);
      html=new String(bytes.toByteArray(),UTF_8);
    }
    WebView w=web=new WebView(ui);
    w.setBackgroundColor(0xff0e1516);
    w.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS);
    WebSettings settings=w.getSettings();
    settings.setAllowFileAccess(false);settings.setAllowContentAccess(false);
    settings.setBlockNetworkLoads(true);settings.setGeolocationEnabled(false);
    settings.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
    settings.setCacheMode(WebSettings.LOAD_NO_CACHE);
    settings.setJavaScriptEnabled(true);
    w.setWebViewClient(new WebViewClient(){
      @Override public boolean shouldOverrideUrlLoading(WebView w,WebResourceRequest r){return true;}
      @Override public WebResourceResponse shouldInterceptRequest(WebView w,WebResourceRequest r){
        return new WebResourceResponse("text/plain","utf-8",new ByteArrayInputStream(new byte[0]));
      }
      @Override public boolean onRenderProcessGone(WebView view,RenderProcessGoneDetail detail){
        if(view==web){
          if(dialog!=null)dialog.dismiss();dispose();
          ui.status("El calendari s’ha tancat. Torna’l a obrir.");
        }
        return true;
      }
      @Override public void onPageFinished(WebView view,String url){
        if(closed||view!=web||port!=null||!url.equals(PAGE))return;
        WebMessagePort[] pair=view.createWebMessageChannel();
        port=pair[0];
        port.setWebMessageCallback(new WebMessagePort.WebMessageCallback(){
          @Override public void onMessage(WebMessagePort source,WebMessage message){
            if(!closed&&source==port)handle(source,message.getData());
          }
        });
        view.postWebMessage(new WebMessage("MicaCalendar",new WebMessagePort[]{pair[1]}),Uri.parse(ORIGIN));
      }
    });
    w.loadDataWithBaseURL(PAGE,html,"text/html","UTF-8",PAGE);
  }
  private int dp(int value){return Math.round(value*ui.getResources().getDisplayMetrics().density);}
  void show(){
    if(closed||dialog!=null)return;
    try{open();}catch(Exception e){dispose();ui.status("No s’ha pogut obrir Calendari. Comprova Android System WebView.");return;}
    dialog=new Dialog(ui,android.R.style.Theme_Material_NoActionBar);
    dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
    Window window=dialog.getWindow();
    window.addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    window.setDecorFitsSystemWindows(false);
    window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
    LinearLayout parent=root=new LinearLayout(ui),top=new LinearLayout(ui);
    parent.setBackgroundColor(0xff0e1516);parent.setOrientation(LinearLayout.VERTICAL);
    parent.setOnApplyWindowInsetsListener((v,i)->{
      Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
      v.setPadding(in.left,in.top,in.right,in.bottom);return i;
    });
    top.setGravity(Gravity.CENTER_VERTICAL);top.setPadding(dp(18),dp(4),dp(8),0);
    TextView title=new TextView(ui);title.setText("Calendari");title.setTextColor(0xfff4f9f8);
    title.setTextSize(21);title.setTypeface(Typeface.DEFAULT_BOLD);
    top.addView(title,new LinearLayout.LayoutParams(0,-2,1));
    Button done=new Button(ui,null,android.R.attr.borderlessButtonStyle);
    done.setText("Fet");done.setAllCaps(false);done.setTextColor(0xff99efd0);done.setTextSize(16);
    done.setOnClickListener(v->dialog.dismiss());top.addView(done);
    parent.addView(top,-1,-2);parent.addView(web,new LinearLayout.LayoutParams(-1,0,1));
    dialogPeer=ui.link.peer();
    dialog.setContentView(parent);
    dialog.setOnDismissListener(d->{
      if(dialog!=d)return;
      dialog=null;dialogPeer="";root=null;
      if(web!=null){parent.removeView(web);if(ready)js("micaCalendarConceal()");}
      if(!enabled()&&waiting==null)dispose();
      if(!closed)ui.calendarClosed();
    });
    dialog.show();window.setLayout(-1,-1);
    if(ready)js("micaCalendarPreview()");
  }
  private void js(String script){
    if(web!=null && !closed)web.evaluateJavascript(script,null);
  }
  void status(String message){
    if(ready&&dialog!=null)js("micaCalendarStatus('"+Base64.encodeToString(message.getBytes(UTF_8),Base64.NO_WRAP)+"',false)");
  }
  private void dispose(){
    finish(null);ready=failed=false;
    if(port!=null){port.close();port=null;}
    if(web!=null){
      if(root!=null)root.removeView(web);
      web.destroy();web=null;
    }
  }
  void destroy(){
    closed=true;timer.removeCallbacksAndMessages(null);waiting=null;
    if(dialog!=null)dialog.dismiss();
    dispose();requests.shutdownNow();vault.shutdown();
  }
  private void finish(JSONObject value){
    Consumer<JSONObject> completion=waiting;
    waiting=null;
    if(completion!=null)completion.accept(value);
  }
  public void snapshot(Consumer<JSONObject> reply){
    if(closed||failed){reply.accept(null);return;}
    final int ticket=++serial;
    waiting=reply;
    try{
      open();
      if(ready)js("micaCalendarSnapshot("+ticket+")");
      timer.postDelayed(()->{if(ticket==serial)finish(null);},100000);
    }catch(Exception e){dispose();}
  }
  private void deliver(WebMessagePort channel,int id,Object value,String error){
    if(closed||port!=channel)return;
    try{
      JSONObject packet=new JSONObject().put("id",id).put("value",value).put("error",error);
      channel.postMessage(new WebMessage(packet.toString()));
    }catch(Exception ignored){/* Session was dismissed. */}
  }
  private void execute(WebMessagePort channel,int id,ExecutorService pool,Callable<Object> action,String error){
    pool.execute(()->{
      try{
        Object value=action.call();
        timer.post(()->deliver(channel,id,value,null));
      }catch(Exception e){
        timer.post(()->deliver(channel,id,null,error));
      }
    });
  }
  private void handle(WebMessagePort channel,String raw){
    int serialID=0;
    try{
      if(raw==null||raw.length()>180000)throw new IOException();
      JSONObject msg=new JSONObject(raw);
      String method=msg.getString("method");
      final int id=serialID=msg.optInt("id");
      JSONObject data=msg.optJSONObject("data");
      switch(method){
        case "ready":
          ready=true;
          if(dialog!=null)js("micaCalendarPreview()");
          if(waiting!=null)js("micaCalendarSnapshot("+serial+")");
          return;
        case "failed":
          failed=true;finish(null);return;
        case "snapshot":
          if(id==serial)finish(data);
          return;
        case "load":
          execute(channel,id,vault,()->{
            String text=new Brain(store).unseal(IDENTITY);
            return text.isEmpty()?new JSONArray():new JSONArray(text);
          },"No s’han pogut desxifrar els calendaris. Revisa el bloqueig del dispositiu.");
          return;
        case "request":
          execute(channel,id,requests,()->CalendarHTTP.read(data),
              "No s’ha pogut llegir el calendari per HTTPS. Revisa l’adreça, el certificat i el límit de 2 MiB.");
          return;
        case "modified":
          ui.schedule.modified(data!=null&&data.optBoolean("withdraw"));
          return;
        default:break;
      }
      if(dialog==null||!ready)throw new IOException();
      switch(method){
        case "local":
          ui.schedule.preview(value->deliver(channel,id,value,value==null?"No s’han pogut llegir els calendaris del mòbil.":null));
          return;
        case "save":
          final JSONArray list=data.getJSONArray("list");
          execute(channel,id,vault,()->{
            if(list.length()>8 || list.toString().length()>64000)throw new IOException();
            boolean enabled=false;
            for(int i=0;i<list.length();i++){
              JSONObject item=list.getJSONObject(i);
              CalendarHTTP.address(item.getString("url"));
              enabled|=item.getBoolean("enabled");
            }
            SharedPreferences.Editor change=store.edit();
            if(list.length()==0)change.clear();
            else{
              new Brain(store).protect(change,IDENTITY,list.toString());
              change.putBoolean("enabled",enabled);
            }
            if(!change.commit())throw new IOException();
            return true;
          },"No s’ha pogut desar la subscripció al magatzem segur.");
          return;
        case "confirm":
          new AlertDialog.Builder(ui).setTitle("Elimina la subscripció?")
            .setMessage(data.optString("name")).setNegativeButton("Cancel·la",(d,w)->deliver(channel,id,false,null))
            .setPositiveButton("Elimina",(d,w)->deliver(channel,id,true,null))
            .setOnCancelListener(d->deliver(channel,id,false,null)).show();
          return;
        case "sync":case "clear":
          if(dialogPeer.isEmpty()||!dialogPeer.equals(ui.link.peer())){
            deliver(channel,id,null,"Connecta la Mica i torna a obrir el calendari per confirmar la connexió.");return;
          }
          if(method.equals("clear")){
            ui.schedule.stopSharing();deliver(channel,id,"S’ha demanat retirar les cites i s’ha aturat l’enviament automàtic.",null);
          }else if(!enabled()&&ui.schedule.selected().isEmpty()){
            deliver(channel,id,null,"Tria un calendari o activa una subscripció.");return;
          }else{
            boolean auto=data.getBoolean("automatic");
            deliver(channel,id,"Llegint el calendari…",null);
            ui.schedule.set(ui.schedule.selected(),data.getBoolean("locations"),auto,data.getInt("lead"));
            if(!auto)ui.schedule.refresh(true);
          }
          return;
        default:throw new IOException();
      }
    }catch(Exception e){deliver(channel,serialID,null,"No s’ha pogut completar l’operació del calendari.");}
  }
}
