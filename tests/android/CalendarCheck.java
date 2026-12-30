package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.*;
import android.net.Uri;
import android.provider.CalendarContract;
import android.provider.CalendarContract.Calendars;
import android.provider.CalendarContract.Events;
import java.time.*;
import java.util.*;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.LinkedBlockingQueue;

/** Run only in an explicitly selected emulator. A temporary, locally scoped
 * calendar is created and removed under the test shell's identity. */
final class CalendarCheck implements AgendaSync.Sink {
  private final Instrumentation test;
  private final Context app;
  private final ContentResolver resolver;
  private final String account="mica-demo-"+UUID.randomUUID();
  private final SharedPreferences prefs;
  private final LinkedBlockingQueue<List<String>> batches=new LinkedBlockingQueue<>();
  private final ArrayList<Uri> calendars=new ArrayList<>();
  private String identity="11:22:33:44:55:66";
  private AgendaSync sync;
  private int revoked;
  private final long now=System.currentTimeMillis();
  CalendarCheck(Instrumentation runner){
    test=runner;
    app=runner.getTargetContext();resolver=app.getContentResolver();
    prefs=app.getSharedPreferences(account,Context.MODE_PRIVATE);
  }
  static void require(boolean ok,String msg){if(!ok)throw new AssertionError(msg);}
  public String peer(){return identity;}
  public void calendar(List<String> batch,Runnable ok,Runnable error){
    batches.add(batch);ok.run();
  }
  public void flushCalendar(boolean clear){if(clear)revoked++;}
  private Uri local(Uri uri){
    return uri.buildUpon().appendQueryParameter(CalendarContract.CALLER_IS_SYNCADAPTER,"true")
      .appendQueryParameter(Calendars.ACCOUNT_NAME,account)
      .appendQueryParameter(Calendars.ACCOUNT_TYPE,CalendarContract.ACCOUNT_TYPE_LOCAL).build();
  }
  long calendar(String name){
    ContentValues data=new ContentValues();
    data.put(Calendars.ACCOUNT_NAME,account);
    data.put(Calendars.ACCOUNT_TYPE,CalendarContract.ACCOUNT_TYPE_LOCAL);
    data.put(Calendars.OWNER_ACCOUNT,account);
    data.put(Calendars.NAME,name);data.put(Calendars.CALENDAR_DISPLAY_NAME,name);
    data.put(Calendars.VISIBLE,1);data.put(Calendars.SYNC_EVENTS,1);
    data.put(Calendars.CALENDAR_ACCESS_LEVEL,Calendars.CAL_ACCESS_OWNER);
    data.put(Calendars.CALENDAR_COLOR,0xff448866);
    data.put(Calendars.CALENDAR_TIME_ZONE,"Europe/Madrid");
    Uri uri=resolver.insert(local(Calendars.CONTENT_URI),data);
    long id=ContentUris.parseId(Objects.requireNonNull(uri));
    calendars.add(local(ContentUris.withAppendedId(Calendars.CONTENT_URI,id)));
    return id;
  }
  Uri event(long id,String title,int shift){
    ContentValues v=new ContentValues();
    v.put(Events.CALENDAR_ID,id);v.put(Events.TITLE,title);
    v.put(Events.DESCRIPTION,"NO_DESCRIPTION");v.put(Events.EVENT_LOCATION,"Parc");
    v.put(Events.EVENT_TIMEZONE,"Europe/Madrid");
    v.put(Events.DTSTART,now+shift*60000L);v.put(Events.DTEND,now+(shift+35)*60000L);
    return Objects.requireNonNull(resolver.insert(Events.CONTENT_URI,v));
  }
  private String batch()throws Exception{
    List<String> pack=batches.poll(12,TimeUnit.SECONDS);
    require(pack!=null&&pack.size()>=2,"No automatic refresh received");
    return String.join("|",pack);
  }
  void deleteFixtures(){
    for(Uri cal:calendars)resolver.delete(cal,null,null);
    app.deleteSharedPreferences(account);
  }
  void run()throws Exception{
    test.getUiAutomation().adoptShellPermissionIdentity("android.permission.WRITE_CALENDAR","android.permission.READ_CALENDAR");
    try {
      long one=calendar("Agenda de prova"),two=calendar("Privat");
      Uri event=event(one,"Reunió de prova",27);
      event(two,"NO_PRIVATE",32);event(one,"NO_LATE",2100);
      Set<String> selected=new HashSet<>();
      for(Agenda.Source s:Agenda.calendars(resolver))if(one==s.id)selected.add(s.key);
      require(selected.size()==1,"Missing visible local calendar");
      test.runOnMainSync(()->{
        sync=new AgendaSync(app,prefs,this,s->{});
        sync.set(selected,false,true);
      });
      String initial=batch();
      require(initial.contains("Reunió de prova")&&!initial.contains("NO_")&&!initial.contains("Parc"),"Data minimisation");
      ContentValues update=new ContentValues();
      update.put(Events.TITLE,"Reunió reprogramada");
      update.put(Events.DTSTART,now+50*60000L);update.put(Events.DTEND,now+65*60000L);
      require(resolver.update(event,update,null,null)==1,"Move the example event");
      String changed=batch();
      require(changed.contains("Reunió reprogramada")&&!changed.contains("NO_")&&!changed.equals(initial),"Changed appointment");
      test.runOnMainSync(()->sync.set(selected,true,true,15));
      String subscribed=batch();
      require(revoked==0 && subscribed.contains("Parc") && subscribed.contains(",1,15|E+") &&
        prefs.getInt(AgendaSync.LEAD,0)==15,"Explicit location sharing and calendar cue");
      require(resolver.delete(event,null,null)==1,"Remove example event");
      require(batch().matches("C\\+[0-9]+,0\\|C=[0-9]+"),"Cancellation sync");
      test.runOnMainSync(()->{
        sync.disconnect();identity="99:22:33:44:55:66";sync.connected();
        require(!sync.active(),"Resharing with another watch");
      });
      require(batches.poll(1100,TimeUnit.MILLISECONDS)==null,"Unapproved peer received agenda");
      test.runOnMainSync(()->{
        identity="11:22:33:44:55:66";sync.connected();
      });
      require(batch().contains(",0|C="),"Link restored without stale appointment");
      test.runOnMainSync(()->sync.set(Collections.emptySet(),false,false));
      require(revoked>=1 && prefs.getInt(AgendaSync.LEAD,-1)==0 && prefs.getString(AgendaSync.AUTO,"").isEmpty(),"Revocation");
    }finally{
      if(sync!=null)test.runOnMainSync(()->sync.destroy());
      deleteFixtures();
      test.getUiAutomation().dropShellPermissionIdentity();
    }
  }
  void service()throws Exception{
    require(Link.archiveRetry(true,600000,0)==3000&&Link.archiveRetry(true,300000,5)==30000&&
        Link.archiveRetry(false,600000,1)==0&&Link.archiveRetry(true,600000,19)==0&&
        Link.archiveRetry(true,1400,4)==0,"WebDAV handover bounds");
    require(Link.retryDelay(8,true,true,145000,0)==2000 &&
        Link.retryDelay(133,true,true,60000,4)==30000&&Link.retryDelay(19,true,true,60000,0)==0&&
        Link.retryDelay(8,true,false,60000,0)==0&&Link.retryDelay(8,false,true,60000,0)==0&&
        Link.retryDelay(8,true,true,60000,10)==0&&Link.retryDelay(8,true,true,1900,2)==0,"Reconnection bounds");
    String[] permissions={"android.permission.BLUETOOTH_CONNECT","android.permission.POST_NOTIFICATIONS"};
    Main m;
    for(String p:permissions)test.getUiAutomation().grantRuntimePermission(app.getPackageName(),p);
    m=(Main)test.startActivitySync(new Intent(app,Main.class).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    test.waitForIdleSync();
    java.lang.reflect.Field peer=Link.class.getDeclaredField("authenticated");peer.setAccessible(true);
    try{
      test.runOnMainSync(()->{
        WristService.keep(m.link);
        require(!WristService.keeping(m.link),"Cannot start before connection");
        // Only the radio is simulated. Android starts the actual service and posts the notification.
        try{peer.set(m.link,identity);}catch(IllegalAccessException e){throw new AssertionError(e);}
        m.prefs.edit().putString("paired",identity).remove(Main.VOICE_PEER).putInt("provider",0).apply();
        m.link.connected=true;
        WristService.keep(m.link);
      });
      android.app.NotificationManager manager=app.getSystemService(android.app.NotificationManager.class);
      android.app.Notification notice=null;
      for(int i=0;i<60&&notice==null;i++){
        Thread.sleep(100);
        for(android.service.notification.StatusBarNotification n:manager.getActiveNotifications())
          if(n.getId()==24)notice=n.getNotification();
      }
      require(notice!=null&&(notice.flags&android.app.Notification.FLAG_FOREGROUND_SERVICE)!=0,"No foreground companion service");
      try(android.os.ParcelFileDescriptor ignored=test.getUiAutomation().executeShellCommand("input keyevent KEYCODE_SLEEP")){
        Thread.sleep(1600);
      }
      require(!app.getSystemService(android.os.PowerManager.class).isInteractive(),"Emulator display is still on");
      test.runOnMainSync(()->{
        Link link=m.link;
        require(link.connected&&WristService.keeping(link)&&!link.visible(),"No background link");
        byte[] begin={'B','c','a','T'},end={'F'};
        m.prefs.edit().putString(Main.VOICE_PEER,identity).apply();
        link.notified(begin);link.notified(end);
        require(link.voiceProgress==VoiceProgress.BLOCKED&&!link.power.held(),"Local dictation behind keyguard");
        m.prefs.edit().putInt("provider",PocketRelay.INDEX).putString("relay","{\"engine\":\"talk\"}")
          .putString(Main.VOICE_PEER,"02:00:00:00:01:BB").apply();
        link.notified(begin);link.notified(end);
        require(link.voiceProgress==VoiceProgress.BLOCKED&&!link.power.held(),"Another watch granted access");
        m.prefs.edit().putString(Main.VOICE_PEER,identity).apply();
        link.watchLocked=true;link.notified(begin);link.watchLocked=false;
        require(!link.serviceVoice()&&!link.power.held(),"Locked watch granted access");
        link.notified(begin);
        require(link.serviceVoice()&&link.power.held()&&link.voiceInBackground,"CPU unavailable during capture");
        m.shareWithWatch(true);
        require(!link.serviceVoice()&&!link.power.held(),"Voice revocation did not stop capture");
        link.notified(end);
        m.prefs.edit().putString(Main.VOICE_PEER,identity).apply();
        link.notified(begin);m.finishAndRemoveTask();
      });
      for(int i=0;i<60&&!m.isDestroyed();i++)Thread.sleep(100);
      test.runOnMainSync(()->{
        Link link=m.link;
        require(m.isDestroyed()&&link.ui==null&&link.serviceVoice()&&link.power.held(),"Activity teardown stopped the watch");
        link.notified(new byte[]{'I'});
        require(!link.power.held()&&!link.serviceVoice(),"Cancelled request retained the CPU");
        link.notified(new byte[]{'B','c','a','T'});
        require(link.power.held()&&link.serviceVoice(),"Cannot receive new voice without an Activity");
      });
      notice.actions[0].actionIntent.send();
      Thread.sleep(700);test.waitForIdleSync();
      test.runOnMainSync(()->require(!m.link.connected&&!WristService.keeping(m.link)&&!m.link.permanent()&&
        !m.link.power.held()&&!m.link.serviceVoice(),"Disconnect notification failed"));
    }finally{
      m.prefs.edit().remove("paired").remove(Link.ALWAYS).remove("relay").remove(Main.VOICE_PEER)
        .remove(AgentProfiles.OTHER_ID).remove("provider").apply();
      try(android.os.ParcelFileDescriptor ignored=test.getUiAutomation().executeShellCommand("input keyevent KEYCODE_WAKEUP")){
        Thread.sleep(300);
      }
      try(android.os.ParcelFileDescriptor ignored=test.getUiAutomation().executeShellCommand("wm dismiss-keyguard")){
        Thread.sleep(250);
      }
      test.runOnMainSync(()->{if(!m.isDestroyed())m.finish();});
    }
  }
  static void fixtures(){
    ZoneId z=ZoneId.of("Europe/Madrid");
    long day=LocalDate.of(2026,3,29).atStartOfDay(ZoneOffset.UTC).toEpochSecond();
    Agenda agenda=new Agenda(day+1000,z);
    require(agenda.include(day,day+86400,true,false,"Festa",""),"All day event");
    require(agenda.items.get(0).end-agenda.items.get(0).begin==23*3600,"Madrid DST");
    require(!agenda.include(day,day+800,false,false,"Old","") &&
      !agenda.include(day,day+2000,false,true,"Declined",""),"Exclude old and declined");
    agenda.include(day+1200,day+2200,false,false,"Reunió\tde\nprimavera","Escola");
    agenda.finish();
    List<String> lines=agenda.commands(25);
    require(lines.size()==4&&lines.get(0).equals("C+25,2")&&lines.get(3).equals("C=25"),"Envelope");
    require(lines.get(1).endsWith("0\tReunió de primavera\tEscola")&&lines.get(2).endsWith("1\tFesta\t"),"Labels");
    require(agenda.voice(day+1200,"ca").contains("Tot el dia Festa")&&!agenda.voice(day+2201,"ca").contains("primavera"),"Local agenda voice");
    require(agenda.commands(2,15).get(0).equals("C+2,2,15"),"Timing preference packet");
    require(agenda.voice(day+1190,"ca","j").contains("d’aquí a 1 minut. Reunió de primavera, Escola."),"Next appointment");
    require(agenda.voice(day+1200,"ca","j").equals(LocalAction.say("j","ca")),"Already ongoing");
    require(agenda.voice(day+1200,"es","o").contains("Escuela")==false && agenda.voice(day+1200,"es","o").contains("Escola, hasta "),"Current appointment");
    require(agenda.voice(day+2200,"it","o").equals(LocalAction.say("o","it")),"Ended appointment");
    require(agenda.voice(day-8640,"en","j").startsWith("Tomorrow 01:20."),"Next day in Madrid");
    String longName=String.join("",Collections.nCopies(100,"Àèç"));
    String line=new Agenda.Item(day,day+60,false,longName,longName).packet(Integer.MAX_VALUE,9);
    require(line.getBytes(java.nio.charset.StandardCharsets.UTF_8).length<=172&&!line.contains("�"),"UTF-8 packet");
    for(int i=0;i<32;i++)agenda.include(day+1800+i,day+3800+i,false,false,"Pendent","Lloc");
    agenda.finish();
    require(agenda.items.size()==10&&!agenda.items.get(9).whole,"Ten timed events first");
  }
}
