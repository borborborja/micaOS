package cat.micaos.pocket;

import android.app.AlertDialog;
import android.view.*;
import android.widget.*;
import cat.micaos.pocket.AgentProfiles.Directory;
import java.util.Locale;
import static cat.micaos.pocket.Main.*;

/** Profiles are owned by the watch. Selection is shown as active only after
 * acknowledgement, and a delayed dialog cannot retarget another pairing. */
final class AgentPicker {
  private final Main ui;
  private final ClawNode node;
  private final AgentProfiles before;
  private final String peer,device,server;
  private final int other;
  private final long alternate;
  private final String[] agents;
  private int provider;
  private long providerId;
  private Directory directory;
  private boolean fetching;
  private LinearLayout profiles,options;
  private TextView hint;
  private AlertDialog editor,selector;
  private int choosing;
  private AgentPicker(Main m){
    ui=m;node=m.link.node;before=node.profiles;
    peer=m.link.peer();device=m.prefs.getString(ClawNode.ID,"");server=node.display();
    other=m.prefs.getInt("otherProvider",0);
    long key=m.prefs.getLong(AgentProfiles.OTHER_ID,0);
    if(key==0&&other>0){
      key=Brain.newDestination();
      m.prefs.edit().putLong(AgentProfiles.OTHER_ID,key).apply();
    }
    alternate=key;
    agents=new String[]{before.first,before.second,before.third};
    provider=before.provider;providerId=before.alternate;
  }
  static void edit(Main m){new AgentPicker(m).open();}
  static void offerExtra(Main m){
    AgentPicker picker=new AgentPicker(m);
    picker.extra();
    picker.open();
  }
  static void choices(Main m,LinearLayout row){
    AgentProfiles p=m.link.node.profiles;
    boolean three=p.enabled(1)&&p.enabled(2);
    boolean compact=m.getResources().getConfiguration().screenWidthDp<360||m.narrowText();
    boolean stacked=three && (compact||m.getResources().getConfiguration().screenWidthDp<425);
    for(int i=0;i<3;i++)if(p.enabled(i)){
      int slot=i;
      Button b=m.button(row,p.label(i),INK,()->{
        if(m.link.node.profiles!=p){m.status("Ha canviat el perfil. Torna-ho a provar.");return;}
        new AgentPicker(m).switchTo(slot);
      });
      boolean selected=i==p.current;
      int ink=AgentGlyph.accent(i);
      android.graphics.drawable.GradientDrawable surface=m.shape(selected?AgentGlyph.surface(i):CARD,17);
      if(selected)surface.setStroke(m.dp(1),ink);
      b.setBackground(new android.graphics.drawable.RippleDrawable(
        android.content.res.ColorStateList.valueOf(0x4079cbbf),surface,null));
      b.setSelected(selected);b.setTextColor(selected?ink:INK);
      b.setContentDescription((selected?"Perfil actiu · ":"Canvia a ")+p.label(i));
      b.setTooltipText(p.label(i));
      b.setTextSize(compact?13:15);b.setSingleLine();b.setEllipsize(android.text.TextUtils.TruncateAt.MIDDLE);
      AgentGlyph icon=new AgentGlyph(m,i,compact?21:26);
      b.setCompoundDrawablesRelative(stacked?null:icon,stacked?icon:null,null,null);
      b.setCompoundDrawablePadding(m.dp(stacked?1:4));
      b.setPadding(m.dp(compact?5:9),m.dp(5),m.dp(compact?5:9),m.dp(5));
      if(i>0)((LinearLayout.LayoutParams)b.getLayoutParams()).leftMargin=m.dp(6);
    }
  }
  static void buttons(Main m,LinearLayout target){
    AgentProfiles p=m.link.node.profiles;
    if(p.multiple())choices(m,m.row(target));
    m.button(target,m.link.node.selectingAgent()?"Esperant la Mica…":"Agents i mascotes  ›",
      MINT,()->edit(m));
  }
  private boolean available(){
    return !ui.isDestroyed()&&!ui.isFinishing()&&node.offersProfiles()&&node.profiles==before&&
      server.equals(node.display())&&device.equals(ui.prefs.getString(ClawNode.ID,""))&&
      !peer.isEmpty()&&peer.equals(ui.link.peer())&&!ui.link.watchLocked;
  }
  private void switchTo(int slot){
    if(before.current==slot){open();return;}
    send(before.select(slot));
  }
  private boolean send(AgentProfiles next){return send(next,null);}
  private boolean send(AgentProfiles next,Runnable after){
    if(!available()||!ui.canChangeChannel()||!node.chooseAgent(next,after)){
      ui.status("Acaba el torn i comprova que la Mica estigui connectada i desbloquejada.");
      return false;
    }
    if(!before.same(next)){
      ui.status("Esperant la confirmació de la Mica…");
      ui.refreshVoiceState();
    }
    return true;
  }
  private LinearLayout content(ScrollView scroll){
    LinearLayout box=ui.group(LinearLayout.VERTICAL);
    box.setPadding(ui.dp(17),ui.dp(4),ui.dp(17),ui.dp(8));
    scroll.addView(box);
    return box;
  }
  private void fit(AlertDialog d){
    d.getWindow().setBackgroundDrawable(new android.graphics.drawable.InsetDrawable(
      ui.shape(0xff101c1d,24),ui.dp(10)));
    if(ui.getResources().getConfiguration().screenWidthDp<430)
      d.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.WRAP_CONTENT);
    for(int id:new int[]{AlertDialog.BUTTON_NEGATIVE,AlertDialog.BUTTON_POSITIVE}){
      Button b=d.getButton(id);
      if(b!=null){b.setAllCaps(false);b.setMinHeight(ui.dp(48));}
    }
  }
  private void open(){
    if(!available()||node.selectingAgent()){ui.status("Revisa la connexió amb la Mica.");return;}
    ScrollView scroll=new ScrollView(ui);
    LinearLayout panel=content(scroll);
    ui.label(panel,"Cada perfil té una conversa i una mascota. Toca el nom per triar l’agent.",15,MUTED);
    profiles=ui.put(panel,ui.group(LinearLayout.VERTICAL),2);
    hint=ui.label(panel,"",14,PEACH);
    hint.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    editor=new AlertDialog.Builder(ui).setTitle("Agents i mascotes").setView(scroll)
      .setNegativeButton("Tanca",null).setPositiveButton("Desa a la Mica",null).show();
    fit(editor);
    editor.setOnDismissListener(d->{if(selector!=null)selector.dismiss();});
    editor.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->save(-1));
    render();
    fetch();
  }
  private AgentProfiles draft(){
    int current=before.current;
    if(current!=0&&agents[current].isEmpty()&&(current!=2||provider==0))current=0;
    return new AgentProfiles(agents[0],agents[1],before.supportsThird?agents[2]:null,
      provider,providerId,current,before.revision);
  }
  private void render(){
    profiles.removeAllViews();
    AgentProfiles next=draft();
    boolean dirty=!before.same(next),erases=false;
    for(int i=0;i<3;i++){
      final int slot=i;
      boolean external=i==2&&provider!=0;
      boolean exists=next.enabled(i);
      erases|=before.enabled(i)&&(!before.label(i).equals(next.label(i))||
          i==2&&(providerId!=before.alternate||provider!=before.provider));
      LinearLayout card=ui.put(profiles,ui.group(LinearLayout.VERTICAL),10);
      card.setBackground(ui.shape(CARD,19));
      card.setPadding(ui.dp(12),ui.dp(6),ui.dp(12),ui.dp(12));
      int ink=AgentGlyph.accent(i);
      String source=external?"Pocket":exists?"OpenClaw":i==2?"Opcional":"OpenClaw";
      TextView title=ui.label(card,"Perfil "+(i+1)+"  ·  "+source+(i==next.current?"  ·  Actiu":""),14,ink);
      title.setGravity(Gravity.CENTER_VERTICAL);
      title.setCompoundDrawablesRelative(new AgentGlyph(ui,i,32),null,null,null);
      title.setCompoundDrawablePadding(ui.dp(9));
      String name=exists?next.label(i):i==2?"+  Afegeix un tercer perfil":"+  Afegeix un agent";
      Button pick=ui.button(card,name+(exists?"  ▾":""),exists?INK:ink,()->choose(slot));
      pick.setContentDescription("Tria l’agent del perfil "+(i+1)+(exists?" · "+name:""));
      if(exists){
        if(i==0||before.supportsThird){
          String portrait=ui.petName(slot);
          TextView pet=ui.label(card,dirty?"Desa i tria la mascota  ›":portrait.isEmpty()?
            "Tria la mascota  ›":"Mascota · "+portrait+"  ›",15,ink);
          pet.setGravity(Gravity.CENTER);pet.setMinHeight(ui.dp(48));pet.setFocusable(true);
          pet.setContentDescription("Tria la mascota de "+name);
          pet.setOnClickListener(v->{
            if(!before.same(draft()))ui.dialog("Desa els perfils i obre el Taller?",
              "La mascota s’assignarà a "+name+". En canviar un agent s’esborra el xat d’aquell perfil al rellotge.",
              "Desa i continua",()->save(slot));
            else save(slot);
          });
        }else ui.label(card,"Actualitza la Mica per personalitzar aquesta mascota.",14,MUTED);
      }
    }
    hint.setText(erases?"Si canvies un agent, s’esborrarà la còpia del seu xat al rellotge. La conversa del servidor es conserva.":
      provider!=0?"El tercer perfil necessita Pocket.":dirty?"Confirma els canvis per enviar-los a la Mica.":"");
    editor.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(dirty);
    editor.getButton(AlertDialog.BUTTON_NEGATIVE).setText(dirty?"Cancel·la":"Tanca");
  }
  private void save(int slot){
    AgentProfiles next=draft();
    if(!editor.isShowing())return;
    if(!available()||!ui.canChangeChannel()){
      hint.setText("Acaba el torn i torna a obrir els perfils amb la Mica desbloquejada.");return;
    }
    Runnable openPet=slot<0?null:()->{
      if(!ui.isDestroyed()&&!ui.isFinishing()&&peer.equals(ui.link.peer())&&device.equals(ui.prefs.getString(ClawNode.ID,""))&&
          server.equals(node.display())&&node.profiles.same(next)&&node.offersProfiles()&&!ui.link.watchLocked)
        ui.choosePet(slot);
    };
    if(send(next,openPet))editor.dismiss();
    else hint.setText("No s’ha pogut desar. Comprova la connexió i el perfil de Pocket.");
  }
  private void fetch(){
    if(fetching)return;
    fetching=true;
    if(selector!=null&&selector.isShowing())populate();
    node.directory(result->{
      fetching=false;
      if(!editor.isShowing())return;
      directory=available()?result:Directory.offline();
      if(selector!=null&&selector.isShowing())populate();
    });
  }
  private void choose(int slot){
    if(!available()){hint.setText("Ha canviat la connexió. Torna a obrir els perfils.");return;}
    choosing=slot;
    ScrollView scroll=new ScrollView(ui);
    options=content(scroll);
    selector=new AlertDialog.Builder(ui).setTitle("Tria l’agent · Perfil "+(slot+1)).setView(scroll)
      .setNegativeButton("Torna",null).show();
    fit(selector);
    populate();
  }
  private int used(String id){
    for(int i=0;i<3;i++)if(i!=choosing&&agents[i].equals(id))return i+1;
    return 0;
  }
  private void populate(){
    options.removeAllViews();
    if(choosing!=2||before.supportsThird){
      ui.label(options,"OpenClaw",18,MINT);
      if(fetching||directory==null){
        TextView loading=ui.label(options,"Consultant els agents del servidor…",15,MUTED);
        loading.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
      }else{
        Directory d=directory;
        if(!d.problem.isEmpty())ui.label(options,d.problem,15,PEACH);
        else if(d.names.isEmpty())ui.label(options,"El servidor no ha retornat cap agent compatible.",15,PEACH);
        else if(d.names.size()==1)ui.label(options,"El servidor només mostra un agent.",15,MUTED);
        EditText search=null;
        if(d.names.size()>6){
          search=ui.put(options,new EditText(ui),8);
          search.setHint("Cerca per nom o identificador");
          search.setSingleLine(true);search.setMinHeight(ui.dp(48));search.setSaveEnabled(false);
          search.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
          search.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
        }
        java.util.ArrayList<Button> rows=new java.util.ArrayList<>();
        for(String id:d.names.keySet()){
          int used=used(id);
          boolean selected=id.equals(agents[choosing]);
          String name=d.names.get(id);
          String info=name.equalsIgnoreCase(id)?"":id;
          if(id.equals(d.primary))info+=(info.isEmpty()?"":" · ")+"Per defecte";
          if(used!=0)info+=(info.isEmpty()?"":" · ")+"Perfil "+used;
          Button option=ui.button(options,(selected?"✓  ":"")+name+(info.isEmpty()?"":"\n"+info),
            selected?MINT:INK,()->pick(id));
          option.setTag((name+" "+id).toLowerCase(Locale.ROOT));rows.add(option);
          option.setGravity(Gravity.CENTER_VERTICAL|Gravity.START);
          option.setPadding(ui.dp(16),ui.dp(10),ui.dp(12),ui.dp(10));
          option.setEnabled(used==0);option.setSelected(selected);
          if(used!=0)option.setTextColor(MUTED);
        }
        if(search!=null){
          TextView empty=ui.label(options,"No hi ha cap coincidència.",15,MUTED);
          empty.setVisibility(View.GONE);
          search.addTextChangedListener(new android.text.TextWatcher(){
            public void beforeTextChanged(CharSequence text,int start,int count,int after){}
            public void onTextChanged(CharSequence text,int start,int before,int count){}
            public void afterTextChanged(android.text.Editable text){
              String key=text.toString().trim().toLowerCase(Locale.ROOT);
              boolean any=false;
              for(Button row:rows){
                boolean match=row.getTag().toString().contains(key);
                row.setVisibility(match?View.VISIBLE:View.GONE);any|=match;
              }
              empty.setVisibility(any?View.GONE:View.VISIBLE);
            }
          });
        }
        ui.button(options,d.problem.isEmpty()?"Actualitza la llista":"Torna-ho a provar",d.problem.isEmpty()?INK:MINT,this::fetch);
      }
      ui.button(options,"Escriu l’identificador",INK,this::manual);
    }else ui.label(options,"Actualitza la Mica per triar un tercer agent d’OpenClaw.",15,PEACH);
    if(choosing==2){
      ui.label(options,"Un altre assistent amb Pocket",17,VIOLET);
      if(other>0&&other<=PocketRelay.INDEX)ui.button(options,
        (provider==other&&alternate==providerId?"✓  ":"")+Brain.providers[other],INK,()->{
          extra();selector.dismiss();render();
        });
      if(other!=PocketRelay.INDEX)
        ui.button(options,other==0?"Configura un assistent":"Canvia l’assistent de Pocket",VIOLET,this::configure);
    }
    if(choosing>0&&draft().enabled(choosing))
      ui.button(options,"Treu el perfil "+(choosing+1),RED,()->pick(""));
  }
  private void extra(){
    if(other>0&&other<=PocketRelay.INDEX){agents[2]="";provider=other;providerId=alternate;}
  }
  private void pick(String id){
    if(!id.isEmpty()&&(!AgentProfiles.validId(id)||used(id)!=0))return;
    agents[choosing]=id;
    if(choosing==2){provider=0;providerId=0;}
    selector.dismiss();render();
  }
  private void manual(){
    LinearLayout panel=ui.group(LinearLayout.VERTICAL);
    panel.setPadding(ui.dp(22),0,ui.dp(22),0);
    ui.label(panel,"Identificador d’OpenClaw, com ara main.",15,MUTED);
    EditText input=ui.put(panel,new EditText(ui),6);
    input.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    input.setSingleLine(true);input.setSaveEnabled(false);input.setTextSize(17);input.setTextColor(INK);
    input.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    input.setText(agents[choosing]);input.setSelectAllOnFocus(true);
    AlertDialog d=new AlertDialog.Builder(ui).setTitle("Identificador de l’agent").setView(panel)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Tria",null).show();
    d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
      String id=input.getText().toString().trim().toLowerCase(Locale.ROOT);
      if(!AgentProfiles.validId(id))input.setError("Fins a 48 lletres, números, guions i guions baixos. Comença amb una lletra o un número.");
      else if(used(id)!=0)input.setError("Ja és al perfil "+used(id)+".");
      else{d.dismiss();pick(id);}
    });
    input.requestFocus();
    d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
  }
  private void configure(){
    if(!available()||!ui.canChangeChannel()||before.external()||!before.same(draft())){
      selector.dismiss();
      hint.setText("Desa els canvis i selecciona un agent d’OpenClaw abans de configurar Pocket.");return;
    }
    String[] choices=java.util.Arrays.copyOfRange(Brain.providers,1,PocketRelay.INDEX);
    new AlertDialog.Builder(ui).setTitle("Assistent de Pocket").setItems(choices,(d,i)->{
      if(!available()||!ui.canChangeChannel())return;
      selector.dismiss();editor.dismiss();ui.openExtraProvider(i+1);
    }).setNegativeButton("Torna",null).show();
  }
}
