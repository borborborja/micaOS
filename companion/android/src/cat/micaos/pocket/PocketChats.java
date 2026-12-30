package cat.micaos.pocket;

import android.content.SharedPreferences;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import org.json.*;

/** Main-thread reading copies only. Never put messages or drafts in an
 * activity Bundle, preferences or logs. The bound is three node profiles
 * and the independent assistant selected while OpenClaw is paused. */
final class PocketChats {
  static final class Page {
    final ArrayList<String[]> turns=new ArrayList<>();
    private final java.util.IdentityHashMap<String[],String> activity=new java.util.IdentityHashMap<>();
    String draft="";
    void clear(){turns.clear();activity.clear();}
    String summary(String[] pair){return activity.get(pair);}
    void append(String[] pair){
      append(pair,"");
    }
    void append(String[] pair,String summary){
      turns.add(pair);
      if(!summary.isEmpty())activity.put(pair,summary);
      if(turns.size()>24)activity.remove(turns.remove(0));
    }
    JSONArray history(){
      JSONArray history=new JSONArray();
      for(int i=Math.max(0,turns.size()-4);i<turns.size();i++){
        String[] pair=turns.get(i);
        if(pair.length!=2)continue;
        try{
          history.put(new JSONObject().put("role","user").put("content",pair[0]));
          history.put(new JSONObject().put("role","assistant").put("content",pair[1]));
        }catch(JSONException ignored){}
      }
      return history;
    }
  }
  private final LinkedHashMap<String,Page> pages=new LinkedHashMap<>(4,.75f,true);
  static String key(SharedPreferences prefs,ClawNode node){
    if(!node.active())return "local/"+prefs.getInt("provider",0)+"/"+prefs.getLong(AgentProfiles.OTHER_ID,0);
    AgentProfiles selected=node.profiles;
    return prefs.getString(ClawNode.ID,"")+"/"+prefs.getString(ClawNode.URL,"")+"/"+
      (selected.external()?"#"+selected.alternate:selected.name());
  }
  Page page(String key){
    Page page=pages.get(key);
    if(page==null){
      page=new Page();
      pages.put(key,page);
      if(pages.size()>4)pages.remove(pages.keySet().iterator().next());
    }
    return page;
  }
  void forgetLookup(String file){
    for(Page page:pages.values())
      page.turns.removeIf(pair->pair.length==4&&"lookup".equals(pair[2])&&file.equals(pair[3]));
  }
  void clear(){pages.clear();}
}
