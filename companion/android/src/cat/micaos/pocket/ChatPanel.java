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
  private TextView recipient,waiting;
  private View latest;
  boolean lastOnly(){return m.prefs.getBoolean("chatLastOnly",false);}
  int visibleStart(int count){return lastOnly()?Math.max(0,count-1):0;}
  int anchor(){return latest==null?Integer.MAX_VALUE:Math.max(0,latest.getTop()-d(54));}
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
    input=null;voice=latest=null;recipient=waiting=null;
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
      labels.add("Agents i mascotes");taps.add(()->AgentPicker.edit(m));
    }
    labels.add(lastOnly()?"Vista · Últim torn":"Vista · Xat continu");
    taps.add(()->new AlertDialog.Builder(m).setTitle("Vista del xat a Pocket")
      .setSingleChoiceItems(new String[]{"Xat continu","Última pregunta i resposta"},lastOnly()?1:0,(d,i)->{
        m.prefs.edit().putBoolean("chatLastOnly",i==1).apply();
        d.dismiss();m.openChat();
      }).setNegativeButton("Cancel·la",null).show());
    labels.add("Com es desa la conversa");
    taps.add(()->{
      String message=index==ClawNode.INDEX?
        "La Mica i Pocket comparteixen la sessió d’aquest agent al teu servidor. Si es talla la connexió, comprova el resultat abans de repetir una ordre.":
        index==PocketRelay.INDEX?"El pont fa servir la sessió configurada a Mica Pont.":
        index==0?"Les ordres locals es resolen en aquest telèfon.":
        "Aquest assistent rep el missatge i fins a quatre torns anteriors de la conversa.";
      new AlertDialog.Builder(m).setTitle("Conversa amb "+name)
        .setMessage(message+"\n\nEl xat de Pocket és temporal. Canviar la vista no esborra missatges. Toca la mascota d’una resposta per desar-la al diari. Al rellotge, tria la vista i la durada a Ajustos → Historial del xat.")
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
      Button current=m.button(header,choose?name+"  ▾":name,INK,()->{
        if(m.link.node.offersProfiles())AgentPicker.edit(m);else m.openVoiceSetup();
      });
      current.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
      current.setContentDescription(name+(choose?". Agents i mascotes":". Assistent i veu"));
      current.setTextColor(AgentGlyph.accent(slot));current.setPadding(d(13),0,d(12),0);
      current.setCompoundDrawablePadding(d(10));
      current.setCompoundDrawablesRelative(new AgentGlyph(m,slot,30),null,null,null);
      current.setBackground(m.shape(AgentGlyph.surface(slot),17));
      current.setSingleLine();current.setEllipsize(TextUtils.TruncateAt.END);
    }
    action(header,PocketArt.MORE,"Opcions del xat",INK,CARD,()->options(index,hasChat,erase));
    if(lastOnly() && hasChat){
      m.button(body,"Mostra tot el xat",AgentGlyph.accent(slot),()->{
        m.prefs.edit().putBoolean("chatLastOnly",false).apply();
        m.openChat();
      });
    }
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
      if(choose)m.button(body,"Agents i mascotes",INK,()->AgentPicker.edit(m));
      TextView link=m.label(body,"Assistent i veu  ›",15,AgentGlyph.accent(slot));
      link.setGravity(Gravity.CENTER);link.setMinHeight(d(48));link.setOnClickListener(v->m.openVoiceSetup());
    }
  }
  private LinearLayout bubble(LinearLayout body,boolean mine){
    LinearLayout pane=m.put(body,m.group(LinearLayout.VERTICAL),mine?11:0);
    LinearLayout.LayoutParams lp=(LinearLayout.LayoutParams)pane.getLayoutParams();
    lp.width=-2;lp.gravity=mine?Gravity.END:Gravity.START;
    if(mine)lp.setMarginStart(d(44));
    pane.setPadding(d(14),d(6),d(14),d(11));
    android.graphics.drawable.GradientDrawable surface=m.shape(mine?0xff19463d:CARD,19);
    float r=d(19),tip=d(5);
    surface.setCornerRadii(new float[]{mine?r:tip,mine?r:tip,mine?tip:r,mine?tip:r,r,r,r,r});
    pane.setBackground(surface);
    return pane;
  }
  private void mine(LinearLayout body,String text,String kind){
    LinearLayout mine=bubble(body,true);
    if(!kind.isEmpty())m.label(mine,kind,13,MINT);
    m.label(mine,text,16,0xffd5fff2).setTextIsSelectable(true);
  }
  private LinearLayout reply(LinearLayout body,boolean local,Runnable save){
    LinearLayout row=m.put(body,m.group(LinearLayout.HORIZONTAL),8);
    latest=row;
    ImageView avatar=new ImageView(m);
    avatar.setImageDrawable(new AgentGlyph(m,local?0:slot,32));
    avatar.setBackground(new RippleDrawable(ColorStateList.valueOf(0x4079cbbf),
      m.shape(AgentGlyph.surface(local?0:slot),23),null));
    avatar.setScaleType(ImageView.ScaleType.CENTER);
    row.addView(avatar,d(46),d(46));
    String sender=local?"Mica":name;
    avatar.setContentDescription(sender+(save==null?"":" · Desa al diari"));
    if(save!=null){
      avatar.setFocusable(true);avatar.setTooltipText("Desa al diari");
      avatar.setOnClickListener(v->new AlertDialog.Builder(m).setTitle(sender)
        .setItems(new String[]{"Desa al diari"},(dialog,i)->save.run()).setNegativeButton("Tanca",null).show());
    }
    LinearLayout pane=bubble(row,false);
    LinearLayout.LayoutParams lp=(LinearLayout.LayoutParams)pane.getLayoutParams();
    lp.weight=0;lp.setMarginStart(d(7));lp.setMarginEnd(d(16));
    return pane;
  }
  LinearLayout answer(LinearLayout body,String[] pair,String summary,Runnable save){
    mine(body,pair[0],pair.length>3?"Consulta de notes":pair.length>2?"Acció local":"");
    LinearLayout pane=reply(body,pair.length==3,save);
    TextView text=m.label(pane,pair[1],17,INK);
    if(pair.length!=3)text.setText(Readable.display(pair[1]));
    text.setTextIsSelectable(true);
    if(summary!=null&&!summary.isEmpty()){
      TextView action=m.label(pane,"Activitat de l’agent  ▾",14,AgentGlyph.accent(slot));
      action.setMinHeight(d(48));action.setGravity(Gravity.CENTER_VERTICAL);action.setFocusable(true);
      TextView details=m.label(pane,summary,14,MUTED);
      details.setVisibility(View.GONE);
      action.setOnClickListener(v->{
        boolean open=details.getVisibility()!=View.VISIBLE;
        details.setVisibility(open?View.VISIBLE:View.GONE);
        action.setText(open?"Amaga l’activitat  ▴":"Activitat de l’agent  ▾");
        if(open)details.post(()->details.requestRectangleOnScreen(new android.graphics.Rect(0,0,
          details.getWidth(),details.getHeight())));
      });
    }
    return pane;
  }
  void pending(LinearLayout body,String text){
    if(!text.isEmpty())mine(body,text,"");
    waiting=m.label(reply(body,false,null),"Pensant…",15,AgentGlyph.accent(slot));
    waiting.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
    activity(m.link.node.activity());
  }
  void activity(AgentActivity step){
    if(waiting!=null&&step!=null)waiting.setText(step.display());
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
