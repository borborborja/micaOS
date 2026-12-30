package cat.micaos.pocket;

import android.graphics.*;
import android.graphics.drawable.Drawable;

/** The three small profile marks also drawn by the watch. */
final class AgentGlyph extends Drawable {
  static int accent(int slot){return slot==1?0xffffb676:slot==2?0xffc7b6ff:Main.MINT;}
  static int surface(int slot){return slot==1?0xff39291f:slot==2?0xff29243e:0xff17372f;}
  private final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
  private int opacity=255;
  private final int slot,size;
  private final Bitmap portrait;
  AgentGlyph(Main m,int profile,int dp){
    slot=profile;size=m.dp(dp);portrait=m.portraits[profile];
    setBounds(0,0,size,size);
    p.setStrokeCap(Paint.Cap.ROUND);
  }
  @Override public int getIntrinsicWidth(){return size;}
  @Override public int getIntrinsicHeight(){return size;}
  @Override public void setAlpha(int a){opacity=a;invalidateSelf();}
  @Override public void setColorFilter(ColorFilter f){p.setColorFilter(f);invalidateSelf();}
  @Override public int getOpacity(){return PixelFormat.TRANSLUCENT;}
  private void rect(Canvas c,int ink,float x,float y,float w,float h,float r){
    p.setColor(ink);
    p.setAlpha(opacity);
    c.drawRoundRect(x-w/2,y-h/2,x+w/2,y+h/2,r,r,p);
  }
  @Override public void draw(Canvas c){
    if(portrait!=null){
      p.setAlpha(opacity);p.setFilterBitmap(portrait.getWidth()>36);
      c.drawBitmap(portrait,null,getBounds(),p);return;
    }
    int save=c.save();
    Rect b=getBounds();
    c.translate(b.exactCenterX(),b.exactCenterY());
    float s=Math.min(b.width(),b.height())/32f;
    c.scale(s,s);
    int color=accent(slot);
    if(slot==1){
      for(int d=-1;d<=1;d+=2){
        c.save();c.rotate(d*15,d*8,-7);
        rect(c,color,d*8,-7,8,11,3);
        rect(c,0xffe26e48,d*8,-7,4,7,2);
        c.restore();
      }
      rect(c,color,0,1,25,22,10);
      rect(c,0xffffead3,0,6,16,12,6);
      for(int d=-1;d<=1;d+=2){
        rect(c,0xff422427,d*4,-1,3.8f,5,2);
        rect(c,0xfffff5e1,d*4-.5f,-2,1.4f,1.4f,1);
        rect(c,0xfffc8463,d*9,3,3.8f,2.4f,1.2f);
        rect(c,0xffae5f38,d*3,-8,1.6f,3,1);
      }
      rect(c,0xffae5f38,0,-8,1.6f,4.5f,1);
      rect(c,0xff422427,0,3.6f,3.4f,2.5f,1.5f);
      rect(c,0xff422427,0,7,3.5f,1.3f,.6f);
    }else{
      boolean robot=slot==2;
      if(robot){
        rect(c,color,0,-10,2,6,1);
        rect(c,color,0,-13,4,4,2);
        rect(c,color,0,2,31,9,3);
      }else{
        rect(c,color,0,-8,2.2f,6,1);
        rect(c,color,2,-11,6,3,1.5f);
        rect(c,color,0,8,30,3,1.5f);
      }
      rect(c,color,0,2,robot?25:26,20,robot?6:9);
      rect(c,robot?0xff25233f:0xff142b2b,0,2,21,15,robot?4:7);
      rect(c,0xffa6f6eb,-4.7f,1,3,5,1.5f);
      rect(c,0xffa6f6eb,4.7f,1,3,5,1.5f);
      rect(c,color,0,6,5,1.5f,1);
    }
    c.restoreToCount(save);
  }
}
