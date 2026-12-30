package cat.micaos.pocket;

import android.content.SharedPreferences;
import org.json.*;
import java.util.Locale;

/** Immutable snapshot from the current authenticated watch. No credentials. */
final class AgentProfiles {
  static final String OTHER_ID="pocketDestination";
  static final AgentProfiles SINGLE=new AgentProfiles("main","",0,0,0,0);
  final String first,second,third;
  final boolean supportsThird;
  final int provider,current;
  final long alternate,revision;
  AgentProfiles(String first,String second,int provider,long alternate,int current,long revision){
    this(first,second,null,provider,alternate,current,revision);
  }
  AgentProfiles(String first,String second,String third,int provider,long alternate,int current,long revision){
    supportsThird=third!=null;
    this.first=first;this.second=second;this.third=supportsThird?third:"";
    this.provider=provider;this.alternate=alternate;
    this.current=current;this.revision=revision;
  }
  static boolean validId(String id){return id!=null&&id.matches("[a-z0-9][a-z0-9_-]{0,47}");}
  static AgentProfiles read(JSONObject data)throws JSONException{
    if(data==null)return SINGLE;
    if(!(data.get("a") instanceof String)||!(data.get("b") instanceof String))throw new JSONException("Invalid agent ID");
    if(data.has("c")&&!(data.get("c") instanceof String))throw new JSONException("Invalid third ID");
    String a=data.getString("a"),b=data.getString("b"),c=data.has("c")?data.getString("c"):null;
    long provider=number(data,"provider"),slot=number(data,"current");
    long rev=number(data,"revision"),other=number(data,"alternate");
    AgentProfiles p=new AgentProfiles(a,b,c,(int)provider,other,(int)slot,rev);
    if(!p.valid())throw new JSONException("Invalid profiles");
    return p;
  }
  boolean valid(){
    return validId(first)&&(second.isEmpty()||validId(second)&&!first.equals(second))&&
      (third.isEmpty()||validId(third)&&!first.equals(third)&&!second.equals(third)&&provider==0)&&
      provider>=0&&provider<=PocketRelay.INDEX&&alternate>=0&&alternate<=0xffffffffL&&
      (provider==0)==(alternate==0)&&enabled(current)&&revision>0;
  }
  AgentProfiles select(int slot){
    return new AgentProfiles(first,second,supportsThird?third:null,provider,alternate,slot,revision);
  }
  private static long number(JSONObject data,String key)throws JSONException{
    Object value=data.get(key);
    long n=data.getLong(key);
    if(!(value instanceof Number)||((Number)value).doubleValue()!=n||n<0||n>0xffffffffL)
      throw new JSONException("Invalid profile index");
    return n;
  }
  boolean external(){return current==2&&provider!=0;}
  boolean multiple(){return enabled(1)||enabled(2);}
  boolean matches(SharedPreferences prefs){
    return provider>0&&provider==prefs.getInt("otherProvider",0)&&alternate==prefs.getLong(OTHER_ID,0);
  }
  boolean enabled(int i){return i==0||i==1&&!second.isEmpty()||i==2&&(!third.isEmpty()||provider>0);}
  String label(int i){return i==0?first:i==1?second:provider>0?Brain.providers[provider]:third;}
  String name(){return label(current);}
  String session(){
    if(external())throw new IllegalStateException("Profile needs Pocket");
    return "agent:"+name()+":mica";
  }
  String voiceTag(){
    return !multiple()&&"main".equals(first)?"":"/"+current+"/"+revision;
  }
  boolean same(AgentProfiles p){
    return first.equals(p.first)&&second.equals(p.second)&&third.equals(p.third)&&provider==p.provider&&alternate==p.alternate&&current==p.current;
  }
  /** Minimal directory held only while the profile dialog is open. */
  static final class Directory {
    final java.util.LinkedHashMap<String,String> names=new java.util.LinkedHashMap<>();
    final String problem;
    String primary="";
    Directory(String error){problem=error;}
    static Directory offline(){return new Directory("El xat d’OpenClaw s’ha desconnectat.");}
    static Directory read(JSONObject payload){
      JSONArray list=payload==null?null:payload.optJSONArray("agents");
      if(list==null)return new Directory("El servidor no ha enviat la llista d’agents.");
      Directory result=new Directory("");
      for(int i=0;i<list.length()&&result.names.size()<100;i++){
        JSONObject row=list.optJSONObject(i);
        if(row==null||!(row.opt("id") instanceof String)||"system".equals(row.opt("kind")))continue;
        String id=row.optString("id").toLowerCase(Locale.ROOT);
        if(!validId(id)||result.names.containsKey(id))continue;
        String name=title(row);
        if(name.isEmpty())name=title(row.optJSONObject("identity"));
        result.names.put(id,name.isEmpty()?id:name);
      }
      String first=payload.optString("defaultId","").toLowerCase(Locale.ROOT);
      if(result.names.containsKey(first))result.primary=first;
      return result;
    }
    private static String title(JSONObject row){
      if(row==null||!(row.opt("name") instanceof String))return "";
      String raw=row.optString("name");
      if(raw.length()>128)return "";
      String text=raw.replaceAll("[\\p{Cc}\\p{Cf}]"," ").trim().replaceAll(" +"," ");
      return text.codePointCount(0,text.length())>48?text.substring(0,text.offsetByCodePoints(0,47))+"…":text;
    }
  }
}
