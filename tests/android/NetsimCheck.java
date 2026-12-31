package cat.micaos.pocket;

import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.*;
import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.net.Uri;
import android.os.*;
import android.provider.CalendarContract.Events;
import android.view.accessibility.AccessibilityNodeInfo;
import java.io.*;
import java.nio.file.Files;
import java.util.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.CalendarCheck.require;

/** Only inside the temporary AVD started by tools/check_android_ble.sh. The
 * instrumentation leaves Link and its BluetoothGattCallback untouched. */
final class NetsimCheck {
  private final Instrumentation test;
  private final Context app;
  private final UiAutomation ui;
  private Main screen;
  private BufferedReader input;
  private PrintWriter out;
  private String address;
  NetsimCheck(Instrumentation test) {
    this.test=test;app=test.getTargetContext();ui=test.getUiAutomation();
  }
  void stage(String label){
    Bundle b=new Bundle();b.putString("stage",label);test.sendStatus(0,b);
  }
  void shell(String command)throws IOException{
    try(InputStream p=new ParcelFileDescriptor.AutoCloseInputStream(ui.executeShellCommand(command))){
      while(p.read()!=-1){}
    }
  }
  private String probe(String command)throws IOException{
    out.println(command);
    String response=input.readLine();
    if(response==null)throw new EOFException("Watch command "+command);
    return response;
  }
  void tap(String key)throws Exception{
    require("ok".equals(probe(key)),"Rejected tap "+key);
  }
  private void await(String command,String value,int seconds)throws Exception{
    long end=SystemClock.elapsedRealtime()+seconds*1000L;
    do{
      if(value.equals(probe(command)))return;
      Thread.sleep(90);
    }while(SystemClock.elapsedRealtime()<end);
    throw new AssertionError("Watch condition missing "+command);
  }
  void check(String condition)throws Exception{await("check-"+condition,"ok",10);}
  private boolean linked(){
    boolean[] yes={false};
    test.runOnMainSync(()->yes[0]=address.equalsIgnoreCase(screen.link.peer()));
    return yes[0];
  }
  private static List<AccessibilityNodeInfo> tree(AccessibilityNodeInfo root){
    List<AccessibilityNodeInfo> nodes=new ArrayList<>();
    if(root!=null)nodes.add(root);
    for(int i=0;i<nodes.size()&&i<400;i++){
      AccessibilityNodeInfo n=nodes.get(i);
      for(int k=0;k<n.getChildCount();k++){
        AccessibilityNodeInfo child=n.getChild(k);
        if(child!=null)nodes.add(child);
      }
    }
    return nodes;
  }
  private static boolean click(AccessibilityNodeInfo node){
    for(;node!=null;node=node.getParent())
      if(node.isClickable()&&node.isEnabled())return node.performAction(AccessibilityNodeInfo.ACTION_CLICK);
    return false;
  }
  private void pair(boolean existing)throws Exception{
    test.runOnMainSync(screen.link::start);
    boolean requested=false,expanded=false,typed=false,cancelled=false;
    long until=SystemClock.elapsedRealtime()+48000,shadeAt=Long.MAX_VALUE;
    String last="";
    while(SystemClock.elapsedRealtime()<until){
      if(linked()){shell("cmd statusbar collapse");return;}
      Thread.sleep(180);
      AccessibilityNodeInfo root=ui.getRootInActiveWindow();
      if(root==null)continue;
      String window=String.valueOf(root.getPackageName());
      if(!window.equals(last)){last=window;stage("Pairing window "+window);}
      List<AccessibilityNodeInfo> nodes=tree(root);
      if(!requested && window.equals(app.getPackageName())){
        boolean correct=false;
        for(AccessibilityNodeInfo node:nodes)
          if(String.valueOf(node.getText()).toUpperCase(Locale.ROOT).contains(address))correct=true;
        if(correct && !existing && !cancelled){
          for(AccessibilityNodeInfo node:nodes)if("Cancel·la".equalsIgnoreCase(String.valueOf(node.getText())) && click(node)){
            Thread.sleep(500);
            test.runOnMainSync(()->{
              require(!screen.link.busy() && !screen.link.connected,"Cancel left a pending pairing");
              screen.link.start();
            });
            cancelled=true;stage("Cancelled before PIN, no orphaned scan, retrying");break;
          }
          continue;
        }
        if(correct)for(AccessibilityNodeInfo node:nodes){
          if((existing?"Reconnecta":"Vincula").equalsIgnoreCase(String.valueOf(node.getText())) && click(node)){
            requested=true;shadeAt=SystemClock.elapsedRealtime()+1200;break;
          }
        }
        continue;
      }
      if(!requested)continue;
      if(window.equals("com.android.settings")){
        require(!existing,"Asked for a new PIN on a valid Android bond");
        expanded=false;shadeAt=SystemClock.elapsedRealtime()+1400;
        AccessibilityNodeInfo entry=null,confirm=null;
        boolean named=false;
        for(AccessibilityNodeInfo node:nodes){
          String text=String.valueOf(node.getText()).toLowerCase(Locale.ROOT);
          if(text.contains("micaos")||text.contains(address.toLowerCase(Locale.ROOT)))named=true;
          if(node.isEditable())entry=node;
          if(text.equals("pair")||text.equals("ok"))confirm=node;
        }
        if(!named)continue;
        if(entry!=null && !typed){
          String pin=probe("passkey");
          if(!pin.matches("[0-9]{6}"))continue;
          Bundle data=new Bundle();
          data.putCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE,pin);
          typed=entry.performAction(AccessibilityNodeInfo.ACTION_SET_TEXT,data);
          require(typed,"PIN input unavailable");
          // The keyboard may steal the active accessibility window as it
          // appears. Keep the positive control from the verified peer dialog.
          if(confirm!=null && confirm.refresh() && click(confirm)){
            stage("Entered displayed passkey");
            Thread.sleep(300);
          }
          continue;
        }
        if(confirm!=null && (entry==null||typed) && click(confirm)){
          stage(entry==null?"Confirmed pairing request":"Entered displayed passkey");
          Thread.sleep(300);
        }
      } else if(window.equals("com.android.systemui")&&typed){
        // A pending shade animation can obscure Settings after the PIN
        // was entered. Close it and re-read the peer dialog before clicking.
        if(SystemClock.elapsedRealtime()>shadeAt){
          shell("cmd statusbar collapse");
          shadeAt=SystemClock.elapsedRealtime()+1500;
        }
      } else if(window.equals("com.android.systemui")&&expanded){
        for(AccessibilityNodeInfo node:nodes){
          String text=String.valueOf(node.getText()).toLowerCase(Locale.ROOT);
          if((text.contains("pair")||text.contains("micaos"))&&click(node)){
            Thread.sleep(240);shell("cmd statusbar collapse");
            expanded=false;shadeAt=SystemClock.elapsedRealtime()+1500;break;
          }
        }
      } else if(!typed && !expanded && SystemClock.elapsedRealtime()>shadeAt){
        shell("cmd statusbar expand-notifications");expanded=true;
      }
    }
    throw new AssertionError("Pairing timed out. Selected="+requested+", passkey entered="+typed+", window="+last);
  }
  private void decide(String ticket,boolean accept)throws Exception{
    await("review",ticket,35);
    // Keep the 450 ms physical guard also present on real devices.
    Thread.sleep(600);
    tap(accept?"yes":"no");
  }
  private void wifi(StudioCheck studio)throws Exception{
    studio.js("$('wifiTab').click()");
    studio.until("!$('wifi').inert && !$('wifi').hidden");
    studio.js("$('wifiRemote').querySelector('.wnAction').click()");
    studio.until("$('status').textContent.includes('noms de xarxa')");
    String ticket=probe("review");
    require(ticket.matches("9-[a-f0-9]{8}"),"No wireless list consent");
    decide(ticket,true);
    studio.until("$('wifiRemote').querySelector('.wnAdd') && !$('wifi').inert");
    studio.js("($('wifiRemote').querySelector('.wnAdd').click(),"+
        "$('wifiRemote').querySelector('[placeholder]').value='Mobile',"+
        "$('wifiRemote').querySelector('[type=password]').value='fixture!',"+
        "$('wifiRemote').querySelectorAll('.wnAction')[1].click())");
    decide("10-65ecaa97",false);
    studio.until("$('wifiRemote').textContent.includes('cancel·lat') && !$('wifi').inert");
    studio.js("$('wifiRemote').querySelectorAll('.wnAction')[1].click()");
    decide("10-65ecaa97",true);
    studio.until("$('wifiRemote').textContent.includes('desats i verificats') && !$('wifi').inert");
    studio.until("$('wifiRemote').querySelector('.wnName b').textContent==='Mobile' && !$('wifiRemote').querySelector('[type=password]').value");
    tap("check-wifi");
    studio.js("$('menuTab').click()");
    studio.until("!$('wifiRemote').querySelector('.wnName')");
    stage("Verified Wi-Fi read consent, W1, rejection, retry, private key at the peer and editor cleanup");
  }
  void decideKind(int kind,boolean accept)throws Exception{
    long end=SystemClock.elapsedRealtime()+24000;
    do{
      String request=probe("review");
      if(request.matches(kind+"-[a-f0-9]{8}")){decide(request,accept);return;}
      Thread.sleep(100);
    }while(SystemClock.elapsedRealtime()<end);
    throw new AssertionError("Missing request type "+kind);
  }
  private void copies(StudioCheck studio)throws Exception{
    String ui="$('backupRemote').shadowRoot.getElementById";
    studio.js("$('backupTab').click()");
    studio.until("!$('backup').hidden&&!$('backup').inert&&!"+ui+"('editPanel').hidden");
    studio.js("("+ui+"('android').click(),"+ui+"('include').click(),"+ui+"('save').click())");
    decideKind(13,false);
    studio.until(ui+"('notice').textContent.includes('cancel·lat')&&!$('backup').inert");
    studio.js(ui+"('save').click()");
    decideKind(13,true);
    studio.until(ui+"('notice').textContent.includes('verificada')&&!$('backup').inert");
    check("copies");
    File dir=new File(app.getFilesDir(),"notes");
    File[] files=dir.listFiles(f->f.getName().endsWith(".ogg")&&new File(f+".origin").isFile());
    require(files!=null&&files.length==1,"Automatic recording missing");
    try(InputStream asset=test.getContext().getAssets().open("test.ogg")){
      ByteArrayOutputStream bytes=new ByteArrayOutputStream();byte[] buffer=new byte[4096];
      int count;
      while((count=asset.read(buffer))!=-1)bytes.write(buffer,0,count);
      require(Arrays.equals(bytes.toByteArray(),Files.readAllBytes(files[0].toPath())),"Automatic audio changed");
      require("250\n".equals(new String(Files.readAllBytes(new File(files[0]+".marks").toPath()),UTF_8)),"Automatic marker changed");
    }
    studio.js(ui+"('read').click()");
    studio.until(ui+"('headline').textContent==='Tot al dia'&&!$('backup').inert");
    // Include the same note again. A lost receipt must never duplicate it.
    studio.js("("+ui+"('include').click(),"+ui+"('locked').click(),"+ui+"('save').click())");decideKind(13,true);
    studio.until(ui+"('notice').textContent.includes('verificada')&&!$('backup').inert");
    test.runOnMainSync(()->WristService.keep(screen.link));
    Thread.sleep(250);
    tap("lock");tap("handover");
    boolean[] limited={false};
    for(int tries=0;tries<220&&!limited[0];tries++){
      Thread.sleep(100);
      test.runOnMainSync(()->limited[0]=screen.link.peer().isEmpty()&&address.equalsIgnoreCase(screen.link.archivePeer()));
    }
    require(limited[0],"Did not resume the private archive channel while locked");
    await("check-copies","ok",18);
    require(!linked(),"General device access while locked");
    tap("unlock");
    for(int i=0;i<100&&!linked();i++)Thread.sleep(100);
    require(linked(),"General link not resumed after unlock");
    test.runOnMainSync(()->WristService.stop(screen.link));
    studio.until("!$('backup').inert");
    studio.js("$('backupTab').click()");
    studio.until("!"+ui+"('editPanel').hidden&&!$('backup').inert&&"+ui+"('locked').checked");
    stage("Wi-Fi handover · bonded archive-only reconnect while locked, restored full channel on unlock");
    files=dir.listFiles(f->f.getName().endsWith(".ogg"));
    require(files!=null&&files.length==1,"Duplicate after retransmission");
    studio.js("("+ui+"('android').click(),"+ui+"('save').click())");decideKind(13,true);
    studio.until(ui+"('headline').textContent==='Còpies desactivades'&&!$('backup').inert");
    stage("Private automatic archive · refused, accepted, HMAC, SHA-256, metadata, deduplication, manual access still off");
  }
  private void workApps(StudioCheck studio)throws Exception{
    studio.js("$('appsTab').click()");
    studio.until("!$('apps').inert");
    studio.catalogueApp("pomodoro");
    decide("0-ad360500",true);
    studio.leaveStore();
    studio.until("$('capacity').textContent==='1 / 8' && !$('apps').inert");
    studio.catalogueApp("tasques");
    decide("0-6939b3e0",true);
    studio.leaveStore();
    studio.until("$('capacity').textContent==='2 / 8' && !$('apps').inert");
    String open="$('installed').querySelector('[aria-label=\"Gestiona · Tasques\"]').click()";
    studio.js(open);decideKind(11,false);
    studio.until("$('status').textContent.includes('cancel·lat') && $('taskEditor').hidden && !$('apps').inert");
    studio.js(open);decideKind(11,true);
    studio.until("!$('taskEditor').hidden && !$('apps').inert");
    // All 24 maximum-size rows with multibyte UTF-8. Exercise chunk boundaries
    // and the full 26-frame response over Android's encrypted GATT connection.
    studio.js("(()=>{for(let i=1;i<=24;i++){$('taskTitle').value=String(i).padStart(2,'0')+' '+ 'é'.repeat(38)+'!';$('taskAdd').click()}})()");
    studio.until("$('taskCount').textContent==='24 / 24' && !$('taskSave').disabled");
    studio.js("$('taskSave').click()");
    decideKind(12,true);
    studio.until("$('taskMessage').textContent.includes('desada i verificada') && !$('apps').inert",380);
    studio.js("$('taskReload').click()");decideKind(11,true);
    studio.until("$('taskMessage').textContent.includes('Llista actualitzada') && !$('apps').inert",380);
    studio.until("$('taskRows').children.length===24 && $('taskRows').textContent.includes('24 '+'é'.repeat(38)+'!')");
    studio.js("$('taskExit').click()");
    studio.until("$('taskEditor').hidden && !$('apps').inert && !$('taskRows').children.length");
    stage("Pomodoro and Tasques installed, declined read, 24 full-size tasks verified over GATT");
  }
  private void home(StudioCheck studio)throws Exception{
    studio.catalogueApp("casa");
    decide("0-20cd0498",true);
    studio.leaveStore();
    studio.until("$('capacity').textContent==='1 / 8' && !$('apps').inert");
    String configure="[...$('installed').querySelectorAll('button')].find(x=>x.textContent==='Configura').click()";
    studio.js(configure);
    studio.until("!$('homeEditor').hidden && !$('apps').inert && !$('homeServer').hidden");
    studio.js("($('homeURL').value='https://ha.example.test:8123',$('homeURL').dispatchEvent(new Event('input')),"+
      "$('homePin').click(),$('homeToken').value='eyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890',"+
      "$('homeTiles').querySelector('.homeID').value='light.menjador',"+
      "$('homeTiles').querySelector('.homeID').dispatchEvent(new Event('input')),"+
      "$('homeTiles').querySelector('.homeName').value='Menjador',$('homeTiles').querySelector('.homeControl').click(),"+
      "$('homeAdd').click(),$('homeTiles').lastChild.querySelector('.homeID').value='sensor.cuina',"+
      "$('homeTiles').lastChild.querySelector('.homeName').value='Cuina',"+
      "$('homeAdd').click(),$('homeTiles').lastChild.querySelector('.homeID').value='camera.entrada',"+
      "$('homeTiles').lastChild.querySelector('.homeID').dispatchEvent(new Event('input')),"+
      "$('homeTiles').lastChild.querySelector('.homeName').value='Entrada',"+
      "$('homeTiles').lastChild.querySelector('.homeStill').click(),$('homeSave').click())");
    decide("5-f3a95aea",true);
    studio.until("$('status').textContent.includes('Casa desada') && $('homeToken').value==='' && !$('apps').inert");
    tap("check-casa");
    studio.js(configure);
    studio.until("!$('homeEditor').hidden && !$('apps').inert && $('homeKeep').checked && $('homePin').checked && $('homeAuth').hidden");
    studio.until("$('homeTiles').lastChild.querySelector('.homeStill').checked && $('homeTiles').lastChild.querySelector('.homeControl').parentElement.hidden");
    studio.js("($('homePin').click(),$('homeTiles').lastChild.querySelector('.homeStill').click(),"+
      "$('homeTiles').lastChild.querySelector('.homeName').value='Estudi',$('homeSave').click())");
    decide("5-c9ba9fa4",true);
    studio.until("$('status').textContent.includes('Casa desada') && !$('apps').inert && $('homeEditor').hidden");
    tap("check-edited");
    studio.js("$('installed').querySelector('.danger').click()");
    decide("2-20cd0498",true);
    studio.until("$('capacity').textContent==='0 / 8' && !$('apps').inert");
    tap("check-removed");
    stage("Casa installed, Home Assistant and camera provisioned, edited with saved key, unpinned and removed");
  }
  private void catalogue()throws Exception{
    test.runOnMainSync(()->screen.openWorkshop("store"));
    StudioCheck studio=new StudioCheck(test,screen);
    studio.until("$('store') && !$('store').inert && $('shopGrid')?.children.length===9",240);
    studio.until("$('shopGrid').querySelectorAll('img').length===9",400);
    stage("Verified nine bundled faces and previews");
    studio.js("$('shopRepos').click()");
    studio.until("$('repoAdd')?.disabled && !!$('repoUrl')");
    studio.js("($('repoUrl').value='http://invalid.example/', $('repoUrl').dispatchEvent(new Event('input')), $('repoAdd').click())");
    studio.until("$('store').textContent.includes('HTTPS pública')");
    studio.js("$('shopBack').click()");
    studio.until("$('shopGrid')?.children.length===9");
    studio.js("$('shop-pet').click()");
    studio.until("!!$('shopImportPet') && $('shopGrid').children.length===3");
    studio.js("($('petSheetFile').onclick=e=>e.preventDefault(),$('shopImportPet').click())");
    studio.until("!$('pets').hidden && !$('file').hidden && $('store').hidden");
    studio.js("$('backToPets').click()");
    studio.until("!$('store').hidden && $('shopGrid').children.length===3");
    for(String[] data:new String[][]{
      {"face","aire_litoral","791c1826","0","2","10","9"},
      {"app","daus","829fba2a","0","2","0","14"},
      {"app","ritme","dec5ccb6","0","2","1","14"},
      {"pet","pet_31594954","31594954","3","4","8","3"}
    }){
      String kind=data[0],crc=data[2],slot=data[5];
      studio.js("$('shop-"+kind+"').click()");
      studio.until("$('shopGrid').children.length==="+data[6]);
      studio.js("$('shopGrid').querySelector('[data-item="+data[1]+"]').click()");
      studio.until("$('shopInstall') && !$('shopInstall').disabled");
      studio.js("$('shopInstall').click()");
      decide(data[3]+"-"+crc,true);
      studio.until("!$('store').inert && $('shopInstall')?.disabled && !!$('store').querySelector('[data-remove=\""+slot+"\"]')",450);
      stage("Catalogue installed "+data[1]+" and verified inventory");
      studio.js("$('shopBack').click()");
    }
    studio.js("$('shopInstalled').click()");
    studio.until("$('store').querySelectorAll('[data-remove]').length===4");
    studio.js("$('store').querySelector('[data-remove]').click()");
    studio.js("$('keepInstalled').click()");
    studio.until("!$('confirmRemove') && $('store').querySelectorAll('[data-remove]').length===4");
    int left=4;
    for(String[] data:new String[][]{{"10","791c1826","2"},{"8","31594954","4"},{"0","829fba2a","2"},{"1","dec5ccb6","2"}}){
      String press="$('store').querySelector('[data-remove=\""+data[0]+"\"]').click()";
      if(left==4){
        studio.js(press);studio.js("$('confirmRemove').click()");
        decide(data[2]+"-"+data[1],false);
        studio.until("!$('store').inert && $('status').textContent.includes('cancel·lat') && $('store').querySelectorAll('[data-remove]').length===4");
      }
      studio.js(press);
      studio.js("$('confirmRemove').click()");
      decide(data[2]+"-"+data[1],true);
      studio.until("!$('store').inert && $('store').querySelectorAll('[data-remove]').length==="+(--left),400);
    }
    stage("Removed apps, face and pet from Pocket after both cancellation paths");
    test.runOnMainSync(()->screen.workshop.close());
  }


  private void smooth(StudioCheck studio)throws Exception{
    ByteArrayOutputStream body=new ByteArrayOutputStream();
    try(InputStream in=test.getContext().getAssets().open("Sol.micapet")){BackupArchive.pipe(in,body,PetFormat.LIMIT);}
    byte[] data=body.toByteArray();
    java.util.zip.CRC32 crc=new java.util.zip.CRC32();crc.update(data);
    String digest=String.format(Locale.ROOT,"%08x",crc.getValue());
    String payload=Base64.getEncoder().encodeToString(data);
    studio.js("(window.petFixture='',true)");
    for(int i=0;i<payload.length();i+=32000)
      studio.js("(window.petFixture+='"+payload.substring(i,Math.min(i+32000,payload.length()))+"',true)");
    studio.js("(()=>{const t=new DataTransfer(),p=$('petFile');"+
      "t.items.add(new File([Uint8Array.from(atob(window.petFixture),x=>x.charCodeAt(0))],'Sol.micapet'));"+
      "delete window.petFixture;p.files=t.files;p.dispatchEvent(new Event('change'));return true})()");
    studio.until("$('petName').value==='Sol' && $('styleInfo').textContent.includes('Suau') && !$('pets').inert");
    // Saving also exercises the large WebView message and atomic phone file.
    studio.js("$('keep').click()");
    studio.until("$('shelf').textContent.includes('Sol') && !$('pets').inert");
    PetShelf store=new PetShelf(app);
    org.json.JSONObject request=new org.json.JSONObject().put("op","read").put("id",digest);
    require(((org.json.JSONObject)store.run(request)).getString("payload").equals(payload),"MPX2 phone payload");
    studio.js("$('quickSend').click()");
    await("review","3-"+digest,130);decide("3-"+digest,true);
    studio.until("$('status').textContent.includes('ja viu') && !$('pets').inert && $('petOnWatch').textContent.includes('"+digest+"')");
    stage("Verified MPX2 through WebView, phone library, encrypted GATT and watch readback");
  }
  private void workshop()throws Exception{
    test.runOnMainSync(()->{
      // The BLE host builds the real Studio but has no OTA partitions.
      screen.link.installed=UpdateWire.announcement("3"+UsbFirmware.CURRENT+".0");
      screen.openWorkshop();
    });
    StudioCheck studio=new StudioCheck(test,screen);
    studio.until("!$('adopt').disabled && !$('pets').inert && $('samples').children.length===3",220);
    smooth(studio);
    studio.until("$('petTargets').querySelectorAll('button:enabled').length===3");
    for(String[] pet:new String[][]{{"1","Troc","972bc072"},{"2","Nuc","8452632e"}}){
      studio.js("$('petTargets').querySelectorAll('button')["+pet[0]+"].click()");
      studio.js("[...$('samples').children].find(x=>x.textContent.includes('"+pet[1]+"')).querySelector('button').click()");
      studio.until("$('petName').value==='"+pet[1]+"' && !$('quickSend').disabled");
      studio.js("$('quickSend').click()");
      decide("3-"+pet[2],true);
      studio.until("$('status').textContent.includes('ja viu') && !$('pets').inert && "+
        "$('petOnWatch').textContent.includes('"+pet[2]+"')");
    }
    studio.until("['Sol','Troc','Nuc'].every(p=>$('petTargets').textContent.includes(p))");
    studio.js("$('petTargets').querySelectorAll('button')[1].click()");
    studio.js("$('petOnWatch').querySelector('.danger').click()");
    decide("4-972bc072",true);
    studio.until("!$('pets').inert && !$('petTargets').textContent.includes('Troc') && "+
      "['Sol','Nuc'].every(p=>$('petTargets').textContent.includes(p))");
    PetShelf shelf=new PetShelf(app);
    for(int i=0;i<3;i++){
      String id=(String)shelf.run(new org.json.JSONObject().put("op","selected").put("profile",i));
      require(i==0?!id.isEmpty():i==1?id.isEmpty():id.equals("8452632e"),"Selected Pocket avatar "+i);
    }
    stage("Three pets on the watch, matching Pocket avatars and independent removal");
    studio.catalogueApp("aigua");
    decide("0-d2bb59ed",true);
    studio.leaveStore();
    studio.until("$('capacity').textContent==='1 / 8' && !$('apps').inert");
    tap("glass");
    String remove="$('installed').querySelector('button').click()";
    studio.js(remove);
    decide("2-d2bb59ed",false);
    studio.until("$('status').textContent.includes('cancel·lat') && $('capacity').textContent==='1 / 8' && !$('apps').inert");
    studio.js(remove);
    decide("2-d2bb59ed",true);
    studio.until("$('capacity').textContent==='0 / 8' && !$('apps').inert");
    stage("Installed, used, kept after refusal, then removed Gots d’aigua");
    home(studio);
    studio.js("$('arrangeTab').click()");
    studio.until("!$('arrange').inert && $('arrangeList').children.length===4");
    studio.js("($('arrangeAdd').click(),$('arrangeWidgets').click(),$('arrangeChoices').firstChild.click(),"+
        "$('arrangeFaces').click(),$('arrangeChoices').firstChild.click(),$('arrangeAdd').click())");
    studio.drag("#arrangeList li:last-child .deckGrip","#arrangeList li:first-child");
    studio.until("$('arrangeList').firstChild.dataset.code==='8' && !root.querySelector('.deckGhost')");
    studio.js("($('arrangeList').firstChild.querySelector('.deckPage').click(),$('arrangeSync').click())");
    decide("8-67fb688b",false);
    studio.until("$('status').textContent.includes('cancel·lat') && !$('arrangeSync').disabled && !$('arrange').inert");
    studio.js("$('arrangeSync').click()");
    decide("8-67fb688b",true);
    studio.until("$('status').textContent.includes('Inici sincronitzat') && !$('arrange').inert && $('arrangeSync').disabled");
    tap("check-layout");
    studio.drag("#arrangeList li:last-child .deckGrip",null);
    studio.until("$('arrangeList').children.length===5 && !$('arrangeSync').disabled");
    studio.keepDraft();
    studio.js("($('arrangeAdd').click(),$('arrangeWidgets').click())");
    studio.drag(".deckChoice[data-code=D]","#arrangeList li:nth-child(2)");
    studio.until("$('arrangeList').children[1].dataset.code==='D' && $('arrangeList').children.length===6 && !$('arrangeSync').disabled");
    studio.js("($('arrangeAdd').click(),$('arrangeUndo').click())");
    studio.until("$('arrangeList').children.length===6 && $('arrangeSync').disabled");
    stage("Android touch drag into, within and out of home, refusal, retry, readback, keep draft and undo");
    studio.js("$('menuTab').click()");
    studio.until("!$('keyLayout').hidden && $('key-swipes').selectedIndex===0 && !$('menu').inert");
    studio.js("($('key-shortcut').value='app.llanterna',$('key-swipes').selectedIndex=1,$('keySave').click())");
    decide("6-a8cd06b6",true);
    studio.until("$('status').textContent.includes('BOOT verificades') && !$('menu').inert && "+
        "$('key-swipes').selectedIndex===1 && $('key-shortcut').value==='app.llanterna'");
    stage("Verified physical gestures and flashlight shortcut with wrist consent");
    wifi(studio);
    workApps(studio);
    copies(studio);
    studio.js("$('petsTab').click()");
    studio.photo();
    test.runOnMainSync(()->screen.workshop.close());
    stage("Converted JPEG in local WebView, reopened saved four-shade coat without source");
  }
  private void setup()throws Exception{
    for(String p:new String[]{"BLUETOOTH_CONNECT","BLUETOOTH_SCAN","POST_NOTIFICATIONS","READ_CALENDAR"})
      ui.grantRuntimePermission(app.getPackageName(),"android.permission."+p);
    shell("cmd bluetooth_manager enable");
    shell("input keyevent KEYCODE_WAKEUP");shell("wm dismiss-keyguard");
    address=probe("address");
    require(address.matches("E2(:[0-9A-F]{2}){5}"),"Wrong simulator");
    launchPocket();
  }
  private void launchPocket()throws InterruptedException{
    screen=(Main)test.startActivitySync(new Intent(app,Main.class).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    test.waitForIdleSync();
    Thread.sleep(1000);
  }
  void run(String name,boolean lan)throws Exception{
    require(name.matches("mica_[0-9a-f]{32}"),"Test control unavailable");
    try(LocalSocket control=new LocalSocket()){
      control.connect(new LocalSocketAddress(name,LocalSocketAddress.Namespace.ABSTRACT));
      control.setSoTimeout(5000);
      input=new BufferedReader(new InputStreamReader(control.getInputStream(),UTF_8));
      out=new PrintWriter(new OutputStreamWriter(control.getOutputStream(),UTF_8),true);
      out.println(name);
      setup();
      try{
        pair(false);check("time");stage("Clock set over encrypted GATT");
        if(lan){new LanCheck(test,this).run(screen);return;}
        // Model the first start of Pocket after a different app paired this
        // phone. Android and the watch still have the same bond.
        test.runOnMainSync(()->{
          screen.link.disconnect();
          screen.link.prefs.edit().remove("paired").apply();
        });
        Thread.sleep(800);
        pair(true);check("time");stage("Reused Android bond with no Pocket history and no second PIN");
        catalogue();
        alarms();
        workshop();
        exercise();
        speech();
        pocket();
      }finally{
        test.runOnMainSync(()->{screen.link.close("Fi de la prova");if(!screen.isDestroyed())screen.finish();});
      }
    }
  }
  void waitWatch(boolean locked)throws Exception{
    boolean[] ok={false};
    for(int i=0;i<240&&!ok[0];i++){
      test.runOnMainSync(()->{
        WatchSettings s=screen.link.settings;
        ok[0]=screen.link.connected && s!=null && s.permanent && s.locked==locked;
      });
      if(!ok[0])Thread.sleep(100);
    }
    require(ok[0],"Missing settings for permanent link, locked="+locked);
  }
  private void pocket()throws Exception{
    tap("always-on");
    waitWatch(false);
    waitOnMain(()->screen.link.acceptsLanguages(),"No consented language control");
    test.runOnMainSync(()->{
      Link link=screen.link;
      SpeechLanguages pair=new SpeechLanguages(0,1);
      require(!link.changeLanguages(pair,"00:01:02:03:04:05"),"Stale language dialog addressed another watch");
      require(link.changeLanguages(pair,link.peer()),"Send Catalan + Spanish");
    });
    waitOnMain(()->screen.link.acceptsLanguages()&&screen.link.spokenLanguages().wire().equals("12"),
      "Missing speech preference acknowledgement");
    test.runOnMainSync(()->WristService.keep(screen.link));
    tap("lock");
    waitWatch(true);
    test.runOnMainSync(()->require(!screen.link.changeLanguages(new SpeechLanguages(2,-1),screen.link.peer()),
      "Speech language write while locked"));
    int before=DebugLog.wristSize();
    // Always span multiple pages, even if the last voice turn was already
    // synced. The first page may contain only pre-lock events.
    int added=DebugLog.PAGE+1;
    for(int i=0;i<added;i++)tap("diag-marker");
    test.runOnMainSync(()->screen.link.diagnostics.refresh());
    tap("interrupt");
    for(int i=0;i<50&&linked();i++)Thread.sleep(50);
    require(!linked(),"GATT interruption not observed");
    waitWatch(true);
    require(before==DebugLog.wristSize(),"Collected a diagnostic page while locked");
    test.runOnMainSync(()->{
      require(screen.link.settings.sensor && screen.link.settings.raise,"Missing raise-to-wake capability");
      screen.link.send("Sr0");
      screen.link.send("Sa0");
      screen.link.send("Si2");
      screen.link.send("Sv31");
    });
    check("pocket");
    test.runOnMainSync(()->require(screen.link.settings.matches("Sr0"),"Missing raise-to-wake acknowledgement"));
    tap("unlock");waitWatch(false);
    waitOnMain(()->screen.link.languageControl&&screen.link.spokenLanguages().wire().equals("12"),
      "The voice languages did not survive the locked reconnect");
    stage("Restored ca + es after a locked reconnect");
    waitOnMain(()->DebugLog.wristSize()>before&&!screen.link.diagnostics.updating(),
      "Diagnostic sync did not finish after reconnection");
    int marks=0;
    for(DebugLog.Row r:DebugLog.state().rows)if(r.watch&&r.id==3)marks++;
    int expected=1+added; // The first marker was recorded when diagnostics started.
    require(marks==expected,"Missing or repeated diagnostic markers after reconnect: "+marks+" of "+expected);
    stage("Restored all "+marks+" diagnostic markers exactly once across multiple pages");
    tap("diag-off");
    test.runOnMainSync(()->screen.link.diagnostics.refresh());
    waitOnMain(DebugLog::watchOff,"Watch stop not acknowledged");
    test.runOnMainSync(()->{screen.link.diagnostics.stop();DebugLog.wipe();});
    test.runOnMainSync(()->screen.link.userStop());
    stage("Restored the approved link while locked and configured raise to wake, dark sleep and volume");
  }
  private void waitOnMain(java.util.function.BooleanSupplier condition,String message)throws Exception{
    boolean[] done={false};
    for(int i=0;i<120;i++){
      test.runOnMainSync(()->done[0]=condition.getAsBoolean());
      if(done[0])return;
      Thread.sleep(100);
    }
    throw new AssertionError(message);
  }
  private android.widget.TextView button(String title){
    for(android.view.View root:android.view.inspector.WindowInspector.getGlobalWindowViews()){
      android.widget.TextView v=DiagnosticCheck.find(root,title);
      if(v!=null&&v.isShown())return v;
    }
    throw new AssertionError("Dialog button missing: "+title);
  }
  private void nodeMessage(String state){
    test.waitForIdleSync();
    test.runOnMainSync(()->{
      require(screen.link.node.status.equals(state),"Unexpected setup step");
      android.view.View v=button("Tanca").getRootView();
      android.widget.TextView message=v.findViewById(android.R.id.message);
      String shown=message.getText().toString();
      require(shown.contains("server.example.test")&&shown.contains(state)&&!shown.contains("temporary_fixture"),
          "Pairing progress not visible or private");
    });
  }
  private void enroll()throws Exception{
    test.runOnMainSync(()->{
      screen.openVoiceSetup();
      button("Configura OpenClaw com a node").performClick();
    });
    test.waitForIdleSync();
    test.runOnMainSync(()->button("Enganxa el codi").performClick());
    test.waitForIdleSync();
    test.runOnMainSync(()->{
      android.widget.TextView next=button("Revisa el servidor");
      for(android.view.View v:next.getRootView().getFocusables(android.view.View.FOCUS_FORWARD)){
        if(v instanceof android.widget.EditText)((android.widget.EditText)v).setText(NodeCheck.fixture());
      }
      next.performClick();
    });
    test.waitForIdleSync();
    test.runOnMainSync(()->button("Envia al rellotge").performClick());
    check("offer");
    nodeMessage(ClawNode.SENDING);
    tap("node-show");
    waitOnMain(()->ClawNode.REVIEW.equals(screen.link.node.status),"Missing GATT receipt");
    nodeMessage(ClawNode.REVIEW);
    tap("node-decline");
    waitOnMain(()->ClawNode.CANCELLED.equals(screen.link.node.status),"Missing watch cancellation");
    nodeMessage(ClawNode.CANCELLED);
    test.runOnMainSync(()->{
      button("Tanca").performClick();
      require(!screen.link.node.paired()&&!screen.prefs.contains(Main.VOICE_PEER),"Cancellation enrolled a node");
      String report=DiagnosticReport.make(screen);
      require(!report.contains("server.example.test")&&!report.contains("temporary_fixture"),"Setup in report");
      screen.openWatch();
    });
    stage("OpenClaw paste dialog · send, wrist receipt, decline, no credential in diagnostics");
  }
  private void speech()throws Exception{
    test.runOnMainSync(()->{DebugLog.set(true);screen.link.diagnostics.refresh();});
    waitOnMain(DebugLog::watchOff,"Watch off did not reply");
    require(DebugLog.last()==0&&DebugLog.wristSize()==0,"Read watch settings without consent");
    tap("diagnostics");
    test.runOnMainSync(()->screen.link.diagnostics.refresh());
    waitOnMain(()->DebugLog.wristSize()>18,"Missing second page of diagnostic events");
    tap("speak-blocked");check("blocked");stage("Spoken request blocked without device authorisation");
    test.runOnMainSync(()->{
      require(!screen.prefs.contains(Main.VOICE_PEER),"Speech attempt did not grant voice");
      require(screen.link.voiceProgress==VoiceProgress.HELP && screen.link.voiceMillis==500,
        "Distinguish a missing permission from missing audio");
      screen.openVoiceSetup();
      android.view.View root=screen.getWindow().getDecorView();
      require(DiagnosticCheck.find(root,"Obre el diagnòstic").getVisibility()==android.view.View.VISIBLE,
        "Keep the last failed attempt reachable");
      require(DiagnosticCheck.find(root,"Activa la veu en aquesta Mica")!=null&&
        DiagnosticCheck.find(root,"Configura OpenClaw com a node")!=null,"Blocked voice recovery choices");
      screen.openWatch();
      require(!screen.prefs.contains(Main.VOICE_PEER),"Guide did not grant voice");
    });
    test.runOnMainSync(()->screen.link.diagnostics.refresh());
    waitOnMain(()->DebugLog.state().rows.stream().anyMatch(r->r.watch&&r.id==33),"Incomplete voice timeline");
    test.runOnMainSync(()->{
      String report=DiagnosticReport.make(screen);
      for(String expected:new String[]{"Pic mono · 1/32768","Paquets de veu enviats · 25","Àudio rebut · 500 ms",
          "Paquets de veu descodificats · 25","no autoritzada per a aquesta Mica","Bateria · 71 %","MARCA DE L’ERROR"})
        require(report.contains(expected),"Diagnostic missing "+expected);
      require(!report.contains(address)&&!report.contains("ha.example.test")&&!report.contains("fixture!"),"Unsafe report");
    });
    tap("speak-nosignal");check("nosignal");
    test.runOnMainSync(()->screen.link.diagnostics.refresh());
    waitOnMain(()->DebugLog.state().rows.stream().anyMatch(r->r.watch&&r.id==26&&r.value==16),
      "Missing digital silence diagnostic");
    test.runOnMainSync(()->{
      String report=DiagnosticReport.make(screen);
      require(report.contains("Pic mono · 0/32768")&&report.contains("micròfon sense senyal"),"No signal report");
    });
    stage("Encrypted watch diagnostics joined to Android · disabled watch, digital silence, blocked voice, 25 frames");
    enroll();
    if(!Arrays.asList(test.getContext().getAssets().list("")).contains("invitation.json"))return;
    Brain brain=new Brain(screen.prefs);
    try{
      PocketRelay invalid=PocketRelay.read(test.getContext().getAssets().open("wrong.json"));
      try{invalid.redeem(brain);throw new AssertionError("Trusted the wrong CA");}
      catch(javax.net.ssl.SSLException expected){}
      PocketRelay relay=PocketRelay.read(test.getContext().getAssets().open("invitation.json"));
      String issued=relay.redeem(brain);
      try{relay.redeem(brain);throw new AssertionError("Invitation reused");}
      catch(PocketRelay.Failure expected){}
      brain.link(relay,issued);
      require(!brain.relaySpeech()&&!screen.prefs.contains(Main.VOICE_PEER),"Missing consent gate");
      if(relay.engine.equals("talk")){
        require(brain.realtime(),"Lost OpenClaw Realtime profile");
        test.runOnMainSync(()->screen.prefs.edit().putString(Main.VOICE_PEER,screen.link.peer()).putBoolean("read",true).apply());
        tap("speak-silent");await("check-silent","ok",65);
        test.runOnMainSync(()->require(screen.link.voiceProgress==VoiceProgress.ANSWER &&
            screen.link.voiceMillis>0,"Pocket received the reply to this wrist turn"));
        stage("OpenClaw Realtime · text only, correct transcript, zero audio packets");
        lockedSpeech();
        return;
      }
      test.runOnMainSync(()->screen.prefs.edit().putString(Main.VOICE_PEER,screen.link.peer())
        .putBoolean("read",false).putBoolean("relaySpeech",true).apply());
      stage("Linked temporary relay and authorised speech on this watch");
      tap("speak-battery");await("check-battery","ok",95);
      stage("Whisper to local device query to Bateria al 71 per cent.");
      tap("speak-sum");await("check-sum","ok",95);
      stage("Whisper to model to verified on-watch answer");
    }finally{
      test.runOnMainSync(()->screen.prefs.edit().remove(Main.VOICE_PEER).apply());
      brain.save(0,"","","");
    }
  }
  private void lockedSpeech()throws Exception{
    tap("always-on");waitWatch(false);
    test.runOnMainSync(()->{
      screen.openVoiceSetup();
      android.view.View root=screen.getWindow().getDecorView();
      android.widget.TextView start=DiagnosticCheck.find(root,"Activa Sempre connectada");
      require(start!=null,"Missing background voice control");
      start.performClick();
      require(WristService.keeping(screen.link)&&screen.link.permanent(),"Service did not keep authorized peer");
      require(DiagnosticCheck.find(root,"Amb el mòbil bloquejat")!=null &&
        DiagnosticCheck.find(root,"Activa Sempre connectada")==null,"Stale activation after consent");
    });
    android.os.PowerManager pm=app.getSystemService(android.os.PowerManager.class);
    android.app.KeyguardManager keys=app.getSystemService(android.app.KeyguardManager.class);
    // netsim.py verifies the AVD and its temporary directory. Recheck here
    // before setting a test PIN; never change an existing screen lock.
    try(BufferedReader in=new BufferedReader(new InputStreamReader(new ParcelFileDescriptor.AutoCloseInputStream(
        ui.executeShellCommand("getprop ro.boot.qemu.avd_name")),UTF_8))){
      String avd=in.readLine();
      require(avd!=null&&avd.matches("mica_radio_[a-zA-Z0-9]{8}")&&!keys.isDeviceSecure(),"Expected blank radio AVD");
    }
    String pin=String.valueOf(100000+new java.security.SecureRandom().nextInt(900000));
    Link original=screen.link;
    require(app.checkSelfPermission("android.permission.RECORD_AUDIO")!=android.content.pm.PackageManager.PERMISSION_GRANTED,
      "The phone microphone must remain unavailable");
    try{
      shell("locksettings set-pin "+pin);
      shell("settings put secure lock_screen_lock_after_timeout 0");
      shell("cmd deviceidle enable deep");
      shell("dumpsys battery unplug");
      shell("cmd deviceidle whitelist +"+app.getPackageName());
      test.runOnMainSync(()->screen.finishAndRemoveTask());
      waitOnMain(()->screen.isDestroyed(),"Pocket screen still open");
      shell("input keyevent KEYCODE_SLEEP");
      waitOnMain(()->keys.isDeviceSecure()&&keys.isDeviceLocked()&&!pm.isInteractive(),"Android did not lock");
      shell("cmd deviceidle force-idle");
      waitOnMain(()->pm.isDeviceIdleMode()&&!WristPower.optimized(app),"No deep idle with Pocket exempt");
      test.runOnMainSync(()->require(original.ui==null&&WristService.keeping(original)&&!original.power.held(),
        "Expected idle link without a screen or CPU reservation"));
      tap("interrupt");
      for(int i=0;i<50&&linked();i++)Thread.sleep(50);
      require(!linked(),"No GATT interruption with the phone asleep");
      waitWatch(false);
      test.runOnMainSync(()->require(original.ui==null&&original.authorized(Link.ALWAYS)&&
        original.authorized(Main.VOICE_PEER),"Need an open app to reconnect"));
      tap("speak-original");await("check-original","ok",65);
      waitOnMain(()->DebugLog.state().rows.stream().anyMatch(r->r.is(DebugLog.Step.SERVICE_VOICE)),
        "Missing service-owned voice turn");
      waitOnMain(()->!original.power.held()&&!original.serviceVoice(),"CPU still reserved after playback");
      test.runOnMainSync(()->require(original.ui==null&&original.voiceProgress==VoiceProgress.ANSWER&&
        original.voiceInBackground&&original.voiceMillis==500,"Reply failed with Pocket closed"));
      require(!pm.isInteractive()&&keys.isDeviceLocked()&&pm.isDeviceIdleMode(),
        "Receiving a wrist reply woke the phone or reopened Pocket");
      stage("OpenClaw Realtime · PIN, deep idle, Pocket closed, bonded GATT rejoin, 4 packets, 1920 watch samples, CPU released");
    }finally{
      shell("cmd deviceidle unforce");
      shell("cmd deviceidle whitelist -"+app.getPackageName());
      shell("dumpsys battery reset");
      shell("locksettings clear --old "+pin);
      shell("input keyevent KEYCODE_WAKEUP");shell("wm dismiss-keyguard");
    }
    waitOnMain(()->!keys.isDeviceLocked()&&pm.isInteractive(),"Lab phone did not wake");
    launchPocket();
    test.runOnMainSync(()->{
      require(screen.link==original&&screen.link.connected&&screen.link.voiceInBackground,"Lost background reply on return");
      screen.link.userStop();screen.openWatch();
    });
  }
  private void notes()throws Exception{
    test.runOnMainSync(()->screen.link.send("L"));
    await("denied","1",6);
    // Let Android process the error on its GATT callback before retrying.
    Thread.sleep(400);
    tap("permit-notes");
    test.runOnMainSync(()->screen.link.send("L"));
    java.lang.reflect.Field field=Main.class.getDeclaredField("remote");field.setAccessible(true);
    @SuppressWarnings("unchecked") List<String[]> clips=(List<String[]>)field.get(screen);
    boolean[] found={false};
    for(int i=0;i<60&&!found[0];i++){
      Thread.sleep(100);
      test.runOnMainSync(()->found[0]=clips.size()==1&&clips.get(0)[0].equals("42"));
    }
    require(found[0],"Did not receive the note list after grant");
    test.runOnMainSync(()->screen.link.send("G42"));
    File vault=new File(app.getFilesDir(),"notes");
    File[] files=null;
    for(int i=0;i<100;i++){
      Thread.sleep(90);
      files=vault.listFiles(f->f.getName().endsWith(".ogg")&&new File(f+".marks").isFile()&&!new File(f+".origin").exists());
      if(files!=null && files.length>0)break;
    }
    require(files!=null&&files.length==1,"Missing BLE note or marks");
    try(InputStream asset=test.getContext().getAssets().open("test.ogg")){
      ByteArrayOutputStream bytes=new ByteArrayOutputStream();byte[] buffer=new byte[4096];
      int count;
      while((count=asset.read(buffer))!=-1)bytes.write(buffer,0,count);
      require(Arrays.equals(bytes.toByteArray(),Files.readAllBytes(files[0].toPath())),"Audio changed");
      require("250\n".equals(new String(Files.readAllBytes(new File(files[0]+".marks").toPath()),UTF_8)),"Marker changed");
      stage("Notes denied before consent, then received "+files[0].length()+" bytes and a 250 ms marker");
    }
  }

  private void notices()throws Exception{
    String post="cmd notification post -t MicaTest ";
    test.runOnMainSync(()->screen.prefs.edit().putString(Alerts.PEER,screen.link.peer())
      .putStringSet("allowed",Collections.singleton("cat.micaos.example")).putBoolean("details",true).apply());
    shell(post+"privat Ocult");Thread.sleep(1000);
    tap("check-quiet");
    test.runOnMainSync(()->screen.prefs.edit().putStringSet("allowed",Collections.singleton("com.android.shell"))
      .putBoolean("details",false).apply());
    shell(post+"generic Pera");check("redacted");
    test.runOnMainSync(()->screen.prefs.edit().putBoolean("details",true).apply());
    shell(post+"public Poma");check("alert");
    stage("Blocked sender filtered, generic notice and full notice verified");
    String fixture="cat.micaos.pocket.test";
    String broadcast="am broadcast -n "+fixture+"/cat.micaos.pocket.DemoClock -a ";
    ui.grantRuntimePermission(fixture,"android.permission.POST_NOTIFICATIONS");
    shell(broadcast+"cleanup");
    test.runOnMainSync(()->{
      screen.prefs.edit().putStringSet("allowed",Collections.singleton(fixture))
        .putBoolean(AlertMirror.PICTURES,true).putBoolean(AlertMirror.ANSWER,true).putBoolean(AlertMirror.DELETE,true).apply();
      screen.link.notices.sync();
    });
    shell(broadcast+"chat");check("rich");tap("rememberchat");
    tap("picture");check("photo");stage("Android BigPicture scaled, requested over BLE and checked pixel by pixel");
    tap("answer");check("ack");chatState(broadcast,1);
    tap("answer");check("gone");
    shell(broadcast+"chat");check("rich");
    tap("dismissold");check("gone");chatState(broadcast,1);
    tap("rememberchat");
    tap("lock");
    require("no".equals(probe("answer")),"Locked watch cannot reply");
    tap("unlock");check("restoredchat");
    tap("answer");check("gone");tap("rememberchat");chatState(broadcast,1);
    shell(broadcast+"another");check("other");tap("rememberother");
    shell(broadcast+"alarmnotice");check("fixed");chatState(broadcast,7);
    tap("dismissboth");check("ack");chatState(broadcast,4);
    shell(broadcast+"callnotice");check("passive");
    shell(broadcast+"cleanup");check("unposted");
    stage("Only one direct reply, lock and stale post protected, two notifications dismissed and protected alarm retained");
    tap("snapshotcount");
  }
  private void chatState(String broadcast,int mask)throws Exception{
    for(int attempt=0;attempt<25;attempt++){
      try(InputStream p=new ParcelFileDescriptor.AutoCloseInputStream(ui.executeShellCommand(broadcast+"chatstate"))){
        ByteArrayOutputStream text=new ByteArrayOutputStream();
        int ch;while((ch=p.read())!=-1)text.write(ch);
        if(text.toString("UTF-8").contains("posted="+mask+",received=1"))return;
      }
      Thread.sleep(100);
    }
    throw new AssertionError("Unexpected synthetic notifications or reply count, expected "+mask);
  }

  private void calendar(CalendarCheck source)throws Exception{
    ContentResolver resolver=app.getContentResolver();
    long one=source.calendar("Prova"),two=source.calendar("Privat");
    Uri first=source.event(one,"Reunió de prova",27);
    source.event(two,"NO_PRIVATE",32);source.event(one,"Cap de setmana",2100);
    Set<String> selected=new HashSet<>();
    for(Agenda.Source s:Agenda.calendars(resolver))if(one==s.id)selected.add(s.key);
    require(selected.size()==1,"Missing calendar");
    test.runOnMainSync(()->screen.schedule.set(selected,false,true));
    check("calendar");
    ContentValues data=new ContentValues();
    data.put(Events.TITLE,"Reunió moguda");
    data.put(Events.DTSTART,System.currentTimeMillis()+3600000);
    data.put(Events.DTEND,System.currentTimeMillis()+4200000);
    require(resolver.update(first,data,null,null)==1,"Event not updated");
    check("update");
    test.runOnMainSync(()->screen.schedule.set(selected,true,true,15));
    check("place");
    require(resolver.delete(first,null,null)==1,"Failed to remove event");
    check("empty");
    source.event(one,"Reunió de prova",15);
    check("place");
    for(int i=0;i<96;i++)source.event(one,"Activitat "+i,2240+i*60);
    await("check-extended","ok",37);
    stage("90-day calendar, 96 sorted occurrences, truncated flag, privacy, 15 min lead and cancellation received");
  }

  private void waitWake(String message,java.util.function.BooleanSupplier check)throws Exception{
    for(int i=0;i<110;i++){
      boolean[] good={false};
      test.runOnMainSync(()->good[0]=check.getAsBoolean());
      if(good[0])return;
      Thread.sleep(100);
    }
    throw new AssertionError(message+" · "+screen.wake.notice+" "+screen.prefs.getString(WakeAlarms.ERROR,""));
  }
  private void awaitStop()throws Exception{
    check("cleared");
    waitWake("Android should be quiet",()->WakeAlarmService.ringing()==null &&
      WakeAlarms.plan(screen.prefs).at[1]==0);
  }
  private void waitForAlarm()throws Exception{
    tap("wake-add");
    waitWake("Exact alarm not registered",()->{
      WakePlan p=WakeAlarms.plan(screen.prefs);
      android.app.AlarmManager.AlarmClockInfo info=app.getSystemService(android.app.AlarmManager.class).getNextAlarmClock();
      return p.at[1]>0&&info!=null&&info.getTriggerTime()==p.at[1]*1000;
    });
    check("firing");
    waitWake("Android alarm not fired",()->WakeAlarmService.ringing()!=null);
  }
  private void phoneButton(int index)throws Exception{
    // startForeground may return before Android publishes the notification.
    // Wait for this occurrence, never tap the previous alarm's stale action.
    android.app.Notification[] posted={null};
    waitWake("Android alarm notification absent",()->{
      WakePlan.Event live=WakeAlarmService.ringing();
      if(live==null)return false;
      for(android.service.notification.StatusBarNotification n:
          app.getSystemService(android.app.NotificationManager.class).getActiveNotifications()){
        if(n.getId()==97 && n.getNotification().when==live.time*1000L){
          posted[0]=n.getNotification();return true;
        }
      }
      return false;
    });
    require(posted[0].actions!=null && posted[0].actions.length==2,"No Stop and Snooze");
    posted[0].actions[index].actionIntent.send();
  }
  private void alarms()throws Exception{
    shell("cmd appops set "+app.getPackageName()+" SCHEDULE_EXACT_ALARM allow");
    waitWake("Exact alarm permission unavailable",()->WakeAlarms.precise(app));
    test.runOnMainSync(()->{screen.openWake();screen.wake.pair();});
    check("consent");Thread.sleep(570);tap("wake-permit");
    waitWake("Alarm consent missing",()->screen.wake.online&&screen.wake.paired()&&!screen.wake.waiting);
    int minutes=(int)((System.currentTimeMillis()/60000+83)%1440);
    test.runOnMainSync(()->screen.wake.edit("="+minutes+",1"));
    waitWake("Daily alarm not mirrored",()->WakeAlarms.plan(screen.prefs).enabled&&WakeAlarms.plan(screen.prefs).minute==minutes);
    test.runOnMainSync(()->screen.wake.edit("~2"));
    waitWake("Tone not shared",()->WakeAlarms.plan(screen.prefs).sound==2);
    check("wake");
    test.runOnMainSync(()->screen.wake.edit("+"+((minutes+1)%1440)));
    waitWake("One-off not created",()->WakeAlarms.plan(screen.prefs).at[1]>0);
    long alarm=WakeAlarms.plan(screen.prefs).at[1];
    test.runOnMainSync(()->screen.wake.edit("x1,"+alarm));
    awaitStop();
    stage("Shared daily and one-off alarms, wrist approval and tone accepted");
    waitForAlarm();
    tap("lock");tap("wake-stop");
    waitWake("Watch did not stop Android while locked",()->WakeAlarmService.ringing()==null);
    tap("unlock");awaitStop();
    stage("Exact alarm fired on Android and stopped from locked watch");
    test.runOnMainSync(()->screen.wake.chooseMode(2));
    waitForAlarm();
    tap("lock");phoneButton(1);check("snooze");tap("unlock");
    waitWake("Snooze not committed",()->WakeAlarmService.ringing()==null &&
      WakeAlarms.plan(screen.prefs).at[1]>WakeAlarms.now()+270);
    long deferred=WakeAlarms.plan(screen.prefs).at[1];
    test.runOnMainSync(()->screen.wake.edit("x1,"+deferred));
    awaitStop();
    stage("Phone notification snoozed matching alarm on locked watch");
    test.runOnMainSync(()->screen.wake.chooseMode(3));
    waitForAlarm();
    WakePlan.Event stale=WakeAlarmService.ringing();
    tap("wake-hold");check("snooze");
    waitWake("Android lost wrist snooze",()->WakeAlarmService.ringing()==null &&
      WakeAlarms.plan(screen.prefs).at[1]>WakeAlarms.now()+270);
    long later=WakeAlarms.plan(screen.prefs).at[1];
    test.runOnMainSync(()->screen.wake.edit("x1,"+later));
    awaitStop();
    stage("Wrist snooze scheduled on Android");
    waitForAlarm();
    test.runOnMainSync(()->WakeAlarms.local(app,stale,false));
    check("firing");
    require(WakeAlarmService.ringing()!=null,"Stale Stop dismissed a new occurrence");
    phoneButton(0);awaitStop();
    stage("Screen-only alarm stopped on both sides from the phone");
    externalClock();
    test.runOnMainSync(()->screen.wake.unlink());
    check("unlink");
    require(app.getSystemService(android.app.AlarmManager.class).getNextAlarmClock()==null,"Alarm survived unlink");
    test.runOnMainSync(()->screen.closeWake());
    stage("Shared alarms unlinked, pending daily alarm cancelled");
  }

  private void externalClock()throws Exception{
    String fixture="cat.micaos.pocket.test";
    String broadcast="am broadcast -n "+fixture+"/cat.micaos.pocket.DemoClock -a ";
    ui.grantRuntimePermission(fixture,"android.permission.POST_NOTIFICATIONS");
    shell("cmd appops set "+fixture+" SCHEDULE_EXACT_ALARM allow");
    String listener=app.getPackageName()+"/"+Alerts.class.getName();
    shell("cmd notification allow_listener "+listener);
    waitWake("Android did not grant listener",()->WakeMirror.allowed(app));
    shell(broadcast+"prepare");
    waitWake("Other app did not schedule",()->WakeMirror.upcoming(app)!=null);
    tap("check-clockstopped");
    test.runOnMainSync(()->screen.wake.mirror.accept(fixture));
    check("nextclock");tap("lock");
    check("clockringing");tap("clock-stop");check("clockstopped");
    try(InputStream p=new ParcelFileDescriptor.AutoCloseInputStream(ui.executeShellCommand(broadcast+"last"))){
      ByteArrayOutputStream text=new ByteArrayOutputStream();
      int ch;while((ch=p.read())!=-1)text.write(ch);
      require(text.toString("UTF-8").contains("last=dismiss"),"Wrong alarm action");
    }
    tap("unlock");
    test.runOnMainSync(()->screen.wake.mirror.forget());
    shell("cmd notification disallow_listener "+listener);
    stage("Next Android alarm and matching Stop verified with a separate clock application");
  }
  private void exercise()throws Exception{
    notes();
    CalendarCheck source=new CalendarCheck(test);
    String listener=app.getPackageName()+"/"+Alerts.class.getName();
    shell("cmd notification allow_listener "+listener);
    ui.adoptShellPermissionIdentity("android.permission.WRITE_CALENDAR","android.permission.READ_CALENDAR");
    try{
      calendar(source);
      notices();
      tap("lock");
      test.runOnMainSync(()->{
        screen.schedule.set(Collections.emptySet(),false,false);
      });
      shell("cmd notification disallow_listener "+listener);
      check("revoked");tap("unlock");
      shell("cmd notification post -t MicaTest nou Revocat");
      Thread.sleep(800);tap("check-revoked");
      stage("Cleared notifications and agenda while locked, no further notice after revocation");
      long other=source.calendar("Canvi");
      source.event(other,"Segona cita",29);
      Set<String> selected=new HashSet<>();
      for(Agenda.Source s:Agenda.calendars(app.getContentResolver()))if(other==s.id)selected.add(s.key);
      require(selected.size()==1,"Second calendar missing");
      test.runOnMainSync(()->screen.schedule.set(selected,false,true));
      check("reconnect");
      test.runOnMainSync(()->screen.link.close("Reconnexió"));
      check("drop");
      Thread.sleep(500);test.runOnMainSync(screen.link::start);
      for(int i=0;i<130&&!linked();i++)Thread.sleep(100);
      require(linked(),"Automatic reconnection failed");
      check("reconnect");
      stage("Reconnected with the same bond and refreshed only the selected source");
    }finally{
      test.runOnMainSync(()->screen.schedule.set(Collections.emptySet(),false,false));
      source.deleteFixtures();
      ui.dropShellPermissionIdentity();
      shell("cmd notification disallow_listener "+listener);
    }
  }
}
