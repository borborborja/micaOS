package cat.micaos.pocket;

import android.app.*;
import android.content.res.ColorStateList;
import android.graphics.*;
import android.graphics.drawable.*;
import android.view.*;
import android.widget.*;
import static cat.micaos.pocket.Main.*;
import static cat.micaos.pocket.PocketArt.*;

/** Watch controls are separate from the agenda, chat and phone settings.
 * Device state always comes from a report, never a speculative local toggle. */
final class Dashboard {
  private final Main m;
  private final Link link;
  private final DockPanel local;
  private AlertDialog display;
  private LinearLayout displayBody;
  private TextView confirmation;
  private String pending="";
  private String signature="";
  private final Runnable expire=()->{
    pending="";
    if(confirmation!=null){
      confirmation.setText("Sense resposta. Comprova l’enllaç i torna-ho a provar.");
      confirmation.setTextColor(PEACH);
    }
  };
  Dashboard(Main activity){m=activity;link=m.link;local=new DockPanel(m);}
  void dock(){local.open();}
  void dockChanged(){local.refresh();}
  void closeDock(){local.close();}
  boolean editing(){return display!=null || local.editing();}
  private int dp(int value){return m.dp(value);}
  private LinearLayout group(int axis){return m.group(axis);}
  private TextView text(LinearLayout parent,String value,int size,int color){
    TextView t=m.label(parent,value,size,color);
    if(size>=16)t.setTypeface(Typeface.create("sans-serif-medium",0));
    return t;
  }
  private RippleDrawable surface(int color,int radius){
    return new RippleDrawable(ColorStateList.valueOf(0x227de6ca),m.shape(color,radius),m.shape(0xffffffff,radius));
  }
  private void title(LinearLayout layout,String title){
    TextView t=text(layout,title,19,INK);t.setPadding(0,dp(14),0,dp(2));
  }
  private void action(LinearLayout parent,int icon,int color,String title,String subtitle,Runnable act){
    LinearLayout l=m.put(parent,group(LinearLayout.HORIZONTAL),7);
    l.setBackground(surface(CARD,17));l.setMinimumHeight(dp(68));l.setPadding(dp(13),dp(10),dp(12),dp(10));
    l.setClickable(true);l.setFocusable(true);l.setOnClickListener(v->act.run());
    l.setContentDescription(title+(subtitle.isEmpty()?"":". "+subtitle));
    PocketArt symbol=new PocketArt(m,icon,color);
    symbol.setPadding(dp(7),dp(7),dp(7),dp(7));
    FrameLayout tile=new FrameLayout(m);tile.setBackground(m.shape(color&0x16ffffff,13));
    tile.addView(symbol,new FrameLayout.LayoutParams(dp(23),dp(23),Gravity.CENTER));
    l.addView(tile,dp(40),dp(40));
    LinearLayout labels=m.put(l,group(LinearLayout.VERTICAL),13);
    labels.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
    TextView top=text(labels,title,16,INK);
    ((LinearLayout.LayoutParams)top.getLayoutParams()).topMargin=0;
    if(!subtitle.isEmpty()){
      TextView sub=text(labels,subtitle,13,MUTED);
      ((LinearLayout.LayoutParams)sub.getLayoutParams()).topMargin=dp(1);
    }
    l.addView(new PocketArt(m,NEXT,MUTED),dp(19),dp(19));
  }
  private String key(){
    return m.voiceSetup.summary()+"|"+AlertPanel.caption(link)+"|"+(link.installed==null?"":link.installed.title())+"|"+link.summary()+"|"+link.pairingHint+"|"+link.pairingError+"|"+(link.appearance==null?"":link.appearance.packet())+"|"+WristService.keeping(link)+"|"+
      (link.settings==null?"":link.settings.permanent+link.settings.standby()+link.settings.lockLabel())+"|"+m.wakeTitle()+"|"+m.offerCopy()+"|"+m.cableHere+"|"+local.caption();
  }
  void refresh(){
    if(!signature.equals(key()))m.refreshDashboard();
  }
  void build(LinearLayout body){
    signature=key();
    final boolean on=link.connected||link.limited(), working=link.busy(), keeping=WristService.keeping(link);
    boolean upgrade=m.pocketOta&&link.installed!=null&&link.installed.pocketOtaAvailable();
    final WatchSettings w=link.settings;
    boolean narrow=m.narrowText();
    if(m.cableHere){
      LinearLayout cable=m.put(body,group(LinearLayout.VERTICAL),3);
      cable.setBackground(m.shape(0xff16292e,20));cable.setPadding(dp(16),dp(10),dp(16),dp(15));
      TextView label=text(cable,"Cable USB detectat",19,SKY);
      label.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
      text(cable,narrow?"Desbloqueja la Mica.":"Desbloqueja la Mica per instal·lar-hi mascotes, esferes i apps.",15,INK);
      m.button(cable,"Envia contingut per USB",MINT,()->m.openWorkshop("store",true));
      m.button(cable,"Actualització i formatatge",INK,m::openUpdates);
    }
    LinearLayout hero=m.put(body,group(LinearLayout.VERTICAL),3);
    int[] colors={0xff203d39,0xff152e2c,0xff122824};
    GradientDrawable bg=new GradientDrawable(GradientDrawable.Orientation.TL_BR,colors);
    bg.setCornerRadius(dp(26));bg.setStroke(dp(1),0xff2a4842);
    hero.setBackground(bg);hero.setPadding(dp(18),dp(12),dp(18),dp(17));
    LinearLayout device=m.put(hero,group(LinearLayout.HORIZONTAL),0);
    LinearLayout info=m.put(device,group(LinearLayout.VERTICAL),0);
    String name=link.appearance==null?"Mica":link.appearance.name;
    TextView head=text(info,on?name:link.radioOff&&!link.lan.automatic()?"Bluetooth apagat":link.waiting?"Reconnectant…":
        working?(link.pairingHint.isEmpty()?"Cercant…":"Connectant…"):
        !link.pairingError.isEmpty()?"No s’ha connectat":"El teu rellotge",25,INK);
    head.setLetterSpacing(-.025f);head.setMaxLines(2);head.setEllipsize(android.text.TextUtils.TruncateAt.END);
    String note=link.limited()?link.channel()+" · Prem BOOT per desbloquejar. Amb versions anteriors, mantén premut PWR.":on?(link.watchLocked?link.channel()+" · Bloquejat. Pots canviar els ajustos de la pantalla i l’esfera.":"Connectat per "+link.channel()+". Els canvis s’apliquen al rellotge."):
        link.waiting&&link.lan.automatic()?"Cercant per Wi-Fi local o Bluetooth. Comprova que la Mica estigui endollada i a la mateixa xarxa.":
        link.radioOff?"Activa el Bluetooth del mòbil. L’enllaç es reprendrà sol.":
        link.waiting?"Quan torni a ser a prop, la Mica es connectarà sola.":
        !link.pairingHint.isEmpty()?link.pairingHint:
        working?"Acosta la Mica al mòbil i obre Bluetooth al rellotge.":
        !link.pairingError.isEmpty()?link.pairingError:
        "Al rellotge, obre Bluetooth i toca Mostra el PIN Bluetooth o Connecta. Tingues a mà les sis xifres.";
    if(narrow && on && !link.limited() && !link.watchLocked)note="Connectat per "+link.channel()+".";
    text(info,note,14,0xffc1dbd5);
    int side=m.getResources().getConfiguration().screenWidthDp<370?98:125;
    if(!narrow)device.addView(new PocketArt(m,DEVICE,MINT),dp(side),dp(137));
    if(upgrade&&link.connected&&!link.watchLocked&&!link.limited()){
      Button ota=m.button(hero,"Comprova la beta "+UsbFirmware.BETA+" · OTA",MINT,m::checkPocketUpdate);
      ota.setBreakStrategy(android.text.Layout.BREAK_STRATEGY_BALANCED);
    }
    Button connect=m.button(hero,on?"Desconnecta":working?"Cancel·la la connexió":link.lan.automatic()?"Connecta la Mica":"Connecta per Bluetooth",on||working?INK:MINT,()->{
      if(on||working)m.disconnect();else if(link.lan.automatic())link.connectKnown();else m.connect();
    });
    connect.setBackground(surface(on||working?0xff304744:MINT,16));
    connect.setMinHeight(dp(49));connect.setTextSize(16);
    if(!on && (!working || !link.pairingError.isEmpty() || link.waiting || !link.pairingHint.isEmpty()))
      m.button(hero,"Ajuda amb el PIN i l’enllaç",INK,m::repairBluetooth);
    LinearLayout always=m.put(body,group(LinearLayout.HORIZONTAL),10);
    always.setBackground(surface(CARD,18));always.setPadding(dp(16),dp(11),dp(12),dp(15));
    LinearLayout words=m.put(always,group(LinearLayout.VERTICAL),0);
    text(words,"Sempre connectada",17,INK);
    boolean both=on && w!=null && w.permanent && keeping;
    String hint=both?"Connexió activa amb el mòbil bloquejat.":keeping && on && w==null?"Activa al mòbil. Desbloqueja la Mica per parlar.":
      keeping && on?"Pots bloquejar el mòbil. Per mantenir també l’enllaç amb la Mica bloquejada, activa Bluetooth → Sempre actiu al rellotge.":keeping?"Esperant el rellotge vinculat.":
        "Mantén l’enllaç amb el mòbil bloquejat.";
    TextView desc=text(words,hint,13,keeping&&!both?PEACH:MUTED);
    desc.setPadding(0,0,dp(8),0);
    Switch toggle=new Switch(m);
    toggle.setChecked(keeping);toggle.setFocusable(false);toggle.setClickable(false);
    toggle.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
    always.addView(toggle,-2,-2);
    always.setFocusable(true);always.setContentDescription("Sempre connectada. "+hint);
    always.setStateDescription(keeping?"Activa":"Desactivada");
    always.setOnClickListener(v->m.background());
    action(body,WIFI,SKY,"Wi-Fi amb USB",local.caption(),this::dock);
    if(m.offerCopy()){
      LinearLayout card=m.put(body,group(LinearLayout.VERTICAL),10);
      card.setBackground(m.shape(0xff192e2a,18));card.setPadding(dp(15),dp(10),dp(15),dp(14));
      text(card,"Vols restaurar una còpia?",17,INK);
      text(card,(m.cableHere?"USB":link.channel())+" · Tria el fitxer i revisa els canvis.",14,MUTED);
      LinearLayout buttons=m.row(card);
      m.button(buttons,"Ara no",INK,m::dismissCopy);
      m.button(buttons,"Tria un fitxer",MINT,()->m.openBackups(true));
    }
    action(body,BELL,SKY,"Notificacions del mòbil",AlertPanel.caption(link),m::openAlerts);
    action(body,CHAT,MINT,"Assistent i veu",m.voiceSetup.summary(),m::openVoiceSetup);
    title(body,"Contingut");
    action(body,APPS,MINT,"Catàleg","Instal·la per USB, Bluetooth o Wi-Fi",()->m.openWorkshop("store"));
    action(body,FACE,VIOLET,"Taller","Crea i edita mascotes, esferes i apps",()->m.openWorkshop("pets"));
    title(body,"Sistema");
    if(!m.cableHere)action(body,USB,upgrade?MINT:PEACH,"Actualització i formatatge",upgrade?
      "OTA disponible · beta "+UsbFirmware.BETA:link.installed==null?"OTA per Bluetooth o cable USB":
      "Instal·lada "+link.installed.title()+" · OTA i USB",m::openUpdates);
    action(body,NOTES,SKY,"Còpies i restauració","Desa, comparteix o recupera dades",()->m.openBackups(false));
    title(body,"Configura el rellotge");
    action(body,MOON,MINT,"Pantalla i repòs",w==null?"Brillantor i pantalla apagada":w.standby(),this::openDisplay);
    action(body,LOCK,SKY,"Bloqueig de pantalla",w==null?"PIN, patró i temps de bloqueig":w.lockLabel(),this::lockGuide);
    action(body,FACE,VIOLET,"Esfera i aparença","Nom, color, personatge i idioma",()->m.needsWatch(()->m.requestProfile("H?")));
    action(body,WIFI,SKY,"Wi-Fi i punt d’accés","Xarxes i prioritat de connexió",this::wifi);
    action(body,HOME,MINT,"Inici, ginys i menú","Ordena les pàgines i les dreceres",()->workshop("arrange"));
    action(body,APPS,VIOLET,"Apps del rellotge","Configura Casa, Tasques i els ginys",()->workshop("apps"));
    action(body,BELL,PEACH,m.wakeTitle(),"Crea i comparteix alarmes",m::openWake);
    action(body,MOON,PEACH,"Botons i apagada","Obre les dreceres de la Mica",this::buttonsGuide);
  }
  private void lockGuide(){
    WatchSettings w=link.settings;
    String current=w!=null && w.hasSleep?w.lockLabel()+".\n\n":"";
    m.guide("Bloqueig de pantalla",current+
        "A la Mica, obre Ajustos → Bloqueig. Tria un PIN de 6 xifres o uneix almenys 4 punts i repeteix el dibuix.\n\n"+
        "Amb USB beta 4 o posterior, toca Bloqueja en repòs. El bloqueig pot ser immediat o al cap de 5, 10, 15, 20 o 30 minuts. Durant aquest temps, qualsevol persona pot obrir el rellotge.\n\n"+
        "El temps comença quan la pantalla entra sola en repòs. Si la bloqueges a mà o reinicies la Mica, et demanarà el codi de seguida.\n\n"+
        "Per canviar de mètode, treu primer el bloqueig actual. Si oblides el codi, caldrà esborrar les dades locals.");
  }
  private void buttonsGuide(){
    m.guide("Botons i apagada","Amb USB beta 4 o posterior, prem BOOT una vegada per activar la Mica i obrir el PIN o el patró, si en tens. Amb versions anteriors, mantén premut PWR.\n\n"+
        "Per veure l’hora, aixeca el canell. Pots activar o desactivar el gest a Pantalla i repòs.\n\n"+
        "Per apagar, mantén premuts BOOT i PWR alhora. Deixa’ls anar quan aparegui el menú i llisca per apagar. També hi pots entrar des del botó vermell de les dreceres.\n\n"+
        "Amb la Mica desbloquejada, el menú permet bloquejar-la o obrir Bluetooth.");
  }
  private void wifi(){
    new AlertDialog.Builder(m).setTitle("Configura la Wi-Fi")
      .setItems(new String[]{"Xarxes de la Mica","Punt d’accés de la Mica · Sense vincular","Internet des del mòbil","Prioritat de connexió al rellotge","Wi-Fi amb USB · Control local"},(d,i)->{
        if(i==4){dock();return;}
        if(i==0){m.needsWatch(()->workshop("wifi"));return;}
        if(i==3){m.guide("Prioritat de connexió","Al rellotge amb USB beta 3 o posterior, obre Ajustos → Connexions i tria Bluetooth » Wi-Fi o l’ordre invers. Amb Quan calgui estalvies bateria.\n\nDesa fins a cinc xarxes de 2,4 GHz a Wi-Fi. Android no comparteix les claus amb Pocket. Per recuperar el Bluetooth amb l’app en segon pla, activa Sempre connectada.");return;}
        if(i==2){m.guide("Comparteix internet","Activa el punt d’accés del mòbil a 2,4 GHz. Al rellotge obre Ajustos → Wi-Fi → Cerca xarxes, tria la xarxa del mòbil i escriu la clau. No cal Bluetooth.");return;}
        new AlertDialog.Builder(m).setTitle("Sense Bluetooth")
          .setMessage("1. Al rellotge, obre Apps → Panell web.\n\n2. Escaneja el primer QR amb la càmera del mòbil i mantén la connexió encara que no hi hagi internet.\n\n3. Toca el QR del rellotge i escaneja el segon, o obre http://192.168.4.1 al navegador. Escriu el PIN del rellotge.")
          .setNegativeButton("Tanca",null).setPositiveButton("Obre la Wi-Fi",(a,b)->{
            try{m.startActivity(new android.content.Intent(android.provider.Settings.ACTION_WIFI_SETTINGS));}
            catch(android.content.ActivityNotFoundException e){m.status("Obre els ajustos de Wi-Fi del mòbil.");}
          }).show();
      }).setNegativeButton("Tanca",null).show();
  }
  private void workshop(String page){
    if(link.watchLocked)m.guide("Desbloqueja la Mica","Prem BOOT i desbloqueja el rellotge per gestionar les xarxes, l’inici o les apps. Amb versions anteriors, mantén premut PWR.");
    else m.openWorkshop(page);
  }
  private void openDisplay(){
    m.needsWatch(()->{
      if(link.settings==null){
        new AlertDialog.Builder(m).setTitle("Actualitza el rellotge")
          .setMessage("Aquesta Mica encara no ha enviat els ajustos de pantalla. Si tens la RC15, instal·la la versió de prova amb un cable USB.")
          .setPositiveButton("Actualització i formatatge",(d,w)->m.openUpdates()).setNegativeButton("Tanca",null).show();
        return;
      }
      ScrollView scroller=new ScrollView(m);
      displayBody=group(LinearLayout.VERTICAL);displayBody.setPadding(dp(17),0,dp(17),dp(18));
      scroller.addView(displayBody);
      display=new AlertDialog.Builder(m).setTitle("Pantalla i repòs").setView(scroller).setPositiveButton("Fet",null).create();
      display.setOnDismissListener(d->{display=null;displayBody=null;confirmation=null;pending="";m.timer.removeCallbacks(expire);});
      controls(link.settings);
      display.show();display.getWindow().setBackgroundDrawable(m.shape(DARK,24));
      link.send("S?");
    });
  }
  private void send(String packet){
    if(!pending.isEmpty()||!link.connected)return;
    pending=packet;confirmation.setText("Aplicant al rellotge…");confirmation.setTextColor(MUTED);
    m.timer.postDelayed(expire,8000);link.send(packet);
  }
  private void choose(char field,String title,String[] choices,int index){
    new AlertDialog.Builder(m).setTitle(title).setSingleChoiceItems(choices,index,(dialog,i)->{
      dialog.dismiss();if(i!=index)send("S"+field+i);
    }).setNegativeButton("Cancel·la",null).show();
  }
  private void slider(String title,int now,int maximum,char field){
    TextView titleView=text(displayBody,title+"   "+now+(maximum==100?"%":" / 8"),16,INK);
    titleView.setPadding(dp(6),dp(9),0,0);
    SeekBar bar=m.put(displayBody,new SeekBar(m),0);bar.setMax(maximum);bar.setProgress(now);
    bar.setMinimumHeight(dp(46));bar.setContentDescription(title);
    bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
      public void onStartTrackingTouch(SeekBar s){}
      public void onProgressChanged(SeekBar s,int v,boolean user){
        if(user)titleView.setText(title+"   "+v+(maximum==100?"%":" / 8"));
      }
      public void onStopTrackingTouch(SeekBar s){if(s.getProgress()!=now)send("S"+field+s.getProgress());}
    });
  }
  private void controls(WatchSettings w){
    LinearLayout list=displayBody;list.removeAllViews();
    TextView hint=text(list,w.economy?"L’estalvi apaga la pantalla al cap de 10 s i pausa el gest d’aixecar.":w.ambient?
        "En repòs es veurà l’hora amb poca llum.":w.raise&&w.sensor?"Pantalla apagada. Aixeca el canell o prem BOOT per activar-la.":
        "En repòs no es veu res. Prem BOOT per activar-la.",14,MUTED);
    hint.setPadding(dp(4),dp(4),dp(4),dp(5));
    LinearLayout options=m.row(list);
    m.button(options,"Apagada",w.ambient?INK:MINT,()->send("Sa0"));
    m.button(options,"Amb hora",w.ambient?MINT:INK,()->send("Sa1"));
    confirmation=text(list,"",13,MINT);
    confirmation.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    if(w.sensor){
      action(list,MOON,MINT,"Aixeca per activar",w.raise?(w.economy?"En pausa per estalvi":"Activat · Aixeca el canell"):"Desactivat",
          ()->choose('r',"Aixeca per activar",new String[]{"Desactivat","Activat"},w.raise?1:0));
    }else if(!w.hasSleep){
      action(list,USB,PEACH,"Aixeca per activar","Comprova la versió del rellotge",()->{display.dismiss();m.openUpdates();});
    }else text(list,"El sensor de moviment no està disponible. Prem BOOT per activar la pantalla.",14,PEACH);
    if(w.hasCover)action(list,MOON,MINT,"Tapa per apagar",(w.cover?"Activat":"Desactivat")+" · Prova el palmell a Ajustos → Pantalla de la Mica",
        ()->choose('c',"Tapa amb el palmell o mantén dos dits separats",new String[]{"Desactivat","Activat"},w.cover?1:0));
    action(list,MOON,MINT,"Entra en repòs",WatchSettings.IDLE[w.idle],()->choose('i',"Entra en repòs",WatchSettings.IDLE,w.idle));
    action(list,LOCK,SKY,"Bloqueig de pantalla",w.lockLabel(),this::lockGuide);
    if(w.ambient)action(list,FACE,SKY,"Apaga del tot",WatchSettings.DARK[w.dark],()->choose('d',"Apaga després de mostrar l’hora",WatchSettings.DARK,w.dark));
    slider("Brillantor",w.brightness,8,'b');
    slider("Volum",w.volume,100,'v');
    action(list,MOON,PEACH,"Estalvi de bateria",w.economy?"Activat":"Desactivat",()->send(w.economy?"Se0":"Se1"));
    action(list,BELL,VIOLET,"No molestis",w.quiet?"Activat":"Desactivat",()->send(w.quiet?"Sq0":"Sq1"));
    action(list,HOME,SKY,"Gestos de l’esfera",WatchSettings.GESTURES[w.gestures],()->choose('g',"Llisca avall i amunt",WatchSettings.GESTURES,w.gestures));
  }
  void report(WatchSettings w){
    if(display!=null){
      controls(w);
      if(!pending.isEmpty() && w.matches(pending)){
        m.timer.removeCallbacks(expire);pending="";
        confirmation.setText("Canvis confirmats pel rellotge.");
      }
    }
    refresh();
  }
  void reject(){
    if(!pending.isEmpty()){m.timer.removeCallbacks(expire);expire.run();}
  }
  void close(){if(display!=null)display.dismiss();}
}
