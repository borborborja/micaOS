package cat.micaos.pocket;

import android.util.Base64;
import org.json.*;
import java.net.*;
import java.io.*;
import java.util.*;
import java.security.*;
import java.security.cert.CertificateFactory;
import java.security.cert.X509Certificate;
import javax.net.ssl.*;
import static java.nio.charset.StandardCharsets.UTF_8;

// One imported private CA for this connection only. The system HTTPS client
// still checks the certificate chain, dates and the IP in subjectAltName.
final class PocketRelay {
  static final int INDEX=6;
  final String engine,target,address,anchor,invite,identity,code;
  final int port;
  private final String host;
  private final X509Certificate root;

  static final class Failure extends IOException {
    Failure(String message){super(message);}
  }
  static PocketRelay read(InputStream stream)throws Exception{
    if(stream==null)throw new IOException();
    try(InputStream input=stream){
      ByteArrayOutputStream data=new ByteArrayOutputStream();
      byte[] bytes=new byte[2048];
      for(int n;(n=input.read(bytes))!=-1;){
        if(data.size()+n>4096)throw new IOException();
        data.write(bytes,0,n);
      }
      return new PocketRelay(data.toString("UTF-8"),true);
    }
  }
  PocketRelay(String data,boolean initial)throws Exception{
    JSONObject item=new JSONObject(data);
    host=item.getString("host");port=item.getInt("port");
    anchor=item.getString("anchor");target=item.getString("target");engine=item.getString("engine");
    if(!item.getString("format").equals("mica-pocket-v1")||!host.matches("[0-9]{1,3}(\\.[0-9]{1,3}){3}")||
       port<1024||port>65535||anchor.length()>1900||target.isEmpty()||target.getBytes(UTF_8).length>160||
       target.matches("(?s).*[\\p{Cntrl}\\p{Cf}].*")||!Arrays.asList("apple","agent","local","talk").contains(engine))throw new IOException();
    InetAddress remote=InetAddress.getByName(host);
    if(!(remote instanceof Inet4Address)||!host.equals(remote.getHostAddress())||
        !(remote.isSiteLocalAddress()||remote.isLoopbackAddress()||remote.isLinkLocalAddress()))throw new IOException();
    address="https://"+host+":"+port+"/pocket/v1/";
    invite=initial?item.getString("invite"):"";
    if(initial){
      if(!invite.matches("[0-9a-zA-Z_-]{43}"))throw new IOException();
      if(item.getLong("expires")<=System.currentTimeMillis()/1000)throw new Failure("La invitació ha caducat. Crea’n una altra al pont.");
    }
    byte[] der=Base64.decode(anchor,Base64.NO_WRAP);
    root=(X509Certificate)CertificateFactory.getInstance("X.509").generateCertificate(new ByteArrayInputStream(der));
    if(!Arrays.equals(root.getEncoded(),der)||root.getBasicConstraints()<0)throw new IOException();
    root.checkValidity();root.verify(root.getPublicKey());
    StringBuilder digest=new StringBuilder();
    for(byte b:MessageDigest.getInstance("SHA-256").digest(der))digest.append(String.format(Locale.ROOT,"%02X",b&255));
    code=digest.substring(0,4)+" "+digest.substring(4,8)+" "+digest.substring(8,12)+" "+digest.substring(12,16);
    identity=address+engine+"|"+target+"|"+digest;
  }
  String configuration()throws JSONException{
    return new JSONObject().put("format","mica-pocket-v1").put("host",host).put("port",port)
      .put("anchor",anchor).put("engine",engine).put("target",target).toString();
  }
  String label(){
    return (engine.equals("talk")?"OpenClaw Realtime":engine.equals("agent")?"OpenClaw":engine.equals("local")?"Ollama":"Apple")+" · "+target+"\n"+host+":"+port;
  }
  private SSLSocketFactory factory()throws Exception{
    KeyStore store=KeyStore.getInstance(KeyStore.getDefaultType());
    store.load(null,null);store.setCertificateEntry("mica",root);
    TrustManagerFactory manager=TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
    manager.init(store);
    SSLContext tls=SSLContext.getInstance("TLS");
    tls.init(null,manager.getTrustManagers(),null);
    return tls.getSocketFactory();
  }

  private JSONObject send(Brain owner,String route,String secret,byte[] content,String voice)throws Exception{
    return send(owner,route,secret,content,voice,null);
  }
  private JSONObject send(Brain owner,String route,String secret,byte[] content,String voice,String turn)throws Exception{
    if(!secret.matches("[0-9a-zA-Z_-]{43}"))throw new Failure("Vincula el pont als ajustos.");
    if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
    HttpsURLConnection conn=(HttpsURLConnection)new URL(address+route).openConnection(Proxy.NO_PROXY);
    owner.active=conn;
    try{
      conn.setSSLSocketFactory(factory());
      conn.setInstanceFollowRedirects(false);conn.setUseCaches(false);
      conn.setRequestMethod("POST");conn.setConnectTimeout(9000);conn.setReadTimeout(route.equals("activate")?10000:99000);
      conn.setRequestProperty("Content-Type",voice==null?"application/json":"application/octet-stream");
      conn.setRequestProperty("Authorization","Bearer "+secret);
      conn.setRequestProperty("Accept","application/json");
      if(voice!=null)conn.setRequestProperty("X-Mica-Language",voice);
      if(turn!=null)conn.setRequestProperty("X-Mica-Turn",turn);
      conn.setDoOutput(true);conn.setFixedLengthStreamingMode(content.length);
      if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
      try(OutputStream out=conn.getOutputStream()){out.write(content);}
      int status=conn.getResponseCode();
      if(status==401)throw new Failure("Accés revocat o invitació caducada. Torna a vincular el pont.");
      if(status==409)throw new Failure("El pont està ocupat o la consulta ja s’ha enviat.");
      if(status==403)throw new Failure("Revisa els permisos de Mica Pont a OpenClaw.");
      if(status==422)throw new Failure("Sense transcripció. Tria Veu o revisa OpenClaw.");
      if(status==429)throw new Failure("Massa consultes. Espera abans de tornar-hi.");
      if(status==503)throw new Failure("Realtime no disponible. Revisa el proveïdor i el model.");
      if(status==504)throw new Failure("Temps esgotat. Comprova l’acció abans de repetir.");
      if(status!=200)throw new Failure("El pont no ha pogut completar la consulta.");
      ByteArrayOutputStream data=new ByteArrayOutputStream();
      try(InputStream in=conn.getInputStream()){
        byte[] chunk=new byte[4096];
        for(int n;(n=in.read(chunk))!=-1;){
          if(data.size()+n>(turn==null?120000:1520000))throw new IOException();
          data.write(chunk,0,n);
        }
      }
      return new JSONObject(data.toString("UTF-8"));
    }finally{conn.disconnect();if(owner.active==conn)owner.active=null;}
  }
  String redeem(Brain owner)throws Exception{
    JSONObject response=send(owner,"activate",invite,"{}".getBytes(UTF_8),null);
    String secret=response.getString("token");
    if(!secret.matches("[0-9a-zA-Z_-]{43}")||secret.equals(invite)||
       !engine.equals(response.getString("engine"))||!target.equals(response.getString("target")))throw new IOException();
    return secret;
  }
  String dictate(Brain owner,String secret,byte[] samples,String lang)throws Exception{
    if(samples.length<3200||samples.length>800000||samples.length%2!=0||!Arrays.asList("ca","es","en","it").contains(lang))
      throw new Failure("Revisa la durada i l’idioma de la pregunta.");
    String result=send(owner,"dictate",secret,samples,lang).getString("text").trim();
    if(result.isEmpty()||result.length()>6000)throw new Failure("No he sentit la pregunta. Torna-hi.");
    return result;
  }
  static final class Reply{
    final String question,answer;
    final short[] sound;
    final boolean clipped;
    Reply(String question,String answer,short[] sound,boolean clipped){
      this.question=question;this.answer=answer;this.sound=sound;this.clipped=clipped;
    }
    Reply(JSONObject reply,boolean spoken)throws Exception{
      question=reply.getString("question").trim();
      answer=Readable.visible(reply.getString("answer")).trim();
      clipped=reply.getBoolean("clipped");
      byte[] raw=Base64.decode(reply.getString("audio"),Base64.NO_WRAP);
      if((!spoken&&raw.length>0)||raw.length%2!=0||raw.length>1024000||
         (answer.isEmpty()&&raw.length==0)||answer.length()>32000||question.length()>6000)throw new IOException();
      sound=new short[raw.length/2];
      java.nio.ByteBuffer.wrap(raw).order(java.nio.ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(sound);
      Arrays.fill(raw,(byte)0);
    }
  }
  Reply talk(Brain owner,String secret,byte[] pcm,String lang,boolean spoken)throws Exception{
    if(!engine.equals("talk")||pcm.length<3200||pcm.length>800000||pcm.length%2!=0||
        !Arrays.asList("ca","es","en","it").contains(lang))throw new Failure("Revisa la durada i l’idioma de la pregunta.");
    String turn=UUID.randomUUID().toString().replace("-","")+(spoken?":voice":":text");
    return new Reply(send(owner,"realtime",secret,pcm,lang,turn),spoken);
  }
  private static String clip(String value){
    return value.substring(0,value.offsetByCodePoints(0,Math.min(1900,value.codePointCount(0,value.length()))));
  }
  String ask(Brain owner,String secret,String text,String lang,JSONArray history,boolean voice)throws Exception{
    if(engine.equals("talk"))throw new Failure("Aquest perfil Realtime admet preguntes de veu. Prem Parla a Xat.");
    JSONArray turns=new JSONArray();
    // Agent mode already has the Gateway's own private session history.
    if(!engine.equals("agent")){
      for(int i=Math.max(0,history.length()-8);i+1<history.length();i+=2){
        JSONObject a=history.getJSONObject(i),b=history.getJSONObject(i+1);
        if("user".equals(a.optString("role"))&&"assistant".equals(b.optString("role")))
          turns.put(new JSONArray().put(clip(a.getString("content"))).put(clip(b.getString("content"))));
      }
    }
    JSONObject payload=new JSONObject().put("id",UUID.randomUUID().toString().replace("-","")).put("history",turns)
      .put("voice",voice).put("text",text).put("lang",lang);
    byte[] body=payload.toString().getBytes(UTF_8);
    if(body.length>155648||text.getBytes(UTF_8).length>68000)throw new Failure("Redueix la pregunta o la memòria.");
    String answer=Readable.visible(send(owner,"ask",secret,body,null).getString("answer"));
    if(answer.isEmpty()||answer.length()>32000)throw new IOException();
    return answer;
  }
}
