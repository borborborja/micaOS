package cat.micaos.pocket;

import android.util.Base64;
import org.json.JSONObject;
import java.net.URI;
import java.util.Locale;
import static java.nio.charset.StandardCharsets.UTF_8;

// Deliberately excludes gateway tokens/passwords, plaintext fallbacks,
// userinfo, non-canonical host names, redirects and unverified TLS pins.
final class SetupCode {
  final String url,code;
  final long until;
  private SetupCode(String url,String code,long until){this.url=url;this.code=code;this.until=until;}

  static String endpoint(String raw){
    try{
      URI uri=URI.create(raw);
      String host=uri.getHost(),path=uri.getRawPath();
      int port=uri.getPort();
      if(raw.length()>=162||!raw.startsWith("wss://")||host==null||host.length()>95||host.endsWith(".")||
         uri.getRawUserInfo()!=null||uri.getRawQuery()!=null||uri.getRawFragment()!=null||
         port==0||port>65535||!(host+(port==-1?"":":"+port)).equalsIgnoreCase(uri.getRawAuthority())||
         !path.matches("[A-Za-z0-9._/-]{0,63}")||path.contains("//")||path.contains(".."))throw new Exception();
      for(String label:host.split("\\.",-1))
        if(!label.matches("[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?"))throw new Exception();
      return "wss://"+host.toLowerCase(Locale.ROOT)+(port==-1||port==443?"":":"+port)+(path.isEmpty()?"/":path);
    }catch(Exception e){throw new IllegalArgumentException("Cal un servidor wss:// amb certificat de confiança i sense credencials a l’adreça.");}
  }

  static SetupCode parse(String text,long now){
    try{
      String raw=text.trim();
      if(raw.length()>8192)throw new Exception();
      if(raw.startsWith("{"))raw=new JSONObject(raw).getString("setupCode").trim();
      if(raw.startsWith("oc-pair://"))raw=raw.substring(10);
      if(!raw.matches("[A-Za-z0-9_-]{20,6000}"))throw new Exception();
      byte[] decoded;
      try{decoded=Base64.decode(raw,Base64.URL_SAFE|Base64.NO_WRAP|Base64.NO_PADDING);}
      catch(IllegalArgumentException ex){throw new Exception();}
      JSONObject item=new JSONObject(new String(decoded,UTF_8));
      if(item.has("token")||item.has("password")||item.has("auth")||item.has("gatewayToken")||
         !(item.opt("bootstrapToken") instanceof String)||!(item.opt("url") instanceof String))throw new Exception();
      if(!item.optString("tlsFingerprint","").isEmpty())
        throw new IllegalArgumentException("Aquest codi exigeix una petjada TLS. Crea’l amb l’adreça pública wss:// i un certificat de confiança.");
      String code=item.getString("bootstrapToken");
      if(!code.matches("[A-Za-z0-9_.-]{16,191}"))throw new Exception();
      long until=item.has("expiresAtMs")?item.getLong("expiresAtMs"):now+600000L;
      if(until<=now+5000)throw new IllegalArgumentException("El codi ha caducat. Genera’n un altre al VPS.");
      return new SetupCode(endpoint(item.getString("url")),code,Math.min(until,now+600000L));
    }catch(IllegalArgumentException e){throw e;}
     catch(Exception e){throw new IllegalArgumentException("Enganxa el codi temporal d’OpenClaw. No hi posis cap contrasenya ni clau d’administració.");}
  }

  static final class Fragments {
    private final byte[] data=new byte[2048];
    private int used,next;
    private long last;
    void reset(){java.util.Arrays.fill(data,(byte)0);used=next=0;}
    String receive(byte[] b,long now){
      if(b.length<3||b.length>172||b[0]!='#'){reset();return null;}
      int seq=b[1]&127;
      if(seq==0)reset();
      if(next!=seq||(seq!=0&&now-last>5000)||b.length-2+used>=data.length){reset();return null;}
      for(int i=2;i<b.length;i++)if(b[i]==0){reset();return null;}
      System.arraycopy(b,2,data,used,b.length-2);
      used+=b.length-2;next++;last=now;
      if((b[1]&128)==0)return null;
      String result=new String(data,0,used,UTF_8);
      reset();
      return result;
    }
  }
}
