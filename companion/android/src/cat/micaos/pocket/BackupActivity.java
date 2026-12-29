package cat.micaos.pocket;

import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.text.*;
import android.widget.*;
import java.util.*;
import java.io.*;
import java.text.DateFormat;
import static cat.micaos.pocket.Main.*;
import static cat.micaos.pocket.BackupPlan.*;
import static cat.micaos.pocket.BackupWire.*;

/** Pick a file with SAF, review its contents and choose the destination(s).
 * Neither an attachment nor an incoming connection ever restores on its own. */
public final class BackupActivity extends DevicePage {
  private static final int OPEN=431,SAVE=432;
  private enum Screen { HOME, CREATE, READY, UNLOCK, REVIEW, DONE }
  private Screen screen=Screen.HOME;
  private boolean full,watch=true,phone=true,encrypted,secrets;
  private BackupArchive archive;
  private BackupPlan plan;
  private File selected;
  private Uri output;
  private boolean restoring;
  private Button apply;
  private LinearLayout paths;
  private final List<Runnable> refresh=new ArrayList<>();

  @Override protected void onCreate(Bundle state){
    super.onCreate(state);
    watch=cable||link!=null&&link.connected;
    if(state!=null){
      String uri=state.getString("finished");
      if(uri!=null){
        output=Uri.parse(uri);full=state.getBoolean("full");encrypted=state.getBoolean("encrypted");
        ready("");return;
      }
    }
    home();
    if(state==null&&getIntent().getBooleanExtra("open",false))choose();
  }
  @Override protected void onSaveInstanceState(Bundle out){
    if(screen==Screen.READY&&output!=null){
      out.putString("finished",output.toString());out.putBoolean("full",full);out.putBoolean("encrypted",encrypted);
    }
    super.onSaveInstanceState(out);
  }
  @Override void back(){
    if(working||screen==Screen.HOME){super.back();return;}
    drop();home();
  }
  private void drop(){
    BackupArchive old=archive;archive=null;plan=null;selected=null;restoring=false;
    if(old!=null)worker.execute(old::dispose);
    refresh.clear();
  }
  @Override void cleanup(){if(archive!=null)archive.dispose();}
  private void home(){
    screen=Screen.HOME;output=null;secrets=encrypted=false;
    getWindow().clearFlags(WindowManager.LayoutParams.FLAG_SECURE);
    page("Còpies i restauració");
    LinearLayout load=card();
    heading(load,"Restaura una còpia",PocketArt.HOME,MINT);
    label(load,"Tria un fitxer i revisa què vols recuperar. La resta es conservarà.",15,MUTED);
    button(load,"Tria un fitxer",MINT,this::choose);
    LinearLayout make=card();
    heading(make,"Crea una còpia",PocketArt.NOTES,PEACH);
    label(make,"Pots desar-la al mòbil o compartir-la amb una altra app.",15,MUTED);
    button(make,"Només configuració · JSON",INK,()->create(false));
    label(make,"Pantalla, connexions, dreceres i preferències.",14,MUTED);
    button(make,"Còpia completa · ZIP",INK,()->create(true));
    label(make,"Inclou també notes, llistes, mascotes, esferes, apps i fitxers associats.",14,MUTED);
    label(body,"Per copiar la Mica cal el firmware beta 8 o posterior. Les còpies automàtiques de veu continuen funcionant per separat.",14,MUTED);
  }
  private void create(boolean everything){
    screen=Screen.CREATE;full=everything;
    page(full?"Còpia completa":"Només configuració");
    LinearLayout source=card();heading(source,"Què vols incloure?",PocketArt.DEVICE,MINT);
    CheckBox w=check(source,"Mica · rellotge",watch),p=check(source,"Pocket · aquest mòbil",phone);
    LinearLayout transport=card();routes(transport);
    transport.setVisibility(watch?View.VISIBLE:View.GONE);
    w.setOnCheckedChangeListener((v,on)->{watch=on;transport.setVisibility(on?View.VISIBLE:View.GONE);});
    p.setOnCheckedChangeListener((v,on)->phone=on);
    LinearLayout privacy=card();
    heading(privacy,"Privadesa",PocketArt.LOCK,PEACH);
    CheckBox protect=check(privacy,"Protegeix amb una contrasenya",encrypted);
    CheckBox privateData=check(privacy,"Inclou claus i xarxes Wi-Fi",secrets);
    label(privacy,"Les contrasenyes Wi-Fi, les claus d’assistents, Casa i les subscripcions privades només es poden desar xifrades.",14,MUTED);
    TextView format=label(privacy,"",14,MINT);
    Runnable hint=()->format.setText(encrypted?"Fitxer protegit · .micabackup":
      full?"ZIP sense xifrar · Inclou dades personals":"JSON sense xifrar · Pot incloure ubicació i recordatoris");
    protect.setOnCheckedChangeListener((v,on)->{encrypted=on;if(!on)privateData.setChecked(false);hint.run();});
    privateData.setOnCheckedChangeListener((v,on)->{secrets=on;if(on)protect.setChecked(true);});
    hint.run();
    label(body,"El PIN, el patró, els vincles, els permisos, el node d’OpenClaw i els registres de diagnòstic no es copien.",14,MUTED);
    dock();button(footer,"Prepara la còpia",MINT,()->{
      if(!phone&&!watch){error("Tria la Mica, Pocket o tots dos.");return;}
      permit(watch,()->{if(encrypted)password(true);else export(null);});
    });
  }
  private EditText secret(LinearLayout view,String hint){
    EditText input=put(view,new EditText(this),7);
    input.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_VARIATION_PASSWORD);
    input.setHint(hint);input.setSingleLine(true);input.setSaveEnabled(false);
    input.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    input.setFilters(new InputFilter[]{new InputFilter.LengthFilter(256)});
    return input;
  }
  private char[] passwordOf(EditText input){
    char[] result=new char[input.length()];input.getText().getChars(0,input.length(),result,0);return result;
  }
  private void password(boolean create){
    LinearLayout fields=column();fields.setPadding(dp(20),dp(6),dp(20),0);
    EditText one=secret(fields,"Contrasenya"),two=create?secret(fields,"Repeteix la contrasenya"):null;
    AlertDialog dialog=new AlertDialog.Builder(this).setTitle(create?"Protegeix la còpia":"Obre la còpia protegida")
      .setMessage(create?"Com a mínim 10 caràcters. Conserva-la en un lloc segur. Sense ella no podràs recuperar les dades.":
        "Es comprovarà tot el fitxer abans de restaurar res.")
      .setView(fields).setNegativeButton("Cancel·la",null).setPositiveButton(create?"Crea":"Obre",null).create();
    dialog.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    dialog.setOnDismissListener(d->{one.getText().clear();if(two!=null)two.getText().clear();});
    dialog.setOnShowListener(d->dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
      if(create&&one.length()<10||one.length()==0){one.setError(create?"Calen almenys 10 caràcters":"Escriu la contrasenya");return;}
      if(two!=null&&!TextUtils.equals(one.getText(),two.getText())){two.setError("Les contrasenyes no coincideixen");return;}
      char[] pass=passwordOf(one);dialog.dismiss();
      if(create)export(pass);else inspect(pass);
    }));
    dialog.show();
  }
  private void export(char[] password){
    run("Creant la còpia",()->{
      BackupArchive data=null;
      try{
        data=new BackupArchive(BackupFile.work(this));data.full=full;
        if(watch)try(BackupWire wire=new BackupWire(port(),this::progress)){data.fromWatch(wire,secrets);}
        if(phone){
          progress("Recollint dades de Pocket…",-1);
          new BackupPhone(this).collect(data,secrets);
        }
        progress("Verificant les dades…",-1);
        File done=data.write(password,this::progress);
        Uri id=BackupFile.freeze(this,done,full,encrypted);
        int files=data.files.size();
        return ()->{output=id;ready(full?files+" fitxers i configuració":"Configuració");};
      }finally{
        if(password!=null)Arrays.fill(password,'\0');
        if(data!=null)data.dispose();
      }
    });
  }
  private void ready(String detail){
    screen=Screen.READY;page("Còpia preparada");
    try{
      File file=BackupFile.file(this,output);
      LinearLayout box=card();
      heading(box,BackupFile.title(file),PocketArt.NOTES,MINT);
      label(box,(detail.isEmpty()?"":detail+" · ")+size(file.length()),15,MUTED);
      label(box,encrypted?"Protegida amb contrasenya. Envia la contrasenya per una altra via.":
        "Sense xifrar. Revisa amb qui comparteixes les dades personals.",15,encrypted?MINT:PEACH);
      button(box,"Desa una còpia",MINT,()->{
        try{
          startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
            .setType(BackupFile.type(output)).putExtra(Intent.EXTRA_TITLE,BackupFile.title(file)),SAVE);
        }catch(ActivityNotFoundException e){error("No s’ha trobat cap gestor de fitxers.");}
      });
      button(box,"Comparteix…",INK,()->{
        try{startActivity(BackupFile.send(this,output));}
        catch(Exception e){error("No s’ha pogut compartir el fitxer. Comprova que no hagi caducat.");}
      });
      label(body,"Aquesta còpia temporal caduca en una hora. Desa-la si la vols conservar.",14,MUTED);
      button(body,"Acaba",INK,this::home);
    }catch(IOException e){home();error("La còpia temporal ha caducat. Torna a crear-la.");}
  }
  private void choose(){
    try{
      startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
        .setType("*/*").putExtra(Intent.EXTRA_TITLE,"Tria una còpia JSON, ZIP o .micabackup"),OPEN);
    }catch(ActivityNotFoundException e){error("No hi ha cap gestor de fitxers disponible.");}
  }
  @Override protected void onActivityResult(int requestCode,int resultCode,Intent data){
    super.onActivityResult(requestCode,resultCode,data);
    if(resultCode!=RESULT_OK||data==null||data.getData()==null||working)return;
    Uri picked=data.getData();
    if(requestCode==SAVE&&output!=null){
      run("Desant la còpia",()->{
        progress("Copiant el fitxer…",-1);BackupFile.save(this,output,picked);
        return ()->ready("Còpia desada");
      });
    }else if(requestCode==OPEN){
      drop();
      run("Obrint la còpia",()->{
        BackupFile.checkExternal(picked);
        archive=new BackupArchive(BackupFile.work(this));selected=archive.temp();
        long available=archive.work.getUsableSpace()-BackupArchive.FREE;
        try(InputStream in=getContentResolver().openInputStream(picked);OutputStream out=new FileOutputStream(selected)){
          if(in==null)throw invalid();
          BackupArchive.pipe(in,out,Math.min(BackupArchive.TOTAL+(4L<<20),available));
        }
        boolean locked=BackupCipher.protectedFile(selected);
        return ()->{if(locked)unlock(true);else inspect(null);};
      });
    }
  }
  private void unlock(boolean showDialog){
    screen=Screen.UNLOCK;page("Còpia protegida");
    button(body,"Escriu la contrasenya",MINT,()->password(false));
    button(body,"Tria un altre fitxer",INK,this::choose);
    if(showDialog)password(false);
  }
  private void inspect(char[] password){
    run("Verificant la còpia",()->{
      try{
        BackupArchive review=new BackupArchive(BackupFile.work(this));
        try{
          review.open(selected,password,this::progress);
          plan=new BackupPlan(review);
        }catch(Exception e){review.dispose();throw e;}
        archive.dispose();archive=review;selected=null;
        return this::review;
      }finally{if(password!=null)Arrays.fill(password,'\0');}
    });
  }
  private void updateCount(){
    int n=plan.count();
    apply.setText(n==0?"Tria què vols recuperar":"Revisa i restaura · "+n);
    apply.setEnabled(n>0);apply.setAlpha(n>0?1f:.5f);
    paths.setVisibility(plan.watch()?View.VISIBLE:View.GONE);
    for(Runnable update:refresh)update.run();
  }
  private void group(String name,List<Choice> items,boolean first){
    LinearLayout box=card();
    TextView title=label(box,name,17,INK);
    title.setAccessibilityHeading(true);
    LinearLayout controls=row(box,1);
    Button expand=button(controls,"",INK,()->{});
    Button all=button(controls,"",INK,()->{});
    LinearLayout list=put(box,column(),2);
    class Rows {
      int shown;
      boolean open;
      Button more;
      boolean changing;
      final ArrayList<CheckBox> boxes=new ArrayList<>();
      void append(){
        if(more!=null)list.removeView(more);
        for(int end=Math.min(items.size(),shown+40);shown<end;++shown){
          Choice c=items.get(shown);
          CheckBox b=check(list,c.title,c.selected);
          b.setContentDescription(c.title+". "+c.detail);
          TextView value=label(list,c.detail,14,c.secret?PEACH:MUTED);
          value.setMaxLines(3);value.setEllipsize(TextUtils.TruncateAt.END);
          value.setPadding(dp(34),0,0,dp(9));
          value.setOnClickListener(v->b.toggle());
          b.setOnCheckedChangeListener((v,on)->{if(!changing){c.selected=on;updateCount();}});
          boxes.add(b);
        }
        if(shown<items.size())more=button(list,"Mostra’n més",INK,this::append);
      }
      void toggle(){
        open=!open;if(open&&shown==0)append();
        list.setVisibility(open?View.VISIBLE:View.GONE);
        expand.setText(open?"Amaga":"Mostra");
      }
      void sync(){
        int n=0;for(Choice c:items)if(c.selected)n++;
        title.setText(name+"   ·   "+n+"/"+items.size());
        all.setText(n==items.size()?"Cap":"Tots");
        changing=true;
        for(int i=0;i<shown;i++)boxes.get(i).setChecked(items.get(i).selected);
        changing=false;
      }
    }
    Rows rows=new Rows();
    rows.open=!first;rows.toggle();refresh.add(rows::sync);
    expand.setOnClickListener(v->rows.toggle());
    title.setOnClickListener(v->rows.toggle());
    all.setOnClickListener(v->{
      boolean on=false;for(Choice c:items)if(!c.selected)on=true;
      for(Choice c:items)c.selected=on;
      updateCount();
    });
  }
  private void review(){
    screen=Screen.REVIEW;page("Tria què vols recuperar");
    refresh.clear();
    if(archive.encrypted)getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    label(body,DateFormat.getDateTimeInstance(DateFormat.MEDIUM,DateFormat.SHORT,new Locale("ca","ES")).format(new Date(archive.created))+
      (archive.full?" · Completa":" · Configuració"),15,MINT);
    label(body,"Només s’aplicaran els elements marcats. Comprova els permisos i la privadesa abans de continuar.",14,MUTED);
    LinearLayout both=row(body,0);
    button(both,"Marca-ho tot",INK,()->{for(Choice c:plan.choices)c.selected=true;updateCount();});
    button(both,"Desmarca-ho tot",INK,()->{for(Choice c:plan.choices)c.selected=false;updateCount();});
    paths=card();routes(paths);
    Map<String,List<Choice>> groups=new LinkedHashMap<>();
    for(Choice c:plan.choices)groups.computeIfAbsent(c.group,key->new ArrayList<>()).add(c);
    boolean first=true;
    for(Map.Entry<String,List<Choice>> section:groups.entrySet()){
      group(section.getKey(),section.getValue(),first);first=false;
    }
    dock();apply=button(footer,"Revisa i restaura",MINT,this::confirm);updateCount();
  }
  private void confirm(){
    try{plan.check();}catch(Exception e){error(e instanceof Problem?e.getMessage():"Revisa la selecció.");return;}
    StringBuilder summary=new StringBuilder();
    for(Choice c:plan.choices)if(c.selected)summary.append("\n• ").append(c.mica?"Mica · ":"Pocket · ").append(c.title).append('\n');
    new AlertDialog.Builder(this).setTitle(plan.count()==1?"Vols restaurar aquest element?":"Vols restaurar "+plan.count()+" elements?")
      .setMessage("Els valors triats substituiran els actuals. Els fitxers es desen un a un. Si s’interromp la connexió, els ja desats es conservaran."+
        (plan.personal()?"\n\nLa selecció inclou credencials privades.":"")+
        (plan.watch()?"\n\nConfirma també al rellotge per "+(cable?"USB.":link!=null?link.channel()+".":"Pocket."):"")+"\n"+summary)
      .setNegativeButton("Revisa",null).setPositiveButton("Restaura",(d,w)->permit(plan.watch(),this::restore)).show();
  }
  private void restore(){
    restoring=true;plan.applied=plan.unchanged=0;
    run("Restaurant la còpia",()->{
      if(plan.watch())try(BackupWire wire=new BackupWire(port(),this::progress)){plan.restoreWatch(wire);}
      plan.restorePhone(new BackupPhone(this),this::progress);
      return ()->{
        int applied=plan.applied,kept=plan.unchanged;
        boolean mica=plan.watch(),music=false,permissions=false;
        for(Choice c:plan.choices)if(c.selected){
          if(!c.entries.isEmpty()&&c.entries.get(0).name.equals("mica/music.hwm"))music=true;
          if(!c.mica)for(String key:c.keys)
            if(key.startsWith("calendar")||BackupPhone.notificationSetting(key)||Arrays.asList("assistant","apiKey","relay","remember","memory",
              "relaySpeech","nodeSpeech",AgendaSync.PLACE).contains(key))permissions=true;
        }
        drop();screen=Screen.DONE;page("Restauració completada");
        LinearLayout box=card();heading(box,applied==0?"Tot al dia":applied==1?"S’ha desat un element":"S’han desat "+applied+" elements",PocketArt.HOME,MINT);
        if(kept>0)label(box,kept==1?"Un element ja hi era.":kept+" elements ja hi eren.",15,MUTED);
        if(mica&&link!=null&&link.connected)link.send("H?");
        if(permissions)label(box,"Revisa els permisos de veu, notificacions i agenda abans de compartir dades amb la Mica.",15,MUTED);
        if(music)label(box,"Reinicia la Mica per carregar la biblioteca de música.",15,PEACH);
        button(body,"Torna a Pocket",MINT,this::finish);
      };
    });
  }
  @Override void failed(String reason){
    if(restoring&&plan!=null){
      reason+="\n\nElements confirmats · "+plan.applied+". Comprova l’últim element abans de repetir.";
      restoring=false;review();
    }else if(screen==Screen.READY&&output!=null)ready("");
    else if(screen==Screen.UNLOCK&&selected!=null)unlock(false);
    else if(screen==Screen.CREATE)create(full);
    else{drop();home();}
    error(reason);
  }
}
