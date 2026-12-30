package cat.micaos.pocket;

import android.app.AlertDialog;
import android.content.res.ColorStateList;
import android.view.*;
import android.widget.*;
import static cat.micaos.pocket.Main.*;

/** Live status is the watch's report. The editable threshold is just a draft
 * until the watch confirms it. Keep the dialog open over a channel change. */
final class DockPanel {
  private final Main m;
  private final Link link;
  private final LanClient lan;
  private AlertDialog dialog;
  private Switch toggle;
  private SeekBar seek;
  private TextView threshold,status;
  private Button apply,forget;
  private boolean draft,updating;
  DockPanel(Main screen){m=screen;link=m.link;lan=link.lan;}
  boolean editing(){return dialog!=null && draft;}
  void close(){if(dialog!=null)dialog.dismiss();}
  String caption(){
    if(lan.supported && lan.enabled){
      if(!lan.paired())return "Autoritza el control per xarxa local";
      if(link.wifi())return "Control local actiu · A partir del "+lan.level+" %";
      return "Des del "+lan.level+" % · "+(lan.first()?"Wi-Fi preferida":"Bluetooth preferit");
    }
    if(lan.automatic())return "Control per la mateixa xarxa Wi-Fi";
    return "Control local mentre la Mica està endollada";
  }
  void open(){
    if(dialog!=null)return;
    if(!link.connected || link.watchLocked){
      if(link.limited() || link.watchLocked)
        m.guide("Wi-Fi amb USB","Desbloqueja la Mica per canviar el llindar o l’accés d’aquest mòbil. El bloqueig manté els mateixos permisos per Wi-Fi i Bluetooth.");
      else if(lan.automatic())
        m.guide("Wi-Fi amb USB","Endolla la Mica i connecta el mòbil a la mateixa Wi-Fi. Al rellotge, revisa el nivell a Ajustos → Connexions → Wi-Fi amb USB. Per reconnectar manualment toca Connecta la Mica.");
      else m.dialog("Wi-Fi amb USB","Connecta per Bluetooth amb la Mica desbloquejada per autoritzar aquest mòbil una vegada. Després podràs controlar-la a la mateixa xarxa mentre estigui endollada.","Connecta",m::connect);
      return;
    }
    if(!lan.supported && (link.installed==null || link.installed.beta<12)){
      m.dialog("Actualitza la Mica","El control per Wi-Fi amb USB necessita micaOS beta 12 o posterior. Instal·la l’actualització des de Pocket.","Actualització i formatatge",m::openUpdates);
      return;
    }
    ScrollView scroll=new ScrollView(m);
    LinearLayout body=m.group(LinearLayout.VERTICAL);
    body.setPadding(m.dp(20),m.dp(5),m.dp(20),m.dp(12));scroll.addView(body);
    status=m.label(body,"",15,MINT);
    status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    toggle=m.put(body,new Switch(m),8);
    toggle.setText("Mantén la Wi-Fi activa");toggle.setTextSize(17);toggle.setTextColor(INK);
    toggle.setMinHeight(m.dp(49));toggle.setSwitchPadding(m.dp(8));
    m.label(body,"Amb el cable connectat i la bateria al nivell triat o superior, fins i tot al 100 % i amb la pantalla apagada.",14,MUTED);
    threshold=m.label(body,"",18,INK);
    threshold.setPadding(0,m.dp(8),0,0);
    seek=m.put(body,new SeekBar(m),6);seek.setMax(20);
    seek.setMinHeight(m.dp(46));seek.setProgressTintList(ColorStateList.valueOf(MINT));
    seek.setThumbTintList(ColorStateList.valueOf(MINT));seek.setContentDescription("Nivell mínim de bateria");
    apply=m.button(body,"Aplica",MINT,()->{
      draft=false;lan.apply(toggle.isChecked(),seek.getProgress()*5);refresh();
    });
    m.label(body,"La primera autorització es fa per Bluetooth. A Xarxes de la Mica, tria Casa o De confiança i desa els canvis. A la resta de xarxes, Pocket només fa servir Bluetooth.",14,MUTED);
    m.label(body,"Tria l’ordre a la Mica, a Ajustos → Connexions. Quan desendollis el rellotge, es recuperarà el funcionament habitual.",14,MUTED);
    m.button(body,"Xarxes de la Mica",INK,()->{
      if(!link.connected || link.watchLocked){m.status("Connecta i desbloqueja la Mica.");return;}
      close();m.openWorkshop("wifi");
    });
    forget=m.button(body,"Retira l’accés local",RED,()->m.dialog("Retira l’accés local?",
        "La Mica deixarà d’acceptar aquest mòbil per Wi-Fi. Conservaràs la vinculació Bluetooth i les xarxes desades.",
        "Retira l’accés",()->{draft=false;lan.revoke();}));
    toggle.setOnCheckedChangeListener((b,on)->{if(!updating){draft=true;refresh();}});
    seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
      public void onProgressChanged(SeekBar s,int v,boolean user){if(user){draft=true;refresh();}}
      public void onStartTrackingTouch(SeekBar s){}
      public void onStopTrackingTouch(SeekBar s){}
    });
    dialog=new AlertDialog.Builder(m).setTitle("Wi-Fi amb USB").setView(scroll).setPositiveButton("Fet",null).create();
    dialog.setOnDismissListener(d->{dialog=null;draft=false;toggle=null;seek=null;threshold=status=null;apply=forget=null;});
    dialog.show();dialog.getWindow().setBackgroundDrawable(m.shape(DARK,24));
    refresh();link.send("&?");
  }
  void refresh(){
    if(dialog==null)return;
    updating=true;
    if(!draft && !lan.saving() && lan.supported){
      toggle.setChecked(lan.enabled);
      seek.setProgress(lan.level/5);
    }
    boolean on=toggle.isChecked(),can=link.connected && !link.watchLocked && lan.supported && !lan.saving();
    boolean enroll=on && !lan.paired();
    int level=seek.getProgress()*5;
    boolean changed=on!=lan.enabled || (on && level!=lan.level) || enroll;
    boolean pending=draft && can && changed;
    status.setText(!link.connected?"Esperant la Mica…":link.watchLocked?"Desbloqueja la Mica per fer canvis.":
        !lan.supported?"Llegint la configuració…":pending?
        (enroll?"Toca «Autoritza i activa» per permetre aquest mòbil.":"Canvis pendents. Toca «Aplica al rellotge»."):lan.detail());
    status.setTextColor(pending || !lan.error.isEmpty()?PEACH:MINT);
    toggle.setEnabled(can);
    threshold.setText("Bateria mínima · "+level+" %");threshold.setTextColor(on?INK:MUTED);
    seek.setEnabled(can && on);seek.setStateDescription(level+" %");
    apply.setText(lan.saving()?"Aplicant…":enroll?"Autoritza i activa":"Aplica al rellotge");
    apply.setEnabled(can && changed);apply.setAlpha(apply.isEnabled()?1f:.55f);
    forget.setVisibility(lan.paired()?View.VISIBLE:View.GONE);forget.setEnabled(can);
    updating=false;
  }
}
