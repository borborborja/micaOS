package cat.micaos.pocket;

import android.app.AlertDialog;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.RippleDrawable;
import android.text.*;
import android.view.*;
import android.view.inputmethod.EditorInfo;
import android.widget.*;
import java.util.ArrayList;
import static cat.micaos.pocket.Main.*;

/** Phone chat. Only messages scroll. Destination and input stay in reach. */
final class ChatPanel {
  private final Main m;
  private final LinearLayout header,dock;
  private int slot;
  private String name;
  private EditText input;
  private View voice;
  private TextView recipient;
  ChatPanel(Main ui,LinearLayout root){
    m=ui;
    header=m.group(LinearLayout.HORIZONTAL);
    header.setPadding(d(14),0,d(12),d(6));
    dock=m.group(LinearLayout.HORIZONTAL);
    dock.setPadding(d(10),d(8),d(10),d(8));
    dock.setBackgroundColor(PAPER);
    root.addView(header,root.getChildCount()-1,new LinearLayout.LayoutParams(-1,-2));
    root.addView(dock,-1,-2);
    reset();
  }
  private int d(int n){return m.dp(n);}
  void reset(){
    header.removeAllViews();dock.removeAllViews();
    header.setVisibility(View.GONE);dock.setVisibility(View.GONE);
    input=null;voice=null;recipient=null;
  }
  private FrameLayout action(LinearLayout parent,int icon,String title,int ink,int surface,Runnable tap){
    FrameLayout hit=new FrameLayout(m);hit.setContentDescription(title);hit.setFocusable(true);
    int size=d(48);
    hit.setBackground(new RippleDrawable(ColorStateList.valueOf(0x4079cbbf),m.shape(surface,23),null));
    hit.addView(new PocketArt(m,icon,ink),new FrameLayout.LayoutParams(d(24),d(24),Gravity.CENTER));
    hit.setOnClickListener(v->tap.run());
    hit.setAccessibilityDelegate(new View.AccessibilityDelegate(){
      @Override public void onInitializeAccessibilityNodeInfo(View v,android.view.accessibility.AccessibilityNodeInfo info){
        super.onInitializeAccessibilityNodeInfo(v,info);
        info.setClassName(Button.class.getName());
      }
    });
    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(size,size);
    if(parent.getChildCount()!=0&&parent.getChildAt(parent.getChildCount()-1)!=recipient)lp.leftMargin=d(6);
    parent.addView(hit,lp);
    return hit;
  }
  private void options(int index,boolean hasChat,Runnable erase){
    final String name=this.name;
    ArrayList<String> labels=new ArrayList<>();
    ArrayList<Runnable> taps=new ArrayList<>();
    labels.add("Assistent i veu");taps.add(m::openVoiceSetup);
    if(m.link.node.offersProfiles()){
      labels.add("Agents i perfils");taps.add(()->AgentPicker.edit(m));
    }
    labels.add("Com es desa la conversa");
    taps.add(()->{
      String message=index==ClawNode.INDEX?
        "La Mica i Pocket comparteixen la sessió d’aquest agent al teu servidor. Si es talla la connexió, comprova el resultat abans de repetir una ordre.":
        index==PocketRelay.INDEX?"El pont fa servir la sessió configurada a Mica Pont.":
        index==0?"Les ordres locals es resolen en aquest telèfon.":
        "Aquest assistent rep el missatge i fins a quatre torns anteriors de la conversa.";
      new AlertDialog.Builder(m).setTitle("Conversa amb "+name)
        .setMessage(message+"\n\nEl xat de Pocket és temporal. Desa al diari només allò que vulguis conservar. Al rellotge pots triar la durada a Ajustos → Historial del xat.")
        .setPositiveButton("Fet",null).show();
    });
    if(hasChat){
      labels.add("Esborra la conversa d’aquest perfil");
      taps.add(()->m.dialog("Esborra el xat amb "+name+"?",
        "S’eliminaran els missatges d’aquest perfil a Pocket. Es conserven el diari i les còpies del rellotge i del servidor.",
        "Esborra del mòbil",erase));
    }
    new AlertDialog.Builder(m).setTitle(name)
      .setItems(labels.toArray(new String[0]),(dialog,i)->taps.get(i).run()).setNegativeButton("Cancel·la",null).show();
  }
  void start(int index,LinearLayout body,boolean hasChat,Runnable erase){
    header.setVisibility(View.VISIBLE);
    ClawNode node=m.link.node;
    AgentProfiles profiles=node.profiles;
    slot=node.active()?profiles.current:0;
    name=node.active()?profiles.name():index==0?"Mica":Brain.providers[index];
    boolean choose=node.offersProfiles();
    if(choose&&profiles.multiple()){
      AgentPicker.choices(m,m.put(header,m.group(LinearLayout.HORIZONTAL),0));
    }else{
      Button current=m.button(header,name,INK,()->{
        if(m.link.node.offersProfiles())AgentPicker.edit(m);else m.openVoiceSetup();
      });
      current.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
      current.setContentDescription(name+(choose?". Agents i perfils":". Assistent i veu"));
      current.setTextColor(AgentGlyph.accent(slot));current.setPadding(d(13),0,d(12),0);
      current.setCompoundDrawablePadding(d(10));
      current.setCompoundDrawablesRelative(new AgentGlyph(m,slot,30),null,null,null);
      current.setBackground(m.shape(AgentGlyph.surface(slot),17));
      current.setSingleLine();current.setEllipsize(TextUtils.TruncateAt.END);
    }
    action(header,PocketArt.MORE,"Opcions del xat",INK,CARD,()->options(index,hasChat,erase));
    if(index==0||node.active()&&!node.chatReady()){
      final boolean local=index==0&&!node.active();
      LinearLayout card=m.put(body,m.group(LinearLayout.VERTICAL),8);
      card.setBackground(m.shape(CARD,20));card.setPadding(d(15),d(10),d(15),d(14));
      m.label(card,local?"Ordres locals":"Revisa l’assistent",19,local?MINT:PEACH);
      m.label(card,local?"Pots escriure «Afegeix llet a la llista de la compra» o triar un assistent per fer-li preguntes.":
        node.active()&&profiles.external()&&!profiles.matches(m.prefs)?"Aquest perfil necessita la configuració original de Pocket. Obre els perfils per canviar d’agent.":node.status,15,INK);
      m.button(card,local?"Configura l’assistent":"Assistent i veu",MINT,m::openVoiceSetup);
    }else if(!hasChat){
      ImageView avatar=m.put(body,new ImageView(m),30);
      avatar.setImageDrawable(new AgentGlyph(m,slot,68));
      avatar.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
      TextView title=m.label(body,"Parla amb "+name,23,INK);title.setGravity(Gravity.CENTER);
      TextView line=m.label(body,index==ClawNode.INDEX?"OpenClaw · Mateixa sessió que a la Mica":
        Brain.providers[index]+" · "+m.prefs.getString("model",""),15,MUTED);
      line.setGravity(Gravity.CENTER);
      TextView link=m.label(body,"Assistent i veu  ›",15,AgentGlyph.accent(slot));
      link.setGravity(Gravity.CENTER);link.setMinHeight(d(48));link.setOnClickListener(v->m.openVoiceSetup());
    }
  }
  private LinearLayout bubble(LinearLayout body,boolean mine){
    LinearLayout pane=m.put(body,m.group(LinearLayout.VERTICAL),mine?16:6);
    LinearLayout.LayoutParams lp=(LinearLayout.LayoutParams)pane.getLayoutParams();
    lp.width=-2;lp.gravity=mine?Gravity.END:Gravity.START;
    if(mine)lp.setMarginStart(d(33));else lp.setMarginEnd(d(14));
    pane.setPadding(d(15),d(8),d(15),d(12));
    pane.setBackground(m.shape(mine?0xff173b34:CARD,19));
    return pane;
  }
  private TextView heading(LinearLayout pane,String text,int color){
    TextView title=m.label(pane,text,13,color);
    title.setTypeface(Typeface.create("sans-serif-medium",0));
    title.setSingleLine();title.setEllipsize(TextUtils.TruncateAt.END);
    return title;
  }
  LinearLayout answer(LinearLayout body,String[] pair,Runnable save){
    LinearLayout mine=bubble(body,true);
    heading(mine,pair.length>3?"Consulta de notes":pair.length>2?"Acció local":"Tu",MINT);
    m.label(mine,pair[0],16,INK).setTextIsSelectable(true);
    LinearLayout pane=bubble(body,false);
    TextView who=heading(pane,pair.length==3?"Mica":name,AgentGlyph.accent(slot));
    who.setCompoundDrawablesRelative(new AgentGlyph(m,slot,21),null,null,null);
    who.setCompoundDrawablePadding(d(5));
    TextView text=m.label(pane,pair[1],17,INK);
    if(pair.length!=3)text.setText(Readable.display(pair[1]));
    text.setTextIsSelectable(true);
    TextView diary=m.label(pane,"Desa al diari",14,MUTED);
    diary.setMinHeight(d(48));diary.setGravity(Gravity.CENTER_VERTICAL|Gravity.START);
    diary.setOnClickListener(v->save.run());diary.setFocusable(true);
    pane.setPadding(d(15),d(6),d(15),d(1));
    return pane;
  }
  void pending(LinearLayout body,String text){
    if(!text.isEmpty()){
      LinearLayout mine=bubble(body,true);
      heading(mine,"Tu",MINT);
      m.label(mine,text,16,INK).setTextIsSelectable(true);
    }
    TextView waiting=m.label(body,name+" · Pensant…",15,AgentGlyph.accent(slot));
    waiting.setPadding(d(10),d(8),0,0);
    waiting.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
  }
  void keyboard(boolean showing,int available){
    if(input==null)return;
    // Keep the destination visible even in a short landscape window.
    boolean tiny=showing&&available<d(211);
    header.setVisibility(tiny?View.GONE:View.VISIBLE);
    recipient.setVisibility(tiny?View.VISIBLE:View.GONE);
    if(voice!=null)voice.setVisibility(tiny?View.GONE:View.VISIBLE);
    input.setHorizontallyScrolling(tiny);
    input.setMaxLines(!showing?4:tiny?1:available<d(356)?2:3);
    int pad=d(tiny?2:8);
    dock.setPadding(d(10),pad,d(10),pad);
  }
  EditText composer(String draft,boolean sending,Runnable dictate,Runnable speak,Runnable send,Runnable stop){
    dock.setVisibility(View.VISIBLE);
    final String name=this.name;
    recipient=new TextView(m);recipient.setText(name);recipient.setTextColor(AgentGlyph.accent(slot));
    recipient.setTextSize(14);recipient.setMaxWidth(d(m.getResources().getConfiguration().screenWidthDp<360?72:120));
    recipient.setSingleLine();recipient.setEllipsize(TextUtils.TruncateAt.MIDDLE);
    recipient.setContentDescription("Perfil actiu · "+name);recipient.setTooltipText(name);
    recipient.setCompoundDrawablesRelative(new AgentGlyph(m,slot,21),null,null,null);
    recipient.setCompoundDrawablePadding(d(5));recipient.setVisibility(View.GONE);
    dock.addView(recipient,-2,-2);
    if(!sending)voice=action(dock,PocketArt.MIC,"Dicta o parla i envia",MINT,CARD,()->
      new AlertDialog.Builder(m).setTitle("Micròfon del mòbil")
        .setItems(new String[]{"Dicta i revisa el text","Parla i envia a "+name},(dialog,i)->{
          if(i==0)dictate.run();else speak.run();
        }).setNegativeButton("Cancel·la",null).show());
    final EditText e=m.put(dock,new EditText(m),6);input=e;
    e.setTextSize(16);e.setTextColor(INK);e.setHintTextColor(MUTED);
    e.setHint("Escriu a "+name+"…");
    e.setBackground(m.shape(CARD,21));e.setPadding(d(15),d(11),d(10),d(11));
    e.setSaveEnabled(false);e.setMinHeight(d(49));e.setMinLines(1);e.setMaxLines(4);
    e.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
    e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(8000)});
    e.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_CAP_SENTENCES|InputType.TYPE_TEXT_FLAG_MULTI_LINE);
    e.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
    e.setImeOptions(EditorInfo.IME_ACTION_SEND|EditorInfo.IME_FLAG_NO_EXTRACT_UI);
    e.setOnEditorActionListener((v,id,key)->{
      if(sending||id!=EditorInfo.IME_ACTION_SEND)return false;
      send.run();return true;
    });
    e.setText(draft);e.setSelection(e.length());
    if(sending)action(dock,PocketArt.STOP,"Atura",RED,0xff40232c,stop);
    else{
      View go=action(dock,PocketArt.UP,"Envia",PAPER,MINT,send);
      e.addTextChangedListener(new TextWatcher(){
        public void onTextChanged(CharSequence s,int p,int b,int c){}
        public void beforeTextChanged(CharSequence s,int p,int c,int a){}
        public void afterTextChanged(Editable s){
          boolean ready=!s.toString().trim().isEmpty();go.setEnabled(ready);go.setAlpha(ready?1:.45f);
        }
      });
      go.setEnabled(!draft.trim().isEmpty());go.setAlpha(go.isEnabled()?1:.45f);
    }
    return e;
  }
}
