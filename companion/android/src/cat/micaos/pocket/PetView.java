package cat.micaos.pocket;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.*;
import android.os.SystemClock;
import android.view.*;
import java.util.function.IntSupplier;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Native home and chat companion. Only the visible frame is expanded. */
final class PetView extends View {
  private final byte[] pet;
  private final IntSupplier mode;
  private final Bitmap image;
  private final int[] palette,pixels;
  private final byte[] indices;
  private final Rect rect=new Rect();
  private final Paint brush=new Paint(0);
  private final int rate;
  private long jump=-2000;
  private int look=-1,previous=-1;

  static String name(byte[] pet){return new String(pet,8,pet[6],UTF_8);}
  PetView(Context context,byte[] data,IntSupplier state){
    super(context);
    pet=data;mode=state;rate=new int[]{100,80,135,92}[pet[5]];
    boolean smooth=PetFormat.smooth(pet);
    int unit=PetFormat.unit(pet);
    image=Bitmap.createBitmap(12*unit,13*unit,Bitmap.Config.ARGB_8888);
    pixels=new int[156*unit*unit];
    indices=smooth?new byte[pixels.length]:null;
    palette=new int[smooth?256:16];
    colors(pet,palette,smooth);
    brush.setFilterBitmap(smooth);
    setFocusable(true);setClickable(true);
    setContentDescription(name(pet)+" · Toca per saltar");
  }
  private static void colors(byte[] pet,int[] palette,boolean smooth){
    for(int i=1;i<palette.length;i++){
      int p=32+3*(i&63),alpha=smooth?Math.round(((i>>6)+1)*255/4f):255;
      palette[i]=Color.argb(alpha,pet[p]&255,pet[p+1]&255,pet[p+2]&255);
    }
  }
  static Bitmap thumbnail(byte[] pet){
    if(pet==null)return null;
    boolean smooth=PetFormat.smooth(pet);
    int u=PetFormat.unit(pet);
    int[] pixels=new int[156*u*u],palette=new int[smooth?256:16];
    colors(pet,palette,smooth);
    PetFormat.draw(pet,0,smooth?new byte[pixels.length]:null,palette,pixels);
    return Bitmap.createBitmap(pixels,12*u,13*u,Bitmap.Config.ARGB_8888);
  }
  static int sector(float x,float y){return (16+(int)Math.round(Math.atan2(x,-y)*8/Math.PI))%16;}
  private void point(MotionEvent event){
    float x=event.getX()-getWidth()*.5f,y=event.getY()-getHeight()*.5f;
    look=pet[4]==73 && Math.hypot(x,y)>getWidth()*.07?sector(x,y):-1;
    invalidate();
  }
  @Override public boolean onTouchEvent(MotionEvent event){
    switch(event.getActionMasked()){
      case MotionEvent.ACTION_DOWN:
        if(getParent()!=null)getParent().requestDisallowInterceptTouchEvent(true);
        point(event);return true;
      case MotionEvent.ACTION_MOVE:point(event);return true;
      case MotionEvent.ACTION_UP:
      case MotionEvent.ACTION_CANCEL:
        if(getParent()!=null)getParent().requestDisallowInterceptTouchEvent(false);
        look=-1;invalidate();
        if(event.getActionMasked()==MotionEvent.ACTION_UP)performClick();
        return true;
      default:return true;
    }
  }
  @Override public boolean performClick(){
    super.performClick();
    jump=SystemClock.uptimeMillis();invalidate();return true;
  }
  int frame(long now,boolean reduced){
    if(look>=0)return 57+look;
    int state=mode.getAsInt();
    int start=state==1?39:state==2?45:state==3?51:0;
    if(reduced)return start;
    long elapsed=now-jump;
    int speed=115*rate/100;
    if(elapsed>=0&&elapsed<speed*10)return 26+(int)(elapsed/speed%5);
    return start+(int)(now/((start==0?245:145)*rate/100)%6);
  }
  @Override protected void onDraw(Canvas canvas){
    boolean enabled=ValueAnimator.areAnimatorsEnabled();
    long now=SystemClock.uptimeMillis();
    int index=frame(now,!enabled);
    if(index!=previous){
      PetFormat.draw(pet,index,indices,palette,pixels);
      image.setPixels(pixels,0,image.getWidth(),0,0,image.getWidth(),image.getHeight());previous=index;
    }
    float scale=Math.min(getWidth()/36f,getHeight()/39f);
    if(scale>=3&&!PetFormat.smooth(pet))scale=(float)Math.floor(scale);
    int w=Math.round(scale*36),h=Math.round(scale*39);
    int x=(getWidth()-w)/2,y=(getHeight()-h)/2;
    rect.set(x,y,x+w,y+h);
    canvas.drawBitmap(image,null,rect,brush);
    if(enabled&&look<0&&isShown()&&getWindowVisibility()==VISIBLE)
      postInvalidateDelayed(Math.max(32,(index>=26&&index<=30?60:index>=39?100:160)*rate/100));
  }
}
