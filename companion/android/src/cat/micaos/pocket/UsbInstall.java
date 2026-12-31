package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.hardware.usb.*;
import android.net.Uri;
import android.os.*;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.Properties;
import java.util.concurrent.*;
import static cat.micaos.pocket.Main.*;

/** USB is always initiated by the user. Attaching a cable never triggers a write. */
public final class UsbInstall extends Activity {
  private final ExecutorService worker=Executors.newSingleThreadExecutor();
  private TextView selected,state,impact,digest,step;
  private ProgressBar bar;
  private Button install,choose,local,more;
  private LinearLayout advanced;
  private CheckBox blank;
  private RadioGroup modes;
  private RadioButton keep,format;
  private AlertDialog formatPrompt;
  private UsbFirmware firmware;
  private UsbManager manager;
  private boolean loading,hasLocal;
  private UsbDevice requesting;
  private String action;
  private final BroadcastReceiver access=new BroadcastReceiver(){
    @Override public void onReceive(Context c,Intent intent){
      if(!action.equals(intent.getAction())||requesting==null)return;
      UsbDevice expected=requesting;requesting=null;render();
      try{
        UsbDevice current=UsbPort.find(manager);
        if(current.getDeviceId()!=expected.getDeviceId() || !manager.hasPermission(current))
          throw new IOException("Accés USB denegat. Torna a connectar la Mica i accepta el permís.");
        confirm(current);
      }catch(IOException|RuntimeException e){error(e);}
    }
  };
  private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
  private GradientDrawable shape(int color,int r){
    GradientDrawable d=new GradientDrawable();d.setColor(color);d.setCornerRadius(dp(r));return d;
  }
  private <T extends View>T put(LinearLayout p,T child,int top){
    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2);lp.topMargin=dp(top);
    p.addView(child,lp);return child;
  }
  private TextView text(LinearLayout p,String s,int size,int color){
    TextView t=put(p,new TextView(this),7);t.setText(s);t.setTextSize(size);t.setTextColor(color);
    t.setLineSpacing(0,1.08f);
    if(size>=18)t.setTypeface(Typeface.create("sans-serif-medium",0));
    return t;
  }
  private Button button(LinearLayout p,String title,boolean primary,Runnable action){
    Button b=put(p,new Button(this),11);
    b.setAllCaps(false);b.setText(title);b.setTextSize(15);b.setMinHeight(dp(50));
    b.setTextColor(primary?PAPER:INK);b.setBackground(shape(primary?MINT:0xff27383a,16));
    b.setOnClickListener(v->action.run());return b;
  }
  private RadioButton mode(String label,int color){
    RadioButton b=new RadioButton(this);
    b.setId(View.generateViewId());b.setSaveEnabled(false);
    b.setText(label);b.setTextSize(15);b.setTextColor(color);b.setMinHeight(dp(48));
    b.setButtonTintList(android.content.res.ColorStateList.valueOf(color));
    modes.addView(b,new RadioGroup.LayoutParams(-1,-2));return b;
  }
  private EspUsb.Mode selection(){
    if(firmware==null || firmware.boot==null)return EspUsb.Mode.UPDATE;
    if(blank.isChecked())return EspUsb.Mode.BLANK;
    return format.isChecked()?EspUsb.Mode.FORMAT:EspUsb.Mode.UPDATE;
  }
  private void error(Exception e){
    state.setText(e instanceof IOException?e.getMessage():"Revisa els permisos i la connexió USB.");
    state.setTextColor(RED);
  }
  @Override public void onCreate(Bundle saved){
    super.onCreate(saved);
    manager=getSystemService(UsbManager.class);
    try{for(String name:getAssets().list(""))if(name.equals("pocket.properties"))hasLocal=true;}
    catch(IOException ignored){}
    action=getPackageName()+".USB_PERMISSION";
    registerReceiver(access,new IntentFilter(action),RECEIVER_NOT_EXPORTED);
    ScrollView scroll=new ScrollView(this);
    getWindow().setDecorFitsSystemWindows(false);
    scroll.setOnApplyWindowInsetsListener((v,i)->{
      Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout());
      v.setPadding(in.left,in.top,in.right,in.bottom);return i;
    });
    LinearLayout root=new LinearLayout(this);root.setOrientation(LinearLayout.VERTICAL);
    root.setPadding(dp(20),dp(8),dp(20),dp(30));scroll.addView(root);
    TextView back=text(root,"‹   Tornar",16,MINT);
    back.setMinHeight(dp(46));back.setGravity(Gravity.CENTER_VERTICAL);back.setOnClickListener(v->finish());
    text(root,"Instal·la per USB",28,INK);
    text(root,"Waveshare ESP32-S3 · 1.75C · 32 MB",14,MUTED);
    LinearLayout panel=put(root,new LinearLayout(this),17);panel.setOrientation(LinearLayout.VERTICAL);
    panel.setPadding(dp(17),dp(10),dp(17),dp(17));panel.setBackground(shape(CARD,22));
    text(panel,"1   Connecta el cable",19,INK);
    text(panel,"Fes servir un cable USB de dades i activa OTG si cal. No cal Bluetooth.",15,MUTED);
    step=text(panel,"2   Tria com instal·lar",19,INK);
    selected=text(panel,"Comprovant el paquet…",15,MINT);
    modes=put(panel,new RadioGroup(this),8);modes.setOrientation(RadioGroup.VERTICAL);
    modes.setSaveEnabled(false);
    keep=mode("Actualitza i conserva les dades",MINT);
    format=mode("Instal·la i formata el rellotge",RED);
    modes.check(keep.getId());
    impact=text(panel,"",14,MUTED);
    impact.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    state=text(panel,"",15,INK);state.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    bar=put(panel,new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal),8);
    bar.setMax(100);
    install=button(panel,"Comprova el cable",true,()->{
      if(UsbService.success){
        UsbService.acknowledge();
        finish();
      }else connect();
    });
    text(root,"Si la Mica no apareix",18,INK);
    text(root,"Amb la placa apagada, mantén premut BOOT mentre connectes el cable. Deixa anar BOOT quan aparegui el port i torna-ho a provar.",14,MUTED);
    more=button(root,"Altres opcions d’instal·lació",false,()->{
      boolean show=advanced.getVisibility()!=View.VISIBLE;
      advanced.setVisibility(show?View.VISIBLE:View.GONE);
      more.setText(show?"Amaga les opcions":"Altres opcions d’instal·lació");
      if(show)scroll.post(()->scroll.fullScroll(View.FOCUS_DOWN));
      else if(blank.isChecked())blank.setChecked(false);
    });
    advanced=put(root,new LinearLayout(this),0);advanced.setOrientation(LinearLayout.VERTICAL);
    advanced.setVisibility(hasLocal?View.GONE:View.VISIBLE);
    digest=text(advanced,"",13,MUTED);
    digest.setTextIsSelectable(true);
    choose=button(advanced,"Tria un fitxer .mica signat",false,()->{
      try{startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*")
          .addCategory(Intent.CATEGORY_OPENABLE),21);}
      catch(ActivityNotFoundException e){error(new IOException("Cal un gestor de fitxers."));}
    });
    local=button(advanced,"Torna al paquet inclòs",false,()->load(null));
    blank=put(advanced,new CheckBox(this),10);blank.setTextColor(INK);blank.setMinHeight(dp(48));
    blank.setSaveEnabled(false);
    blank.setText("Primera instal·lació en una placa buida");
    blank.setOnCheckedChangeListener((b,on)->{modes.check(keep.getId());render();});
    modes.setOnCheckedChangeListener((group,id)->render());
    text(advanced,"Si la placa encara té el sistema de fàbrica, fes-ne una còpia i la primera instal·lació des de l’ordinador.",14,MUTED);
    setContentView(scroll);
    if(hasLocal){
      load(null);
      // Only a fresh, explicit choice from the format screen may preselect
      // this radio. Loading another package, leaving or rotating clears it.
      if(saved==null&&getIntent().getBooleanExtra("format",false))modes.check(format.getId());
    }
    else render();
  }
  @Override protected void onStart(){super.onStart();UsbService.bind(this);render();}
  private void clearConsent(){
    if(formatPrompt!=null)formatPrompt.dismiss();
    if(format.isChecked()){
      requesting=null;
      modes.check(keep.getId());
    }
  }
  @Override public void onConfigurationChanged(android.content.res.Configuration config){
    super.onConfigurationChanged(config);
    clearConsent();
  }
  @Override protected void onStop(){
    // Some devices open a full-screen system activity for USB permission.
    // No consent has been entered yet. The permission is followed by a dialog.
    if(requesting==null)clearConsent();
    if(isFinishing() && UsbService.success)UsbService.acknowledge();
    UsbService.detach(this);super.onStop();
  }
  @Override protected void onDestroy(){
    unregisterReceiver(access);worker.shutdownNow();super.onDestroy();
  }
  @Override protected void onActivityResult(int request,int result,Intent data){
    super.onActivityResult(request,result,data);
    if(request!=21||result!=RESULT_OK||data==null||UsbService.busy())return;
    Uri uri=data.getData();
    if(uri!=null && "content".equals(uri.getScheme()))load(uri);
    else error(new IOException("Tria un fitxer local .mica."));
  }
  private byte[] asset(String name,int limit)throws IOException{
    return UsbFirmware.read(getAssets().open(name),limit);
  }
  private void load(Uri uri){
    loading=true;firmware=null;blank.setChecked(false);modes.check(keep.getId());render();
    worker.execute(()->{
      try{
        UsbFirmware value;
        if(uri==null){
          Properties p=new Properties();
          try(InputStream input=getAssets().open("pocket.properties")){p.load(input);}
          value=UsbFirmware.bundled(asset("pocket.bin",UsbFirmware.CAPACITY),asset("bootloader.bin",32768),
              asset("partitions.bin",4096),p);
          UpdateWire.bundled(value,asset("pocket.header",UsbFirmware.HEADER),asset("mica-release.der",512));
        }else{
          byte[] blob=UsbFirmware.read(getContentResolver().openInputStream(uri),UsbFirmware.CAPACITY+UsbFirmware.HEADER);
          value=UsbFirmware.release(blob,asset("mica-release.der",512));
        }
        runOnUiThread(()->{if(!isDestroyed()){loading=false;firmware=value;render();}});
      }catch(IOException|RuntimeException e){
        runOnUiThread(()->{if(!isDestroyed()){loading=false;render();error(e);}});
      }
    });
  }
  void render(){
    boolean busy=UsbService.busy(),written=UsbService.success,ready=!busy && !written && !loading && requesting==null;
    if(busy)getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    selected.setText(loading?"Comprovant el paquet…":firmware==null?"Tria un fitxer .mica signat.":
        "micaOS "+firmware.label+(firmware.boot!=null?"\nInclòs a l’app. No cal baixar res.":"\nFitxer signat extern."));
    digest.setVisibility(firmware!=null?View.VISIBLE:View.GONE);
    digest.setText(firmware==null?"":"SHA-256\n"+firmware.sha);
    boolean host=manager!=null&&getPackageManager().hasSystemFeature(PackageManager.FEATURE_USB_HOST);
    final EspUsb.Mode operation=selection();
    boolean erase=operation==EspUsb.Mode.FORMAT;
    step.setText(written?"3   Comprova el rellotge":busy?"3   Instal·lació en curs":"2   Tria com instal·lar");
    selected.setVisibility(busy||written?View.GONE:View.VISIBLE);
    if(busy||written){
      advanced.setVisibility(View.GONE);
      more.setText("Altres opcions d’instal·lació");
    }else if(!hasLocal)advanced.setVisibility(View.VISIBLE);
    more.setVisibility(hasLocal&&!busy&&!written?View.VISIBLE:View.GONE);
    modes.setVisibility(firmware!=null&&firmware.boot!=null&&!blank.isChecked()&&!busy&&!written?View.VISIBLE:View.GONE);
    keep.setEnabled(ready);format.setEnabled(ready);
    impact.setVisibility(firmware!=null&&!busy&&!written?View.VISIBLE:View.GONE);
    impact.setTextColor(erase?RED:MUTED);
    impact.setText(erase?"S’esborraran les notes, la música, els ajustos, el bloqueig i els enllaços de la Mica. Es conserven les dades del mòbil. Caldrà tornar a vincular el rellotge.":
      operation==EspUsb.Mode.BLANK?"Només per a una placa completament buida.":
      "Es conserven els ajustos, les notes, la música i els enllaços del rellotge.");
    state.setTextColor(busy?INK:UsbService.success?MINT:PEACH);
    state.setText(busy?UsbService.message+"  "+UsbService.progress+"%":written?UsbService.message:
      requesting!=null?"Accepta el permís USB al mòbil.":!host?"Aquest dispositiu Android no admet USB Host.":
      UsbService.message.isEmpty()?"La Mica es reiniciarà durant la instal·lació.":UsbService.message);
    bar.setVisibility(busy?View.VISIBLE:View.GONE);bar.setProgress(UsbService.progress);
    install.setText(written?"Entesos":busy?"Instal·lant…":"Comprova el cable");
    install.setEnabled(written || (ready && host && firmware!=null));install.setAlpha(install.isEnabled()?1f:.46f);
    choose.setEnabled(ready);local.setEnabled(ready);more.setEnabled(ready);
    local.setVisibility(hasLocal && (firmware==null||firmware.boot==null)?View.VISIBLE:View.GONE);
    blank.setEnabled(ready);blank.setVisibility(firmware!=null&&firmware.boot!=null?View.VISIBLE:View.GONE);
  }
  private void connect(){
    try{
      UsbDevice device=UsbPort.find(manager);
      if(manager.hasPermission(device)){confirm(device);return;}
      requesting=device;render();
      PendingIntent result=PendingIntent.getBroadcast(this,device.getDeviceId(),
          new Intent(action).setPackage(getPackageName()),PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
      manager.requestPermission(device,result);
    }catch(IOException|RuntimeException e){requesting=null;render();error(e);}
  }
  private void confirm(UsbDevice device){
    final UsbFirmware fw=firmware;
    if(fw==null||UsbService.busy()||isFinishing())return;
    final EspUsb.Mode operation=selection();
    if(operation==EspUsb.Mode.FORMAT){
      confirmFormat(()->UsbService.start(this,device,fw,operation));
      return;
    }
    boolean first=operation==EspUsb.Mode.BLANK;
    String warning=first?"Només s’instal·larà si la memòria és buida.":"Es conservaran les dades. Si canvies a una versió sense patró, treu abans el patró al rellotge.";
    new AlertDialog.Builder(this).setTitle(first?"Instal·la a la placa buida?":"Actualitza la Mica?")
      .setMessage("Comprova que és la Waveshare 1.75C de 32 MB.\n\nmicaOS "+fw.label+"\n\n"+warning+
        "\n\nNo desconnectis el cable. Si tens una transferència en curs, acaba-la abans de continuar.")
      .setNegativeButton("Cancel·la",null).setPositiveButton("Instal·la",(d,w)->{
        if(firmware==fw && selection()==operation)UsbService.start(this,device,fw,operation);
      }).show();
  }
  AlertDialog confirmFormat(Runnable confirmed){
    // A new explicit confirmation is mandatory for each attempt, including a
    // reinstall of the current firmware. Do not retain consent across rotation.
    final UsbFirmware fw=firmware;
    if(fw==null || selection()!=EspUsb.Mode.FORMAT || formatPrompt!=null || UsbService.busy())return null;
    ScrollView scroll=new ScrollView(this);
    LinearLayout body=new LinearLayout(this);body.setOrientation(LinearLayout.VERTICAL);
    body.setPadding(dp(20),0,dp(20),dp(10));scroll.addView(body);
    text(body,"Waveshare 1.75C · 32 MB\nmicaOS "+fw.label,14,MINT);
    text(body,"Es perdran totes les dades del rellotge, inclosos el PIN o patró, els vincles Bluetooth i les xarxes Wi-Fi. No es pot desfer.",16,RED);
    text(body,"Desa una còpia i acaba les gravacions. Mantén el cable connectat fins que torni a aparèixer l’esfera.",14,INK);
    TextView label=text(body,"Escriu ESBORRA per confirmar",15,INK);
    EditText phrase=put(body,new EditText(this),4);
    phrase.setId(View.generateViewId());label.setLabelFor(phrase.getId());
    phrase.setSingleLine();phrase.setTextColor(INK);phrase.setSaveEnabled(false);
    phrase.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    phrase.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    AlertDialog dialog=new AlertDialog.Builder(this).setTitle("Vols esborrar la Mica?")
      .setView(scroll).setNegativeButton("Cancel·la",null)
      .setPositiveButton("Formata",null).create();
    formatPrompt=dialog;
    dialog.setOnDismissListener(d->{
      phrase.setText("");
      if(formatPrompt==dialog){formatPrompt=null;modes.check(keep.getId());}
    });
    dialog.show();
    dialog.getWindow().setBackgroundDrawable(shape(CARD,22));
    Button submit=dialog.getButton(AlertDialog.BUTTON_POSITIVE);
    submit.setTextColor(new android.content.res.ColorStateList(
        new int[][]{{android.R.attr.state_enabled},{}},new int[]{RED,0xff778183}));
    submit.setEnabled(false);
    phrase.addTextChangedListener(new TextWatcher(){
      public void beforeTextChanged(CharSequence s,int start,int count,int after){}
      public void onTextChanged(CharSequence s,int start,int before,int count){}
      public void afterTextChanged(Editable s){submit.setEnabled("ESBORRA".equalsIgnoreCase(s.toString().trim()));}
    });
    submit.setOnClickListener(v->{
      if(!"ESBORRA".equalsIgnoreCase(phrase.getText().toString().trim()) || isFinishing() ||
          !dialog.isShowing() || formatPrompt!=dialog || isDestroyed() || firmware!=fw ||
          selection()!=EspUsb.Mode.FORMAT || UsbService.busy())return;
      submit.setEnabled(false);
      dialog.dismiss();
      confirmed.run();
    });
    return dialog;
  }
}
