package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.*;
import java.util.concurrent.*;
import java.util.*;
import java.net.*;
import java.io.*;
import java.security.*;
import java.security.cert.Certificate;
import java.security.cert.CertificateFactory;
import java.security.spec.PKCS8EncodedKeySpec;
import javax.net.ssl.*;
import java.time.*;
import java.time.format.DateTimeFormatter;
import org.json.*;
import static java.nio.charset.StandardCharsets.UTF_8;
import static cat.micaos.pocket.CalendarCheck.require;

/** Real Calendar Provider, WebView Worker, encrypted preferences, TLS and DAV
 * verbs. The temporary CA lives only in the instrumentation process. */
final class CalendarPageCheck implements AgendaSync.Sink {
  final Instrumentation test;
  final Context app;
  Main activity;
  private final BlockingQueue<String> sent=new ArrayBlockingQueue<>(8);
  private final List<String> methods=Collections.synchronizedList(new ArrayList<>());
  private volatile String failure;
  private SSLServerSocket server;
  private String origin;
  CalendarPageCheck(Instrumentation runner){test=runner;app=runner.getTargetContext();}
  public String peer(){return "EE:11:22:33:44:55";}
  public boolean extended(){return true;}
  public void calendar(List<String> batch,Runnable ok,Runnable error){sent.add(String.join("|",batch));ok.run();}
  public void flushCalendar(boolean clear){}
  private void server()throws Exception{
    Certificate cert;
    PrivateKey key;
    try(InputStream ca=test.getContext().getAssets().open("test.crt");
        InputStream input=test.getContext().getAssets().open("test.der")){
      cert=CertificateFactory.getInstance("X.509").generateCertificate(ca);
      ByteArrayOutputStream data=new ByteArrayOutputStream();
      byte[] buffer=new byte[4096];int n;
      while((n=input.read(buffer))!=-1)data.write(buffer,0,n);
      key=KeyFactory.getInstance("RSA").generatePrivate(new PKCS8EncodedKeySpec(data.toByteArray()));
    }
    KeyStore store=KeyStore.getInstance(KeyStore.getDefaultType());
    store.load(null,null);store.setCertificateEntry("test",cert);
    TrustManagerFactory trust=TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
    trust.init(store);
    SSLContext client=SSLContext.getInstance("TLS");client.init(null,trust.getTrustManagers(),null);
    SSLContext.setDefault(client);
    store.setKeyEntry("key",key,"test".toCharArray(),new Certificate[]{cert});
    KeyManagerFactory keys=KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm());
    keys.init(store,"test".toCharArray());
    SSLContext context=SSLContext.getInstance("TLS");context.init(keys.getKeyManagers(),null,null);
    server=(SSLServerSocket)context.getServerSocketFactory().createServerSocket(0,8,InetAddress.getByName("127.0.0.1"));
    origin="https://127.0.0.1:"+server.getLocalPort();
    Thread responder=new Thread(()->{
      while(!server.isClosed()){
        try(Socket s=server.accept()){
          s.setSoTimeout(12000);
          BufferedReader req=new BufferedReader(new InputStreamReader(s.getInputStream(),UTF_8));
          String method=req.readLine().split(" ")[0],line;
          int size=0;
          while(!(line=req.readLine()).isEmpty())if(line.toLowerCase(Locale.ROOT).startsWith("content-length:"))size=Integer.parseInt(line.substring(15).trim());
          char[] body=new char[size];int read=0;
          while(read<size){int n=req.read(body,read,size-read);if(n<0)throw new EOFException();read+=n;}
          boolean dav=!method.equals("GET");
          if(method.equals("REPORT"))require(new String(body).contains("c:time-range"),"Missing range");
          methods.add(method);
          String title=dav?"Assaig":"Bàsquet";
          String starts=ZonedDateTime.now(ZoneOffset.UTC).plusDays(2).withHour(9).format(DateTimeFormatter.ofPattern("yyyyMMdd'T'HHmmss'Z'",Locale.ROOT));
          String ics="BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:"+title+"\r\nDTSTART:"+starts+
            "\r\nSUMMARY:"+title+"\r\nLOCATION:Auditori\r\nDURATION:PT45M\r\nRRULE:FREQ=WEEKLY;COUNT=3\r\nEND:VEVENT\r\nEND:VCALENDAR";
          String prop=method.equals("REPORT")?"<c:calendar-data><![CDATA["+ics+"]]></c:calendar-data>":
            "<d:displayname>Coral</d:displayname><d:resourcetype><c:calendar/></d:resourcetype>";
          String response=dav?"<d:multistatus xmlns:d='DAV:' xmlns:c='urn:ietf:params:xml:ns:caldav'><d:response>"+
            "<d:href>/dav/</d:href><d:propstat><d:prop>"+prop+"</d:prop><d:status>HTTP/1.1 200 OK</d:status>"+
            "</d:propstat></d:response></d:multistatus>":ics;
          byte[] bytes=response.getBytes(UTF_8);
          String headers="HTTP/1.1 "+(dav?"207 Multi-Status":"200 OK")+"\r\nConnection: close\r\nContent-Length: "+bytes.length+"\r\n\r\n";
          s.getOutputStream().write(headers.getBytes(UTF_8));s.getOutputStream().write(bytes);s.getOutputStream().flush();
        }catch(Throwable e){if(!server.isClosed())failure=e.toString();}
      }
    });
    responder.setDaemon(true);responder.start();
  }
  String js(String expression)throws Exception{
    BlockingQueue<String> result=new ArrayBlockingQueue<>(1);
    test.runOnMainSync(()->activity.calendar.web.evaluateJavascript("(()=>{const $=id=>document.getElementById('mc'+id);return "+expression+"})()",s->result.add(s==null?"null":s)));
    return result.poll(5,TimeUnit.SECONDS);
  }
  void waitFor(String expression)throws Exception{
    for(int i=0;i<120;i++){
      if("true".equals(js(expression)))return;
      Thread.sleep(100);
    }
    throw new AssertionError(expression+" · "+js("[$('Status')?.textContent,$('Sources')?.textContent]")+" / "+methods+" / "+failure);
  }
  void run()throws Exception{
    SSLContext original=SSLContext.getDefault();
    CalendarCheck data=new CalendarCheck(test);
    SharedPreferences prefs=app.getSharedPreferences("calendar-v1",0);
    test.getUiAutomation().adoptShellPermissionIdentity("android.permission.WRITE_CALENDAR","android.permission.READ_CALENDAR");
    try{
      prefs.edit().clear().commit();
      server();
      long id=data.calendar("Agenda compartida");
      data.event(id,"Classe de música",3*1440);
      Set<String> selected=new HashSet<>();
      for(Agenda.Source s:Agenda.calendars(app.getContentResolver()))if(s.id==id)selected.add(s.key);
      require(selected.size()==1,"Selected calendar");
      activity=(Main)test.startActivitySync(new Intent(app,Main.class).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
      test.runOnMainSync(()->{activity.schedule.set(selected,false,false);activity.calendar.show();});
      waitFor("$('Sources')?.textContent.includes('1 seleccionat')");
      js("($('Add').click(),$('URL').value='"+origin+"/secret.ics', $('Name').value='Esports', $('Save').click())");
      waitFor("$('Sources').textContent.includes('Esports')");
      js("($('Add').click(),$('Kind').value='dav',$('Kind').onchange(),$('URL').value='"+origin+"/dav/',"+
        "$('Login').value='fixture',$('Password').value='test-only-credential',$('Discover').click())");
      waitFor("$('Name').value==='Coral'");
      js("$('Save').click()");
      waitFor("$('Sources').textContent.includes('Coral') && !$('Refresh').disabled");
      require(methods.containsAll(Arrays.asList("GET","PROPFIND","REPORT")),"HTTP methods");
      require(!prefs.getAll().toString().contains("secret.ics")&&!prefs.getAll().toString().contains("test-only-credential"),"Credential leak");
      js("document.querySelector('[data-mc-view=list]').click()");
      waitFor("['Classe de música','Bàsquet','Assaig','Agenda compartida'].every(t=>$('Events').textContent.includes(t))");
      AgendaSync schedule=new AgendaSync(app,app.getSharedPreferences("calendar-test",0),this,msg->{});
      test.runOnMainSync(()->{schedule.remote=activity.calendar;schedule.set(selected,false,true);});
      String batch=sent.poll(12,TimeUnit.SECONDS);
      require(batch!=null&&batch.startsWith("C*1,7,0,")&&batch.contains("Classe de música")&&batch.contains("Bàsquet")&&
        batch.contains("Assaig")&&!batch.contains("Agenda compartida")&&!batch.contains("Auditori")&&!batch.contains("secret.ics"),"Merged calendar");
      test.runOnMainSync(()->schedule.set(Collections.emptySet(),true,true,10));
      batch=sent.poll(12,TimeUnit.SECONDS);
      require(batch!=null&&batch.contains(",6,10,")&&batch.contains("Auditori")&&!batch.contains("Classe de música"),"Remote-only calendar");
      test.runOnMainSync(()->{schedule.destroy();activity.schedule.set(Collections.emptySet(),false,false);});
    }finally{
      if(activity!=null)test.runOnMainSync(()->activity.finish());
      if(server!=null)server.close();
      SSLContext.setDefault(original);data.deleteFixtures();
      app.deleteSharedPreferences("calendar-v1");app.deleteSharedPreferences("calendar-test");
      test.getUiAutomation().dropShellPermissionIdentity();
    }
  }
}
