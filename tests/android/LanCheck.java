package cat.micaos.pocket;

import android.app.Instrumentation;
import android.os.SystemClock;
import android.view.View;
import android.view.inspector.WindowInspector;
import android.widget.TextView;
import java.net.Socket;
import java.util.concurrent.*;
import javax.net.ssl.*;
import static cat.micaos.pocket.CalendarCheck.require;

/** Real pairing on a blank Android AVD, production keystore, TLS and UI.
 * The loopback peer runs watch code with simulated power, lock and station. */
final class LanCheck {
  private final Instrumentation test;
  private final NetsimCheck watch;
  LanCheck(Instrumentation t,NetsimCheck w){test=t;watch=w;}
  private <T> T ui(Callable<T> code)throws Exception{
    FutureTask<T> call=new FutureTask<>(code);test.runOnMainSync(call);return call.get(10,TimeUnit.SECONDS);
  }
  private void waitFor(Callable<Boolean> ready,String message)throws Exception{
    long end=SystemClock.elapsedRealtime()+42000;
    while(SystemClock.elapsedRealtime()<end){
      if(ui(ready))return;
      SystemClock.sleep(120);
    }
    throw new AssertionError(message);
  }
  private static TextView label(String name){
    for(View window:WindowInspector.getGlobalWindowViews()){
      TextView v=DiagnosticCheck.find(window,name);if(v!=null)return v;
    }
    return null;
  }
  private void setTrust(Main m,int before,int after)throws Exception{
    test.runOnMainSync(()->m.openWorkshop("wifi"));
    StudioCheck studio=new StudioCheck(test,m);
    studio.until("$('wifi') && !$('wifi').hidden && !$('wifi').inert && !!$('wifiRemote')?.querySelector('.wnAction')",240);
    studio.js("$('wifiRemote').querySelector('.wnAction').click()");
    watch.decideKind(9,true);
    String selector="$('wifiRemote').querySelector('.wnTrust select')";
    studio.until(selector+"?.value==='"+before+"' && !$('wifi').inert");
    studio.js("("+selector+".value='"+after+"',"+selector+".dispatchEvent(new Event('change')))");
    studio.js("$('wifiRemote').querySelectorAll('.wnAction')[1].click()");
    watch.decideKind(10,true);
    studio.until("$('wifiRemote').textContent.includes('desats i verificats') && !$('wifi').inert");
    studio.until(selector+".value==='"+after+"' && !$('wifiRemote').querySelector('[type=password]').value");
    test.runOnMainSync(()->m.workshop.close());
    watch.stage("Selected and verified local access "+after+" with wrist approval via "+m.link.channel());
  }
  void run(Main m)throws Exception{
    Link link=m.link;
    LanClient lan=link.lan;
    LanNetwork network=LanNetwork.wifi(test.getTargetContext());
    require(network!=null && LanTls.nearby(network.here,network.prefix,0x0a000202),"Test Wi-Fi unavailable");
    require(!LanTls.nearby(network.here,network.prefix,0x0a000402),"Off subnet");
    watch.tap("always-on");watch.waitWatch(false);
    // Capability reporting is independent of the OTA beta build number.
    ui(()->{WristService.keep(link);m.dismissCopy();return true;});
    waitFor(()->lan.supported,"No status over GATT");
    ui(()->{lan.apply(true,50);return true;});
    watch.check("grant");
    waitFor(()->lan.paired() && lan.automatic() && !lan.saving(),"No authorization over GATT");
    watch.tap("plug");
    waitFor(()->(lan.flags&65)==65 && lan.trustedCount==0,"Untrusted status");
    watch.check("private");watch.check("ble");
    watch.stage("Pinned both peers over GATT. No service on Internet-only Wi-Fi");
    watch.tap("ble-first");setTrust(m,0,2);
    waitFor(()->!lan.first() && lan.zone==2 && (lan.flags&4)!=0,"Home ready");
    LanTls.Client identity=LanKey.get(false);
    require(identity.key.getEncoded()==null,"Non-exportable private key");
    require(!LanTls.match(new byte[49],49,0x0a000202,LanKey.discovery()),"Forged packet");
    try(Socket s=network.connect(0x0a000202)){
      try(SSLSocket ignored=LanTls.connect(s,identity,new byte[32])){
        throw new AssertionError("Wrong pin");
      }catch(SSLException expected){}
    }
    watch.check("ble");
    watch.tap("wifi-first");
    waitFor(()->link.wifi() && link.connected && lan.supported && link.settings!=null,"Local handshake");
    watch.check("local");
    ui(()->{
      require(!link.offerRestore && lan.zone==2 && lan.paired() && lan.level==50,"Home grant");
      TextView status=label("Connectada");
      require(status!=null && status.getContentDescription().toString().contains("Wi-Fi") &&
          status.getCompoundDrawablesRelative()[0]!=null,"Accessible Wi-Fi icon");
      status.performClick();return true;
    });
    waitFor(()->label("Bateria mínima · 50 %")!=null,"Power controls");
    ui(()->{lan.apply(true,45);return true;});
    waitFor(()->lan.level==45 && !lan.saving() && label("Bateria mínima · 45 %")!=null,"Threshold commit");
    watch.shell("input keyevent KEYCODE_BACK");
    ui(()->{link.send("H1432:Lluna");return true;});
    waitFor(()->link.appearance!=null && "Lluna".equals(link.appearance.name),"Appearance round trip");
    watch.stage("Switched to Home Wi-Fi and applied threshold and appearance");
    setTrust(m,2,1);
    waitFor(()->link.wifi() && link.connected && lan.zone==1,"Trust changed without disconnect");
    watch.tap("lock");watch.waitWatch(true);
    ui(()->{link.send("Sr0");link.send("Sa0");link.send("Si2");link.send("Sv31");return true;});
    watch.check("pocket");
    watch.tap("full");
    waitFor(()->lan.battery==100 && link.wifi() && link.connected && label("Bloquejada")!=null,"Fully charged");
    watch.tap("ble-first");
    waitFor(()->!link.wifi() && link.connected && lan.supported,"Return to preferred Bluetooth");
    watch.check("ble");
    watch.stage("Locked controls, full charge and return to preferred Bluetooth");
    watch.tap("wifi-first");
    waitFor(()->link.wifi() && link.connected && lan.supported,"Second local handshake");
    watch.tap("untrust");
    waitFor(()->!link.wifi() && link.connected && lan.trustedCount==0 && lan.supported,"Trust revoked");
    watch.check("private");watch.check("ble");
    watch.stage("Revoking trust closes the Wi-Fi session");
    watch.tap("home");
    waitFor(()->link.wifi() && link.connected && lan.paired(),"Trusted again");
    watch.tap("unplug");
    waitFor(()->!link.wifi() && link.connected && lan.supported && (lan.flags&128)==0,"Return on unplug");
    watch.check("ble");watch.tap("unlock");watch.waitWatch(false);
    ui(()->{lan.revoke();return true;});
    waitFor(()->!lan.allowed() && !lan.saving(),"Grant not removed");
    ui(()->{link.disconnect();require(!link.autoResume(),"Intentional disconnect");return true;});
    watch.stage("Return on unplug, grant removed over GATT, manual disconnect");
  }
}
