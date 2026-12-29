package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.content.res.ColorStateList;
import android.graphics.*;
import android.graphics.drawable.*;
import android.hardware.usb.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.util.concurrent.*;
import java.io.*;
import static cat.micaos.pocket.Main.*;

/** Native foreground pages for operations on the watch. Opening a page never
 * touches the serial port, grants access or starts an install or restore. */
abstract class DevicePage extends Activity {
  final ExecutorService worker=Executors.newSingleThreadExecutor();
  final Handler handler=new Handler(Looper.getMainLooper());
  LinearLayout body,footer;
  ScrollView scroll;
  Link link;
  UsbManager manager;
  boolean cable;
  private String action;
  private UsbDevice requesting;
  private Runnable authorized;
  private volatile Thread task;
  private volatile boolean stopping;
  boolean working;
  private TextView message;
  private ProgressBar bar;
  private long updated;
  private String last="";
  private final BroadcastReceiver access=new BroadcastReceiver(){
    @Override public void onReceive(Context c,Intent intent){
      if(!action.equals(intent.getAction())||requesting==null)return;
      UsbDevice expected=requesting;requesting=null;
      Runnable next=authorized;authorized=null;
      try{
        UsbDevice current=UsbPort.find(manager);
        if(current.getDeviceId()!=expected.getDeviceId()||!manager.hasPermission(current))
          throw new IOException("Accés USB denegat. Torna a connectar la Mica i accepta el permís.");
        next.run();
      }catch(IOException e){error(e.getMessage());}
      catch(RuntimeException e){error("No s’ha pogut obrir el port USB.");}
    }
  };
  @Override protected void onCreate(Bundle state){
    super.onCreate(state);
    manager=getSystemService(UsbManager.class);
    link=WristService.foreground();
    cable=getIntent().getBooleanExtra("usb",usbConnected(this));
    action=getPackageName()+".TRANSFER_"+java.util.UUID.randomUUID();
    registerReceiver(access,new IntentFilter(action),RECEIVER_NOT_EXPORTED);
    getWindow().setDecorFitsSystemWindows(false);
    LinearLayout root=column();root.setBackgroundColor(PAPER);
    root.setOnApplyWindowInsetsListener((v,i)->{
      Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
      v.setPadding(in.left,in.top,in.right,in.bottom);return i;
    });
    LinearLayout nav=row(root,0);nav.setGravity(Gravity.CENTER_VERTICAL);nav.setPadding(dp(7),dp(3),dp(16),dp(3));
    TextView up=label(nav,"‹   Tornar",16,MINT);
    up.setPadding(dp(13),0,dp(22),0);up.setMinHeight(dp(48));up.setGravity(Gravity.CENTER_VERTICAL);
    up.setFocusable(true);up.setOnClickListener(v->back());
    TextView brand=label(nav,"Mica Pocket",14,MUTED);brand.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
    scroll=new ScrollView(this);root.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
    body=column();body.setPadding(dp(17),0,dp(17),dp(24));scroll.addView(body);
    footer=put(root,column(),0);footer.setBackgroundColor(DARK);
    getOnBackInvokedDispatcher().registerOnBackInvokedCallback(android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,this::back);
    setContentView(root);
  }
  static boolean usbConnected(Context c){
    try{UsbPort.find(c.getSystemService(UsbManager.class));return true;}catch(Exception ignored){return false;}
  }
  int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
  GradientDrawable shape(int color,int r){
    GradientDrawable d=new GradientDrawable();d.setColor(color);d.setCornerRadius(dp(r));return d;
  }
  LinearLayout column(){LinearLayout v=new LinearLayout(this);v.setOrientation(LinearLayout.VERTICAL);return v;}
  <T extends View>T put(LinearLayout p,T v,int top){
    boolean split=p.getOrientation()==LinearLayout.HORIZONTAL;
    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(split?0:-1,-2,split?1:0);
    lp.topMargin=dp(top);if(split&&p.getChildCount()>0)lp.leftMargin=dp(8);
    p.addView(v,lp);return v;
  }
  LinearLayout row(LinearLayout p,int top){return put(p,new LinearLayout(this),top);}
  LinearLayout card(){
    LinearLayout v=put(body,column(),12);
    v.setPadding(dp(16),dp(10),dp(16),dp(16));v.setBackground(shape(CARD,21));return v;
  }
  TextView label(LinearLayout p,String text,int size,int color){
    TextView t=put(p,new TextView(this),5);t.setText(text);t.setTextColor(color);t.setTextSize(size);
    t.setLineSpacing(0,1.08f);
    if(size>=16)t.setTypeface(Typeface.create("sans-serif-medium",0));
    return t;
  }
  TextView heading(LinearLayout p,String text,int icon,int color){
    LinearLayout r=row(p,3);r.setGravity(Gravity.CENTER_VERTICAL);
    PocketArt art=new PocketArt(this,icon,color);r.addView(art,dp(22),dp(22));
    TextView title=label(r,text,18,INK);title.setAccessibilityHeading(true);return title;
  }
  Button button(LinearLayout p,String text,int tint,Runnable run){
    Button b=put(p,new Button(this),10);b.setText(text);b.setAllCaps(false);b.setTextSize(15);
    b.setMinHeight(dp(49));b.setPadding(dp(12),dp(9),dp(12),dp(9));
    boolean secondary=tint==INK;
    b.setTextColor(secondary?INK:PAPER);
    b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33101314),
      shape(secondary?0xff293a3c:tint,15),shape(Color.WHITE,15)));
    b.setOnClickListener(v->run.run());return b;
  }
  CheckBox check(LinearLayout p,String name,boolean value){
    CheckBox c=put(p,new CheckBox(this),3);
    c.setText(name);c.setTextColor(INK);c.setTextSize(15);c.setMinHeight(dp(48));
    c.setSaveEnabled(false);
    c.setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_checked},{}},new int[]{MINT,MUTED}));
    c.setChecked(value);c.jumpDrawablesToCurrentState();return c;
  }
  void page(String title){
    body.removeAllViews();footer.removeAllViews();footer.setPadding(0,0,0,0);scroll.scrollTo(0,0);
    label(body,title,26,INK).setAccessibilityHeading(true);
  }
  void dock(){footer.setPadding(dp(17),dp(3),dp(17),dp(12));}
  void routes(LinearLayout box){
    boolean bt=link!=null&&link.connected&&!link.watchLocked;
    label(box,"Connexió amb la Mica",16,INK);
    RadioGroup modes=put(box,new RadioGroup(this),0);
    for(boolean usb:new boolean[]{false,true}){
      RadioButton b=new RadioButton(this);b.setId(View.generateViewId());b.setSaveEnabled(false);
      b.setText(usb?"USB"+(usbConnected(this)?" · Cable detectat":" · Cable de dades"):
        (link!=null && (link.connected || link.limited())?link.channel():"Bluetooth o Wi-Fi")+(bt?" · Connectada":link!=null&&link.watchLocked?" · Desbloqueja la Mica":" · Sense connexió"));
      b.setTextSize(15);b.setTextColor(INK);b.setButtonTintList(ColorStateList.valueOf(MINT));b.setMinHeight(dp(48));
      modes.addView(b,new RadioGroup.LayoutParams(-1,-2));if(usb==cable)modes.check(b.getId());
      b.setOnCheckedChangeListener((v,on)->{if(on)cable=usb;});
    }
    label(box,"Per a fitxers grans, et recomanem USB. Deixa la Mica encesa i desbloquejada.",14,MUTED);
  }
  void permit(boolean needsWatch,Runnable next){
    if(working||requesting!=null)return;
    if(!needsWatch){next.run();return;}
    if(UsbService.busy()){error("Espera que acabi la instal·lació USB.");return;}
    if(!cable){
      if(link==null||!link.connected||link.watchLocked||link.limited())
        error("Connecta la Mica a Pocket i desbloqueja-la, o tria USB.");
      else next.run();
      return;
    }
    try{
      UsbDevice device=UsbPort.find(manager);
      if(manager.hasPermission(device)){next.run();return;}
      requesting=device;authorized=next;
      PendingIntent result=PendingIntent.getBroadcast(this,device.getDeviceId(),
        new Intent(action).setPackage(getPackageName()),PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT);
      manager.requestPermission(device,result);
    }catch(Exception e){
      requesting=null;authorized=null;
      error(e instanceof IOException?e.getMessage():"No s’ha pogut demanar el permís USB.");
    }
  }
  BackupWire.Port port()throws IOException{
    if(UsbService.busy())throw new BackupWire.Problem("Espera que acabi la instal·lació USB.");
    if(cable)return new BackupSerial(new UsbPort(manager,UsbPort.find(manager)));
    if(link==null)throw new BackupWire.Problem("Connecta la Mica a Pocket i torna-hi.");
    return new BackupBle(link);
  }
  void error(String text){
    if(!isFinishing()&&!isDestroyed())new AlertDialog.Builder(this).setTitle("Mica Pocket")
      .setMessage(text).setPositiveButton("Entesos",null).show();
  }
  void back(){if(working)askStop();else if(requesting==null)finish();}
  void askStop(){
    if(!working||stopping)return;
    new AlertDialog.Builder(this).setTitle("Vols cancel·lar l’operació?")
      .setMessage("Els elements que ja s’hagin desat es conservaran.")
      .setNegativeButton("Continua",null).setPositiveButton("Cancel·la l’operació",(d,w)->{
        stopping=true;if(message!=null)message.setText("Cancel·lant…");
        Thread t=task;if(t!=null)t.interrupt();
      }).show();
  }
  interface Operation {Runnable execute()throws Exception;}
  void run(String title,Operation operation){
    if(working)return;
    working=true;stopping=false;last="";updated=0;
    page(title);
    LinearLayout box=card();message=label(box,"Preparant…",17,INK);
    message.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    bar=put(box,new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal),18);
    bar.setMax(100);bar.setIndeterminate(true);
    button(box,"Cancel·la",INK,this::askStop);
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    worker.execute(()->{
      task=Thread.currentThread();
      Runnable next;
      try{
        if(stopping)throw new InterruptedIOException();
        next=operation.execute();
      }catch(Exception e){
        boolean cancelled=stopping||e instanceof InterruptedIOException;
        String reason=cancelled?"Operació cancel·lada.":e instanceof BackupWire.Problem?e.getMessage():
          "No s’ha pogut completar l’operació. Comprova l’espai, la connexió i el format del fitxer.";
        next=()->failed(reason);
      }finally{task=null;Thread.interrupted();}
      Runnable result=next;
      runOnUiThread(()->{
        if(isDestroyed()||isFinishing())return;
        working=false;message=null;bar=null;
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        result.run();
      });
    });
  }
  void progress(String text,int percent)throws IOException{
    if(stopping||Thread.currentThread().isInterrupted())throw new InterruptedIOException();
    long now=SystemClock.elapsedRealtime();
    if(now-updated<165&&text.equals(last)&&percent!=100)return;
    updated=now;last=text;
    runOnUiThread(()->{
      if(message==null||stopping||!working)return;
      message.setText(text+(percent>=0?"  ·  "+percent+" %":""));
      bar.setIndeterminate(percent<0);if(percent>=0)bar.setProgress(percent);
    });
  }
  abstract void failed(String reason);
  void cleanup(){}
  @Override protected void onDestroy(){
    stopping=true;Thread t=task;if(t!=null)t.interrupt();
    handler.removeCallbacksAndMessages(null);unregisterReceiver(access);
    worker.execute(this::cleanup);worker.shutdown();
    super.onDestroy();
  }
}
