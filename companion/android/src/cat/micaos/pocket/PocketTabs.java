package cat.micaos.pocket;

import android.graphics.Typeface;
import android.text.TextPaint;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.*;
import android.widget.*;
import static cat.micaos.pocket.Main.*;

/** Leave the channel name intact. Share spare tab width with the longer
 * labels before reducing the type size of the navigation bar as a whole. */
final class PocketTabs extends LinearLayout {
  static final class Brand extends TextView {
    Brand(Main m){
      super(m);
      setContentDescription("Mica Pocket");setTextColor(INK);setTextSize(20);
      setTypeface(Typeface.create("sans-serif-medium",0));
      setLetterSpacing(-.02f);setMaxLines(1);
    }
    @Override protected void onMeasure(int width,int height){
      int room=MeasureSpec.getSize(width);
      String text=MeasureSpec.getMode(width)==MeasureSpec.UNSPECIFIED ||
        getPaint().measureText("Mica Pocket")<=room?"Mica Pocket":getPaint().measureText("Mica")<=room?"Mica":"";
      if(!text.contentEquals(getText()))setText(text);
      super.onMeasure(width,height);
    }
  }
  private final Main m;
  private final TextView[] captions=new TextView[tabs.length];
  private final int[] need=new int[tabs.length];
  private final float preferred;
  private int lastWidth=-1;
  PocketTabs(Main m){
    super(m);this.m=m;
    setGravity(Gravity.CENTER_VERTICAL);setBaselineAligned(false);
    setPadding(m.dp(5),m.dp(8),m.dp(5),m.dp(7));setBackgroundColor(DARK);
    preferred=TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP,12,getResources().getDisplayMetrics());
  }
  void select(int tab,java.util.function.IntConsumer open){
    removeAllViews();lastWidth=-1;
    for(final int j:new int[]{0,4,1,2,3}){
      boolean selected=j==tab;
      LinearLayout item=m.put(this,m.group(LinearLayout.VERTICAL),0);
      item.setGravity(Gravity.CENTER);item.setPadding(0,m.dp(2),0,m.dp(3));item.setMinimumHeight(m.dp(48));
      item.setOnClickListener(v->open.accept(j));item.setSelected(selected);item.setFocusable(true);
      item.setContentDescription(tabs[j]);item.setTooltipText(tabs[j]);
      FrameLayout glyph=new FrameLayout(m);
      if(selected)glyph.setBackground(m.shape(0xff20433a,18));
      glyph.addView(new PocketArt(m,j,selected?MINT:MUTED),new FrameLayout.LayoutParams(m.dp(23),m.dp(23),Gravity.CENTER));
      item.addView(glyph,m.dp(48),m.dp(31));
      TextView text=m.label(item,tabs[j],12,selected?MINT:MUTED);
      text.setGravity(Gravity.CENTER);text.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
      text.setMaxLines(1);text.setEllipsize(TextUtils.TruncateAt.END);
      ((LayoutParams)text.getLayoutParams()).topMargin=m.dp(2);
      captions[j]=text;
    }
  }
  @Override protected void onMeasure(int width,int height){
    int room=MeasureSpec.getSize(width)-getPaddingLeft()-getPaddingRight();
    if(room>0 && room!=lastWidth && getChildCount()==tabs.length){
      lastWidth=room;
      TextPaint paint=new TextPaint(captions[0].getPaint());
      float size=preferred;
      int total,max;
      while(true){
        paint.setTextSize(size);total=max=0;
        for(int i=0;i<tabs.length;i++){
          need[i]=Math.max(m.dp(48),(int)Math.ceil(paint.measureText(tabs[i]))+m.dp(5));
          total+=need[i];max=Math.max(max,need[i]);
        }
        if(total<=room || size<=m.dp(12))break;
        size=Math.max(m.dp(12),size-1);
      }
      for(int i=0;i<tabs.length;i++){
        TextView text=captions[i];
        if(size!=text.getTextSize())text.setTextSize(TypedValue.COMPLEX_UNIT_PX,size);
        LayoutParams lp=(LayoutParams)((View)text.getParent()).getLayoutParams();
        lp.width=max*tabs.length<=room || total>room?0:need[i];
      }
    }
    super.onMeasure(width,height);
  }
}
