package cat.micaos.pocket;

import android.os.Handler;
import android.os.Looper;
import java.util.concurrent.ThreadLocalRandom;

// Always use the existing authenticated GATT link. Do not start a service,
// initiate pairing or preempt a voice, calendar or file transfer for a log.
final class DiagnosticSync {
  private final Link link;
  private final Handler timer=new Handler(Looper.getMainLooper());
  private final Runnable tick=this::poll;
  private final Runnable timeout=()->failure(-1);
  private int next=ThreadLocalRandom.current().nextInt(),pending;
  private int lastError;
  private boolean queued,more;

  DiagnosticSync(Link owner){link=owner;}
  private boolean ready(){
    return DebugLog.enabled&&link.connected&&!link.watchLocked&&!link.peer().isEmpty();
  }
  void stop(){
    timer.removeCallbacksAndMessages(null);link.dropDiagnostic();
    pending=lastError=0;queued=more=false;
  }
  void refresh(){
    if(!ready()){stop();return;}
    if(pending==0){queued=true;later(0);}
  }
  boolean updating(){return ready()&&(pending!=0||queued||more);}
  private void later(int delay){
    timer.removeCallbacks(tick);timer.postDelayed(tick,delay);
  }
  private void poll(){
    if(!ready()){stop();return;}
    if(++next==0)++next;
    byte[] page=DebugLog.request(next);
    if(page==null)return;
    if(!link.sendDiagnostic(page)){
      queued=true;later(900);return;
    }
    if(!ready()){stop();return;}
    queued=false;
    pending=next;
    timer.postDelayed(timeout,6500);
  }
  void rejected(byte[] sent,int status){
    if(pending!=0&&sent.length==14&&(int)DebugLog.u32(sent,2)==pending)failure(status);
  }
  private void failure(int reason){
    timer.removeCallbacks(timeout);link.dropDiagnostic();
    if(reason!=lastError)DebugLog.record(DebugLog.Step.DIAG_FAILURE,reason);
    pending=0;lastError=reason;more=false;
    if(ready())later(reason==-1?6000:30000);
  }
  void receive(byte[] b){
    if(pending==0||!ready())return;
    DebugLog.Result result=DebugLog.receive(b,pending,System.currentTimeMillis());
    if(result==DebugLog.Result.INVALID)return;
    timer.removeCallbacks(timeout);pending=lastError=0;
    more=result==DebugLog.Result.MORE;
    later(more?95:8000);
  }
  String status(){
    if(DebugLog.other())return "Has canviat de rellotge. Desa l’informe anterior i esborra els registres per començar.";
    if(!DebugLog.enabled)return "Recollida aturada al mòbil.";
    if(link.watchLocked||link.limited())return "Desbloqueja la Mica per recollir el registre.";
    if(!link.connected)return "Quan tornis a connectar la Mica per Bluetooth es recolliran els últims esdeveniments.";
    if(lastError!=0)return "Sense resposta de diagnòstic. Acaba la conversa, desbloqueja la Mica i comprova que té USB beta 7 o posterior.";
    if(queued)return "Esperant que acabi la transferència en curs.";
    if(more)return "Recollint l’historial de la Mica…";
    if(DebugLog.watchOff())return "Registre aturat al rellotge. Activa’l a la Mica.";
    if(DebugLog.last()==0||pending!=0)return "Demanant el registre a la Mica…";
    return "Registres de la Mica i Pocket recollits.";
  }
}
