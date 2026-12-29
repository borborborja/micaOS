package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.graphics.Typeface;
import android.provider.Settings;
import android.text.*;
import android.view.*;
import android.widget.*;
import java.util.*;
import static cat.micaos.pocket.Main.*;

/** One place to select sources, authorize a specific peer and choose which
 * actions the watch is allowed to perform. No Android access on first open. */
final class AlertPanel {
  private final Main ui;
  private final Link link;
  private final SharedPreferences prefs;
  private final LinearLayout root;
  private TextView message,summary,hint;
  private Button apps,access,grant,test;
  private Switch images,replies;
  private AlertDialog dialog;
  private Set<String> summarized;
  private boolean closed,updating;
  AlertPanel(Main context,LinearLayout body){
    ui=context;link=ui.link;prefs=ui.prefs;root=body;
  }
  static String caption(Link link){
    int n=link.prefs.getStringSet("allowed",Collections.emptySet()).size();
    if(n==0)return "Tria les apps que vols veure al canell";
    String source=n==1?"1 app":n+" apps";
    return source+(link.authorized(Alerts.PEER)?" · Bluetooth":" · Configura les notificacions");
  }
  private LinearLayout card(){
    LinearLayout p=ui.put(root,ui.group(LinearLayout.VERTICAL),12);
    p.setPadding(ui.dp(16),ui.dp(10),ui.dp(16),ui.dp(16));p.setBackground(ui.shape(CARD,20));return p;
  }
  void attach(){
    ui.button(root,"‹  Torna",INK,ui::closeAlerts);
    ui.label(root,"Notificacions del mòbil",25,INK).setAccessibilityHeading(true);
    message=ui.label(root,"",15,MINT);
    LinearLayout box=card();
    ui.label(box,"Què vols rebre?",19,INK);
    summary=ui.label(box,"",14,MUTED);
    apps=ui.button(box,"Tria aplicacions",MINT,this::choose);
    box=card();
    ui.label(box,"Accés i connexió",19,INK);
    ui.label(box,"El permís d’Android permet llegir totes les notificacions. Pocket només envia les de les apps triades a la Mica que autoritzis.",14,MUTED);
    access=ui.button(box,"Accés a les notificacions",INK,this::access);
    grant=ui.button(box,"Autoritza aquesta Mica",INK,this::grant);
    test=ui.button(box,"Envia una notificació de prova",MINT,this::test);
    box=card();
    ui.label(box,"Al rellotge",19,INK);
    toggle(box,"Mostra el text","details","Si ho desactives, només veuràs l’app i «Notificació nova».");
    images=toggle(box,"Veure imatges",AlertMirror.PICTURES,"Activa Mostra el text i toca Imatge al rellotge per veure’n una miniatura.");
    replies=toggle(box,"Respondre",AlertMirror.ANSWER,"Si veus el text i l’app permet respondre, podràs escriure o triar una resposta ràpida i revisar-la abans d’enviar.");
    toggle(box,"Esborra també al mòbil",AlertMirror.DELETE,"Treu una notificació o totes les visibles. Es mantenen les trucades, les alarmes i les notificacions fixes.");
    toggle(box,"Permet rebutjar trucades","calls","Només si l’app de trucades ofereix l’acció.");
    box=card();
    ui.label(box,"On són les notificacions?",18,INK);
    hint=ui.label(box,"",14,MUTED);
    ui.label(box,"Les accions i les imatges necessiten la beta 9 o posterior al rellotge. Pots comprovar la versió a Actualització i formatatge.",14,MUTED);
    ui.button(box,"Actualització i formatatge",INK,ui::openUpdates);
    refresh();
  }
  private Switch toggle(LinearLayout box,String title,String key,String note){
    Switch v=ui.put(box,new Switch(ui),10);
    v.setSaveEnabled(false);v.setText(title);v.setTextColor(INK);v.setTextSize(16);
    v.setMinHeight(ui.dp(46));v.setSwitchPadding(ui.dp(12));
    v.setChecked(prefs.getBoolean(key,false));
    ui.label(box,note,14,MUTED);
    v.setOnCheckedChangeListener((w,on)->{
      if(updating)return;
      SharedPreferences.Editor change=prefs.edit().putBoolean(key,on);
      if("details".equals(key)&&!on)change.putBoolean(AlertMirror.PICTURES,false).putBoolean(AlertMirror.ANSWER,false);
      change.apply();
      if("details".equals(key)&&!on){
        updating=true;images.setChecked(false);replies.setChecked(false);updating=false;
      }
      changed();
    });
    return v;
  }
  private void changed(){
    if(link.authorized(Alerts.PEER)){Alerts.revoke(link);link.notices.sync();}
    refresh();
  }
  private void access(){
    try{
      ui.startActivity(new Intent(Settings.ACTION_NOTIFICATION_LISTENER_DETAIL_SETTINGS)
        .putExtra(Settings.EXTRA_NOTIFICATION_LISTENER_COMPONENT_NAME,new ComponentName(ui,Alerts.class).flattenToString()));
    }catch(ActivityNotFoundException|SecurityException e){
      try{ui.startActivity(new Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS));}
      catch(RuntimeException missing){ui.status("Obre Accés a les notificacions als ajustos d’Android i tria Mica Pocket.");}
    }
  }
  private void grant(){
    if(!prefs.contains(Alerts.PEER)){
      if(prefs.getStringSet("allowed",Collections.emptySet()).isEmpty()){choose();return;}
      if(!WakeMirror.allowed(ui)){access();return;}
      if(!link.connected||link.watchLocked){ui.status("Connecta la Mica per Bluetooth i desbloqueja-la.");return;}
    }
    ui.shareWithWatch(false);refresh();
  }
  private void test(){
    if(!link.connected||link.watchLocked||!link.authorized(Alerts.PEER)||!WakeMirror.allowed(ui))return;
    if(link.notices.capable())link.notices.test();
    else link.send("N"+System.currentTimeMillis()/1000+"\tMica Pocket\tNotificació de prova · El Bluetooth funciona.");
    ui.status("Obre Notificacions al rellotge per veure la prova.");
  }
  void refresh(){
    if(closed||message==null||images==null||replies==null||hint==null)return;
    Set<String> selected=prefs.getStringSet("allowed",Collections.emptySet());
    boolean permit=WakeMirror.allowed(ui),authorized=link.authorized(Alerts.PEER);
    boolean sent=permit&&authorized&&!link.watchLocked&&Alerts.listener()!=null;
    boolean quiet=link.settings!=null&&link.settings.quiet;
    String status=selected.isEmpty()?"Primer, tria una o més aplicacions.":!permit?"Falta el permís d’Android.":
       !link.connected?"Connecta la Mica per Bluetooth.":link.watchLocked?"Desbloqueja la Mica.":
       !authorized?"Falta autoritzar aquesta Mica.":!sent?"Esperant el servei d’Android…":
       quiet?"Al rellotge, desactiva No molestis per rebre notificacions.":
       link.notices.capable()?"Actives · Bluetooth · Mica connectada":"Actives · Bluetooth · Notificacions de text";
    message.setText(status);message.setTextColor(sent&&!quiet&&!selected.isEmpty()?MINT:PEACH);
    int gestures=link.settings==null?0:link.settings.gestures;
    String route=gestures==1?"Llisca amunt des de l’esfera.":gestures==2?"Llisca avall des de l’esfera.":
      "Llisca avall des de l’esfera i toca Notificacions.";
    hint.setText(route+" Quan desbloqueges la Mica, s’hi recuperen fins a deu notificacions actives. Per continuar amb la pantalla del mòbil apagada, activa Sempre connectada.");
    if(!selected.equals(summarized)){
      summarized=new HashSet<>(selected);
      List<String> names=new ArrayList<>();
      for(String pkg:selected)names.add(appName(ui.getPackageManager(),pkg));
      names.sort(String.CASE_INSENSITIVE_ORDER);
      int shown=Math.min(3,names.size());
      summary.setText(names.isEmpty()?"Cap aplicació seleccionada.":TextUtils.join(" · ",names.subList(0,shown))+
        (names.size()>shown?" · +"+(names.size()-shown):""));
    }
    apps.setText(selected.isEmpty()?"Tria aplicacions":"Tria aplicacions · "+selected.size());
    access.setText(permit?"Accés d’Android concedit · Revisa":"Dona accés a les notificacions");
    grant.setText(prefs.contains(Alerts.PEER)?authorized?"Retira les notificacions d’aquesta Mica":"Retira l’autorització anterior":"Envia les notificacions a aquesta Mica");
    test.setVisibility(sent&&!quiet&&!selected.isEmpty()?View.VISIBLE:View.GONE);
    for(Switch s:new Switch[]{images,replies}){
      s.setEnabled(prefs.getBoolean("details",false));s.setAlpha(s.isEnabled()?1f:.5f);
    }
  }
  private static final class App {
    final String name,pkg;
    App(String name,String pkg){this.name=name;this.pkg=pkg;}
  }
  private static String appName(PackageManager pm,String pkg){
    try{
      String label=Alerts.clean(pm.getApplicationLabel(pm.getApplicationInfo(pkg,0)),80);
      if(!label.isEmpty())return label;
    }catch(Exception ignored){}
    return pkg;
  }
  private void choose(){
    if(closed||dialog!=null)return;
    Set<String> chosen=new HashSet<>(prefs.getStringSet("allowed",Collections.emptySet()));
    PackageManager pm=ui.getPackageManager();
    List<App> all=new ArrayList<>();
    Set<String> known=new HashSet<>(chosen);
    try{
      for(ResolveInfo info:pm.queryIntentActivities(new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER),0))
        known.add(info.activityInfo.packageName);
      Alerts service=Alerts.listener();
      if(service!=null){
        android.service.notification.StatusBarNotification[] active=service.getActiveNotifications();
        if(active!=null)for(android.service.notification.StatusBarNotification n:active)
          if(n.getUser().equals(android.os.Process.myUserHandle()))known.add(n.getPackageName());
      }
    }catch(RuntimeException ignored){}
    known.remove(ui.getPackageName());
    for(String pkg:known)all.add(new App(appName(pm,pkg),pkg));
    all.sort(Comparator.comparing((App a)->!chosen.contains(a.pkg)).thenComparing(a->a.name,String.CASE_INSENSITIVE_ORDER));
    List<App> rows=new ArrayList<>();
    LinearLayout box=ui.group(LinearLayout.VERTICAL);
    box.setPadding(ui.dp(20),0,ui.dp(20),0);
    EditText query=new EditText(ui);query.setHint("Cerca pel nom o paquet");query.setSingleLine(true);
    query.setSaveEnabled(false);box.addView(query,-1,-2);
    TextView count=new TextView(ui);count.setPadding(0,ui.dp(5),0,ui.dp(5));box.addView(count,-1,-2);
    ListView view=new ListView(ui);
    box.addView(view,new LinearLayout.LayoutParams(-1,ui.dp(415),1));
    BaseAdapter adapter=new BaseAdapter(){
      public int getCount(){return rows.size();}
      public App getItem(int position){return rows.get(position);}
      public long getItemId(int position){return position;}
      public View getView(int i,View recycled,ViewGroup parent){
        CheckBox cell=recycled==null?new CheckBox(ui):(CheckBox)recycled;
        App a=rows.get(i);
        cell.setClickable(false);cell.setFocusable(false);cell.setMinHeight(ui.dp(58));
        cell.setChecked(chosen.contains(a.pkg));cell.setTextSize(15);
        SpannableString label=new SpannableString(a.name+"\n"+a.pkg);
        label.setSpan(new android.text.style.StyleSpan(Typeface.BOLD),0,a.name.length(),0);
        label.setSpan(new android.text.style.RelativeSizeSpan(.78f),a.name.length()+1,label.length(),0);
        cell.setText(label);return cell;
      }
    };
    view.setAdapter(adapter);
    Runnable filter=()->{
      String term=query.getText().toString().trim().toLowerCase(Locale.ROOT);
      rows.clear();
      for(App a:all)if((a.name+"\n"+a.pkg).toLowerCase(Locale.ROOT).contains(term))rows.add(a);
      count.setText((chosen.size()==1?"1 seleccionada":chosen.size()+" seleccionades")+" · "+
        (rows.isEmpty()?"Cap coincidència":rows.size()==1?"1 visible":rows.size()+" visibles"));
      adapter.notifyDataSetChanged();
    };
    view.setOnItemClickListener((v,row,i,id)->{
      String pkg=rows.get(i).pkg;
      if(!chosen.add(pkg))chosen.remove(pkg);
      filter.run();
    });
    query.addTextChangedListener(new TextWatcher(){
      public void beforeTextChanged(CharSequence s,int at,int n,int count){}
      public void onTextChanged(CharSequence s,int at,int old,int n){}
      public void afterTextChanged(Editable s){filter.run();}
    });
    filter.run();
    dialog=new AlertDialog.Builder(ui).setTitle("Tria aplicacions").setView(box)
      .setNegativeButton("Cancel·la",null).setNeutralButton("Cap",null)
      .setPositiveButton("Desa",(d,w)->{
        if(link.authorized(Alerts.PEER))Alerts.revoke(link);
        SharedPreferences.Editor change=prefs.edit().putStringSet("allowed",new HashSet<>(chosen));
        if(chosen.isEmpty())change.remove(Alerts.PEER);
        change.apply();link.notices.sync();refresh();
      }).create();
    dialog.setOnDismissListener(d->dialog=null);
    dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
    dialog.show();
    dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v->{chosen.clear();filter.run();});
  }
  void close(){
    closed=true;
    if(dialog!=null)dialog.dismiss();
  }
}
