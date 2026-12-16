package cat.micaos.pocket;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.ContentObserver;
import android.os.Handler;
import android.os.Looper;
import android.provider.CalendarContract;
import java.util.*;
import java.util.concurrent.*;
import java.util.function.Consumer;

/** All control paths (including permission checks and ACKs) run on the UI thread.
 * Only Calendar Provider queries use the worker. */
final class AgendaSync {
  interface Sink {
    String peer();
    void calendar(List<String> batch,Runnable done,Runnable rejected);
    void flushCalendar(boolean clear);
  }
  static final String SOURCES="agendaCalendars",AUTO="agendaPeer",PLACE="agendaPlace",LEAD="agendaLead";
  private final Context app;
  private final SharedPreferences prefs;
  private final Sink sink;
  private final Consumer<String> state;
  private final ExecutorService worker=Executors.newSingleThreadExecutor();
  private final Handler timer=new Handler(Looper.getMainLooper());
  private int generation,token;
  private boolean observing,closed;
  private Agenda last;
  private final Runnable changed=()->refresh(false);
  private final ContentObserver observer=new ContentObserver(timer){
    @Override public void onChange(boolean self){
      if(automatic()){
        timer.removeCallbacks(changed);
        timer.postDelayed(changed,900);
      }
    }
  };
  AgendaSync(Context context,SharedPreferences prefs,Sink sink,Consumer<String> state){
    app=context.getApplicationContext();this.prefs=prefs;this.sink=sink;this.state=state;
  }
  private boolean permission(){
    return app.checkSelfPermission(Manifest.permission.READ_CALENDAR)==PackageManager.PERMISSION_GRANTED;
  }
  private boolean automatic(){
    return !closed && !sink.peer().isEmpty() && sink.peer().equals(prefs.getString(AUTO,""));
  }
  Set<String> selected(){return new HashSet<>(prefs.getStringSet(SOURCES,Collections.emptySet()));}
  boolean active(){return automatic()&&permission()&&!selected().isEmpty();}
  void list(Consumer<ArrayList<Agenda.Source>> callback){
    if(closed)return;
    String peer=sink.peer();
    worker.execute(()->{
      try{
        ArrayList<Agenda.Source> calendars=Agenda.calendars(app.getContentResolver());
        timer.post(()->{if(!closed && peer.equals(sink.peer()) && permission())callback.accept(calendars);});
      }catch(Exception e){timer.post(()->{if(!closed)state.accept("No s’han pogut llegir els calendaris.");});}
    });
  }
  int lead(){
    int value=prefs.getInt(LEAD,0);
    return Agenda.LEADS.contains(value)?value:0;
  }
  void set(Set<String> ids,boolean locations,boolean enabled){set(ids,locations,enabled,0);}
  void set(Set<String> ids,boolean locations,boolean enabled,int minutes){
    if(closed)return;
    String target=enabled&&!ids.isEmpty()?sink.peer():"";
    prefs.edit().putStringSet(SOURCES,new HashSet<>(ids)).putBoolean(PLACE,locations).putString(AUTO,target)
      .putInt(LEAD,!ids.isEmpty()&&Agenda.LEADS.contains(minutes)?minutes:0).apply();
    reset(true);
    if(!target.isEmpty())connected();
    else state.accept(ids.isEmpty()?"Agenda desactivada.":"Enviament manual de l’agenda.");
  }
  void connected(){
    if(!automatic())return;
    if(!permission()){revoked();return;}
    if(!observing){
      try{
        app.getContentResolver().registerContentObserver(CalendarContract.CONTENT_URI,true,observer);
        observing=true;
      }catch(RuntimeException ignored){ /* still refresh periodically */ }
    }
    refresh(false);
  }
  void resume(){
    if(closed)return;
    if(!permission()&&(last!=null||automatic())){revoked();return;}
    if(automatic())connected();
  }
  void unlocked(){if(automatic()){last=null;refresh(false);}}
  void disconnect(){reset(false);}
  void destroy(){closed=true;reset(false);worker.shutdownNow();}
  private void revoked(){
    prefs.edit().remove(AUTO).apply();
    reset(true);state.accept("Cal permís de calendari. S’ha aturat la sincronització.");
  }
  private void reset(boolean clear){
    ++generation;last=null;
    timer.removeCallbacksAndMessages(null);
    if(observing){
      observing=false;
      try{app.getContentResolver().unregisterContentObserver(observer);}catch(RuntimeException ignored){}
    }
    sink.flushCalendar(clear);
  }
  String voice(String lang){return voice(lang,"a");}
  String voice(String lang,String kind){
    if(last==null || sink.peer().isEmpty() || !permission() || !java.time.ZoneId.systemDefault().equals(last.zone) ||
       Math.abs(System.currentTimeMillis()/1000-last.at)>=86400)return LocalAction.say("a",lang);
    return last.voice(System.currentTimeMillis()/1000,lang,kind);
  }
  void refresh(boolean manual){
    if(closed || (!manual&&!automatic()))return;
    if(!permission()){revoked();return;}
    String peer=sink.peer();
    if(peer.isEmpty()){state.accept("Primer connecta el rellotge.");return;}
    final int request=++generation;
    timer.removeCallbacks(changed);
    if(automatic())timer.postDelayed(changed,10*60000L);
    Set<String> selected=selected();
    if(selected.isEmpty()){state.accept("Tria els calendaris que vols enviar.");return;}
    boolean locations=prefs.getBoolean(PLACE,false);
    if(manual)state.accept("Llegint els calendaris triats…");
    worker.execute(()->{
      try{
        Agenda day=Agenda.query(app.getContentResolver(),selected,locations);
        timer.post(()->{
          if(request!=generation||!peer.equals(sink.peer())||(!manual&&!automatic()))return;
          if(!permission()){revoked();return;}
          if(!manual && last!=null && day.items.equals(last.items)){last=day;return;}
          if(token==Integer.MAX_VALUE)token=0;
          sink.calendar(day.commands(++token,lead()),()->{
            if(request!=generation||!peer.equals(sink.peer()))return;
            last=day;
            int n=day.items.size();
            state.accept(n==0?"Agenda sincronitzada · cap cita":n==1?"Agenda sincronitzada · 1 cita":"Agenda sincronitzada · "+n+" cites");
          },()->{
            if(request!=generation)return;
            last=null;state.accept("Sense confirmació de l’agenda. Desbloqueja la Mica i torna-hi.");
          });
        });
      }catch(Exception e){
        timer.post(()->{
          if(request!=generation)return;
          if(!permission()){revoked();return;}
          state.accept("No s’ha pogut actualitzar l’agenda. Revisa els calendaris.");
        });
      }
    });
  }
}
