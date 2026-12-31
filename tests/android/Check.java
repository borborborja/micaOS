package cat.micaos.pocket;
import android.app.Instrumentation;
import android.content.*;
import android.os.Bundle;
import java.io.*;
import java.util.Arrays;
import java.nio.file.Files;
import java.net.*;
import javax.net.ssl.*;
import org.json.*;
import java.security.cert.Certificate;
import static java.nio.charset.StandardCharsets.UTF_8;

public class Check extends Instrumentation {
  private void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
  private boolean fixture,session,pocket;
  private String radio,lan;
  private int nodePort;
  @Override public void onCreate(Bundle args){
    radio=args==null?null:args.getString("netsim");
    lan=args==null?null:args.getString("lan");
    if(args!=null)nodePort=Integer.parseInt(args.getString("node","0"));
    pocket=args!=null&&"fixture".equals(args.getString("pocket"));
    fixture=args!=null&&"fixture".equals(args.getString("calendars"));
    session=args!=null&&"display".equals(args.getString("wrist"));
    start();
  }
  private void launcher()throws Exception{
    Context app=getTargetContext();
    android.graphics.drawable.Drawable icon=app.getApplicationInfo().loadIcon(app.getPackageManager());
    check(icon instanceof android.graphics.drawable.AdaptiveIconDrawable,"Android must mask the launcher icon");
    android.graphics.drawable.AdaptiveIconDrawable adaptive=(android.graphics.drawable.AdaptiveIconDrawable)icon;
    android.graphics.drawable.Drawable monochrome=adaptive.getMonochrome();
    check(monochrome!=null,"Missing themed launcher icon");
    for(android.graphics.drawable.Drawable layer:new android.graphics.drawable.Drawable[]{
        adaptive.getBackground(),adaptive.getForeground(),monochrome,app.getDrawable(PocketArt.glyph(app))}){
      android.graphics.Bitmap image=android.graphics.Bitmap.createBitmap(108,108,android.graphics.Bitmap.Config.ARGB_8888);
      layer.setBounds(0,0,108,108);layer.draw(new android.graphics.Canvas(image));
      boolean bg=layer==adaptive.getBackground();
      int painted=0;
      for(int y=0;y<108;y++)for(int x=0;x<108;x++){
        int alpha=image.getPixel(x,y)>>>24;
        if(bg){check(alpha==255,"Launcher background must be full bleed");continue;}
        if(alpha>0){
          painted++;
          if(layer==adaptive.getForeground()||layer==monochrome)
            check(Math.hypot(x-53.5,y-53.5)<33,"Clipped outside the adaptive safe area");
        }
      }
      if(!bg)check(painted>500&&painted<5000&&image.getPixel(54,54)==0&&image.getPixel(0,0)==0,
        "Expected a hollow mark without an opaque tile");
      image.recycle();
    }
  }

  @Override public void onStart(){
    Bundle r=new Bundle();
    try{
      if(nodePort>0){
        NodeCheck.integration(this,nodePort);r.putString("node","MICA NODE ANDROID PASS");finish(-1,r);return;
      }
      if(radio!=null){new NetsimCheck(this).run(radio,lan!=null);r.putString("result","MICA NETSIM PASS");finish(-1,r);return;}
      if(pocket){relay();r.putString("result","MICA POCKET PASS");finish(-1,r);return;}
      launcher();r.putString("launcher","MICA ADAPTIVE ICON PASS");
      if(Arrays.asList(getTargetContext().getAssets().list("")).contains("pocket.properties")){
        new UsbInstallCheck(this).run();r.putString("usb","MICA USB UI PASS");
      }
      Appearance style=Appearance.parse("H1432:L·luna");
      check(style!=null && style.color==4 && style.language==2 && style.pixel==1 && "H1432:L·luna".equals(style.packet()),"Style");
      for(String bad:new String[]{"H1001:","H2413:A","H1500:A","H0024:Llum","H1011:🎤","H1012:a\n", "H1002:ççççççççççççç"})
        check(Appearance.parse(bad)==null,"Invalid style accepted");
      review();recording();commands();CalendarCheck.fixtures();packets();opus();brain();
      NodeCheck.basic();NodeCheck.enrollment(this);r.putString("node","MICA NODE QR PASS");
      r.putString("speech",WhisperCheck.run(this));
      new ChatCheck(this).run();r.putString("chat","MICA CHAT UI PASS");
      new DiagnosticCheck(this).run();r.putString("diagnosis","MICA DIAGNOSTIC PASS");
      new PlaybackCheck(this).run();r.putString("playback","MICA PLAYBACK PASS");
      new BackupCheck(this).run();r.putString("backup","MICA BACKUP PASS");
      if(fixture){new CalendarCheck(this).run();new CalendarPageCheck(this).run();r.putString("calendar","MICA CALENDAR PASS");}
      new StudioCheck(this).run();r.putString("workshop","MICA WORKSHOP PASS");
      if(session){new CalendarCheck(this).service();r.putString("service","MICA WRIST PASS");}
      r.putString("result","MICA ANDROID PASS");finish(-1,r);
    }catch(Throwable e){
      r.putString("failure",android.util.Log.getStackTraceString(e));finish(0,r);
    }
  }
  private void testDrafts()throws Exception {
    SharedPreferences p=getTargetContext().getSharedPreferences("isolated-drafts",0);
    p.edit().clear().putString("event","Antic").commit();
    try{
      java.time.ZoneId zone=java.time.ZoneId.of("Europe/Madrid");
      java.time.ZonedDateTime ref=java.time.LocalDateTime.of(2026,12,16,16,32).atZone(zone);
      Draft a=Draft.proposed(LocalAction.parse("Crea una cita demà a les deu, Llibres").dated("ca",ref));
      check(Draft.save(p,a,true,false)&&Draft.read(p).size()==2,"Keep RC2 draft");
      Draft b=Draft.proposed(LocalAction.parse("Crea una cita el divendres, Teatre").dated("ca",ref));
      check(b.at==0 && Draft.save(p,b,true,false),"Preserve a missing time");
      Intent intent=a.calendar();
      check(Intent.ACTION_INSERT.equals(intent.getAction()) &&
        android.provider.CalendarContract.Events.CONTENT_URI.equals(intent.getData()) &&
        "Llibres".equals(intent.getStringExtra(android.provider.CalendarContract.Events.TITLE)) &&
        intent.getLongExtra(android.provider.CalendarContract.EXTRA_EVENT_BEGIN_TIME,-1)==a.at &&
        intent.getLongExtra(android.provider.CalendarContract.EXTRA_EVENT_END_TIME,-1)==a.at+1800000,"Send a 30 minute draft to the calendar editor");
      check(a.edit("test",java.time.LocalDateTime.of(2026,10,25,2,45),zone)==null &&
        a.edit("test",java.time.LocalDateTime.of(2026,3,29,2,15),zone)==null,"No impossible times");
      String value="Visita, lectura; cafè\\\r\nBEGIN:VALARM "+"Àngel i Núria. Àngel i Núria. Àngel i Núria. Àngel i Núria. Àngel i Núria.";
      Draft edited=b.edit(value,java.time.LocalDateTime.of(2027,1,3,11,0),zone);
      check(edited!=null&&Draft.save(p,edited,false,false),"Manual edit");
      String ics=new String(edited.ics(),UTF_8);
      for(String piece:ics.split("\r\n"))check(piece.getBytes(UTF_8).length<=75,"Folding by UTF-8 bytes");
      check(ics.contains("DTSTART:20270103T100000Z\r\nDTEND:20270103T103000Z") &&
        ics.replace("\r\n ","").contains("Visita\\, lectura\\; cafè\\\\  BEGIN:VALARM") &&
        ics.contains("\r\nTRIGGER:-PT10M\r\n") && ics.indexOf("\r\nBEGIN:VALARM")==ics.lastIndexOf("\r\nBEGIN:VALARM"),"ICS");
      check(Draft.save(p,a,false,true)&&!Draft.save(p,a,false,true)&&Draft.read(p).get(0).title.equals(value.trim())&&
        Draft.read(p).get(1).title.equals("Antic"),"Other drafts survive stale UI");
      p.edit().putString("calendarDrafts","{").commit();
      check(!Draft.save(p,b,true,false)&&p.getString("calendarDrafts","").equals("{"),"Reject unreadable storage");
    }finally{p.edit().clear().commit();}
  }
  private void review()throws Exception{
    testDrafts();
    StringBuilder many=new StringBuilder();
    for(int i=0;i<2000;i++)many.append("El gat dorm a la porta. ");
    many.append("L’última factura va ser de 146 euros.");
    File[] files={new File("101.wav"),new File("103.ogg")};
    Review.Lookup lookup=new Review.Lookup("l’ultima factura");
    lookup.include(files[0],"Casa",many.toString(),false);
    check(lookup.source()==null,"Search needs explicit consent");
    lookup.include(files[1],"Botiga","Preu per unitat. 8 €. ",true);
    check(lookup.source()==null,"Search cannot fall back to unrelated data");
    lookup.include(files[0],"Casa",many.toString(),true);
    check(lookup.done()&&lookup.source().equals(files[0])&&lookup.excerpt().startsWith("Casa. ")&&
      lookup.excerpt().contains("146 euros")&&lookup.excerpt().length()<340,"Search with late evidence");
    Review comparison=new Review(files,new String[]{many.toString(),"L’any anterior van ser 123 euros."},"Quants euros costava la factura?",false);
    check(comparison.calls==1&&comparison.partial&&comparison.reports.get(0).contains("146")&&comparison.reports.get(0).contains("123"),"Relevant passages");
    Review digest=new Review(new File[]{files[0]},new String[]{many.toString()},"Resumeix",true);
    int[] count={0,0};
    String answer=digest.run((text,index)->{count[0]++;if(text.contains("146 euros"))count[1]++;return "Resum";});
    check(answer.equals("Resum")&&count[0]==digest.calls&&count[1]==1,"Full summary coverage");
  }
  private void recording()throws Exception{
    File dir=Files.createTempDirectory(getTargetContext().getCacheDir().toPath(),"take").toFile();
    byte[] data=new byte[32000];
    for(int i=0;i<data.length;i++)data[i]=(byte)(i*29+23);
    File regular;
    try(Take take=new Take(dir,101)){
      take.append(data,data.length);check(take.mark()==1 && take.millis()==1000,"Wrong position");
      take.append(data,data.length);regular=take.finish();
    }
    check(regular.length()==64044 && new String(Files.readAllBytes(new File(regular+".marks").toPath()),UTF_8).equals("1000\n"),"Marker");
    File pending=new File(dir,"102.take");
    try(Take cut=new Take(dir,102)){
      cut.append(data,data.length);cut.mark();cut.append(data,data.length);
    }
    try(FileOutputStream odd=new FileOutputStream(pending,true)){odd.write(5);}
    File rescued=Take.recover(pending);
    check(Arrays.equals(Files.readAllBytes(rescued.toPath()),Files.readAllBytes(regular.toPath())),"Rescue mismatch");
    ByteArrayOutputStream out=new ByteArrayOutputStream();Audio.decode(rescued,out::write,5);
    check(out.size()==64000 && Arrays.equals(Arrays.copyOfRange(out.toByteArray(),0,data.length),data),"PCM mismatch");
    // A word spans the old 14 s boundary. The last quiet gap is at 12 s.
    byte[] longNote=new byte[32000*16];
    Arrays.fill(longNote,(byte)31);
    Arrays.fill(longNote,32000*12,32000*12+6400,(byte)0);
    out.reset();
    java.util.List<Integer> sections=new java.util.ArrayList<>();
    Audio.Pcm split=new Audio.Pcm(bytes->{sections.add(bytes.length);out.write(bytes);},16);
    split.add(java.nio.ByteBuffer.wrap(longNote),16000,1);
    split.flush();
    check(sections.size()==2&&sections.get(0)>32000*12&&sections.get(0)<32000*12+6400&&
      Arrays.equals(out.toByteArray(),longNote),"A quiet boundary without gaps, overlap or lost samples");
    for(int tone:new int[]{2000,12000}){
      out.reset();
      Audio.Pcm resampler=new Audio.Pcm(out::write,2);
      for(int i=0;i<48000;){
        int size=Math.min(113,48000-i);
        java.nio.ByteBuffer block=java.nio.ByteBuffer.allocate(2*size).order(java.nio.ByteOrder.LITTLE_ENDIAN);
        for(int k=0;k<size;k++,i++)block.putShort((short)(15000*Math.sin(i*2*Math.PI*tone/48000.0)));
        block.flip();
        resampler.add(block,48000,1);
      }
      resampler.flush();
      check(out.size()==32000,"Resampled duration");
      double energy=0;
      java.nio.ByteBuffer samples=java.nio.ByteBuffer.wrap(out.toByteArray()).order(java.nio.ByteOrder.LITTLE_ENDIAN);
      for(int i=100;i<15900;i++)energy+=Math.pow(samples.getShort(i*2),2);
      double rms=Math.sqrt(energy/15800);
      check(tone==2000?rms>10000:rms<30,"Speech passband and antialiasing");
    }
    for(File f:dir.listFiles())f.delete();
    dir.delete();
  }
  private void commands()throws Exception{
    String formatted="<think>hidden</think>**Resposta**\n*Demà* · 3 * 5 * 2\n- [font](https://mica.invalid)";
    check(Readable.plain(formatted).equals("Resposta\nDemà · 3 * 5 * 2\nfont"),"voice formatting");
    android.text.SpannableStringBuilder shown=Readable.display(formatted);
    check(shown.toString().endsWith("• font (https://mica.invalid)") &&
      shown.getSpans(0,shown.length(),android.text.style.StyleSpan.class).length==2&&
      shown.getSpans(0,shown.length(),android.text.style.ClickableSpan.class).length==0,"inert text");
    check(Readable.visible("Resposta<think>notes").equals("Resposta"),"unclosed reasoning");
    check(!Link.allowed("","")&&!Link.allowed("a","b")&&Link.allowed("a","a"),"per-watch sharing");
    JSONObject sample=new JSONObject("{\"time\":[1,3601,7201,10801],\"temperature_2m\":[-1.6,14.4,22,32],\"weather_code\":[0,1,3,95]}");
    check(Weather.encode(sample,332,200).equals("W332,1,-2,0,14,1,22,3,32,95"),"forecast");
    try{Weather.encode(sample,332,360000);throw new AssertionError("stale forecast");}
    catch(IOException expected){}
    try(BufferedReader in=new BufferedReader(new InputStreamReader(getContext().getAssets().open("drafts.tsv"),UTF_8))){
      java.time.ZoneId zone=java.time.ZoneId.of("Europe/Madrid");
      for(String row;(row=in.readLine())!=null;){
        if(row.isEmpty())continue;
        String[] parts=row.split("\t");
        java.time.ZonedDateTime ref=java.time.LocalDateTime.parse(parts[0]).atZone(zone);
        LocalAction raw=LocalAction.parse(parts[2]);
        check(raw!=null&&raw.kind.equals("E"),row);
        LocalAction event=raw.dated(parts[1],ref);
        check(event.value.getBytes(UTF_8).length<=78,row);
        if(parts[3].equals("-"))check(event==raw&&event.eventMs==0,row);
        else {
          check(event.value.equals(parts[3])&&event.eventTitle.equals(parts[3].substring(19)),row+" got "+event.value);
          long at=java.time.LocalDateTime.parse(parts[3].substring(0,16).replace(' ','T')).atZone(zone).toInstant().toEpochMilli();
          check(event.eventMs==at&&event.dated(parts[1],ref.plusDays(2))==event,row);
        }
      }
    }
    try(BufferedReader in=new BufferedReader(new InputStreamReader(getContext().getAssets().open("intents.tsv"),UTF_8))){
      for(String row;(row=in.readLine())!=null;){
        if(row.isEmpty())continue;
        String[] parts=row.split("\t");
        LocalAction a=LocalAction.parse(parts[0]);
        if(a==null){check(parts[1].equals("?"),row);continue;}
        check(a.kind.equals(parts[1])&&a.value.equals(parts.length>2?parts[2]:""),row);
        if(a.fact()){
          check(a.query().matches("K[0-9a-f]{8}[hdpcy]")&&!a.writes(),"watch query");
          check(("Bateria al 71 per cent.").equals(a.reading(a.nonce+"Bateria al 71 per cent.")),"reading");
          check(a.reading("00000000hello")==null&&a.reading(a.nonce+"")==null&&
            a.reading(a.nonce+"hola\nmón")==null&&a.reading(a.nonce+new String(new char[76]).replace('\0','à'))==null,"invalid reading");
        }else check(a.reading(a.nonce+"hello")==null,"unexpected reading");
        if(a.writes())check(a.wire().matches("J[0-9a-f]{8}[SMRDTEBAKC].+")&&a.wire().getBytes(UTF_8).length<=88 ,"invalid action "+row);
      }
    }
  }
  private void packets()throws Exception{
    StringBuilder partial=new StringBuilder();
    Spoken.Live live=new Spoken.Live(value->partial.append(value).append('|'));
    live.words("  Quin   temps",0);live.words("Quin temps fa",100);
    live.words("Quin temps fa",200);live.words("Quin temps fa",600);
    byte[] block=new byte[640];block[1]=7;
    for(int i=0;i<750;i++)live.frame(block);
    live.close();live.words("Tard",1000);live.frame(block);
    ByteArrayOutputStream sink=new ByteArrayOutputStream();
    live.write(sink);
    check(sink.size()==480000 && sink.toByteArray()[641]==7 && !live.unsupported, "live PCM");
    check(partial.toString().equals("Quin temps|Quin temps fa|"),"partial words");
    Spoken.Live bad=new Spoken.Live(partial::append);bad.frame(new byte[50]);
    check(bad.unsupported,"bad frame");bad.cancel();check(bad.result.isCancelled(),"late result");

    String body=String.join("",java.util.Collections.nCopies(100,"Àngela 🍊 ")).trim();
    java.util.List<String> fragments=Voice.answer(body);
    check(fragments.get(0).startsWith("Z+")&&fragments.get(fragments.size()-1).startsWith("Z."),"full reply");
    StringBuilder assembled=new StringBuilder();
    for(String fragment:fragments){
      check(fragment.getBytes(UTF_8).length<=158,"oversized reply");assembled.append(fragment.substring(2));
    }
    check(assembled.toString().equals(body),"reply reconstructed");
    check(Voice.answer("Hola.\nAdeu!").get(0).equals("Z=Hola. Adeu!"),"single");
    check(String.join("",Voice.answer(body+body)).endsWith("…"),"reply limit");
    String message="Avui tens reunió a les deu i després pots anar a recollir el llibre a la biblioteca.";
    java.util.ArrayDeque<Voice.Page> pages=Voice.pages(message,160000);
    check(pages.size()>1&&pages.peek().offset==0,"First caption");
    StringBuilder joined=new StringBuilder();
    for(Voice.Page p:pages){
      if(joined.length()>0)joined.append(' ');
      joined.append(p.text);check(p.text.getBytes(UTF_8).length<=144&&p.offset<160000,"Caption size");
    }
    check(joined.toString().equals(message),"Complete captions");
    Voice rx=new Voice(),tx=new Voice();
    try(DataInputStream data=new DataInputStream(getContext().getAssets().open("voice.sample"))){
      byte[] p=new byte[165];short[] audio=new short[320];
      for(int j=0;j<800;j++){
        data.readFully(p);check(p[0]=='V',"marker");
        ByteArrayOutputStream out=new ByteArrayOutputStream();
        check(rx.unpack(p,out)&&out.size()==640,"unpack "+j);
        p[0]='P';
        for(int i=0;i<320;i++)audio[i]=(short)((i*2027+j*199)%37000-18500);
        check(Arrays.equals(tx.pack(audio,0),p),"bit mismatch "+j);
      }
      check(data.read()==-1,"extra");
      p[1]=(byte)800;p[4]=89;
      check(!rx.unpack(p,new ByteArrayOutputStream()),"bad ADPCM index");
    }
  }
  private void opus()throws Exception{
    File file=new File(getTargetContext().getCacheDir(),"test.ogg");
    file.delete();
    try(InputStream in=getContext().getAssets().open("test.ogg")){
      Files.copy(in,file.toPath());
      ByteArrayOutputStream out=new ByteArrayOutputStream();
      Audio.decode(file,out::write,5);
      check(out.size()>=94000&&out.size()<=96000,"Opus duration "+out.size());
      file.delete();
    }
  }
  static class Fake extends HttpsURLConnection {
    ByteArrayOutputStream body=new ByteArrayOutputStream();
    Fake(URL url){super(url);}
    public void connect(){}
    public boolean usingProxy(){return false;}
    public String getCipherSuite(){return "test";}
    public Certificate[] getLocalCertificates(){return null;}
    public Certificate[] getServerCertificates(){return null;}
    public void disconnect(){}
    public int getResponseCode(){return 200;}
    public OutputStream getOutputStream(){return body;}
    @Override public InputStream getInputStream(){
      return new ByteArrayInputStream((url.getHost().equals("api.anthropic.com")?
          "{\"content\":[{\"type\":\"text\",\"text\":\"ok\"}]}":
          "{\"choices\":[{\"message\":{\"content\":\"ok\"}}]}").getBytes(UTF_8));
    }
  }
  private Fake last;
  private void relay()throws Exception{
    SharedPreferences prefs=getTargetContext().getSharedPreferences("isolated-relay",0);
    prefs.edit().clear().commit();
    try{
      Brain b=new Brain(prefs);
      PocketRelay wrong=PocketRelay.read(getContext().getAssets().open("wrong.json"));
      try{wrong.redeem(b);throw new AssertionError("Wrong trust anchor accepted");}catch(SSLException expected){}
      PocketRelay relay=PocketRelay.read(getContext().getAssets().open("invitation.json"));
      String key=relay.redeem(b);
      check(key.length()==43&&!key.equals(relay.invite),"Issued a distinct mobile key");
      try{relay.redeem(b);throw new AssertionError("Invitation reused");}catch(PocketRelay.Failure expected){}
      b.link(relay,key);
      check(!prefs.getAll().toString().contains(key)&&!prefs.getAll().toString().contains(relay.invite),"unencrypted relay key");
      check(!b.relaySpeech(),"no silent audio relay");
      byte[] samples;
      try(InputStream input=getContext().getAssets().open("spoken.pcm")){
        ByteArrayOutputStream data=new ByteArrayOutputStream();
        byte[] piece=new byte[4096];
        for(int n;(n=input.read(piece))!=-1;)data.write(piece,0,n);
        samples=data.toByteArray();
      }
      try{b.dictate(samples,"ca");throw new AssertionError("No audio consent");}catch(IOException expected){}
      prefs.edit().putBoolean("relaySpeech",true).apply();
      String transcript=b.dictate(samples,"ca");
      LocalAction action=LocalAction.parse(transcript);
      check(action!=null&&action.kind.equals("p"),"Local request from Whisper: "+transcript);
      JSONArray turns=new JSONArray().put(new JSONObject().put("role","user").put("content","Hola"))
          .put(new JSONObject().put("role","assistant").put("content","Bon dia."));
      String answer=b.ask("Quant fan dos més dos? Respon amb el nombre en català.","",turns,"ca",true);
      check(answer.toLowerCase(java.util.Locale.ROOT).matches("(?s).*\\b(4|quatre)\\b.*"),"Calculation: "+answer);
      b.save(0,"","","");
      check(!prefs.contains("key")&&!prefs.contains("relay")&&!b.relaySpeech(),"unlinked");
    }finally{prefs.edit().clear().commit();}
  }
  private void brain()throws Exception{
    URL.setURLStreamHandlerFactory(protocol->!"https".equals(protocol)?null:new URLStreamHandler(){
      protected URLConnection openConnection(URL u){return last=new Fake(u);}
    });
    SharedPreferences p=getTargetContext().getSharedPreferences("isolated-test",0);
    p.edit().clear().commit();
    Brain b=new Brain(p);
    for(String invalid:new String[]{"http://example.test/","https://user:password@example.test/api","https://example.test/api?token=abc"}){
      try{Brain.endpoint(1,invalid);throw new AssertionError("URL accepted");}catch(IllegalArgumentException ok){}
    }
    for(int id=1;id<=5;id++){
      b.save(id,"https://mica.test/v1/chat/completions","openclaw:main","fake-credential");
      check(!p.getAll().toString().contains("fake-credential"),"unencrypted key");
      check(b.ask("test","música",new JSONArray(),"Catalan").equals("ok"),"reply "+id);
      check(last!=null&&!last.getInstanceFollowRedirects(),"redirects");
      check((id==4?"fake-credential":"Bearer fake-credential").equals(last.getRequestProperty(id==4?"x-api-key":"Authorization")),"credential");
      check(new JSONObject(last.body.toString("UTF-8")).getString("model").equals("openclaw:main"),"model");
    }
    b.save(5,"https://other.test/api","managed","");
    check(!p.contains("key"),"key retained for a different URL");
    p.edit().clear().commit();
  }
}
