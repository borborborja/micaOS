package cat.micaos.pocket;

import android.content.SharedPreferences;
import org.json.*;
import java.util.ArrayList;
import java.util.Locale;

/** Immutable snapshot from the current authenticated watch. No credentials. */
final class AgentProfiles {
  static final String OTHER_ID="pocketDestination";
  static final AgentProfiles SINGLE=new AgentProfiles("main","",0,0,0,0);
  final String first,second;
  final int provider,current;
  final long alternate,revision;
  AgentProfiles(String first,String second,int provider,long alternate,int current,long revision){
    this.first=first;this.second=second;this.provider=provider;this.alternate=alternate;
    this.current=current;this.revision=revision;
  }
  static boolean validId(String id){return id!=null&&id.matches("[a-z0-9][a-z0-9_-]{0,47}");}
  static AgentProfiles read(JSONObject data)throws JSONException{
    if(data==null)return SINGLE;
    if(!(data.get("a") instanceof String)||!(data.get("b") instanceof String))throw new JSONException("Invalid agent ID");
    String a=data.getString("a"),b=data.getString("b");
    long provider=number(data,"provider"),slot=number(data,"current");
    long rev=number(data,"revision"),other=number(data,"alternate");
    if(!validId(a)||!b.isEmpty()&&!validId(b)||a.equals(b)||rev==0||provider>PocketRelay.INDEX||
       (provider==0)!=(other==0)||slot>2||slot==1&&b.isEmpty()||slot==2&&provider==0)
      throw new JSONException("Invalid profiles");
    return new AgentProfiles(a,b,(int)provider,other,(int)slot,rev);
  }
  private static long number(JSONObject data,String key)throws JSONException{
    Object value=data.get(key);
    long n=data.getLong(key);
    if(!(value instanceof Number)||((Number)value).doubleValue()!=n||n<0||n>0xffffffffL)
      throw new JSONException("Invalid profile index");
    return n;
  }
  boolean external(){return current==2;}
  boolean multiple(){return !second.isEmpty()||provider!=0;}
  boolean matches(SharedPreferences prefs){
    return provider>0&&provider==prefs.getInt("otherProvider",0)&&alternate==prefs.getLong(OTHER_ID,0);
  }
  boolean enabled(int i){return i==0||i==1&&!second.isEmpty()||i==2&&provider>0;}
  String label(int i){return i==0?first:i==1?second:Brain.providers[provider];}
  String name(){return label(current);}
  String session(){
    if(external())throw new IllegalStateException("Profile needs Pocket");
    return "agent:"+name()+":mica";
  }
  String voiceTag(){
    return !multiple()&&"main".equals(first)?"":"/"+current+"/"+revision;
  }
  boolean same(AgentProfiles p){
    return first.equals(p.first)&&second.equals(p.second)&&provider==p.provider&&alternate==p.alternate&&current==p.current;
  }
  // The gateway's result can contain server paths and other details. Keep
  // only selectable IDs, in memory, for the current dialog.
  static ArrayList<String> ids(JSONObject payload){
    ArrayList<String> result=new ArrayList<>();
    JSONArray list=payload==null?null:payload.optJSONArray("agents");
    if(list!=null)for(int i=0;i<list.length()&&result.size()<100;i++){
      JSONObject row=list.optJSONObject(i);
      if(row==null||!(row.opt("id") instanceof String))continue;
      String id=row.optString("id","").toLowerCase(Locale.ROOT);
      if(validId(id)&&!result.contains(id))result.add(id);
    }
    return result;
  }
}
