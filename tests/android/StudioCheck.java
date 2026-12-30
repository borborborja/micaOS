package cat.micaos.pocket;

import android.app.Instrumentation;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.content.*;
import java.util.*;
import java.util.zip.CRC32;
import java.lang.reflect.*;
import java.io.*;
import java.util.concurrent.*;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.CalendarCheck.require;

/** Run the APK's actual WebView and message port. Only the GATT peer is simulated. */
final class StudioCheck {
  private final Instrumentation test;
  private Main activity;
  private final Field authenticated,queue;
  private final Method complete,receive;
  StudioCheck(Instrumentation test)throws Exception{
    this.test=test;
    queue=Link.class.getDeclaredField("outgoing");queue.setAccessible(true);
    authenticated=Link.class.getDeclaredField("authenticated");authenticated.setAccessible(true);
    complete=Link.class.getDeclaredMethod("studioComplete",boolean.class);complete.setAccessible(true);
    receive=Link.class.getDeclaredMethod("receive",byte[].class);receive.setAccessible(true);
  }
  StudioCheck(Instrumentation test,Main activity)throws Exception{
    this(test);this.activity=activity;
  }
  String js(String expression)throws Exception{
    ArrayBlockingQueue<String> response=new ArrayBlockingQueue<>(1);
    test.runOnMainSync(()->{
      require(activity.workshop!=null,"Missing workshop");
      String source="(()=>{const root=document.querySelector('main')?.shadowRoot;if(!root)return false;"+
        "const $=id=>root.getElementById(id);return "+expression+"})()";
      activity.workshop.web.evaluateJavascript(source,r->response.add(r==null?"null":r));
    });
    String text=response.poll(4,TimeUnit.SECONDS);
    require(text!=null,"WebView unresponsive");
    return text;
  }
  void until(String expression)throws Exception{until(expression,100);}
  void catalogueApp(String id)throws Exception{
    js("($('appsTab').click(),$('browseApps').click())");
    until("!$('store').hidden && !$('store').inert && !!$('shopGrid')?.querySelector('[data-item="+id+"]')",220);
    js("$('shopGrid').querySelector('[data-item="+id+"]').click()");
    until("!!$('shopInstall') && !$('shopInstall').disabled");
    js("$('shopInstall').click()");
  }
  void leaveStore()throws Exception{
    until("!$('store').inert && !$('shopLeave').hidden && $('shopInstall')?.disabled",320);
    js("$('shopLeave').click()");
    until("$('store').hidden && !$('apps').hidden && !$('apps').inert");
  }
  void local(String name,String source)throws Exception{
    js("(()=>{const t=new DataTransfer(),p=$('shopFile');t.items.add(new File(["+source+"],"+JSONObject.quote(name)+"));"+
       "p.files=t.files;p.dispatchEvent(new Event('change'));return true})()");
  }
  void until(String expression,int attempts)throws Exception{
    for(int i=0;i<attempts;i++){if("true".equals(js(expression)))return;Thread.sleep(45);}
    throw new AssertionError("Workshop condition failed "+expression+", "+js("$('status').textContent"));
  }
  // Deliver touch events to Android's real WebView, not synthetic DOM
  // events. The test only addresses the current Activity's own window.
  void drag(String selector,String target)throws Exception{
    String startRect="root.querySelector("+JSONObject.quote(selector)+").getBoundingClientRect()";
    String destination=target==null?startRect:"root.querySelector("+JSONObject.quote(target)+").getBoundingClientRect()";
    js("(()=>{const a="+startRect+",b="+destination+";"+
        "scrollBy(0,(a.y+a.height/2+b.y+b.height/2-innerHeight)/2);return true})()");
    Thread.sleep(140);
    JSONArray rect=new JSONArray(js("(()=>{const a="+startRect+",b="+destination+";"+
        "return [a.x+a.width/2,a.y+a.height/2,b.x+65,b.y+12,innerWidth,innerHeight]})()"));
    int width=rect.getInt(4),height=rect.getInt(5);
    float x=(float)rect.getDouble(0),y=(float)rect.getDouble(1);
    float tx=target==null?width/2f:(float)rect.getDouble(2),ty=target==null?height-40:(float)rect.getDouble(3);
    require(width>0&&ty>0&&ty<height&&y>0&&y<height-55,"Home drag outside WebView "+rect);
    final long start=SystemClock.uptimeMillis();
    for(int i=0;i<=15;i++){
      final float f=Math.min(i/14f,1);
      final int kind=i==0?MotionEvent.ACTION_DOWN:i==15?MotionEvent.ACTION_UP:MotionEvent.ACTION_MOVE;
      test.runOnMainSync(()->{
        android.webkit.WebView web=activity.workshop.web;
        float scale=(float)web.getWidth()/width;
        MotionEvent event=MotionEvent.obtain(start,SystemClock.uptimeMillis(),kind,(x+f*(tx-x))*scale,(y+f*(ty-y))*scale,0);
        event.setSource(InputDevice.SOURCE_TOUCHSCREEN);
        web.dispatchTouchEvent(event);event.recycle();
      });
      Thread.sleep(28);
      if(i==11)until("!!root.querySelector('.deckGhost')");
    }
  }
  void keepDraft()throws Exception{
    Workshop workshop=activity.workshop;
    Field pending=Workshop.class.getDeclaredField("homePending");pending.setAccessible(true);
    Field discard=Workshop.class.getDeclaredField("discard");discard.setAccessible(true);
    test.waitForIdleSync();
    for(int i=0;i<60&&!pending.getBoolean(workshop);i++)Thread.sleep(40);
    require(pending.getBoolean(workshop),"Native layer did not receive dirty home flag");
    test.runOnMainSync(workshop::requestClose);
    android.app.AlertDialog dialog=(android.app.AlertDialog)discard.get(workshop);
    require(dialog!=null&&activity.workshop==workshop,"Discard confirmation missing");
    test.runOnMainSync(()->dialog.getButton(DialogInterface.BUTTON_NEGATIVE).performClick());
    test.waitForIdleSync();
    require(activity.workshop==workshop,"Workshop closed after continuing");
  }
  void petSheet()throws Exception{
    // A scaled transparent sheet made entirely inside the disposable WebView.
    js("(()=>{const c=document.createElement('canvas');c.width=768;c.height=1144;"+
      "const ctx=c.getContext('2d');[6,8,8,4,5,8,6,6,6,8,8].forEach((n,row)=>{"+
      "for(let col=0;col<n;col++){ctx.fillStyle=col%2?'#ee8834':'#48ddad';"+
      "ctx.fillRect(col*96+12,row*104+22+col,66,66)}});c.toBlob(blob=>{"+
      "const t=new DataTransfer();t.items.add(new File([blob],'Estel.png',{type:'image/png'}));"+
      "const input=$('petSheetFile');input.files=t.files;input.dispatchEvent(new Event('change'))})})()");
    until("$('recipe').textContent==='ChatGPT Pets' && $('size').textContent.includes('73 fotogrames') && !$('pets').inert");
    require("true".equals(js("$('petName').value==='Estel' && !$('pose').lastElementChild.disabled")),"ChatGPT sheet");
    js("$('smoothPet').click()");
    until("$('smoothPet').getAttribute('aria-pressed')==='true' && $('styleInfo').textContent.includes('144 × 156') && !$('pets').inert");
    js("$('pixelPet').click()");
    until("$('pixelPet').getAttribute('aria-pressed')==='true' && $('styleInfo').textContent.includes('36 × 39') && !$('pets').inert");
    js("$('ideaTab').click()");
  }
  void smoothPet()throws Exception{
    ByteArrayOutputStream body=new ByteArrayOutputStream();
    try(InputStream in=test.getContext().getAssets().open("Sol.micapet")){BackupArchive.pipe(in,body,PetFormat.LIMIT);}
    byte[] data=body.toByteArray();
    String payload=Base64.getEncoder().encodeToString(data);
    require(data.length>65535&&Arrays.equals(data,PetShelf.pet(crc(data),payload)),"MPX2 file");
    byte[] damaged=data.clone();damaged[376]=0;
    require(!PetFormat.valid(damaged,0)&&!PetFormat.valid(Arrays.copyOf(data,data.length-1),0),"MPX2 invalid reference and missing tail");
    test.runOnMainSync(()->{
      PetView view=new PetView(activity,data,()->2);
      view.layout(0,0,144,156);
      android.graphics.Bitmap image=android.graphics.Bitmap.createBitmap(144,156,android.graphics.Bitmap.Config.ARGB_8888);
      view.draw(new android.graphics.Canvas(image));
      require(image.getPixel(0,0)==0xffff0000&&(image.getPixel(1,0)>>>24)==191&&image.getPixel(0,155)==0,"MPX2 rendered alpha");
    });
  }
  void photo()throws Exception{
    String example;
    try(InputStream asset=test.getContext().getAssets().open("coat.js");
        java.util.Scanner code=new java.util.Scanner(asset,"UTF-8").useDelimiter("\\A")){
      example=code.next();
    }
    require("true".equals(js("("+example+"\n)")),"JPEG input");
    until("!$('coatLab').hidden && !$('coatApply').disabled && !$('pets').inert");
    js("($('coatShape').value='gos',$('coatShape').dispatchEvent(new Event('change')),$('coatApply').click())");
    until("!$('coatBadge').hidden && $('species').value==='gos' && $('coatLab').hidden");
    require("true".equals(js("!$('coatPhoto').getContext('2d').getImageData(0,0,600,408).data.some(Boolean)")),"Discard reference");
    js("($('petName').value='BoscTest',$('keep').click())");
    until("$('shelf').textContent.includes('BoscTest') && !$('pets').inert");
    JSONObject request=new JSONObject().put("op","list");
    PetShelf store=new PetShelf(test.getTargetContext());
    JSONArray identifiers=(JSONArray)store.run(request);
    String match="";
    for(int i=0;i<identifiers.length();i++){
      String id=identifiers.getString(i);
      JSONObject saved=(JSONObject)store.run(new JSONObject().put("op","read").put("id",id));
      byte[] pet=PetShelf.pet(id,saved.getString("payload"));
      if(!"BoscTest".equals(PetView.name(pet)))continue;
      require(!saved.toString().contains("PRIVATE_EXAMPLE_17") && !saved.toString().contains("data:image/"),"Photo metadata leaked to Pocket");
      require(saved.getJSONObject("recipe").getString("coat").matches("[a-f0-9]{24}[02-7]{425}"),"Stored coat");
      match=id;
    }
    require(!match.isEmpty(),"Missing reference design");
    js("$('coatReset').click()");
    until("$('coatBadge').hidden");
    test.runOnMainSync(()->{activity.workshop.close();activity.openWorkshop();});
    until("$('shelf').textContent.includes('BoscTest')");
    js("[...$('shelf').children].find(x=>x.textContent.includes('BoscTest')).querySelector('button').click()");
    until("!$('coatBadge').hidden && $('species').value==='gos' && $('petName').value==='BoscTest'");
    store.run(new JSONObject().put("op","del").put("id",match));
  }
  private byte[] next(char op)throws Exception{
    ArrayBlockingQueue<byte[]> result=new ArrayBlockingQueue<>(1);
    for(int i=0;i<800;i++){
      test.runOnMainSync(()->{
        try{
          ArrayDeque<?> waiting=(ArrayDeque<?>)queue.get(activity.link);
          if(!waiting.isEmpty()){
            byte[] data=(byte[])waiting.remove();
            require(waiting.isEmpty()&&data.length>=10&&data.length<=172&&data[0]=='@'&&data[1]==op,"GATT "+op);
            result.add(data);
            complete.invoke(activity.link,Boolean.TRUE);
          }
        }catch(ReflectiveOperationException e){throw new AssertionError(e);}
      });
      if(!result.isEmpty())return result.remove();
      Thread.sleep(3);
    }
    throw new AssertionError("No workshop write "+op+" "+js("$('status').textContent"));
  }
  private static String tag(byte[] b){return new String(b,2,8,UTF_8);}
  private void line(String id,String reply){
    test.runOnMainSync(()->{
      try{receive.invoke(activity.link,(Object)("@"+id+reply).getBytes(UTF_8));}
      catch(ReflectiveOperationException e){throw new AssertionError(e);}
    });
  }
  private void inventory(String pet)throws Exception{inventory(pet,pet==null);}
  private void inventory(String pet,boolean infoNeeded)throws Exception{
    String token=tag(next('?'));
    line("notvalid","!format");
    line(token,"H|0|13445120|78461|65209|5428190|1|"+(pet==null?0:1)+"|0|1|0");
    line(token,"A|1|tasques|1|98|6939b3e0|Tasques|2");
    if(pet!=null)line(token,"P|51326|"+pet+"|73|NiuTest");
    line(token,"=");
    if(infoNeeded){
      String info=tag(next('I'));
      line(info,"I|1|0.9.0-rc13|0|0|1|83|"+"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");line(info,"=");
    }
    byte[] query=next('K');
    require(query.length==11 && query[10]=='2',"Missing gesture negotiation");
    String keys=tag(query);
    line(keys,"K|2|0||11||4||0|1");line(keys,"=");
    until("!$('physicalKeys').hidden && $('key-hold').value==='4' && $('key-triple').value==='11' && "+
        "!$('keyLayout').hidden && $('key-swipes').selectedIndex===1");
    until("!$('adopt').disabled && !$('pets').inert");
  }
  private void send(byte[] payload)throws Exception{
    js("$('adopt').click()");
    byte[] start=next('+');
    String nonce=tag(start),header=new String(start,UTF_8);
    CRC32 crc=new CRC32();crc.update(payload);
    String digest=String.format(Locale.ROOT,"%08x",crc.getValue());
    require(header.equals("@+"+nonce+"P"+Integer.toHexString(payload.length)+digest),"Pet header");
    int i=0;
    while(i<payload.length){
      byte[] block=next(':');
      require(tag(block).equals(nonce)&&Integer.parseInt(new String(block,10,4,UTF_8),16)==i,"Offset");
      require(block.length==14+Math.min(158,payload.length-i),"Block length");
      for(int j=14;j<block.length;j++)require(payload[i++]==block[j],"Lost bytes after NUL");
    }
    require(tag(next('=')).equals(nonce),"Final token");
    line(nonce,"?");
    until("$('status').textContent.includes('"+digest+"')");
    line(nonce,"+");
    inventory(digest);
    until("$('petOnWatch').textContent.includes('NiuTest')&&$('status').textContent.includes('viu al rellotge')");
  }
  private static String crc(byte[] payload){
    CRC32 crc=new CRC32();crc.update(payload);return String.format(Locale.ROOT,"%08x",crc.getValue());
  }
  private void tasks()throws Exception{
    js("($('appsTab').click(),$('installed').querySelector('[aria-label=\"Gestiona · Tasques\"]').click())");
    String id=tag(next('J'));line(id,"?");line(id,"J|00000000|0000000000000000|0");line(id,"=");
    until("!$('taskEditor').hidden && !$('apps').inert");
    js("($('taskTitle').value='Cafè',$('taskAdd').click())");
    Field pending=Workshop.class.getDeclaredField("tasksPending");pending.setAccessible(true);
    until("!$('taskCommit').hidden");
    require(pending.getBoolean(activity.workshop),"Pending task draft");
    js("$('taskSave').click()");
    byte[] start=next('+');id=tag(start);
    require(start[10]=='T',"Task opcode");
    byte[] packet=next(':');
    require(tag(packet).equals(id)&&tag(next('=')).equals(id),"Task token");
    byte[] bytes=Arrays.copyOfRange(packet,14,packet.length);
    require(new String(start,UTF_8).endsWith(crc(bytes)),"Task digest");
    String wire=new String(bytes,UTF_8);
    require(wire.matches("00000000MTS10{16}\\n[a-f0-9]{16}0{26}Cafè\\n"),"Task wire format");
    line(id,"?");
    line(id,"J|"+crc(Arrays.copyOfRange(bytes,8,bytes.length))+"|0000000000000000|1");
    line(id,"T|"+wire.split("\n")[1]);line(id,"=");
    until("$('taskMessage').textContent.includes('desada') && !$('apps').inert");
    require(!pending.getBoolean(activity.workshop),"Saved draft");
    js("$('taskExit').click()");
    inventory(null,false);
    until("$('taskEditor').hidden && !$('apps').inert");
    android.util.Log.i("MicaTest","Tasques · authenticated list read, edit and consent, verified replacement OK");
  }
  private void cableShortcut()throws Exception{
    if(DevicePage.usbConnected(activity))return;
    Field field=Workshop.class.getDeclaredField("cable");field.setAccessible(true);
    Method connected=Workshop.class.getDeclaredMethod("connected");connected.setAccessible(true);
    test.runOnMainSync(()->{
      // Simulate unplugging between displaying the shortcut and tapping it.
      boolean radio=activity.link.connected;
      try{
        activity.cableHere=true;activity.openWatch();
        android.widget.TextView send=DiagnosticCheck.find(activity.getWindow().getDecorView(),"Envia contingut per USB");
        require(send!=null&&send.performClick()&&activity.workshop!=null,"USB shortcut must open the catalogue");
        StudioCable cable=(StudioCable)field.get(activity.workshop);
        activity.link.connected=true;
        require(cable!=null&&cable.wired()&&!cable.active()&&Boolean.FALSE.equals(connected.invoke(activity.workshop)),
          "A lost cable must not silently use Bluetooth or Wi-Fi");
      }catch(ReflectiveOperationException e){throw new AssertionError(e);}
      finally{
        activity.link.connected=radio;activity.cableHere=false;
        if(activity.workshop!=null)activity.workshop.close();
        activity.openWatch();
      }
    });
  }
  void run()throws Exception{
    Context app=test.getTargetContext();
    PetShelf shelf=new PetShelf(app);
    JSONObject list=new JSONObject().put("op","list");
    JSONArray before=(JSONArray)shelf.run(list);
    String prior=(String)shelf.run(new JSONObject().put("op","selected"));
    require(before.length()<8,"Use a disposable emulator with space for one test design");
    activity=(Main)test.startActivitySync(new Intent(app,Main.class).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    String id=null;
    try{
      cableShortcut();
      test.runOnMainSync(activity::openWorkshop);
      until("!$('quickPin').disabled && $('savedCount').textContent==='"+before.length()+" / 8'");
      until("$('adopt').disabled && $('browse').hidden && !$('catalog').children.length && $('appsTab').hidden && !$('designsTab').hidden && !window.Pocket");
      petSheet();smoothPet();
      js("($('prompt').value='Un mussol blau amb ulleres i un mocador groc que es digui NiuTest',$('create').click())");
      until("$('species').value==='mussol' && $('eyes').value==='ulleres' && $('petName').value==='NiuTest'");
      js("$('keep').click()");
      until("$('shelf').textContent.includes('NiuTest') && !$('pets').inert");
      JSONArray after=(JSONArray)shelf.run(list);
      require(after.length()==before.length()+1,"One saved design");
      for(int i=0;i<after.length();i++)if(!before.toString().contains(after.getString(i)))id=after.getString(i);
      require(id!=null,"Expected one new ID");
      JSONObject stored=(JSONObject)shelf.run(new JSONObject().put("op","read").put("id",id));
      byte[] bytes=PetShelf.pet(id,stored.getString("payload"));
      require(bytes.length==51326&&bytes[4]==73&&stored.getJSONObject("recipe").getString("species").equals("mussol"),"Stored data");
      try{PetShelf.pet("00000000",stored.getString("payload"));throw new AssertionError("CRC not checked");}
      catch(IOException expected){}
      js("$('quickPin').click()");
      until("$('pinHere').getAttribute('aria-pressed')==='true' && !$('pets').inert");
      require(Arrays.equals(bytes,shelf.selected()),"Loaded home portrait");
      test.runOnMainSync(()->{
        PetView view=new PetView(activity,bytes,()->0);
        view.layout(0,0,144,156);
        require(PetView.sector(1,0)==4&&PetView.sector(-1,0)==12&&PetView.sector(0,-1)==0,"Look sectors");
        view.performClick();
        long t=android.os.SystemClock.uptimeMillis();
        require(view.frame(t,false)>=26&&view.frame(t,false)<31&&view.frame(t,true)==0,"Jump and reduced motion");
        android.graphics.Bitmap image=android.graphics.Bitmap.createBitmap(144,156,android.graphics.Bitmap.Config.ARGB_8888);
        view.draw(new android.graphics.Canvas(image));
        int ink=0;
        for(int p=0;p<1404;p++)if(image.getPixel(p%36*4,p/36*4)!=0)ink++;
        require(ink>=8&&ink<1404,"Original image with transparent background");
        activity.workshop.close();activity.openWorkshop();
      });
      until("$('shelf').textContent.includes('NiuTest') && $('quickPin').getAttribute('aria-pressed')==='true'");
      js("$('quickPin').click()");
      until("$('pinHere').getAttribute('aria-pressed')==='false' && !$('pets').inert");
      require(shelf.selected()==null,"Unpinned portrait");
      js("$('pinHere').click()");
      until("$('pinHere').getAttribute('aria-pressed')==='true' && !$('pets').inert");
      js("[...$('shelf').children].find(x=>x.textContent.includes('NiuTest')).querySelector('button').click()");
      until("$('petName').value==='NiuTest' && $('species').value==='mussol'");
      test.runOnMainSync(()->{
        try{authenticated.set(activity.link,"02:00:00:00:01:BB");}catch(IllegalAccessException e){throw new AssertionError(e);}
        activity.link.connected=true;
        activity.workshop.connection();
      });
      inventory(null);
      tasks();
      js("$('designsTab').click()");
      until("$('designSamples').children.length>=7 && !$('designSave').disabled");
      until("!$('designDisplay').hidden && !!$('layerEdit') && $('designSamples').querySelectorAll('canvas').length===7");
      until("new Set(new Uint32Array($('designPreview').getContext('2d').getImageData(0,0,466,466).data.buffer)).size>10");
      js("$('layerEdit').click()");
      until("!$('layerInspector').hidden && $('layerEdit').getAttribute('aria-pressed')==='true'");
      js("$('layerEdit').click()");
      js("(window.original=$('designSource').value,$('designInstall').click())");
      until("!$('store').hidden && $('store').textContent.includes('Taller') && !!$('shopInstall') && !!$('store').querySelector('.shopDesign')");
      js("$('shopLeave').click()");
      until("!$('designs').hidden && $('designSource').value===window.original");
      js("$('petsTab').click()");
      send(bytes);
      js("($('appsTab').click(),$('browseApps').click())");
      until("!$('store').hidden && !!$('shopGrid') && !!$('shopLocal') && $('browse').hidden");
      local("fake.micaapp","'MICA1|bad'");
      until("!$('store').querySelector('.shopMessage').hidden && !$('shopInstall')");
      local("project.micaface","window.original");
      until("!!$('shopInstall') && $('store').textContent.includes('Fitxer local') && !!$('store').querySelector('.shopDesign')");
      js("$('shopBack').click()");
      local("pet.micapet","Uint8Array.from(atob('"+Base64.getEncoder().encodeToString(bytes)+"'),c=>c.charCodeAt(0))");
      until("!!$('shopInstall') && $('store').textContent.includes('NiuTest') && !!$('store').querySelector('canvas')");
      js("$('shopBack').click()");
      local("aigua.micaapp",JSONObject.quote("MICA1|aigua|1|2|Gots d’aigua|Local\nS|00183c3c7e76663c|Gots|8|a|8\nB|Un got|a+1"));
      until("!!$('shopInstall') && !$('shopInstall').disabled && $('store').textContent.includes('Gots d’aigua')");
      js("$('shopInstall').click()");
      byte[] start=next('+');
      require(start[10]=='A',"App type");
      String token=tag(start);
      ByteArrayOutputStream appBytes=new ByteArrayOutputStream();
      int size=Integer.parseInt(new String(start,11,4,UTF_8),16);
      while(appBytes.size()<size){
        byte[] piece=next(':');require(tag(piece).equals(token),"App token");
        appBytes.write(piece,14,piece.length-14);
      }
      require(appBytes.toString("UTF-8").startsWith("MICA1|aigua|"),"Catalogue content");
      require(tag(next('=')).equals(token),"App completion");
      line(token,"?");line(token,"!declined");
      until("$('status').textContent.includes('cancel·lat') && !$('store').inert");
      js("$('shopLeave').click()");
      js("($('menuTab').click(),$('switches').querySelector('input').click(),$('applyMenu').click())");
      byte[] change=next('M');
      require(new String(change,10,3,UTF_8).equals("001"),"Menu toggle");
      test.runOnMainSync(()->{activity.link.connected=false;activity.workshop.connection();});
      until("$('applyMenu').disabled && $('adopt').disabled && !$('menu').inert");
      js("($('petsTab').click(),$('petsSaved').click())");
      String remove="[...$('shelf').children].find(x=>x.textContent.includes('NiuTest')).querySelector('.danger')";
      js("("+remove+".click(),"+remove+".click())");
      until("!$('shelf').textContent.includes('NiuTest')");
      require(((JSONArray)shelf.run(list)).length()==before.length(),"Deleted test design only");
      require(shelf.selected()==null,"Active portrait removed");
    }finally{
      test.runOnMainSync(()->{
        activity.link.connected=false;
        if(activity.workshop!=null)activity.workshop.close();
        activity.finish();
      });
      if(id!=null)shelf.run(new JSONObject().put("op","del").put("id",id));
      if(!prior.isEmpty())shelf.run(new JSONObject().put("op","select").put("id",prior));
    }
  }
}
