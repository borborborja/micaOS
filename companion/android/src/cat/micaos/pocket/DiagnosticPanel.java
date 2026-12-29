package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.*;
import android.view.View;
import android.widget.*;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.*;
import static cat.micaos.pocket.Main.*;

final class DiagnosticPanel {
  static final int SAVE=83;
  private final Main ui;
  private final DiagnosticSync sync;
  private final Handler timer=new Handler(Looper.getMainLooper());
  private final SimpleDateFormat hour=new SimpleDateFormat("HH:mm:ss",Locale.ROOT);
  private final Runnable tick=this::update;
  private TextView phone,wrist,hint,markTime;
  private Button mark,poll,preview,erase;
  private LinearLayout root;
  private Switch toggle;
  private AlertDialog dialog;
  private Uri saving;
  private long waitUntil,marked;
  private boolean visible;

  DiagnosticPanel(Main owner,Bundle state){
    ui=owner;sync=ui.link.diagnostics;
    if(state!=null)saving=state.getParcelable("diagnosticFile",Uri.class);
    DiagnosticFile.clean(ui,false);
  }
  void saveState(Bundle state){if(saving!=null)state.putParcelable("diagnosticFile",saving);}
  void resume(){visible=true;update();}
  void pause(){visible=false;timer.removeCallbacksAndMessages(null);waitUntil=0;}
  void detach(){timer.removeCallbacksAndMessages(null);root=null;waitUntil=0;}
  void destroy(){detach();if(dialog!=null)dialog.dismiss();}
  private LinearLayout card(){
    LinearLayout p=ui.put(root,ui.group(LinearLayout.VERTICAL),12);
    p.setPadding(ui.dp(16),ui.dp(10),ui.dp(16),ui.dp(16));p.setBackground(ui.shape(CARD,20));return p;
  }
  void attach(LinearLayout body){
    root=body;
    ui.button(root,"‹  Torna als ajustos",INK,()->ui.openDiagnostics(false));
    ui.label(root,"Diagnòstic i registres",25,INK);
    LinearLayout device=card();
    toggle=ui.put(device,new Switch(ui),0);toggle.setTextColor(INK);toggle.setTextSize(17);
    toggle.setText("Recull registres");toggle.setMinHeight(ui.dp(48));toggle.setSwitchPadding(ui.dp(12));
    toggle.setChecked(DebugLog.enabled);
    phone=ui.label(device,"",15,MINT);
    wrist=ui.label(device,"",15,MUTED);
    hint=ui.label(device,"",14,INK);
    ui.label(device,"A la Mica, obre Ajustos → Diagnòstic → Activa el registre. Cal USB beta 7 o posterior.",14,MUTED);
    poll=ui.button(device,"Recull ara",INK,()->{sync.refresh();timer.postDelayed(tick,250);});
    LinearLayout p=card();
    ui.label(p,"Reprodueix el problema",19,INK);
    ui.label(p,"Quan passi, marca l’error aquí o al rellotge. Desbloqueja la Mica i deixa que Pocket en reculli el registre per Bluetooth.",15,MUTED);
    mark=ui.button(p,"Marca l’error",VIOLET,()->{
      if(!DebugLog.enabled)return;
      DebugLog.record(DebugLog.Step.MARK);DiagnosticReport.noteConfig(ui);
      marked=System.currentTimeMillis();sync.refresh();update();
    });
    markTime=ui.label(p,"",14,MINT);
    preview=ui.button(p,"Revisa l’informe",MINT,this::review);
    ui.label(p,"Inclou ajustos i esdeveniments tècnics. No desa la veu, els missatges, els PIN ni les claus. Només s’envia si el comparteixes.",14,MUTED);
    erase=ui.button(root,"Atura i esborra del mòbil",RED,()->ui.dialog("Esborra els registres del mòbil",
      "S’aturarà la recollida i s’eliminaran els registres i informes temporals de Pocket. A la Mica, toca «Atura i esborra». Les còpies que ja has desat o compartit es conserven.",
      "Esborra",()->{
        sync.stop();DebugLog.wipe();DiagnosticFile.clean(ui,true);saving=null;marked=waitUntil=0;
        ui.openDiagnostics(true);
      }));
    toggle.setOnCheckedChangeListener((v,on)->{
      if(!v.isEnabled()||on==DebugLog.enabled)return;
      waitUntil=0;
      if(on){
        DebugLog.set(true);DiagnosticReport.noteConfig(ui);sync.refresh();
      }else{sync.stop();DebugLog.set(false);}
      update();
    });
    update();
  }
  private static void enabled(Button b,boolean on){b.setEnabled(on);b.setAlpha(on?1:.52f);}
  private void update(){
    if(root==null)return;
    timer.removeCallbacks(tick);
    boolean on=DebugLog.enabled;
    int a=DebugLog.phoneSize(),b=DebugLog.wristSize();
    long last=DebugLog.last();
    boolean available=last!=0&&on&&!DebugLog.watchOff()&&ui.link.connected&&!ui.link.watchLocked&&System.currentTimeMillis()-last<20000;
    toggle.setEnabled(!DebugLog.other());toggle.setChecked(on);
    phone.setText("Pocket · "+(on?"Actiu":"Aturat")+" · "+a+" esdeveniments");
    phone.setTextColor(on?MINT:MUTED);
    wrist.setText("Mica · "+b+" esdeveniments"+(last!=0?" · "+hour.format(new Date(last)):""));
    wrist.setTextColor(available?MINT:PEACH);hint.setText(sync.status());
    poll.setVisibility(on?View.VISIBLE:View.GONE);
    enabled(poll,ui.link.connected&&!ui.link.watchLocked);
    enabled(mark,on);enabled(preview,waitUntil==0&&(a+b>0||last!=0));
    preview.setText(waitUntil!=0?"Recollint…":"Revisa l’informe");
    markTime.setVisibility(marked==0?View.GONE:View.VISIBLE);
    if(marked!=0)markTime.setText("Error marcat a les "+hour.format(new Date(marked)));
    erase.setVisibility(a+b>0||last!=0||DebugLog.other()?View.VISIBLE:View.GONE);
    if(visible)timer.postDelayed(tick,1000);
  }
  private void review(){
    if(waitUntil!=0)return;
    sync.refresh();waitUntil=SystemClock.elapsedRealtime()+5500;update();
    timer.postDelayed(this::showReport,150);
  }
  private void showReport(){
    if(root==null||waitUntil==0||!visible)return;
    if(sync.updating()&&SystemClock.elapsedRealtime()<waitUntil){timer.postDelayed(this::showReport,150);return;}
    waitUntil=0;update();
    final String text=DiagnosticReport.make(ui);
    ScrollView scroll=new ScrollView(ui);scroll.setBackgroundColor(PAPER);
    TextView report=new TextView(ui);report.setTextColor(INK);report.setTextSize(13);
    report.setTypeface(Typeface.MONOSPACE);report.setTextIsSelectable(true);
    report.setPadding(ui.dp(16),ui.dp(16),ui.dp(16),ui.dp(16));report.setText(text);scroll.addView(report);
    dialog=new AlertDialog.Builder(ui).setTitle("Informe de diagnòstic").setView(scroll)
      .setPositiveButton("Comparteix",(d,which)->export(text,true))
      .setNegativeButton("Desa .txt",(d,which)->export(text,false))
      .setNeutralButton("Tanca",null).show();
  }
  private void export(String text,boolean share){
    try{
      Uri uri=DiagnosticFile.freeze(ui,text);
      if(share){
        Intent intent=new Intent(Intent.ACTION_SEND).setType(DiagnosticFile.TYPE)
          .putExtra(Intent.EXTRA_STREAM,uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        intent.setClipData(ClipData.newRawUri("Mica · Diagnòstic",uri));
        ui.startActivity(Intent.createChooser(intent,"Comparteix l’informe"));
      }else{
        saving=uri;
        ui.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
          .setType(DiagnosticFile.TYPE).putExtra(Intent.EXTRA_TITLE,DiagnosticFile.name(System.currentTimeMillis())),SAVE);
      }
    }catch(IOException|RuntimeException e){saving=null;ui.status("No s’ha pogut preparar l’informe. Revisa l’espai del mòbil.");}
  }
  void saved(int code,Intent data){
    final Uri from=saving;saving=null;
    if(code!=Activity.RESULT_OK||data==null||from==null)return;
    Context app=ui.getApplicationContext();
    Uri to=data.getData();
    new Thread(()->{
      try{
        DiagnosticFile.copy(app,from,to);
        ui.runOnUiThread(()->ui.status("Informe desat."));
      }catch(IOException|RuntimeException e){
        ui.runOnUiThread(()->ui.status("No s’ha pogut desar. Torna a obrir l’informe i tria una altra carpeta."));
      }
    },"mica-diagnostic-export").start();
  }
}
