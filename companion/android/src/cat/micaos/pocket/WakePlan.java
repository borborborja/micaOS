package cat.micaos.pocket;

import java.time.*;
import java.util.Locale;

/** US and UZ are tied to both a slot and an absolute UTC occurrence. Only
 * the daily slot recurs. Calendar rules belong to the watch's selected zone. */
final class WakePlan {
  static final String[] zones={"Europe/Madrid","UTC","Europe/London","America/New_York",
    "America/Los_Angeles","Asia/Tokyo","Australia/Sydney","America/Chicago"};
  static final int COUNT=8;
  final long[] at=new long[COUNT];
  final String revision,source;
  final int minute,sound;
  final boolean enabled;
  final ZoneId zone;
  private static long number(String s,long limit){
    if(s.isEmpty()||s.length()>10)throw new IllegalArgumentException();
    long x=0;
    for(int i=0;i<s.length();i++){
      int digit=s.charAt(i)-'0';
      if(digit<0||digit>9)throw new IllegalArgumentException();
      x=x*10+digit;
    }
    if(x>limit)throw new IllegalArgumentException();
    return x;
  }
  static boolean valid(long t){return t>=1704067200L&&t<4102444800L;}
  private WakePlan(String text){
    if(text.length()>144||!text.startsWith("="))throw new IllegalArgumentException();
    String[] parts=text.substring(1).split(",",-1);
    if(parts.length!=5+COUNT)throw new IllegalArgumentException();
    source=text;
    int z=(int)number(parts[1],7);
    zone=ZoneId.of(zones[z]);
    minute=(int)number(parts[2],1439);
    enabled=number(parts[3],1)==1;
    sound=(int)number(parts[4],3);
    int h=0x811c9dc5;
    for(int i=0;i<COUNT;i++){
      long stamp=at[i]=number(parts[i+5],4102444799L);
      if(stamp!=0&&!valid(stamp))throw new IllegalArgumentException();
      h=(h^(int)stamp)*16777619;
    }
    h=((h^minute)*16777619)^(z<<4)^(sound<<1)^(enabled?1:0);
    revision=Long.toString((h|0x80000000)&0xffffffffL);
    if(!revision.equals(parts[0])||(!enabled&&at[0]!=0))throw new IllegalArgumentException();
  }
  static WakePlan parse(String text){
    try{return text==null?null:new WakePlan(text);}
    catch(IllegalArgumentException|DateTimeException bad){return null;}
  }
  static String hour(int minutes){return String.format(Locale.ROOT,"%02d:%02d",minutes/60,minutes%60);}
  String label(long stamp) {
    ZonedDateTime t=Instant.ofEpochSecond(stamp).atZone(zone);
    return String.format(Locale.ROOT,"%02d/%02d · %02d:%02d",t.getDayOfMonth(),t.getMonthValue(),t.getHour(),t.getMinute());
  }
  long after(int slot,long utc) {
    long fixed=at[slot];
    if(fixed>utc)return fixed;
    if(slot!=0||!enabled||!valid(fixed))return 0;
    LocalDate day=Instant.ofEpochSecond(utc).atZone(zone).toLocalDate();
    LocalDate first=Instant.ofEpochSecond(fixed).atZone(zone).toLocalDate();
    for(int i=0;i<4;i++,day=day.plusDays(1)){
      if(!day.isAfter(first))continue;
      LocalDateTime l=day.atTime(minute/60,minute%60);
      if(zone.getRules().getValidOffsets(l).isEmpty())continue;
      long stamp=l.atZone(zone).withEarlierOffsetAtOverlap().toEpochSecond();
      if(stamp>utc && valid(stamp))return stamp;
    }
    return 0;
  }
  static final class Event {
    final int slot;
    final long time;
    Event(int n,long t){slot=n;time=t;}
    String key(){return slot+","+time;}
    static Event read(String key){
      try{
        if(key==null||key.length()!=12||key.charAt(1)!=',')return null;
        int n=(int)number(key.substring(0,1),COUNT-1);
        long stamp=number(key.substring(2),4102444799L);
        return valid(stamp)?new Event(n,stamp):null;
      }catch(IllegalArgumentException bad){return null;}
    }
  }
  Event next(long now,long[] done,long[] later) {
    Event result=null;
    for(int i=0;i<COUNT;++i) {
      long bound=Math.max(now-60,done[i]);
      long stamp=after(i,bound);
      // A snooze accepted locally keeps working while the link is down.
      if(later[i]>bound && (stamp==0 || later[i]<stamp))stamp=later[i];
      if(stamp!=0&&(result==null||stamp<result.time))result=new Event(i,stamp);
    }
    return result;
  }
}
