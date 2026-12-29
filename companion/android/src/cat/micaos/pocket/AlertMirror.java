package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.os.*;
import android.service.notification.StatusBarNotification;
import java.security.SecureRandom;
import java.util.*;
import static cat.micaos.pocket.AlertWire.*;

/** Lives on the main looper with Link and the notification listener. A new
 * posting, even for the same key, gets a different handle. A handle cannot
 * follow a replacement message into a different conversation or BLE session. */
final class AlertMirror {
  static final String DELETE="alertDismiss", ANSWER="alertReply", PICTURES="alertImages";
  private static final SecureRandom rng=new SecureRandom();
  private final Link link;
  private final LinkedHashMap<String,Post> recent=new LinkedHashMap<>();
  private final Handler ui=new Handler(Looper.getMainLooper());
  private boolean capable;
  private Photo photo;
  private byte[] flight;
  private Post loading;
  private boolean decoding;
  private static final class Post {
    final String key,app;
    final int token,features,uid;
    final long time;
    boolean answered;
    Post(StatusBarNotification sbn,int token,int flags){
      key=sbn.getKey();app=sbn.getPackageName();uid=sbn.getUid();time=sbn.getPostTime();
      this.token=token;features=flags;
    }
    boolean matches(StatusBarNotification n){
      return n!=null&&time==n.getPostTime()&&uid==n.getUid()&&app.equals(n.getPackageName())&&key.equals(n.getKey());
    }
  }
  AlertMirror(Link owner){link=owner;}
  boolean capable(){return capable;}
  void disconnect(){capable=false;reset();}
  private boolean available(){
    return capable&&link.connected&&!link.watchLocked&&link.authorized(Alerts.PEER)&&Alerts.listener()!=null;
  }
  private boolean pref(String key){return link.prefs.getBoolean(key,false);}
  private void stopPhoto(){
    if(photo!=null)photo.clear();
    flight=null;photo=null;loading=null;
    link.dropPhoto();
  }
  void reset(){
    stopPhoto();recent.clear();
    link.dropAlerts();
  }
  static boolean allowed(StatusBarNotification sbn,String self,Set<String> selected){
    if(sbn==null||sbn.getKey()==null||sbn.getPackageName().equals(self)||
        !android.os.Process.myUserHandle().equals(sbn.getUser())||!selected.contains(sbn.getPackageName()))return false;
    Notification n=sbn.getNotification();
    return n!=null&&n.extras!=null&&n.visibility!=Notification.VISIBILITY_SECRET&&
        (n.flags&(Notification.FLAG_LOCAL_ONLY|Notification.FLAG_GROUP_SUMMARY))==0;
  }
  private boolean allowed(StatusBarNotification sbn){
    return available()&&allowed(sbn,link.app.getPackageName(),
        link.prefs.getStringSet("allowed",Collections.emptySet()));
  }
  private Post byToken(int id){
    for(Post p:recent.values())if(p.token==id)return p;
    return null;
  }
  private int token(){
    int id;
    do{id=rng.nextInt()&0x7fffffff;}while(id==0||byToken(id)!=null);
    return id;
  }
  static Notification.Action replyAction(StatusBarNotification sbn){
    Notification n=sbn.getNotification();
    if(n.actions==null||Notification.CATEGORY_CALL.equals(n.category))return null;
    Notification.Action fallback=null;
    for(Notification.Action action:n.actions){
      if(action==null||action.actionIntent==null||action.actionIntent.isImmutable()||action.isContextual()||
          !sbn.getPackageName().equals(action.actionIntent.getCreatorPackage())||
          action.actionIntent.getCreatorUid()!=sbn.getUid())continue;
      RemoteInput[] inputs=action.getRemoteInputs();
      if(inputs==null||inputs.length!=1||inputs[0]==null||!inputs[0].getAllowFreeFormInput())continue;
      if(action.getSemanticAction()==Notification.Action.SEMANTIC_ACTION_REPLY)return action;
      if(action.getSemanticAction()==Notification.Action.SEMANTIC_ACTION_NONE&&
          Notification.CATEGORY_MESSAGE.equals(n.category))fallback=action;
    }
    return fallback;
  }
  private static boolean clearable(StatusBarNotification sbn){
    Notification n=sbn.getNotification();
    return sbn.isClearable()&&!sbn.isOngoing()&&!Notification.CATEGORY_CALL.equals(n.category)&&
        !Notification.CATEGORY_ALARM.equals(n.category)&&(n.flags&Notification.FLAG_FOREGROUND_SERVICE)==0;
  }
  private String name(String pkg){
    try{
      android.content.pm.PackageManager pm=link.app.getPackageManager();
      String label=Alerts.clean(pm.getApplicationLabel(pm.getApplicationInfo(pkg,0)),28);
      if(!label.isEmpty())return label;
    }catch(Exception ignored){}
    return Alerts.clean(pkg,28);
  }
  private void remove(Post p){
    if(p==null||recent.get(p.key)!=p)return;
    recent.remove(p.key);
    if(loading==p)stopPhoto();
    if(available())link.alertFrame(frame('X',p.token,6));
  }
  void removed(StatusBarNotification sbn){
    if(sbn==null)return;
    Post p=recent.get(sbn.getKey());
    if(p!=null&&p.matches(sbn))remove(p);
  }
  void withdraw(String key){remove(recent.get(key));}
  void post(StatusBarNotification sbn){post(sbn,false);}
  private void post(StatusBarNotification sbn,boolean recovered){
    if(sbn==null||!available())return;
    remove(recent.get(sbn.getKey()));
    if(!allowed(sbn))return;
    Notification n=sbn.getNotification();
    boolean call=Notification.CATEGORY_CALL.equals(n.category);
    boolean details=pref("details");
    int flags=clearable(sbn)&&pref(DELETE)?DISMISS:0;
    if(details&&pref(ANSWER)&&replyAction(sbn)!=null)flags|=REPLY;
    if(!call&&details&&pref(PICTURES)&&AlertPhoto.find(n)!=null)flags|=IMAGE;
    String source=name(sbn.getPackageName()),title=source,body="Notificació nova";
    if(details){
      Bundle b=n.extras;
      String value=Alerts.clean(b.getCharSequence(Notification.EXTRA_TITLE),54);
      if(!value.isEmpty())title=value;
      body=Alerts.clean(b.getCharSequence(Notification.EXTRA_BIG_TEXT),156);
      if(body.isEmpty())body=Alerts.clean(b.getCharSequence(Notification.EXTRA_TEXT),156);
      if(body.isEmpty())body=(flags&IMAGE)!=0?"Imatge":"Notificació nova";
    }
    if(recent.size()>=CAP)remove(recent.values().iterator().next());
    Post p=new Post(sbn,token(),flags);
    recent.put(p.key,p);
    link.alertFrame(AlertWire.post(p.token,p.time/1000,flags|(recovered?RECOVERED:0),source,title,body));
  }
  void sync(){
    if(!available())return;
    reset();
    link.alertFrame(new byte[]{':','C'});
    try{
      StatusBarNotification[] all=Alerts.listener().getActiveNotifications();
      if(all==null)return;
      List<StatusBarNotification> selected=new ArrayList<>();
      for(StatusBarNotification n:all)if(allowed(n)&&!Notification.CATEGORY_CALL.equals(n.getNotification().category))
        selected.add(n);
      selected.sort(Comparator.comparingLong(StatusBarNotification::getPostTime));
      for(int i=Math.max(0,selected.size()-CAP);i<selected.size();i++){
        try{post(selected.get(i),true);}catch(RuntimeException ignored){}
      }
    }catch(RuntimeException ignored){}
  }
  void test(){
    if(available())link.alertFrame(AlertWire.post(-1,System.currentTimeMillis()/1000,0,
      "Mica Pocket","Notificació de prova","El Bluetooth funciona."));
  }
  private StatusBarNotification live(Post post){
    if(post==null||recent.get(post.key)!=post||!available())return null;
    StatusBarNotification[] result=Alerts.listener().getActiveNotifications(new String[]{post.key});
    return result!=null&&result.length==1&&post.matches(result[0])&&allowed(result[0])?result[0]:null;
  }
  private int clear(int[] ids){
    if(!pref(DELETE))return UNSUPPORTED;
    List<String> keys=new ArrayList<>();
    for(int id:ids){
      Post post=byToken(id);
      if(post==null||(post.features&DISMISS)==0)continue;
      StatusBarNotification n=live(post);
      if(n!=null&&clearable(n))keys.add(post.key);
    }
    if(keys.isEmpty())return GONE;
    // Never call cancelAllNotifications(). Even "all" is an explicit list
    // of handles actually displayed and confirmed on this watch.
    Alerts.listener().cancelNotifications(keys.toArray(new String[0]));
    return keys.size()==ids.length?OK:PARTIAL;
  }
  private int reply(Post post,String text)throws PendingIntent.CanceledException{
    if(post==null||post.answered)return GONE;
    if(text==null||!pref("details")||!pref(ANSWER)||(post.features&REPLY)==0)return UNSUPPORTED;
    StatusBarNotification sbn=live(post);
    if(sbn==null)return GONE;
    Notification.Action action=replyAction(sbn);
    if(action==null)return UNSUPPORTED;
    if(action.isAuthenticationRequired()&&link.app.getSystemService(KeyguardManager.class).isDeviceLocked())return UNLOCK;
    RemoteInput[] inputs=action.getRemoteInputs();
    Bundle results=new Bundle();
    results.putCharSequence(inputs[0].getResultKey(),text);
    Intent intent=new Intent();
    RemoteInput.addResultsToIntent(inputs,intent,results);
    RemoteInput.setResultsSource(intent,RemoteInput.SOURCE_FREE_FORM_INPUT);
    post.answered=true;
    action.actionIntent.send(link.app,0,intent);
    return OK;
  }
  private void result(char kind,int token,int status){
    if(available())link.alertFrame(AlertWire.result(kind,token,status));
  }
  private boolean canView(Post post){
    return available()&&post!=null&&recent.get(post.key)==post&&
        (post.features&IMAGE)!=0&&pref("details")&&pref(PICTURES);
  }
  private void picture(int id){
    Post p=byToken(id);
    if(!canView(p)){result('P',id,GONE);return;}
    StatusBarNotification sbn=live(p);
    if(sbn==null){result('P',id,GONE);return;}
    AlertPhoto source=AlertPhoto.find(sbn.getNotification());
    if(source==null||decoding){result('P',id,UNSUPPORTED);return;}
    stopPhoto();loading=p;decoding=true;
    new Thread(()->{
      Photo data=null;
      try{data=source.thumbnail(link.app,p.app,id);}catch(Exception|OutOfMemoryError ignored){}
      final Photo image=data;
      ui.post(()->{
        decoding=false;
        if(loading!=p||!canView(p)){
          if(image!=null)image.clear();
          return;
        }
        if(image==null){stopPhoto();result('P',id,FAILED);return;}
        photo=image;next();
      });
    },"mica-alert-image").start();
  }
  private void next(){
    if(!canView(loading)){stopPhoto();return;}
    flight=photo.next();
    if(flight==null)stopPhoto();else link.alertFrame(flight);
  }
  void written(byte[] frame,boolean ok){
    if(flight==frame){
      if(ok)next();else stopPhoto();
    }
  }
  void receive(byte[] b){
    if(b.length==3&&b[1]=='H'&&b[2]=='1'){
      if(!capable&&link.connected&&!link.watchLocked&&!link.peer().isEmpty()){
        capable=true;sync();link.alertStatus();
      }
      return;
    }
    if(!available()||b.length<6||b.length>MAX)return;
    int id=number(b,2);
    if(id==0)return;
    char op=(char)b[1];
    try{
      if(op=='D'){
        int[] ids=targets(b);
        if(ids!=null)result(op,id,clear(ids));
      }else if(op=='R')result(op,id,reply(byToken(id),message(b)));
      else if(op=='P'&&b.length==6)picture(id);
      else if(op=='X'&&b.length==6&&loading!=null&&loading.token==id)stopPhoto();
    }catch(PendingIntent.CanceledException|RuntimeException e){result(op,id,FAILED);}
  }
}
