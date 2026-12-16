package cat.micaos.pocket;

import android.Manifest;
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.database.Cursor;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.*;
import android.provider.CalendarContract;
import android.provider.Settings;
import android.text.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import java.text.DateFormat;
import java.util.*;
import java.util.concurrent.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;

public final class Main extends Activity {
  static final int PAPER=0xff0c1112,INK=0xffeff8f6,MINT=0xff90ebd1,MUTED=0xff9cb0ae,CARD=0xff182325,DARK=0xff11191b,
    VIOLET=0xffcdb2ff,PEACH=0xffffb36c,RED=0xffffada9;
  static final String[] tabs={"Mica","Xat","Notes","Ajustos"};
  static final String[] languages={"ca","es","en","it"};
  static final String[] languageNames={"Català","Castellano","English","Italiano"};
  static final String[] categories={"Veu","Reunió","Idea","Somni","Estèreo"};
  private final ExecutorService worker=Executors.newSingleThreadExecutor();
  SharedPreferences prefs;
  Link link;
  private Brain brain;
  private Spoken speech;
  private MediaPlayer player;
  private TextView status;
  private LinearLayout body,nav;
  private ScrollView scroll;
  private File notes,export;
  private final ExecutorService searchWorker=Executors.newSingleThreadExecutor();
  private volatile int searchId;
  private final ArrayList<String[]> remote=new ArrayList<>();
  private final ArrayList<String[]> chat=new ArrayList<>();
  private String draft="",details="";
  private int tab,revision;
  private boolean sending,phoneReply;
  private Future<?> current;
  private EditText composer;
  private Runnable permission;
  private String[] required;
  private boolean voice;
  private LocalAction pendingAction;
  private String actionLang,agendaText;
  private long agendaUntil;
  private boolean allowWeather;
  private int weatherGeneration;
  private String styleSent;
  private AlertDialog editor;
  private final Runnable styleTimeout=()->{
    styleSent=null;status("Sense confirmació. Desbloqueja la Mica i torna-hi.");
  };
  private void requestProfile(String message) {
    if(!link.connected){status("Primer connecta el rellotge.");return;}
    timer.removeCallbacks(styleTimeout);
    styleSent=message;
    status("Esperant la resposta del rellotge…");
    link.send(message);
    timer.postDelayed(styleTimeout,8000);
  }
  void profile(Appearance current) {
    if(isDestroyed()||isFinishing()||styleSent==null)return;
    timer.removeCallbacks(styleTimeout);
    String expected=styleSent;styleSent=null;
    if(!expected.equals("H?")){
      status(expected.equals(current.packet())?"Canvis aplicats al rellotge.":"El rellotge ha retornat uns altres ajustos.");
      return;
    }
    status("Ajustos rebuts de "+current.name);
    showProfile(current);
  }
  void showProfile(Appearance current) {
    if(editor!=null)editor.dismiss();
    ScrollView container=new ScrollView(this);
    LinearLayout p=group(LinearLayout.VERTICAL);
    p.setBackgroundColor(PAPER);p.setPadding(dp(20),dp(10),dp(20),dp(16));
    container.addView(p);
    tag(p,"NOM",MINT);
    EditText name=input(p,"Ex. Mica",current.name,1);
    tag(p,"PERSONATGE",MINT);
    Spinner style=select(p,new String[]{"Halo","Píxel"},current.pixel);
    tag(p,"COLOR",MINT);
    Spinner color=select(p,new String[]{"Menta","Préssec","Cel","Corall","Lila"},current.color);
    tag(p,"ESFERA",MINT);
    Spinner face=select(p,new String[]{"Mica","Halo","Analògica","Matriu"},current.face);
    tag(p,"IDIOMA DEL RELLOTGE",MINT);
    Spinner language=select(p,new String[]{"English","Castellano","Català","Italiano"},current.language);
    editor=new AlertDialog.Builder(this).setTitle("Personalitza la Mica").setView(container)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Aplica al rellotge",null).show();
    editor.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
      String message=new Appearance(style.getSelectedItemPosition(),color.getSelectedItemPosition(),
        face.getSelectedItemPosition(),language.getSelectedItemPosition(),name.getText().toString()).packet();
      if(message==null){
        name.setError("Tria un nom curt amb lletres, números o signes del teclat.");
        name.requestFocus();return;
      }
      requestProfile(message);editor.dismiss();
    });
    editor.setOnDismissListener(d->{if(d==editor)editor=null;});
  }
  void resetPhone(){
    timer.removeCallbacks(styleTimeout);styleSent=null;
    if(editor!=null)editor.dismiss();
    weatherGeneration++;allowWeather=false;agendaText=null;agendaUntil=0;
  }
  void forecast(String request){
    if(request.equals("?")){status("Activa la previsió a Inici.");return;}
    if(request.equals("-")){allowWeather=false;status("Configura el municipi al rellotge.");if(tab==0)show(0);return;}
    if(!allowWeather)return;
    int key=++weatherGeneration;
    worker.submit(()->{
      String result;
      try{result=Weather.fetch(request);}
      catch(Exception e){result="W!";}
      final String outgoing=result;
      runOnUiThread(()->{
        if(isDestroyed()||key!=weatherGeneration||!link.connected||!allowWeather)return;
        link.send(outgoing);
        status(outgoing.equals("W!")?"Revisa la connexió amb Open-Meteo.":"Previsió a la cua d’enviament.");
      });
    });
  }
  private AlertDialog choice;
  private final Handler timer=new Handler(Looper.getMainLooper());
  private final Runnable expireChoice=()->{
    if(pendingAction!=null)decision(pendingAction.nonce+"-",voice);
  };
  private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
  private GradientDrawable shape(int color,int radius){
    GradientDrawable bg=new GradientDrawable();bg.setColor(color);bg.setCornerRadius(dp(radius));return bg;
  }
  private LinearLayout group(int axis){
    LinearLayout l=new LinearLayout(this);l.setOrientation(axis);l.setGravity(Gravity.CENTER_VERTICAL);return l;
  }
  private <T extends View>T put(LinearLayout parent,T child,int margin){
    boolean row=parent.getOrientation()==LinearLayout.HORIZONTAL;
    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(row?0:-1,-2,row?1:0);
    if(row)lp.leftMargin=dp(parent.getChildCount()==0?0:margin);else lp.topMargin=dp(margin);
    parent.addView(child,lp);return child;
  }
  private LinearLayout row(LinearLayout p){return put(p,group(LinearLayout.HORIZONTAL),4);}
  private LinearLayout card(){
    LinearLayout pane=put(body,group(LinearLayout.VERTICAL),14);
    pane.setPadding(dp(18),dp(13),dp(18),dp(18));pane.setBackground(shape(CARD,22));
    return pane;
  }
  private TextView label(LinearLayout p,String text,int size,int color){
    TextView t=put(p,new TextView(this),5);
    t.setText(text);t.setTextColor(color);t.setTextSize(size);t.setLineSpacing(0,1.08f);
    if(size>=19)t.setTypeface(Typeface.create("sans-serif-medium",0));
    return t;
  }
  private TextView tag(LinearLayout p,String text,int color){
    TextView t=label(p,text,12,color);t.setTypeface(Typeface.MONOSPACE);t.setLetterSpacing(.075f);return t;
  }
  private void title(String s,String h){label(body,s,29,INK);label(body,h,15,MUTED);}
  private Button button(LinearLayout p,String s,int color,Runnable clicked){
    Button b=put(p,new Button(this),9);
    b.setBackground(shape(color==MINT?MINT:color==RED?0xff3d2429:0xff27383a,16));
    b.setTextColor(color==MINT?PAPER:color);b.setTextSize(15);b.setAllCaps(false);
    b.setMinHeight(dp(50));b.setMinimumHeight(dp(50));b.setGravity(Gravity.CENTER);
    b.setPadding(dp(8),dp(8),dp(8),dp(8));b.setText(s);b.setStateListAnimator(null);
    b.setOnClickListener(v->clicked.run());return b;
  }
  private EditText input(LinearLayout p,String hint,String value,int lines){
    EditText e=put(p,new EditText(this),9);
    e.setTextSize(16);e.setTextColor(INK);e.setHintTextColor(MUTED);e.setHint(hint);
    e.setBackground(shape(DARK,12));e.setPadding(dp(12),dp(11),dp(12),dp(11));
    e.setSaveEnabled(false);e.setMinHeight(dp(49));e.setMinLines(lines);
    if(lines==1)e.setSingleLine(true);else e.setGravity(Gravity.TOP|Gravity.START);
    e.setText(value);e.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    return e;
  }
  private Spinner select(LinearLayout p,String[] choices,int choice){
    Spinner s=put(p,new Spinner(this),7);
    ArrayAdapter<String> a=new ArrayAdapter<>(this,android.R.layout.simple_spinner_item,choices);
    a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
    s.setAdapter(a);s.setSelection(choice);s.setMinimumHeight(dp(50));return s;
  }
  private CheckBox toggle(LinearLayout p,String name,String key,boolean def){
    CheckBox b=put(p,new CheckBox(this),3);
    b.setText(name);b.setTextSize(15);b.setTextColor(INK);b.setMinHeight(dp(46));
    b.setChecked(prefs.getBoolean(key,def));
    b.setOnCheckedChangeListener((v,checked)->prefs.edit().putBoolean(key,checked).apply());
    return b;
  }
  void dialog(String title,String message,String action,Runnable yes){
    new AlertDialog.Builder(this).setTitle(title).setMessage(message).setNegativeButton("Cancel·la",null)
      .setPositiveButton(action,(d,w)->yes.run()).show();
  }
  private void edit(String title,String key){
    LinearLayout p=group(LinearLayout.VERTICAL);p.setPadding(dp(22),0,dp(22),0);
    EditText e=input(p,"Escriu aquí",prefs.getString(key,""),5);
    e.setMaxLines(10);e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(8000)});
    new AlertDialog.Builder(this).setTitle(title).setView(p).setNegativeButton("Cancel·la",null)
      .setPositiveButton("Desa",(d,w)->{prefs.edit().putString(key,e.getText().toString().trim()).apply();show(tab);}).show();
  }
  @Override public void onCreate(Bundle state){
    super.onCreate(state);
    prefs=getSharedPreferences("private",MODE_PRIVATE);
    notes=new File(getFilesDir(),"notes");notes.mkdirs();
    for(File f:Objects.requireNonNull(getCacheDir().listFiles()))if(f.getName().endsWith(".part")||
      f.getName().startsWith("mica-say-"))f.delete();
    brain=new Brain(prefs);speech=new Spoken(this);link=new Link(this);Alerts.bind(link);
    LinearLayout root=group(LinearLayout.VERTICAL);root.setBackgroundColor(PAPER);
    getWindow().setDecorFitsSystemWindows(false);
    root.setOnApplyWindowInsetsListener((v,i)->{
      Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
      v.setPadding(in.left,in.top,in.right,in.bottom);return i;
    });
    LinearLayout mast=put(root,group(LinearLayout.HORIZONTAL),0);
    mast.setPadding(dp(20),dp(9),dp(20),dp(8));
    ImageView badge=new ImageView(this);badge.setImageDrawable(getApplicationInfo().loadIcon(getPackageManager()));
    badge.setClipToOutline(true);badge.setBackground(shape(CARD,14));
    mast.addView(badge,dp(47),dp(47));
    LinearLayout brand=put(mast,group(LinearLayout.VERTICAL),12);
    tag(brand,"micaOS    /    POCKET",MINT);
    status=label(brand,"Sense connexió",14,INK);
    status.setMaxLines(2);status.setEllipsize(TextUtils.TruncateAt.END);
    status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    scroll=new ScrollView(this);
    root.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
    body=group(LinearLayout.VERTICAL);body.setPadding(dp(18),dp(10),dp(18),dp(22));scroll.addView(body);
    nav=put(root,group(LinearLayout.HORIZONTAL),0);nav.setPadding(dp(12),0,dp(12),dp(10));
    nav.setBackgroundColor(PAPER);
    getOnBackInvokedDispatcher().registerOnBackInvokedCallback(android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,()->{
      if(!details.isEmpty()){details="";stopPlayer();show(2);}
      else if(tab!=0)show(0);
      else moveTaskToBack(true);
    });
    setContentView(root);show(0);
  }
  void status(String s){if(!isDestroyed()){status.setText(s);status.setTextColor(link.connected?MINT:INK);}}
  private String language(){return languages[prefs.getInt("lang",0)];}
  private void show(int i){
    if(isDestroyed())return;
    searchId++;
    if(composer!=null){draft=composer.getText().toString();composer=null;}
    if(tab!=i){details="";stopPlayer();}
    tab=i;body.removeAllViews();nav.removeAllViews();
    for(int k=0;k<tabs.length;k++){
      final int j=k;Button b=button(nav,tabs[k],k==tab?MINT:MUTED,()->{details="";show(j);});
      b.setTextSize(14);b.setSelected(k==tab);b.setPadding(dp(2),dp(9),dp(2),dp(9));
    }
    if(i==0)home();else if(i==1)chat();else if(i==2)library();else settings();
    scroll.post(()->{if(tab==1&&chat.size()>1)scroll.fullScroll(View.FOCUS_DOWN);else scroll.scrollTo(0,0);});
  }
  private void authorize(String[] perms,Runnable action){
    for(String p:perms)if(checkSelfPermission(p)!=PackageManager.PERMISSION_GRANTED){
      required=perms;permission=action;requestPermissions(perms,7);return;
    }
    action.run();
  }
  @Override public void onRequestPermissionsResult(int code,String[] p,int[] grant){
    super.onRequestPermissionsResult(code,p,grant);
    if(code==9){record();return;}
    if(code!=7||permission==null)return;
    Runnable after=permission;permission=null;
    for(String name:required)if(checkSelfPermission(name)!=PackageManager.PERMISSION_GRANTED){
      status("Sense permís. Revisa els ajustos d’Android.");if(tab==3)show(3);return;
    }
    after.run();
  }
  private void home(){
    Calendar c=Calendar.getInstance();
    int hour=c.get(Calendar.HOUR_OF_DAY);
    title(hour<12?"Bon dia":hour<20?"Bona tarda":"Bona nit",DateFormat.getDateInstance(DateFormat.FULL,Locale.forLanguageTag("ca")).format(c.getTime()));
    LinearLayout device=card();
    tag(device,"01   CONNEXIÓ",MINT);
    label(device,"Mica al canell",23,INK);
    label(device,"A la Mica, obre Bluetooth i toca Connecta. Escriu aquí el PIN de sis xifres quan Android te’l demani.",15,MUTED);
    LinearLayout controls=row(device);
    button(controls,"Connecta",MINT,()->authorize(new String[]{Manifest.permission.BLUETOOTH_SCAN,Manifest.permission.BLUETOOTH_CONNECT},link::start));
    button(controls,"Desconnecta",INK,()->link.close("Desconnectada"));
    button(device,"Personalitza la Mica",INK,()->requestProfile("H?"));
    LinearLayout today=card();
    tag(today,"02   AVUI",PEACH);
    label(today,"Agenda de les pròximes 24 h",20,INK);
    label(today,"Envia només l’hora, el títol i el lloc dels pròxims deu actes. S’esborren en desconnectar.",15,MUTED);
    button(today,"Envia l’agenda",INK,()->{
      if(!link.connected){status("Connecta la Mica per enviar l’agenda.");return;}
      authorize(new String[]{Manifest.permission.READ_CALENDAR},this::calendar);
    });
    String event=prefs.getString("event","");
    if(!event.isEmpty()){
      label(today,event,17,INK);
      button(today,"Descarta l’esborrany",INK,()->{prefs.edit().remove("event").apply();show(0);});
    }
    button(today,event.isEmpty()?"Crea un acte o recordatori":"Revisa la cita al calendari",INK,()->{
      Intent create=new Intent(Intent.ACTION_INSERT).setData(CalendarContract.Events.CONTENT_URI);
      if(!event.isEmpty())create.putExtra(CalendarContract.Events.TITLE,event);
      try{startActivity(create);}catch(ActivityNotFoundException e){status("No hi ha cap calendari disponible.");}
    });
    button(today,allowWeather?"Atura la previsió per Bluetooth":"Temps amb Open-Meteo",INK,()->{
      if(!link.connected){status("Primer connecta el rellotge.");return;}
      if(allowWeather){
        allowWeather=false;weatherGeneration++;link.send("W-");show(0);
      }else dialog("Temps al rellotge","Durant aquesta connexió, envia a Open-Meteo les coordenades del municipi que has triat a la Mica. No cal accedir a la ubicació del telèfon.","Activa",()->{
        if(link.connected){allowWeather=true;link.send("W+");show(0);}
      });
    });
    LinearLayout memory=card();
    tag(memory,"03   MEMÒRIA LOCAL",VIOLET);
    label(memory,"Les teves llistes",21,INK);
    lists(memory,"Compra","shopping");lists(memory,"Recordatoris","reminders");lists(memory,"Diari","diary");
    label(memory,"Només es desen en aquest mòbil. Per rebre una alerta, crea un acte al calendari.",14,MUTED);
  }
  private void lists(LinearLayout box,String title,String key){
    button(box,"Edita · "+title,INK,()->edit(title,key));
    String text=prefs.getString(key,"");
    if(!text.isEmpty())label(box,text,16,INK).setTextIsSelectable(true);
  }
  private void calendar(){
    long start=System.currentTimeMillis();
    Calendar midnight=Calendar.getInstance();midnight.add(Calendar.DATE,1);midnight.set(Calendar.HOUR_OF_DAY,0);
    midnight.set(Calendar.MINUTE,0);midnight.set(Calendar.SECOND,0);midnight.set(Calendar.MILLISECOND,0);
    worker.execute(()->{
      ArrayList<String> items=new ArrayList<>(),today=new ArrayList<>();
      try(Cursor c=CalendarContract.Instances.query(getContentResolver(),
            new String[]{CalendarContract.Instances.BEGIN,CalendarContract.Instances.TITLE,CalendarContract.Instances.EVENT_LOCATION},
            start,start+86400000L)){
        if(c==null)throw new IOException();
        while(c.moveToNext()&&items.size()<10){
          String name=Alerts.clean(c.getString(1),36),where=Alerts.clean(c.getString(2),60);
          if(c.getLong(0)<midnight.getTimeInMillis())today.add(
            DateFormat.getTimeInstance(DateFormat.SHORT).format(new Date(c.getLong(0)))+" "+name);
          items.add("E"+c.getLong(0)/1000+"\t"+(name.isEmpty()?"Acte":name)+"\t"+where);
        }
        runOnUiThread(()->{
          if(!link.connected)return;
          agendaText=String.join(", ",today);agendaUntil=midnight.getTimeInMillis();
          link.send("C");for(String event:items)link.send(event);
          status(items.size()+" actes a la cua d’enviament.");
        });
      }catch(Exception e){runOnUiThread(()->status("No s’ha pogut llegir el calendari."));}
    });
  }
  private void chat(){
    int index=prefs.getInt("provider",0);
    title("Parla amb la Mica",index==0?"Ordres locals actives. Prova «Afegeix llet a la llista de la compra».":Brain.providers[index]+"   ·   "+prefs.getString("model",""));
    if(index==0)button(body,"Configura l’assistent",MINT,()->show(3));
    if(!chat.isEmpty()){
      button(body,"Esborra la conversa",INK,()->{cancelSpeech();chat.clear();show(1);});
      for(String[] pair:chat){
        LinearLayout paper=card();
        tag(paper,pair.length>3?"CONSULTA DE NOTES":pair.length>2?"NOMÉS EN AQUEST MÒBIL":"TU",MUTED);
        label(paper,pair[0],16,INK).setTextIsSelectable(true);
        tag(paper,"MICA",MINT);
        label(paper,pair[1],17,INK).setTextIsSelectable(true);
        for(int i=3;i<pair.length;i++){
          File source=new File(notes,pair[i]);
          if(source.isFile())button(paper,"Obre ["+pair[i]+"]",VIOLET,()->{details=source.getName();tab=2;show(2);});
          else label(paper,"Nota eliminada",14,MUTED);
        }
        button(paper,"Al diari",INK,()->{
          String before=prefs.getString("diary","");
          String entry=DateFormat.getDateTimeInstance().format(new Date())+"\n"+pair[0]+"\n"+pair[1];
          if(before.length()+entry.length()>7998){status("El diari és ple. Edita’l per continuar.");return;}
          prefs.edit().putString("diary",entry+"\n\n"+before).apply();status("Desat al diari.");
        });
      }
    }
    LinearLayout compose=card();
    tag(compose,sending?"PENSANT…":"TORN NOU",MINT);
    composer=input(compose,"Què vols saber?",draft,2);
    composer.setFilters(new InputFilter[]{new InputFilter.LengthFilter(8000)});
    LinearLayout actions=row(compose);
    button(actions,"Dicta",INK,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->recognize(null,language(),false)));
    if(sending)button(actions,"Atura",RED,()->{cancelSpeech();show(1);});
    else button(actions,"Envia",MINT,()->{
      String text=composer.getText().toString().trim();
      if(text.isEmpty())return;
      ask(text,text,language(),false,false);
    });
    if(!sending)button(compose,"Parla i envia",INK,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
      if(Capture.active){status("Atura primer la gravació.");return;}
      stopPlayer();cancelSpeech();
      String lang=language();
      status("Escoltant · S’enviarà el text quan acabis.");
      speech.recognize(null,lang,text->ask(text,text,lang,false,false,true));
    }));
    label(compose,"El xat és temporal. S’envien el missatge i fins a quatre torns anteriors. La memòria és opcional.",14,MUTED);
  }
  private boolean watchInput;
  void cancelSpeech(){
    watchInput=false;
    revision++;
    timer.removeCallbacks(expireChoice);pendingAction=null;
    if(choice!=null){choice.dismiss();choice=null;}
    if(current!=null)current.cancel(true);
    current=null;sending=false;voice=false;phoneReply=false;
    brain.cancel();speech.cancel();
  }
  void endSpeech(String reason){
    status(reason);
    if(link.connected&&voice)link.send("D");
    voice=false;
  }
  void speechError(){
    if(voice&&link.connected)link.send("AVeu local no disponible");
    endSpeech("No s’ha reconegut la veu. Comprova l’idioma local i l’entrada d’àudio.");
  }
  private boolean voiceAllowed(){
    return prefs.getBoolean("voice",false) &&
      checkSelfPermission(Manifest.permission.RECORD_AUDIO)==PackageManager.PERMISSION_GRANTED;
  }
  void startListening(String language){
    cancelSpeech();
    if(Capture.active||!voiceAllowed())return;
    watchInput=true;
    String selected=Arrays.asList(languages).contains(language)?language:language();
    speech.begin(selected,text->{
      if(link.connected && voiceAllowed())link.preview(text);
    });
  }
  void listen(byte[] block){speech.audio(block);}
  void recognize(byte[] audio,String language,boolean reply){
    if(reply && !watchInput && !Capture.active && voiceAllowed()){
      link.send("ATorn cancel·lat");link.send("D");return;
    }
    boolean early=reply&&speech.streaming()&&voiceAllowed()&&!Capture.active;
    watchInput=false;
    if(!early)cancelSpeech();
    voice=reply;
    if(Capture.active){
      if(reply)link.send("AEstàs gravant al mòbil");
      endSpeech("Atura primer la gravació.");return;
    }
    if(reply&&!voiceAllowed()){
      link.send("AActiva la veu a l’app");endSpeech("Activa la veu del canell a Ajustos.");return;
    }
    if(!Arrays.asList(languages).contains(language))language=language();
    final String selected=language;
    status("Escoltant en local…");
    if(early){
      speech.finish(audio,language,text->{
        if(!voiceAllowed()||!link.connected){endSpeech("Torn cancel·lat.");return;}
        link.send("A"+Alerts.clean(text,110));ask(text,text,selected,true,false);
      });
      return;
    }
    speech.recognize(audio,language,text->{
      if(reply){link.send("A"+Alerts.clean(text,110));ask(text,text,selected,true,false);}
      else{
        if(composer!=null)composer.setText(text);
        else draft=text;
        status("Revisa el text abans d’enviar-lo.");
      }
    });
  }
  private void local(LocalAction action,String language,boolean fromWatch){
    if(composer!=null)composer.setText("");
    draft="";
    if(!action.writes()){
      String result;
      switch(action.kind){
        case "s":result=prefs.getString("shopping","");break;
        case "r":result=prefs.getString("reminders","");break;
        case "a":result=System.currentTimeMillis()<agendaUntil&&agendaText!=null?agendaText:LocalAction.say("a",language);break;
        default:result=LocalAction.say(action.kind,language);
      }
      localResult(result.trim().isEmpty()?LocalAction.say("n",language):result,language,fromWatch);
      return;
    }
    if(!fromWatch&&action.kind.equals("B")){
      localResult(LocalAction.say("u",language),language,false);return;
    }
    if(!fromWatch&&action.kind.equals("T")){
      localResult(LocalAction.say("w",language),language,false);return;
    }
    pendingAction=action;actionLang=language;sending=true;
    timer.postDelayed(expireChoice,48000);
    if(fromWatch){
      link.send(action.wire());status("Confirma l’acció al rellotge.");
    } else {
      String title;
      switch(action.kind){
        case "S":title="Afegeix a la compra";break;
        case "D":title="Escriu al diari";break;
        case "R":title="Crea un recordatori";break;
        case "E":title="Prepara una cita";break;
        default:title="Desa a la memòria local";
      }
      choice=new AlertDialog.Builder(this).setTitle(title).setMessage(action.value)
        .setPositiveButton("Confirma",(d,w)->decision(action.nonce+"+",false))
        .setNegativeButton("Cancel·la",(d,w)->decision(action.nonce+"-",false))
        .setOnCancelListener(d->decision(action.nonce+"-",false)).show();
    }
  }
  void decision(String wire,boolean fromWatch){
    LocalAction a=pendingAction;
    if(a==null||fromWatch!=voice||!(wire.equals(a.nonce+"+")||wire.equals(a.nonce+"-")||wire.equals(a.nonce+"!")))return;
    timer.removeCallbacks(expireChoice);pendingAction=null;
    if(choice!=null){choice.dismiss();choice=null;}
    String result=wire.endsWith("!")?(a.kind.equals("B")?"f":"!"):"-";
    if(wire.endsWith("+")){
      result=a.kind;
      if(!a.kind.equals("T")&&!a.kind.equals("B")){
        String key=a.kind.equals("R")?"reminders":a.kind.equals("D")?"diary":a.kind.equals("S")?"shopping":a.kind.equals("M")?"memory":"event";
        String prior=prefs.getString(key,"").trim();
        String value=a.kind.equals("D")?DateFormat.getDateTimeInstance().format(new Date())+" · "+a.value:a.value;
        String next=prior.isEmpty()||a.kind.equals("E")?value:prior+"\n"+value;
        SharedPreferences.Editor change=prefs.edit().putString(key,next);
        if(a.kind.equals("M"))change.putBoolean("remember",false);
        if(next.length()>8000||!change.commit())result="!";
        else if(a.kind.equals("E"))show(0);
      }
    }
    localResult(LocalAction.say(result,actionLang),actionLang,fromWatch);
  }
  private void localResult(String value,String language,boolean reply){
    sending=false;
    // Private receipts and list contents are excluded from model context.
    chat.add(new String[]{"Acció local",value,"local"});
    if(chat.size()>24)chat.remove(0);
    if(tab==1||tab==0)show(tab);
    status("Acció local");
    if(phoneReply && prefs.getBoolean("read",true))speech.readHere(value,language);
    if(reply&&link.connected){
      link.reply(value);
      if(prefs.getBoolean("read",true))speech.read(Alerts.clean(value,900),language);
      else endSpeech("Resposta local en text");
    }
  }
  private void ask(String question,String caption,String language,boolean reply,boolean note){
    ask(question,caption,language,reply,note,false);
  }
  private void ask(String question,String caption,String language,boolean reply,boolean note,boolean aloud){
    cancelSpeech();
    voice=reply;phoneReply=aloud;
    if(!note){
      LocalAction action=LocalAction.parse(question);
      if(action!=null){local(action,language,reply);return;}
    }
    int index=prefs.getInt("provider",0);
    if(index==0){
      if(reply)link.send("AConfigura la IA a l’app");
      endSpeech("Configura un assistent a Ajustos.");return;
    }
    final int ticket=revision;
    sending=true;
    if(reply)link.send("APensant…");
    status("Esperant "+Brain.providers[index]+"…");
    JSONArray history=new JSONArray();
    if(!note){
      for(int i=Math.max(0,chat.size()-4);i<chat.size();i++){
        try{
          String[] pair=chat.get(i);
          if(pair.length>2)continue;
          history.put(new JSONObject().put("role","user").put("content",pair[0]));
          history.put(new JSONObject().put("role","assistant").put("content",pair[1]));
        }catch(JSONException ignored){}
      }
    }
    String memory=prefs.getBoolean("remember",false)?prefs.getString("memory",""):"";
    if(tab==1)show(1);
    current=worker.submit(()->{
      try{
        String result=brain.ask(question,memory,history,Spoken.locale(language).getDisplayLanguage(Locale.ENGLISH));
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;chat.add(new String[]{caption,result});
          if(chat.size()>24)chat.remove(0);
          if(composer!=null&&composer.getText().toString().trim().equals(question))composer.setText("");
          if(note||tab==1)show(1);
          status("Resposta rebuda · "+Brain.providers[index]);
          if(phoneReply && prefs.getBoolean("read",true))speech.readHere(result,language);
          if(reply&&link.connected){
            link.reply(result);
            if(prefs.getBoolean("read",true))speech.read(result,language);
            else endSpeech("Resposta rebuda en text");
          }
        });
      }catch(Exception e){
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;
          if(reply&&link.connected)link.send("AComprova la IA al mòbil");
          endSpeech(e instanceof IllegalArgumentException&&e.getMessage()!=null&&e.getMessage().startsWith("Resposta HTTP")?
            e.getMessage():"No hi ha resposta. Revisa la xarxa, el certificat i el model.");
          if(tab==1)show(1);
        });
      }
    });
  }

  private void settings(){
    title("Ajustos","Tria on es processa el text. L’àudio es queda al mòbil i a la Mica.");
    LinearLayout ai=card();
    tag(ai,"ASSISTENT",MINT);
    int index=prefs.getInt("provider",0);
    Spinner provider=select(ai,Brain.providers,index);
    EditText endpoint=input(ai,"https://…/v1/chat/completions",prefs.getString("url",""),1);
    endpoint.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_URI);
    EditText model=input(ai,"Identificador del model",prefs.getString("model",""),1);
    EditText api=input(ai,prefs.contains("key")?"Clau desada · deixa en blanc per conservar-la":"Clau d’accés (si cal)","",1);
    api.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_PASSWORD);
    TextView explain=label(ai,"",14,MUTED);
    provider.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
      public void onNothingSelected(AdapterView<?> v){}
      public void onItemSelected(AdapterView<?> parent,View v,int which,long id){
        boolean same=which==prefs.getInt("provider",0);
        endpoint.setEnabled(which==1||which==5);
        endpoint.setText(same?prefs.getString("url",""):Brain.urls[which]);
        model.setText(same?prefs.getString("model",""):which==1?"openclaw:main":"");
        api.setText("");
        api.setHint(same&&prefs.contains("key")?"Clau desada · deixa en blanc per conservar-la":"Clau d’accés (si cal)");
        for(View field:new View[]{endpoint,model,api})field.setVisibility(which==0?View.GONE:View.VISIBLE);
        explain.setText(which==0?"Desa aquesta opció per esborrar la clau i desactivar les consultes.":
          which==1?"Activa Chat Completions a OpenClaw. Fes servir una passarel·la HTTPS amb permisos limitats. Evita la clau d’administració.":
          "En desar, les consultes s’enviaran a aquest servei. Si canvies de destí caldrà reintroduir la clau.");
      }
    });
    button(ai,"Desa l’assistent",MINT,()->{
      try{
        int which=provider.getSelectedItemPosition();
        String url=Brain.endpoint(which,endpoint.getText().toString());
        String id=model.getText().toString().trim();
        boolean changed=!url.equals(prefs.getString("url",""))||which!=index||!id.equals(prefs.getString("model",""));
        cancelSpeech();brain.save(which,url,id,api.getText().toString().trim());
        if(changed){chat.clear();prefs.edit().putBoolean("remember",false).apply();}
        api.setText("");status("Configuració desada");show(3);
      }catch(IllegalArgumentException ex){status(ex.getMessage());}
       catch(Exception ex){status("Error en desar la clau al dispositiu.");}
    });
    lists(ai,"Memòria de l’assistent","memory");
    toggle(ai,"Inclou la memòria en cada consulta","remember",false);
    LinearLayout audio=card();
    tag(audio,"VEU",VIOLET);
    label(audio,"Android ha de tenir instal·lats el reconeixement i la veu locals. El servei pot ignorar l’entrada externa. Revisa el permís de micròfon.",14,MUTED);
    Spinner language=select(audio,languageNames,prefs.getInt("lang",0));
    language.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
      public void onNothingSelected(AdapterView<?> parent){}
      public void onItemSelected(AdapterView<?> p,View v,int i,long id){prefs.edit().putInt("lang",i).apply();}
    });
    CheckBox watch=toggle(audio,"Envia el dictat del canell a l’assistent","voice",false);
    watch.setOnCheckedChangeListener((v,checked)->{
      prefs.edit().putBoolean("voice",false).apply();
      if(checked)authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->prefs.edit().putBoolean("voice",true).apply());
      else cancelSpeech();
    });
    toggle(audio,"Llegeix les respostes de veu","read",true);
    LinearLayout alerts=card();
    tag(alerts,"AVISOS",PEACH);
    label(alerts,"Android dona accés a les notificacions. Mica només reenvia les aplicacions triades quan està vinculada.",14,MUTED);
    button(alerts,"Tria aplicacions · "+prefs.getStringSet("allowed",Collections.emptySet()).size(),INK,this::chooseApps);
    toggle(alerts,"Mostra el contingut dels avisos","details",false);
    toggle(alerts,"Permet rebutjar trucades compatibles","calls",false);
    button(alerts,"Accés a les notificacions",INK,()->{
      try{startActivity(new Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS));}
      catch(ActivityNotFoundException e){status("Obre els permisos especials d’Android.");}
    });
    label(body,"micaOS Pocket    0.9.0-rc1    ·    Android 13+",13,MUTED);
  }
  private void chooseApps(){
    Intent app=new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER);
    PackageManager pm=getPackageManager();
    TreeMap<String,String> labels=new TreeMap<>(String.CASE_INSENSITIVE_ORDER);
    for(ResolveInfo info:pm.queryIntentActivities(app,0)){
      String pkg=info.activityInfo.packageName;
      if(!pkg.equals(getPackageName()))labels.put(info.loadLabel(pm)+"\n"+pkg,pkg);
    }
    String[] choices=labels.keySet().toArray(new String[0]),pkgs=labels.values().toArray(new String[0]);
    boolean[] chosen=new boolean[pkgs.length];
    Set<String> selected=new HashSet<>(prefs.getStringSet("allowed",Collections.emptySet()));
    for(int i=0;i<chosen.length;i++)chosen[i]=selected.contains(pkgs[i]);
    new AlertDialog.Builder(this).setTitle("Envia només els avisos de…")
      .setMultiChoiceItems(choices,chosen,(d,i,value)->chosen[i]=value)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Desa",(d,w)->{
        selected.clear();
        for(int i=0;i<chosen.length;i++)if(chosen[i])selected.add(pkgs[i]);
        prefs.edit().putStringSet("allowed",selected).apply();
        Alerts.bind(link);show(3);
      }).show();
  }
  void remoteNote(String payload){
    if(payload.equals(".")){
      if(tab==2)show(2);
      status("Notes a la Mica · "+remote.size());return;
    }
    String[] row=payload.split(",");
    if(remote.size()<99&&row.length==4&&row[0].matches("[0-9]{1,10}")&&row[1].matches("[0-9]{1,10}")&&
       row[2].matches("[0-4]")&&row[3].matches("[0-9]{1,10}"))remote.add(row);
  }
  private static boolean validMarks(String data){
    for(String n:data.split("\n",-1))if(!n.isEmpty()&&!n.matches("[0-9]{1,8}"))return false;
    return !data.trim().isEmpty()&&!data.contains("\n\n")&&!data.startsWith("\n");
  }
  void importNote(File pending,String extension,String markers)throws IOException{
    File audio=new File(notes,System.currentTimeMillis()+"."+extension);
    if(audio.exists()||!pending.renameTo(audio))throw new IOException();
    if(!markers.isEmpty()&&validMarks(markers))Files.write(side(audio,".marks").toPath(),markers.getBytes(UTF_8));
    status("Nota desada al mòbil");details=audio.getName();show(2);
  }
  private File side(File audio,String suffix){return new File(notes,audio.getName()+suffix);}
  private String textOf(File file){
    try{
      if(file.length()>1600000)return "";
      return new String(Files.readAllBytes(file.toPath()),UTF_8);
    }catch(IOException e){return "";}
  }
  private TextView counter;
  private boolean showedCapture,foregroundOnly;
  private long startingUntil;
  private final Runnable monitor=new Runnable(){
    public void run(){
      if(isDestroyed())return;
      boolean active=Capture.active;
      if(active)startingUntil=0;
      if(!active && Capture.receipt!=null){
        String receipt=Capture.receipt;Capture.receipt=null;startingUntil=0;
        status(receipt);
      }
      boolean recording=active || SystemClock.elapsedRealtime()<startingUntil;
      if(recording!=showedCapture){
        showedCapture=recording;
        if(tab==2&&details.isEmpty())show(2);
      }
      if(recording && counter!=null){
        long seconds=Capture.duration/1000;
        counter.setText(active?String.format(Locale.ROOT,"●  %02d:%02d   ·   %d marques",seconds/60,seconds%60,Capture.marks):"Obrint el micròfon…");
      }
      if(recording)timer.postDelayed(this,300);
    }
  };
  private void checkCapture(){
    timer.removeCallbacks(monitor);timer.post(monitor);
  }
  @Override public void onStart(){
    super.onStart();
    if(!Capture.active && startingUntil==0){
      File[] incomplete=notes.listFiles((d,n)->n.matches("[0-9]+\\.take"));
      if(incomplete!=null)for(File f:incomplete)try{
        if(Take.recover(f)!=null)status("Nota interrompuda recuperada.");
      }catch(IOException e){status("No s’ha pogut recuperar una nota. Comprova l’espai.");}
    }
    checkCapture();
  }
  @Override public void onStop(){
    timer.removeCallbacks(monitor);
    if(foregroundOnly&&!isChangingConfigurations())Capture.finish();
    super.onStop();
  }
  private void record(){
    if(Capture.active||startingUntil>SystemClock.elapsedRealtime())return;
    if(checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){
      status("Cal permís de micròfon.");return;
    }
    stopPlayer();cancelSpeech();
    foregroundOnly=!getSystemService(NotificationManager.class).areNotificationsEnabled();
    try{
      startingUntil=SystemClock.elapsedRealtime()+5000;
      startForegroundService(new Intent(this,Capture.class).setAction("Record"));
      status(foregroundOnly?"En sortir de l’app es desarà la nota.":"Pots bloquejar la pantalla mentre graves.");
      checkCapture();
    }catch(Exception e){startingUntil=0;status("No s’ha pogut començar la gravació.");}
  }
  private void recorder(){
    LinearLayout pane=card();
    tag(pane,"AL MÒBIL",PEACH);
    if(showedCapture){
      counter=label(pane,"Gravant…",20,RED);
      label(pane,foregroundOnly?"La gravació s’atura si surts de l’app.":"Pots aturar-la des de la notificació, també amb la pantalla bloquejada.",15,MUTED);
      LinearLayout controls=row(pane);
      button(controls,"Marca",INK,Capture::mark);
      button(controls,"Desa i atura",RED,Capture::finish);
    }else{
      counter=null;
      label(pane,"Per continuar gravant amb la pantalla bloquejada, permet les notificacions. L’àudio es queda al mòbil.",15,MUTED);
      button(pane,"Grava una nota",MINT,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
        if(checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)==PackageManager.PERMISSION_GRANTED)record();
        else requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},9);
      }));
    }
  }
  private void library(){
    if(!details.isEmpty()){
      File selected=new File(notes,details);
      if(selected.isFile()){reader(selected);return;}
      details="";
    }
    title("Notes de veu","Una biblioteca privada al mòbil");
    recorder();
    if(showedCapture)return;
    LinearLayout sync=card();
    tag(sync,"DES DE LA MICA",MINT);
    label(sync,"A Bluetooth, toca Comparteix les notes. L’accés es tanca al cap de deu minuts. Per a fitxers llargs utilitza el panell web.",15,MUTED);
    button(sync,"Cerca notes al canell",MINT,()->{remote.clear();link.send("L");});
    for(String[] r:remote){
      String name=categories[Integer.parseInt(r[2])]+" · "+Long.parseLong(r[1])/24000+" s · #"+r[0];
      button(sync,"Importa "+name,INK,()->link.send("G"+r[0]));
    }
    button(sync,"Obre un Ogg o WAV del panell",INK,()->{
      Intent open=new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("audio/*").addCategory(Intent.CATEGORY_OPENABLE);
      try{startActivityForResult(open,10);}catch(ActivityNotFoundException e){status("Gestor de fitxers no disponible.");}
    });
    File[] audio=notes.listFiles((dir,n)->n.matches("[0-9]+\\.(ogg|wav)"));
    tag(body,"BIBLIOTECA",VIOLET);
    if(audio==null||audio.length==0){label(body,"Encara no hi ha notes.",16,MUTED);return;}
    Arrays.sort(audio,Collections.reverseOrder());
    ArrayList<File> transcribed=new ArrayList<>();
    for(File f:audio)if(side(f,".txt").length()>0)transcribed.add(f);
    if(transcribed.size()>1)button(body,"Pregunta a diverses notes",VIOLET,()->selectNotes(transcribed));
    EditText filter=input(body,"Cerca títols i transcripcions","",1);
    LinearLayout matches=put(body,group(LinearLayout.VERTICAL),1);
    filter.addTextChangedListener(new TextWatcher(){
      public void beforeTextChanged(CharSequence s,int start,int before,int count){}
      public void afterTextChanged(Editable s){}
      public void onTextChanged(CharSequence s,int start,int before,int count){
        String term=Review.normalized(s.toString().trim());
        final int request=++searchId;
        if(term.isEmpty()){
          for(int i=0;i<matches.getChildCount();i++)matches.getChildAt(i).setVisibility(View.VISIBLE);
          return;
        }
        searchWorker.submit(()->{
          boolean[] found=new boolean[audio.length];
          for(int j=0;j<audio.length;j++){
            if(request!=searchId||Thread.currentThread().isInterrupted())return;
            File f=audio[j];
            found[j]=Review.normalized(textOf(side(f,".name"))+" "+date(f)).contains(term)
              ||Review.normalized(textOf(side(f,".txt"))).contains(term)
              ||Review.normalized(textOf(side(f,".summary"))).contains(term);
          }
          runOnUiThread(()->{
            if(request!=searchId||isDestroyed())return;
            for(int j=0;j<found.length;j++)matches.getChildAt(j).setVisibility(found[j]?View.VISIBLE:View.GONE);
          });
        });
      }
    });
    for(File f:audio){
      String name=textOf(side(f,".name"));
      button(matches,name.isEmpty()?date(f)+"   ·   "+f.length()/1024+" kB":name,INK,()->{details=f.getName();show(2);});
    }
  }
  private String date(File file){
    return DateFormat.getDateTimeInstance(DateFormat.MEDIUM,DateFormat.SHORT,Locale.forLanguageTag("ca")).format(new Date(file.lastModified()));
  }
  private void stopPlayer(){if(player!=null){player.release();player=null;}}
  private void play(File file,int ms){
    stopPlayer();player=new MediaPlayer();MediaPlayer local=player;
    try{
      local.setDataSource(file.getAbsolutePath());
      local.setOnCompletionListener(p->{if(player==p){stopPlayer();status("Reproducció acabada");}});
      local.setOnErrorListener((p,w,e)->{if(player==p){stopPlayer();status("No es pot reproduir la nota.");}return true;});
      local.setOnPreparedListener(p->{if(player==p){if(ms>0)p.seekTo(ms);p.start();status("Reproduint la nota…");}});
      local.prepareAsync();
    }catch(Exception ex){stopPlayer();status("No es pot reproduir la nota.");}
  }
  private void reader(File file){
    button(body,"‹  Totes les notes",INK,()->{stopPlayer();details="";show(2);});
    LinearLayout paper=card();
    tag(paper,"NOTA   ·   "+date(file),MINT);
    EditText title=input(paper,"Títol o categoria",textOf(side(file,".name")),1);
    title.setFilters(new InputFilter[]{new InputFilter.LengthFilter(80)});
    LinearLayout controls=row(paper);
    button(controls,"Escolta",MINT,()->play(file,0));
    button(controls,"Atura",INK,()->{stopPlayer();cancelSpeech();status("Aturat");});
    String marks=textOf(side(file,".marks"));
    if(!marks.isEmpty()){
      tag(paper,"MARCADORS",PEACH);
      String[] times=marks.trim().split("\n");
      button(paper,"Salta a una marca · "+times.length,INK,()->{
        String[] timestrings=new String[times.length];
        for(int i=0;i<times.length;i++){
          long s=Long.parseLong(times[i])/1000;
          timestrings[i]=String.format(Locale.ROOT,"%02d:%02d",s/60,s%60);
        }
        new AlertDialog.Builder(this).setItems(timestrings,(d,i)->play(file,Integer.parseInt(times[i]))).show();
      });
    }
    File transcript=side(file,".txt");
    EditText text=input(paper,"Transcripció editable",textOf(transcript),4);
    text.setMaxLines(15);text.setFilters(new InputFilter[]{new InputFilter.LengthFilter(400000)});
    button(paper,"Transcriu en local",INK,()->authorize(new String[]{Manifest.permission.RECORD_AUDIO},()->{
      stopPlayer();cancelSpeech();status("Transcrivint en local…");
      speech.transcribe(file,language(),words->{
        if(!file.exists())return;
        try{
          if(text.length()==0){
            Files.write(transcript.toPath(),words.getBytes(UTF_8));text.setText(words);status("Transcripció desada.");
          }else dialog("Substitueix el text?","La transcripció actual es conserva fins que premis Desa.","Substitueix",()->text.setText(words));
        }catch(IOException e){status("No s’ha pogut desar la transcripció.");}
      });
    }));
    button(paper,"Desa els canvis",MINT,()->{
      try{
        Files.write(side(file,".name").toPath(),title.getText().toString().trim().getBytes(UTF_8));
        String current=text.getText().toString();
        if(!current.equals(textOf(transcript)))side(file,".summary").delete();
        Files.write(transcript.toPath(),current.getBytes(UTF_8));status("Canvis desats.");
      }catch(IOException e){status("No s’han pogut desar els canvis.");}
    });
    LinearLayout assistant=card();
    tag(assistant,"PREGUNTA A LA NOTA",VIOLET);
    String summary=textOf(side(file,".summary"));
    if(!summary.isEmpty())label(assistant,summary,16,INK).setTextIsSelectable(true);
    label(assistant,"Amb la teva confirmació s’enviarà el text d’aquesta nota a l’assistent configurat.",14,MUTED);
    EditText question=input(assistant,"Pregunta sobre el contingut","",2);
    button(assistant,"Pregunta",INK,()->analyze(new File[]{file},new String[]{text.getText().toString()},question.getText().toString(),false));
    button(assistant,"Resumeix i classifica",INK,()->{
      if(!text.getText().toString().equals(textOf(transcript))){status("Desa els canvis abans de resumir.");return;}
      analyze(new File[]{file},new String[]{text.getText().toString()},"Fes un resum, proposa una categoria i enumera els acords i les tasques, si n’hi ha.",true);
    });
    LinearLayout files=card();
    button(files,"Exporta l’àudio",INK,()->exportFile(file));
    button(files,"Exporta el text desat",INK,()->exportFile(transcript));
    button(files,"Esborra del mòbil",RED,()->dialog("Esborra la còpia local?","S’esborraran l’àudio, els marcadors i el text només del mòbil.","Esborra",()->{
      stopPlayer();cancelSpeech();
      if(!file.delete()){status("No s’ha pogut esborrar.");return;}
      for(String suffix:new String[]{".marks",".txt",".name",".summary"})side(file,suffix).delete();
      details="";show(2);
    }));
  }
  private void selectNotes(ArrayList<File> available) {
    String[] labels=new String[available.size()];
    boolean[] picked=new boolean[labels.length];
    for(int i=0;i<available.size();i++){
      File f=available.get(i);String title=textOf(side(f,".name"));
      labels[i]=(title.isEmpty()?date(f):title)+" ["+f.getName()+"]";
    }
    new AlertDialog.Builder(this).setTitle("Tria fins a quatre notes")
      .setMultiChoiceItems(labels,picked,(d,index,checked)->picked[index]=checked)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Següent",(d,w)->{
        ArrayList<File> chosen=new ArrayList<>();
        for(int i=0;i<available.size();i++)if(picked[i])chosen.add(available.get(i));
        if(chosen.size()<1||chosen.size()>4){status("Selecciona entre una i quatre notes.");return;}
        LinearLayout form=group(LinearLayout.VERTICAL);form.setPadding(dp(20),dp(8),dp(20),dp(10));
        EditText query=input(form,"Què vols comparar?","",3);
        new AlertDialog.Builder(this).setTitle("Compara les notes").setView(form)
          .setNegativeButton("Cancel·la",null).setPositiveButton("Revisa",(item,which)->{
            File[] files=chosen.toArray(new File[0]);
            String[] transcripts=new String[files.length];
            for(int i=0;i<files.length;i++)transcripts[i]=textOf(side(files[i],".txt"));
            analyze(files,transcripts,query.getText().toString(),false);
          }).show();
      }).show();
  }
  private void analyze(File[] files,String[] words,String question,boolean summary){
    int index=prefs.getInt("provider",0);
    if(index==0){status("Tria l’assistent a Ajustos.");return;}
    if(Capture.active){status("Atura primer la gravació.");return;}
    cancelSpeech();stopPlayer();
    final int ticket=revision;
    status("Preparant les fonts al mòbil…");
    current=worker.submit(()->{
      try{
        Review review=new Review(files,words,question,summary);
        String scope=review.partial?"Fragments seleccionats al mòbil":"Text complet";
        String message=scope+" · "+review.size+" caràcters a "+Brain.providers[index]+". "+
          (review.calls>1?"Es faran "+review.calls+" consultes, que poden tenir cost. ":"")+
          "L’àudio, l’historial i la memòria queden fora de la consulta.";
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed()||isFinishing())return;
          dialog(summary?"Resumeix aquesta nota?":"Consulta les notes triades?",message,"Envia",()->{
            if(ticket==revision && prefs.getInt("provider",0)==index)review(review);
          });
        });
      }catch(IllegalArgumentException ex){
        runOnUiThread(()->{if(ticket==revision)status("Cal una transcripció i una pregunta de menys de 900 caràcters.");});
      }
    });
  }
  private void review(Review request){
    cancelSpeech();stopPlayer();
    final int ticket=revision;
    sending=true;
    String lang=Spoken.locale(language()).getDisplayLanguage(Locale.ENGLISH);
    show(1);
    current=worker.submit(()->{
      try{
        String answer=request.run((q,progress)->{
          runOnUiThread(()->{if(ticket==revision)status("Analitzant · "+progress+" de "+request.calls);});
          return brain.ask(q,"",new JSONArray(),lang);
        });
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;
          String[] pair=new String[request.files.length+3];
          pair[0]=request.question;pair[1]=(request.partial?"Resposta sobre fragments seleccionats\n\n":"")+answer;pair[2]="notes";
          for(int i=0;i<request.files.length;i++)pair[i+3]=request.files[i].getName();
          chat.add(pair);
          if(chat.size()>24)chat.remove(0);
          status("Resposta rebuda.");
          if(request.summary){
            File f=request.files[0];
            if(f.exists()&&request.transcripts[0].equals(textOf(side(f,".txt"))))try{
              Files.write(side(f,".summary").toPath(),answer.getBytes(UTF_8));
              status("Resum desat a la nota.");
            }catch(IOException e){status("No s’ha pogut desar el resum.");}
          }
          if(tab==1)show(1);
        });
      }catch(Exception e){
        runOnUiThread(()->{
          if(ticket!=revision||isDestroyed())return;
          sending=false;status("Consulta interrompuda. Revisa la connexió i el model.");if(tab==1)show(1);
        });
      }
    });
  }
  private void exportFile(File file){
    if(!file.exists()){status("Desa la nota abans d’exportar-la.");return;}
    export=file;
    String mime=file.getName().endsWith(".txt")?"text/plain":file.getName().endsWith(".ogg")?"audio/ogg":"audio/wav";
    try{startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType(mime).addCategory(Intent.CATEGORY_OPENABLE)
        .putExtra(Intent.EXTRA_TITLE,"Mica-"+file.getName()),11);}
    catch(ActivityNotFoundException e){status("No hi ha cap gestor de fitxers.");}
  }
  @Override protected void onActivityResult(int requestCode,int resultCode,Intent data){
    super.onActivityResult(requestCode,resultCode,data);
    if(resultCode!=RESULT_OK||data==null||data.getData()==null)return;
    Uri uri=data.getData();
    File selected=export;
    worker.submit(()->{
      File pending=null;
      try{
        if(requestCode==10){
          pending=File.createTempFile("audio-",".part",getCacheDir());
          try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(pending)){
            byte[] buf=new byte[16384];
            for(int n;(n=in.read(buf))!=-1;){
              if(pending.length()+n>400000000L)throw new IOException();
              out.write(buf,0,n);
            }
          }
          String ext;
          try(DataInputStream audio=new DataInputStream(new FileInputStream(pending))){
            int id=audio.readInt();
            if(id==0x4f676753)ext="ogg";else if(id==0x52494646)ext="wav";else throw new IOException();
          }
          File file=pending;
          runOnUiThread(()->{try{importNote(file,ext,"");}catch(IOException e){file.delete();status("Error en importar la nota.");}});
        }else if(requestCode==11&&selected!=null){
          try(OutputStream out=getContentResolver().openOutputStream(uri,"wt")){Files.copy(selected.toPath(),out);}
          runOnUiThread(()->status("Fitxer exportat."));
        }
      }catch(Exception e){
        if(pending!=null)pending.delete();
        runOnUiThread(()->status("Error de fitxer. Comprova l’espai i el format."));
      }
    });
  }
  @Override public void onDestroy(){
    timer.removeCallbacks(monitor);searchWorker.shutdownNow();
    Alerts.bind(null);stopPlayer();link.close("Desconnectada");cancelSpeech();speech.destroy();worker.shutdownNow();
    super.onDestroy();
  }
}
