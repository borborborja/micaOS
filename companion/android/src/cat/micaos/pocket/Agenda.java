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
    final String key,label;
    Source(long id,String title,String account,String type,String owner){
      this.id=id;
      label=Alerts.clean(title,68)+(account==null?"":"\n"+Alerts.clean(account,74));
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
    final String name,place;
    Item(long start,long until,boolean whole,String what,String where){
      this.begin=start;end=until;this.whole=whole;
      String title=clip(what,58);
      name=title.isEmpty()?"Acte":title;
      place=clip(where,118);
    }
    String packet(int token,int index){
      String prefix="E+"+token+","+index+","+begin+","+end+","+(whole?1:0)+"\t"+name+"\t";
      return prefix+clip(place,172-prefix.getBytes(UTF_8).length);
    }
    @Override public boolean equals(Object obj){
      if(!(obj instanceof Item))return false;
      Item o=(Item)obj;
      return begin==o.begin&&end==o.end&&whole==o.whole&&name.equals(o.name)&&place.equals(o.place);
    }
    @Override public int hashCode(){return Objects.hash(begin,end,whole,name,place);}
  }
  final ArrayList<Item> items=new ArrayList<>();
  final long at;
  final ZoneId zone;
  Agenda(long epoch,ZoneId zone){at=epoch;this.zone=zone;}

  private long allDay(long epoch){
    return Instant.ofEpochSecond(epoch).atZone(ZoneOffset.UTC).toLocalDate().atStartOfDay(zone).toEpochSecond();
  }
  boolean include(long start,long end,boolean whole,boolean cancelled,String what,String where){
    if(cancelled || start<LOWER || end>=UPPER || end<start)return false;
    if(whole){start=allDay(start);end=allDay(end);}
    if(end==start)end+=60;
    if(end<=at||start>=at+86400||start<LOWER||end>=UPPER)return false;
    items.add(new Item(start,end,whole,what,where));
    return true;
  }
  void finish(){
    items.sort(Comparator.comparing((Item item)->item.whole).thenComparingLong(item->item.begin)
             .thenComparing(item->item.name).thenComparingLong(item->item.end).thenComparing(item->item.place));
    if(items.size()>10)items.subList(10,items.size()).clear();
  }
  static final List<Integer> LEADS=Arrays.asList(0,5,10,15,30);
  List<String> commands(int token){return commands(token,0);}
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
    Agenda day=new Agenda(System.currentTimeMillis()/1000,ZoneId.systemDefault());
    ArrayList<String> ids=new ArrayList<>();
    for(Source s:calendars(resolver))if(chosen.contains(s.key))ids.add(Long.toString(s.id));
    if(ids.isEmpty())return day; // Never interpret an empty selection as "all".
    Uri.Builder range=Instances.CONTENT_URI.buildUpon();
    ContentUris.appendId(range,(day.at-86400)*1000);
    ContentUris.appendId(range,(day.at+172800)*1000);
    String[] cols={Instances.BEGIN,Instances.END,Instances.ALL_DAY,Instances.STATUS,Instances.SELF_ATTENDEE_STATUS,
                   Instances.TITLE,Instances.EVENT_LOCATION};
    if(!locations)cols=Arrays.copyOf(cols,6);
    String selected=Instances.VISIBLE+"=1 AND "+Instances.CALENDAR_ID+" IN ("+
       String.join(",",Collections.nCopies(ids.size(),"?"))+")";
    try(Cursor c=resolver.query(range.build(),cols,selected,ids.toArray(new String[0]),Instances.BEGIN+" ASC")){
      if(c==null)throw new IOException();
      while(c.moveToNext()){
        boolean skip=c.getInt(3)==Events.STATUS_CANCELED || c.getInt(4)==Attendees.ATTENDEE_STATUS_DECLINED;
        day.include(c.getLong(0)/1000,c.getLong(1)/1000,c.getInt(2)==1,skip,c.getString(5),locations?c.getString(6):"");
      }
    }
    day.finish();return day;
  }
}
