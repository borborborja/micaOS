package cat.micaos.pocket;

import android.graphics.Typeface;
import android.text.*;
import android.text.style.*;
import java.util.regex.*;

// Limited, inert formatting. A model cannot add clickable spans, images or
// network requests. Originals remain available to history and export.
final class Readable {
  private static final Pattern style=Pattern.compile(
    "(?m)^(#{1,6})[ \\t]+([^\\n]+)|^[ \\t]{0,3}[-*][ \\t]+|"+
    "\\[([^\\[\\]\\n]{1,256})\\]\\((https?://[^\\s()]{1,512})\\)|"+
    "(?<![\\p{L}\\p{N}_*])([*_]{1,2})(?!\\s)([^*_\\n]{1,1200})(?<!\\s)\\5(?![\\p{L}\\p{N}_*])|"+
    "\u0060([^\u0060\\n]{1,1200})\u0060");
  private static final Pattern hidden=Pattern.compile("(?is)<think>.*?(?:</think>|\\z)");
  static String visible(String text){return hidden.matcher(text).replaceAll("").trim();}
  static SpannableStringBuilder display(String raw){return format(raw,false);}
  static String plain(String raw){return format(raw,true).toString();}
  private static SpannableStringBuilder format(String raw,boolean voice){
    String text=visible(raw);
    SpannableStringBuilder out=new SpannableStringBuilder();
    boolean literal=false;
    for(String line:text.split("\n",-1)){
      if(line.trim().startsWith("\u0060\u0060\u0060")){literal=!literal;continue;}
      if(out.length()>0)out.append('\n');
      if(literal){
        int pos=out.length();out.append(line);
        span(out,new TypefaceSpan("monospace"),pos);continue;
      }
      Matcher m=style.matcher(line);
      int prev=0;
      while(m.find()){
        out.append(line,prev,m.start());prev=m.end();
        int start=out.length();
        if(m.group(1)!=null){
          out.append(m.group(2));span(out,new StyleSpan(Typeface.BOLD),start);
        }else if(m.group(3)!=null){
          out.append(m.group(3));span(out,new UnderlineSpan(),start);
          if(!voice)out.append(" (").append(m.group(4)).append(")");
        }else if(m.group(5)!=null){
          out.append(m.group(6));span(out,new StyleSpan(m.group(5).length()>1?Typeface.BOLD:Typeface.ITALIC),start);
        }else if(m.group(7)!=null){
          out.append(m.group(7));span(out,new TypefaceSpan("monospace"),start);
        }else if(!voice)out.append("• ");
      }
      out.append(line,prev,line.length());
    }
    return out;
  }
  private static void span(SpannableStringBuilder text,Object span,int start){
    if(text.length()>start)text.setSpan(span,start,text.length(),Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
  }
}
