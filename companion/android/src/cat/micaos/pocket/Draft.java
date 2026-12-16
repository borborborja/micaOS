package cat.micaos.pocket;

import android.content.Intent;
import android.content.SharedPreferences;
import android.provider.CalendarContract;
import java.nio.charset.StandardCharsets;
import java.text.DateFormat;
import java.time.*;
import java.time.format.DateTimeFormatter;
import java.util.*;
import org.json.*;

/** Calendar edits stay local until the user opens a calendar or exports a file. */
final class Draft {
  private static final String KEY="calendarDrafts";
  final String id,title;
  final long at;
  private Draft(String id,String title,long at){
    this.id=id;this.title=title;this.at=at;
  }
  static Draft empty(){return new Draft(UUID.randomUUID().toString(),"",0);}
  static Draft proposed(LocalAction offer){
    if(!offer.kind.equals("E"))throw new IllegalArgumentException();
    return new Draft(UUID.randomUUID().toString(),offer.eventTitle,offer.eventMs);
  }
  Draft edit(String value,LocalDateTime local,ZoneId zone){
    value=value.trim();
    List<ZoneOffset> offsets=zone.getRules().getValidOffsets(local);
    if(value.isEmpty()||value.length()>180||offsets.size()!=1)return null;
    return new Draft(id,value,local.toInstant(offsets.get(0)).toEpochMilli());
  }
  String date(){
    return at==0?"Tria el dia i l’hora":DateFormat.getDateTimeInstance(DateFormat.MEDIUM,DateFormat.SHORT,Locale.forLanguageTag("ca")).format(new Date(at));
  }
  static List<Draft> read(SharedPreferences prefs)throws JSONException {
    List<Draft> rows=new ArrayList<>();
    if(prefs.contains(KEY)){
      JSONArray items=new JSONArray(prefs.getString(KEY,""));
      for(int i=0;i<items.length();i++){
        JSONObject j=items.getJSONObject(i);
        rows.add(new Draft(j.getString("id"),j.getString("title"),j.getLong("at")));
      }
    }else{
      String previous=prefs.getString("event","").trim();
      if(!previous.isEmpty())rows.add(new Draft("legacy",previous,0));
    }
    return rows;
  }
  /** Update by ID, preserving other proposals that arrived while an editor was open. */
  static boolean save(SharedPreferences prefs,Draft item,boolean append,boolean remove){
    try{
      List<Draft> rows=read(prefs);
      int target=-1;
      for(int i=0;i<rows.size();i++)if(rows.get(i).id.equals(item.id))target=i;
      if(append){
        if(target>=0||rows.size()>=32||remove)return false;
        rows.add(0,item);
      }else if(target<0)return false;
      else if(remove)rows.remove(target);
      else rows.set(target,item);
      JSONArray data=new JSONArray();
      for(Draft d:rows)data.put(new JSONObject().put("id",d.id).put("at",d.at).put("title",d.title));
      return prefs.edit().remove("event").putString(KEY,data.toString()).commit();
    }catch(JSONException bad){return false;}
  }
  Intent calendar(){
    Intent edit=new Intent(Intent.ACTION_INSERT).setData(CalendarContract.Events.CONTENT_URI);
    edit.putExtra(CalendarContract.Events.TITLE,title);
    if(at>0)edit.putExtra(CalendarContract.EXTRA_EVENT_BEGIN_TIME,at)
      .putExtra(CalendarContract.EXTRA_EVENT_END_TIME,at+1800000L);
    return edit;
  }
  private static final DateTimeFormatter format=DateTimeFormatter.ofPattern("uuuuMMdd'T'HHmmss'Z'",Locale.ROOT)
    .withZone(ZoneOffset.UTC);
  private static void line(StringBuilder b,String input){
    int bytes=0;
    for(int i=0;i<input.length();){
      int c=input.codePointAt(i),width=c<128?1:c<2048?2:c<65536?3:4;
      if(bytes+width>75){b.append("\r\n ");bytes=1;}
      b.appendCodePoint(c);bytes+=width;i+=Character.charCount(c);
    }
    b.append("\r\n");
  }
  byte[] ics(){
    if(at<=0)throw new IllegalStateException("Select a start time");
    String safe=title.replaceAll("[\\p{Cntrl}]"," ").replace("\\","\\\\").replace(",","\\,").replace(";","\\;");
    StringBuilder calendar=new StringBuilder();
    Instant start=Instant.ofEpochMilli(at);
    for(String field:new String[]{"BEGIN:VCALENDAR","VERSION:2.0","PRODID:-//micaOS//Mica Pocket//CA",
        "BEGIN:VEVENT","UID:"+UUID.randomUUID()+"@mica.local","DTSTAMP:"+format.format(Instant.now()),
        "DTSTART:"+format.format(start),"DTEND:"+format.format(start.plusSeconds(1800)),"SUMMARY:"+safe,
        "BEGIN:VALARM","TRIGGER:-PT10M","ACTION:DISPLAY","DESCRIPTION:"+safe,"END:VALARM","END:VEVENT","END:VCALENDAR"})
      line(calendar,field);
    return calendar.toString().getBytes(StandardCharsets.UTF_8);
  }
}
