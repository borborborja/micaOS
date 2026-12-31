package cat.micaos.pocket;

import android.app.AlertDialog;
import android.os.Build;
import android.speech.*;
import android.view.*;
import android.widget.*;
import java.util.ArrayList;
import static cat.micaos.pocket.Main.*;

/** Reused in voice setup, voice options and the recording editor. */
final class LanguagePicker {
  private final Main ui;
  private final boolean notes;
  private final String peer;
  private final TextView trigger;
  private SpeechLanguages current;
  private Button primary,secondary,swap;
  private TextView hint;
  private CheckBox sync;
  private AlertDialog dialog;
  private SpeechRecognizer probe;
  private LinearLayout models;
  private LanguagePicker(Main m,boolean file,TextView button){
    ui=m;notes=file;peer=m.link.peer();trigger=button;
    current=selected(m,file);
  }
  private static SpeechLanguages selected(Main ui,boolean notes){
    return notes?SpeechLanguages.read(ui.prefs):ui.link.spokenLanguages();
  }
  private static String label(Main ui,boolean notes){
    return (notes?"Transcripció":"Idiomes de veu")+" · "+selected(ui,notes).label()+"  ›";
  }
  static void button(Main ui,LinearLayout pane,boolean notes){
    Button b=ui.button(pane,label(ui,notes),INK,()->{});
    b.setOnClickListener(v->new LanguagePicker(ui,notes,b).open());
  }
  private void open(){
    ScrollView scroll=new ScrollView(ui);
    LinearLayout pane=ui.group(LinearLayout.VERTICAL);
    pane.setPadding(ui.dp(20),ui.dp(4),ui.dp(20),ui.dp(14));
    scroll.addView(pane);
    ui.label(pane,"Principal",15,MINT);
    primary=ui.button(pane,"",INK,()->choose(true));
    ui.label(pane,"Segon idioma · opcional",15,MINT);
    secondary=ui.button(pane,"",INK,()->choose(false));
    swap=ui.button(pane,"Canvia l’ordre",SKY,()->{current=current.swap();refresh();});
    hint=ui.label(pane,"",14,INK);
    SpeechLanguages mobile=SpeechLanguages.read(ui.prefs),watch=ui.link.spokenLanguages();
    if(!mobile.wire().equals(watch.wire()))
      ui.label(pane,"Ara a Pocket · "+mobile.label()+"\nAra a la Mica · "+watch.label(),14,MUTED);
    if(!notes&&ui.link.node.usesNode()&&ui.link.node.voiceMode()==NodeVoice.NOTE)
      ui.label(pane,ui.link.localNote()?"Whisper transcriu al mòbil. L’agent només rep el text.":
        "OpenClaw controla el dictat del servidor. Si surt en anglès, a Assistent i veu toca Transcripció i tria Whisper al mòbil.",14,MUTED);
    if(ui.link.acceptsLanguages()){
      sync=ui.put(pane,new CheckBox(ui),8);
      sync.setText("Aplica-ho també a la Mica");
      sync.setTextColor(INK);sync.setMinHeight(ui.dp(48));sync.setChecked(!notes);
      if(!notes){
        TextView where=ui.label(pane,"Sense marcar, només canvien els idiomes de Pocket. La Mica conserva la tria desada al canell.",14,MUTED);
        where.setVisibility(View.GONE);
        sync.setOnCheckedChangeListener((box,on)->where.setVisibility(on?View.GONE:View.VISIBLE));
      }
    }else if(!notes){
      ui.label(pane,ui.link.connected&&ui.link.watchLocked?"Desbloqueja la Mica per aplicar-li els idiomes.":
        ui.link.connected&&ui.link.installed!=null&&ui.link.installed.beta<20?
        "Pots desar els idiomes a Pocket. Per triar-los també al rellotge, actualitza la Mica a la beta 20 o posterior.":
        "Connecta la Mica actualitzada per desar-hi els idiomes i fer-los servir sense mòbil.",14,MUTED);
    }
    ui.button(pane,"Comprova els idiomes d’Android",SKY,this::check);
    models=ui.put(pane,ui.group(LinearLayout.VERTICAL),0);
    if(notes||WhisperNotes.installed(ui)){
      if(notes)ui.label(pane,"Whisper transcriu les gravacions al mòbil. Amb dos idiomes, en tria un a cada tram.",14,MUTED);
      if(WhisperNotes.installed(ui)){
        ui.button(pane,"Treu el model de Whisper · 190 MB",PEACH,()->ui.dialog("Treu el model de Whisper?",
          "Es conservaran les gravacions i les transcripcions. Si utilitzes Whisper per al canell, hauràs de tornar a baixar el model o triar la transcripció del servidor.","Treu el model",()->{
            if(!ui.canChangeChannel()||ui.link.serviceVoice()){ui.status("Acaba primer la pregunta.");return;}
            ui.status(WhisperNotes.model(ui).delete()?"Model eliminat del mòbil.":"No s’ha pogut treure el model.");
            dialog.dismiss();
            ui.refreshVoiceState();
          }));
      }
    }
    dialog=new AlertDialog.Builder(ui).setTitle("Idiomes de veu").setView(scroll)
      .setPositiveButton("Desa",null).setNegativeButton("Cancel·la",null).create();
    dialog.setOnDismissListener(d->release());
    dialog.show();
    dialog.getWindow().setBackgroundDrawable(new android.graphics.drawable.InsetDrawable(
      ui.shape(CARD,22),ui.dp(10)));
    dialog.getButton(AlertDialog.BUTTON_POSITIVE).setTextColor(MINT);
    dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setTextColor(MUTED);
    dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->save());
    refresh();
  }
  private void choose(boolean first){
    ArrayList<String> names=new ArrayList<>();
    ArrayList<Integer> values=new ArrayList<>();
    if(!first){names.add("Cap · només "+current.name());values.add(-1);}
    for(int i=0;i<languageNames.length;i++)if(first||i!=current.first){
      names.add(languageNames[i]);values.add(i);
    }
    new AlertDialog.Builder(ui).setTitle(first?"Idioma principal":"Segon idioma")
      .setSingleChoiceItems(names.toArray(new String[0]),values.indexOf(first?current.first:current.second),(d,i)->{
        int next=values.get(i);
        current=first?next==current.second?current.swap():new SpeechLanguages(next,current.second):
          new SpeechLanguages(current.first,next);
        d.dismiss();refresh();
      }).setNegativeButton("Cancel·la",null).show();
  }
  private void refresh(){
    release();models.removeAllViews();
    primary.setText(current.name()+"  ▾");
    secondary.setText((current.second<0?"Cap · només "+current.name():languageNames[current.second])+"  ▾");
    swap.setVisibility(current.second<0?View.GONE:View.VISIBLE);
    hint.setText(current.second<0?"Pocket farà servir "+current.name()+" per a les notes i el dictat.":
      (Build.VERSION.SDK_INT>=34?"Android pot alternar entre tots dos si el reconeixedor ho admet i tens els dos idiomes instal·lats.":
        "En aquesta versió d’Android, toca «Canvia l’ordre» abans de dictar en l’altre idioma.")+
      " Els serveis d’un sol idioma utilitzen "+current.name()+".");
  }
  private void save(){
    boolean apply=sync!=null&&sync.isChecked();
    if(apply&&!ui.link.changeLanguages(current,peer)){
      hint.setText("La Mica no està disponible. Acaba el torn, desbloqueja-la o desa només a Pocket.");return;
    }
    current.save(ui.prefs);
    dialog.dismiss();
    trigger.setText(label(ui,notes));ui.refreshVoiceState();
    ui.status(apply?"Esperant que la Mica confirmi els idiomes…":"Idiomes desats a Pocket · "+current.label());
  }
  private void release(){
    if(probe!=null){probe.destroy();probe=null;}
  }
  private void check(){
    release();models.removeAllViews();
    try{
      if(!SpeechRecognizer.isOnDeviceRecognitionAvailable(ui)){
        ui.label(models,"Aquest mòbil no té un reconeixedor local disponible.",14,PEACH);return;
      }
      probe=SpeechRecognizer.createOnDeviceSpeechRecognizer(ui);
      inspect(probe,current.single());
      if(current.second>=0)inspect(probe,current.swap().single());
    }catch(RuntimeException e){unavailable();}
  }
  private void unavailable(){
    release();models.removeAllViews();
    ui.label(models,"El servei d’Android no permet consultar els idiomes. Revisa el dictat sense connexió als ajustos del mòbil.",14,PEACH);
  }
  private static boolean contains(java.util.List<String> values,SpeechLanguages lang){
    String tag=Spoken.locale(lang.code()).toLanguageTag();
    for(String v:values)if(tag.equalsIgnoreCase(v)||lang.code().equalsIgnoreCase(v))return true;
    return false;
  }
  private void inspect(SpeechRecognizer service,SpeechLanguages lang){
    TextView state=ui.label(models,lang.name()+" · Comprovant…",14,MUTED);
    service.checkRecognitionSupport(lang.intent(),ui.getMainExecutor(),new RecognitionSupportCallback(){
      public void onError(int reason){if(probe==service)unavailable();}
      public void onSupportResult(RecognitionSupport result){
        if(probe!=service)return;
        if(contains(result.getInstalledOnDeviceLanguages(),lang)){
          state.setText(lang.name()+" · Instal·lat");state.setTextColor(MINT);
        }else if(contains(result.getPendingOnDeviceLanguages(),lang)){
          state.setText(lang.name()+" · Descàrrega pendent");
        }else if(contains(result.getSupportedOnDeviceLanguages(),lang)){
          state.setText(lang.name()+" · Disponible per descarregar");
          ui.button(models,"Descarrega "+lang.name(),INK,()->{
            if(probe!=service)return;
            try{
              service.triggerModelDownload(lang.intent());
              state.setText(lang.name()+" · Descàrrega sol·licitada a Android");
            }catch(RuntimeException e){unavailable();}
          });
        }else state.setText(lang.name()+" · No consta al reconeixedor local");
      }
    });
  }
}
