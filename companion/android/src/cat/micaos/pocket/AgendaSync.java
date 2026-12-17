package cat.micaos.pocket;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.ContentObserver;
import android.os.Handler;
import android.os.Looper;
import android.provider.CalendarContract;
import org.json.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.function.Consumer;

/** All control paths (including permission checks and ACKs) run on the UI thread.
 * Only Calendar Provider queries use the worker. */
final class AgendaSync {
  interface Sink {
    String peer();
    default boolean extended(){return false;}
    void calendar(List<String> batch,Runnable done,Runnable rejected);
    void flushCalendar(boolean clear);
  }
  interface Remote {
    boolean enabled();
    void snapshot(Consumer<JSONObject> reply);
  }
  Remote remote;
  boolean subscribed(){return remote!=null && remote.enabled();}
  private boolean configured(){return !selected().isEmpty()||subscribed();}
  private boolean allowed(){return selected().isEmpty()||permission();}
  static final String SOURCES="agendaCalendars",AUTO="agendaPeer",PLACE="agendaPlace",LEAD="agendaLead";
  private final Context app;
  private final SharedPreferences prefs;
  private final Sink sink;
  private final Consumer<String> state;
  private final ExecutorService worker=Executors.newSingleThreadExecutor();
  private final Handler timer=new Handler(Looper.getMainLooper());
  private int generation,token;
  private boolean observing,closed,shared;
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
  boolean active(){return automatic()&&allowed()&&configured();}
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
    boolean sources=!ids.isEmpty()||subscribed();
    String target=enabled&&sources?sink.peer():"";
    // Never erase a confirmed batch while re-reading the same permissions.
    boolean withdraw=shared&&(!ids.containsAll(selected())||(!locations&&prefs.getBoolean(PLACE,false))||
      !sources||(automatic()&&target.isEmpty()));
    prefs.edit().putStringSet(SOURCES,new HashSet<>(ids)).putBoolean(PLACE,locations).putString(AUTO,target)
      .putInt(LEAD,sources&&Agenda.LEADS.contains(minutes)?minutes:0).apply();
    reset(withdraw);
    if(!target.isEmpty())connected();
    else state.accept(!sources?"Agenda desactivada.":"Enviament manual de l’agenda.");
  }
  void connected(){
    if(!automatic())return;
    if(!allowed()){revoked();return;}
    if(!observing&&!selected().isEmpty()){
      try{
        app.getContentResolver().registerContentObserver(CalendarContract.CONTENT_URI,true,observer);
        observing=true;
      }catch(RuntimeException ignored){ /* still refresh periodically */ }
    }
    refresh(false);
  }
  void resume(){
    if(closed)return;
    if(!allowed()&&(last!=null||automatic())){revoked();return;}
    if(automatic())connected();
  }
  void unlocked(){if(automatic()){last=null;refresh(false);}}
  void disconnect(){shared=false;reset(false);}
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
    if(clear)shared=false;
    sink.flushCalendar(clear);
  }
  String voice(String lang){return voice(lang,"a");}
  String voice(String lang,String kind){
    if(last==null || sink.peer().isEmpty() || !allowed() || !java.time.ZoneId.systemDefault().equals(last.zone) ||
       Math.abs(System.currentTimeMillis()/1000-last.at)>=86400)return LocalAction.say("a",lang);
    return last.voice(System.currentTimeMillis()/1000,lang,kind);
  }
  void modified(boolean withdraw){
    if(closed)return;
    if(!configured())prefs.edit().remove(AUTO).apply();
    reset(shared&&withdraw);
    if(automatic())connected();
  }
  void stopSharing(){
    prefs.edit().remove(AUTO).apply();
    reset(true);state.accept("S’ha demanat retirar les cites de la Mica.");
  }
  void preview(Consumer<JSONObject> reply){
    if(closed)return;
    final Set<String> ids=selected();
    final boolean locations=prefs.getBoolean(PLACE,false);
    worker.execute(()->{
      JSONObject info=new JSONObject();
      try{
        JSONArray rows=new JSONArray();
        boolean can=ids.isEmpty()||permission();
        if(can){
          Agenda day=Agenda.query(app.getContentResolver(),ids,locations,true);
          for(Agenda.Item e:day.days)rows.put(new JSONObject().put("from",e.begin).put("to",e.end).put("title",e.name)
            .put("place",e.place).put("name",e.source).put("allDay",e.whole).put("color",e.color));
          info.put("partial",day.partial);
        }
        info.put("rows",rows).put("name","Telèfon").put("error",!can)
          .put("note",!can?"Cal permís per llegir els calendaris.":ids.isEmpty()?"Tria els calendaris del mòbil a Pocket.":
            ids.size()+(ids.size()==1?" seleccionat · ":" seleccionats · ")+rows.length()+(rows.length()==1?" cita":" cites"));
      }catch(Exception e){info=null;}
      final JSONObject data=info;
      timer.post(()->{
        if(closed)return;
        if(!ids.equals(selected())||data==null||(!allowed()&&!data.optBoolean("error"))){reply.accept(null);return;}
        try{data.put("connected",!sink.peer().isEmpty()).put("automatic",active()).put("locations",locations).put("lead",lead());}
        catch(JSONException e){reply.accept(null);return;}
        reply.accept(data);
      });
    });
  }
  void refresh(boolean manual){
    if(closed || (!manual&&!automatic()))return;
    if(!allowed()){revoked();return;}
    String peer=sink.peer();
    if(peer.isEmpty()){state.accept("Primer connecta el rellotge.");return;}
    final int request=++generation;
    timer.removeCallbacks(changed);
    if(automatic())timer.postDelayed(changed,10*60000L);
    Set<String> selected=selected();
    if(!configured()){state.accept("Tria els calendaris que vols enviar.");return;}
    boolean locations=prefs.getBoolean(PLACE,false);
    if(manual)state.accept("Llegint els calendaris triats…");
    Consumer<JSONObject> collect=remoteData->{
      if(request!=generation||!peer.equals(sink.peer())||(!manual&&!automatic()))return;
      if(remoteData==null||remoteData.optBoolean("unavailable")){
        state.accept("No s’ha pogut llegir una subscripció. Es conserva l’agenda anterior.");return;
      }
      worker.execute(()->{
       try{
        Agenda day=Agenda.query(app.getContentResolver(),selected,locations);
        JSONArray rows=remoteData.optJSONArray("rows");
        if(rows!=null){
          if(rows.length()>96)throw new JSONException("Límit");
          for(int i=0;i<rows.length();i++){
            JSONObject row=rows.getJSONObject(i);
            day.add(row.getLong("from"),row.getLong("to"),row.getBoolean("allDay"),row.getString("title"),
              locations?row.optString("place"):"",row.optInt("color"));
          }
          day.partial|=remoteData.optBoolean("partial");
          day.stale=remoteData.optBoolean("stale");
          day.finish();
        }
        timer.post(()->{
          if(request!=generation||!peer.equals(sink.peer())||(!manual&&!automatic()))return;
          if(!allowed()){revoked();return;}
          if(!manual && last!=null && day.from==last.from && day.partial==last.partial && day.stale==last.stale &&
             day.items.equals(last.items) && day.days.equals(last.days)){last=day;return;}
          if(token==Integer.MAX_VALUE)token=0;
          boolean full=sink.extended();
          shared=true;
          sink.calendar(day.commands(++token,lead(),full),()->{
            if(request!=generation||!peer.equals(sink.peer()))return;
            last=day;
            int n=full?day.days.size():day.items.size();
            state.accept("Agenda sincronitzada · "+(n==0?"cap cita":n==1?"1 cita":n+" cites")+
              (!full?" · Només Avui. Actualitza la Mica per veure més dies.":day.stale?" · Amb dades de l’última lectura.":day.partial?" · Dades parcials.":""));
          },()->{
            if(request!=generation)return;
            last=null;state.accept("Sense confirmació de l’agenda. Desbloqueja la Mica i torna-hi.");
          });
        });
      }catch(Exception e){
        timer.post(()->{
          if(request!=generation)return;
          if(!allowed()){revoked();return;}
          state.accept("No s’ha pogut actualitzar l’agenda. Revisa els calendaris.");
        });
       }
      });
    };
    if(subscribed())remote.snapshot(collect);else collect.accept(new JSONObject());
  }
}
