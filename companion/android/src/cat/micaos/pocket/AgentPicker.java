package cat.micaos.pocket;

import android.app.AlertDialog;
import android.text.InputFilter;
import android.view.*;
import android.widget.*;
import java.util.ArrayList;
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
  }
  static void buttons(Main m,LinearLayout target){
    AgentProfiles p=m.link.node.profiles;
    if(p.multiple()){
      LinearLayout row=m.row(target);
      for(int i=0;i<3;i++)if(p.enabled(i)){
        int slot=i;
        Button b=m.button(row,p.label(i),i==p.current?MINT:INK,()->new AgentPicker(m).switchTo(slot));
        b.setSelected(i==p.current);
        b.setContentDescription((i==p.current?"Perfil actiu · ":"Canvia a ")+p.label(i));
        b.setMaxLines(2);b.setEllipsize(android.text.TextUtils.TruncateAt.END);
      }
    }
    m.button(target,m.link.node.selectingAgent()?"Esperant la Mica…":p.multiple()?"Edita els perfils":"Agents i perfils · "+p.name()+"  ›",
      INK,()->new AgentPicker(m).open());
  }
  private boolean available(){
    return !ui.isDestroyed()&&!ui.isFinishing()&&node.offersProfiles()&&node.profiles==before&&
      server.equals(node.display())&&device.equals(ui.prefs.getString(ClawNode.ID,""))&&
      !peer.isEmpty()&&peer.equals(ui.link.peer())&&!ui.link.watchLocked;
  }
  private void switchTo(int slot){
    if(before.current==slot)return;
    send(new AgentProfiles(before.first,before.second,before.provider,before.alternate,slot,before.revision));
  }
  private boolean send(AgentProfiles next){
    if(!available()||!ui.canChangeChannel()||!node.chooseAgent(next)){
      ui.status("Acaba el torn i comprova que la Mica estigui connectada i desbloquejada.");
      return false;
    }
    if(!before.same(next)){
      ui.status("Esperant la confirmació de la Mica…");
      ui.refreshVoiceState();
    }
    return true;
  }
  private void open(){
    if(!available()||node.selectingAgent()){ui.status("Revisa la connexió amb la Mica.");return;}
    AlertDialog loading=new AlertDialog.Builder(ui).setTitle("Agents d’OpenClaw")
      .setMessage("Consultant el teu servidor…").setNegativeButton("Cancel·la",null).show();
    node.discover(ids->{
      if(!loading.isShowing())return;
      loading.dismiss();
      if(available())edit(ids);
      else ui.status("Ha canviat la connexió. Torna a obrir els perfils.");
    });
  }
  private AutoCompleteTextView field(LinearLayout box,String title,String value,ArrayList<String> ids){
    TextView label=ui.label(box,title,15,INK);
    AutoCompleteTextView input=ui.put(box,new AutoCompleteTextView(ui),5);
    input.setId(View.generateViewId());label.setLabelFor(input.getId());
    input.setSingleLine(true);input.setSaveEnabled(false);input.setTextSize(16);input.setTextColor(INK);
    input.setHintTextColor(MUTED);input.setHint("Identificador de l’agent");
    input.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    input.setBackground(ui.shape(DARK,12));
    int pad=ui.dp(12);input.setPadding(pad,pad,pad,pad);input.setMinHeight(ui.dp(49));
    input.setFilters(new InputFilter[]{new InputFilter.LengthFilter(48)});
    input.setAdapter(new ArrayAdapter<>(ui,android.R.layout.simple_dropdown_item_1line,ids));
    input.setText(value,false);
    input.setOnClickListener(v->{if(!ids.isEmpty())input.showDropDown();});
    input.setSelectAllOnFocus(true);
    return input;
  }
  private void edit(ArrayList<String> ids){
    ScrollView scroll=new ScrollView(ui);LinearLayout fields=ui.group(LinearLayout.VERTICAL);
    fields.setPadding(ui.dp(22),ui.dp(8),ui.dp(22),ui.dp(6));scroll.addView(fields);
    ui.label(fields,ids.isEmpty()?"Escriu l’identificador que mostra «openclaw agents list».":
      "Toca un camp per triar un agent del teu servidor. Cada perfil té la seva conversa.",15,MUTED);
    AutoCompleteTextView a=field(fields,"Perfil 1 · OpenClaw",before.first,ids);
    AutoCompleteTextView b=field(fields,"Perfil 2 · opcional",before.second,ids);
    CheckBox extra=null;
    if(other>0&&other<=PocketRelay.INDEX){
      extra=ui.put(fields,new CheckBox(ui),8);extra.setTextColor(INK);extra.setMinHeight(ui.dp(48));
      extra.setText("Inclou "+Brain.providers[other]+" · "+ui.prefs.getString("model",""));
      extra.setChecked(before.matches(ui.prefs));
      ui.label(fields,"Aquest perfil necessita Pocket. Quan el triïs, només aquest assistent rebrà les preguntes.",14,MUTED);
    }else{
      ui.label(fields,"Per afegir una altra IA, tria un proveïdor als ajustos de l’assistent i desa’l com a perfil de Pocket.",14,MUTED);
    }
    TextView hint=ui.label(fields,"Canviar un identificador esborra la còpia del xat d’aquell perfil al rellotge. El xat del servidor es conserva.",14,PEACH);
    final CheckBox include=extra;
    AlertDialog dialog=new AlertDialog.Builder(ui).setTitle("Agents i perfils").setView(scroll)
      .setNegativeButton("Cancel·la",null).setPositiveButton("Desa a la Mica",null).show();
    dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
      String first=a.getText().toString().trim().toLowerCase(Locale.ROOT);
      String second=b.getText().toString().trim().toLowerCase(Locale.ROOT);
      if(!AgentProfiles.validId(first)||!second.isEmpty()&&!AgentProfiles.validId(second)||first.equals(second)){
        hint.setText("Tria dos identificadors diferents. Utilitza lletres, números, guions i guions baixos.");return;
      }
      if(!ids.isEmpty()&&(!ids.contains(first)||!second.isEmpty()&&!ids.contains(second))){
        hint.setText("Tria un identificador de la llista del teu servidor.");return;
      }
      boolean add=include!=null&&include.isChecked();
      int slot=before.current;
      if(slot==1&&second.isEmpty()||slot==2&&!add)slot=0;
      if(send(new AgentProfiles(first,second,add?other:0,add?alternate:0,slot,before.revision)))dialog.dismiss();
      else hint.setText("Acaba el torn o obre de nou els perfils amb la Mica connectada.");
    });
  }
}
