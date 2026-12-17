package cat.micaos.pocket;

import android.content.ContentResolver;
import android.content.ContentUris;
import android.database.Cursor;
import android.net.Uri;
import android.provider.CalendarContract.*;
import java.io.IOException;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.text.Normalizer;
import java.time.*;
import java.time.format.DateTimeFormatter;
import java.util.*;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Projection for the watch. No phone calendar, event identifiers, attendees,
 * notes or account details are part of the BLE protocol. */
final class Agenda {
  static final long LOWER=1704067200L,UPPER=4102444800L;
  static final class Source {
    final long id;
    final String key,label,name;
    Source(long id,String title,String account,String type,String owner){
      this.id=id;
      name=clip(title,68);
      label=name+(account==null?"":"\n"+Alerts.clean(account,74));
      try {
        byte[] digest=MessageDigest.getInstance("SHA-256").digest(
          (id+"\n"+type+"\n"+account+"\n"+owner).getBytes(UTF_8));
        key=Base64.getEncoder().encodeToString(digest);
      }catch(NoSuchAlgorithmException impossible){throw new AssertionError(impossible);}
    }
  }
  static ArrayList<Source> calendars(ContentResolver resolver)throws IOException{
    ArrayList<Source> found=new ArrayList<>();
    String[] cols={Calendars._ID,Calendars.CALENDAR_DISPLAY_NAME,Calendars.ACCOUNT_NAME,
                   Calendars.ACCOUNT_TYPE,Calendars.OWNER_ACCOUNT};
    try(Cursor c=resolver.query(Calendars.CONTENT_URI,cols,Calendars.VISIBLE+"=1",null,Calendars.CALENDAR_DISPLAY_NAME+" ASC")){
      if(c==null)throw new IOException();
      while(c.moveToNext())found.add(new Source(c.getLong(0),c.getString(1),c.getString(2),c.getString(3),c.getString(4)));
    }
    return found;
  }
  static String clip(CharSequence label,int maxBytes){
    String value=Normalizer.normalize(Alerts.clean(label,maxBytes),Normalizer.Form.NFC);
    byte[] data=value.getBytes(UTF_8);
    if(data.length<=maxBytes)return value;
    while(maxBytes>0&&(data[maxBytes]&192)==128)maxBytes--;
    return new String(data,0,maxBytes,UTF_8);
  }
  static final class Item {
    final long begin,end;
    final boolean whole;
    final int color;
    final String name,place,source;
    Item(long start,long until,boolean whole,String what,String where){
      this(start,until,whole,what,where,0,"");
    }
    Item(long start,long until,boolean whole,String what,String where,int tint,String source){
      this.source=source;
      this.begin=start;end=until;this.whole=whole;color=tint&7;
      String title=clip(what,58);
      name=title.isEmpty()?"Acte":title;
      place=clip(where,118);
    }
    String packet(int token,int index){return packet(token,index,false);}
    String packet(int token,int index,boolean full){
      int flags=(whole?1:0)+(full?2*color:0);
      String prefix="E+"+token+","+index+","+begin+","+end+","+flags+"\t"+name+"\t";
      return prefix+clip(place,Math.min(full?71:118,172-prefix.getBytes(UTF_8).length));
    }
    @Override public boolean equals(Object obj){
      if(!(obj instanceof Item))return false;
      Item o=(Item)obj;
      return begin==o.begin&&end==o.end&&whole==o.whole&&color==o.color&&name.equals(o.name)&&place.equals(o.place);
    }
    @Override public int hashCode(){return Objects.hash(begin,end,whole,color,name,place);}
  }
  final ArrayList<Item> items=new ArrayList<>();
  final ArrayList<Item> days=new ArrayList<>();
  private final Set<String> seen=new HashSet<>();
  final long at,from,to;
  boolean partial,stale;
  final ZoneId zone;
  Agenda(long epoch,ZoneId zone){
    at=epoch;this.zone=zone;
    LocalDate today=Instant.ofEpochSecond(epoch).atZone(zone).toLocalDate();
    from=Math.max(LOWER,today.minusDays(14).atStartOfDay(zone).toEpochSecond());
    to=Math.min(UPPER-1,today.plusDays(76).atStartOfDay(zone).toEpochSecond());
  }

  private long allDay(long epoch){
    return Instant.ofEpochSecond(epoch).atZone(ZoneOffset.UTC).toLocalDate().atStartOfDay(zone).toEpochSecond();
  }
  boolean include(long start,long end,boolean whole,boolean cancelled,String what,String where){
    if(cancelled || start<LOWER || end>=UPPER || end<start)return false;
    if(whole){start=allDay(start);end=allDay(end);}
    if(end==start)end+=60;
    return add(start,end,whole,what,where,0)&&end>at&&start<at+86400;
  }
  boolean add(long start,long end,boolean whole,String what,String where,int color){
    return add(start,end,whole,what,where,color,"");
  }
  private boolean add(long start,long end,boolean whole,String what,String where,int color,String source){
    if(end<=start || end<=from || start>=to || start<LOWER || end>=UPPER)return false;
    Item entry=new Item(start,end,whole,what,where,color,source);
    if(!seen.add(start+"/"+end+"/"+whole+"/"+entry.name.toLowerCase(Locale.ROOT)))return false;
    if(end>at && start<at+86400)items.add(entry);
    days.add(entry);
    return true;
  }
  void finish(){finish(96);}
  private void finish(int limit){
    items.sort(Comparator.comparing((Item item)->item.whole).thenComparingLong(item->item.begin)
             .thenComparing(item->item.name).thenComparingLong(item->item.end).thenComparing(item->item.place));
    if(items.size()>10)items.subList(10,items.size()).clear();
    Comparator<Item> byTime=Comparator.comparingLong((Item i)->i.begin).thenComparingLong(i->i.end).thenComparing(i->i.name);
    if(days.size()>limit){
      days.sort((a,b)->{
        boolean old=a.end<=at;
        if(old!=(b.end<=at))return old?1:-1;
        return old?byTime.compare(b,a):byTime.compare(a,b);
      });
      partial=true;
      days.subList(limit,days.size()).clear();
    }
    days.sort(byTime);
  }
  static final List<Integer> LEADS=Arrays.asList(0,5,10,15,30);
  List<String> commands(int token){return commands(token,0);}
  List<String> commands(int token,int lead,boolean full){
    if(!full)return commands(token,lead);
    if(token<=0||days.size()>96||!LEADS.contains(lead)||from>=to)throw new IllegalArgumentException();
    ArrayList<String> out=new ArrayList<>();
    out.add("C*"+token+","+days.size()+","+lead+","+from+","+to+","+(partial?1:0));
    for(int i=0;i<days.size();i++)out.add(days.get(i).packet(token,i,true));
    out.add("C="+token);
    return out;
  }
  List<String> commands(int token,int lead){
    if(token<=0||items.size()>10)throw new IllegalArgumentException();
    ArrayList<String> out=new ArrayList<>();
    if(!LEADS.contains(lead))throw new IllegalArgumentException();
    out.add("C+"+token+","+items.size()+(lead!=0&&!items.isEmpty()?","+lead:""));
    for(int i=0;i<items.size();i++)out.add(items.get(i).packet(token,i));
    out.add("C="+token);
    return out;
  }
  String voice(long now,String language){return voice(now,language,"a");}
  String voice(long now,String language,String kind){
    LocalDate day=Instant.ofEpochSecond(now).atZone(zone).toLocalDate();
    String all="ca".equals(language)?"Tot el dia":"es".equals(language)?"Todo el día":"it".equals(language)?"Tutto il giorno":"All day";
    DateTimeFormatter time=DateTimeFormatter.ofPattern("HH:mm",Locale.ROOT).withZone(zone);
    long cutoff=day.plusDays(1).atStartOfDay(zone).toEpochSecond();
    ArrayList<String> active=new ArrayList<>();
    if(kind.equals("j")||kind.equals("o")){
      for(Item item:items){
        if(item.whole||item.end<=now)continue;
        String subject=item.name+(item.place.isEmpty()?"":", "+item.place);
        if(kind.equals("j")&&item.begin>now){
          long minutes=(item.begin-now+59)/60;
          String ahead=minutes>60?"":", "+LocalAction.say("nextSoon",language)+" "+minutes+" "+
            LocalAction.say(minutes==1?"nextMinute":"nextMinutes",language);
          return LocalAction.say(item.begin<cutoff?"nextToday":"nextTomorrow",language)+" "+
            time.format(Instant.ofEpochSecond(item.begin))+ahead+". "+subject+".";
        }
        if(kind.equals("o")&&item.begin<=now)
          active.add(subject+", "+LocalAction.say("until",language)+" "+time.format(Instant.ofEpochSecond(item.end)));
      }
      return active.isEmpty()?LocalAction.say(kind,language):String.join(". ",active);
    }
    for(Item item:items)if(item.begin<cutoff && item.end>now)
      active.add((item.whole?all:time.format(Instant.ofEpochSecond(item.begin)))+" "+item.name);
    return String.join(", ",active);
  }
  static Agenda query(ContentResolver resolver,Set<String> chosen,boolean locations)throws IOException{
    return query(resolver,chosen,locations,false);
  }
  static Agenda query(ContentResolver resolver,Set<String> chosen,boolean locations,boolean preview)throws IOException{
    Agenda day=new Agenda(System.currentTimeMillis()/1000,ZoneId.systemDefault());
    if(chosen.isEmpty())return day;
    ArrayList<String> ids=new ArrayList<>(),names=new ArrayList<>();
    for(Source s:calendars(resolver))if(chosen.contains(s.key)){ids.add(Long.toString(s.id));names.add(s.name);}
    if(ids.isEmpty())return day; // Never interpret an empty selection as "all".
    Uri.Builder range=Instances.CONTENT_URI.buildUpon();
    ContentUris.appendId(range,(day.from-86400)*1000);
    ContentUris.appendId(range,(day.to+86400)*1000);
    String[] cols={Instances.BEGIN,Instances.END,Instances.ALL_DAY,Instances.STATUS,Instances.SELF_ATTENDEE_STATUS,
                   Instances.TITLE,Instances.CALENDAR_ID,Instances.EVENT_LOCATION};
    if(!locations)cols=Arrays.copyOf(cols,7);
    String selected=Instances.VISIBLE+"=1 AND "+Instances.CALENDAR_ID+" IN ("+
       String.join(",",Collections.nCopies(ids.size(),"?"))+")";
    try(Cursor c=resolver.query(range.build(),cols,selected,ids.toArray(new String[0]),Instances.BEGIN+" ASC")){
      if(c==null)throw new IOException();
      while(c.moveToNext()){
        boolean skip=c.getInt(3)==Events.STATUS_CANCELED || c.getInt(4)==Attendees.ATTENDEE_STATUS_DECLINED;
        if(skip)continue;
        long start=c.getLong(0)/1000,end=c.getLong(1)/1000;
        boolean whole=c.getInt(2)==1;
        if(whole){start=day.allDay(start);end=day.allDay(end);}
        if(start==end)end+=60;
        int color=ids.indexOf(c.getString(6));
        if(color>=0)day.add(start,end,whole,c.getString(5),locations?c.getString(7):"",color,preview?names.get(color):"");
        if(day.days.size()>4000){day.partial=true;break;}
      }
    }
    day.finish(preview?512:96);return day;
  }
}
