package cat.micaos.pocket;

import android.content.Context;
import android.graphics.*;
import android.view.View;

/** Resolution-independent artwork for the dashboard. Interactive labels
 * live on the surrounding native controls, including at large font sizes. */
final class PocketArt extends View {
  static final int WATCH=0,CHAT=1,NOTES=2,SETTINGS=3,CALENDAR=4,MOON=5,FACE=6,
      WIFI=7,HOME=8,BELL=9,APPS=10,LOCK=11,USB=12,NEXT=13,BT=14,DEVICE=15,MIC=16,UP=17,MORE=18,STOP=19;
  // The launcher adds its own adaptive mask. The status bar only uses the ink.
  static int glyph(Context context){
    return context.getResources().getIdentifier("mica","drawable",context.getPackageName());
  }

  private final int kind,color;
  private final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
  PocketArt(Context context,int kind,int color){
    super(context);this.kind=kind;this.color=color;
    setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);
  }
  private void line(Canvas c,float... xy){
    Path path=new Path();path.moveTo(xy[0],xy[1]);
    for(int i=2;i<xy.length;i+=2)path.lineTo(xy[i],xy[i+1]);
    c.drawPath(path,p);
  }
  private void fill(int ink){p.setShader(null);p.setColor(ink);p.setStyle(Paint.Style.FILL);}
  private void stroke(float width,int ink){fill(ink);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(width);}
  private void gradient(int a,int b,float r){
    fill(a);p.setShader(new LinearGradient(-r,-r,r,r,a,b,Shader.TileMode.CLAMP));
  }
  private void watch(Canvas c){
    // A round AMOLED, satin steel bezel and ribbed silicone band.
    c.rotate(10);
    final int ink=0xff0a1717;
    fill(ink);
    p.setShader(new RadialGradient(0,0,68,new int[]{0x8048daba,0x446ae0c6,0x006ae0c6},
        new float[]{0,.6f,1},Shader.TileMode.CLAMP));
    c.drawCircle(0,0,68,p);
    gradient(0xff4b6c66,0xff192e2a,61);
    c.drawRoundRect(-30,-76,30,76,11,11,p);
    stroke(1.05f,0x33000000);
    for(int x=-26;x<=26;x+=4)c.drawLine(x,-73,x,73,p);
    fill(0xff72928d);
    c.drawRoundRect(47,-24,54,-8,3,3,p);
    c.drawRoundRect(47,10,53,21,3,3,p);
    gradient(0xffc7dad5,0xff1a302f,43);
    c.drawCircle(0,0,52,p);
    gradient(0xff2e4240,0xff8daba8,45);
    c.drawCircle(0,0,50.5f,p);
    fill(0xff030909);c.drawCircle(0,0,48,p);
    gradient(0xff132724,0xff050d0c,34);c.drawCircle(0,0,43,p);
    for(int i=0;i<60;i++){
      stroke(i%5==0?1.5f:.65f,i%5==0?color:0x626cd2bd);
      c.drawLine(0,-42,0,i%5==0?-39:-41,p);
      c.rotate(6);
    }
    stroke(2.2f,color);
    c.drawArc(-36,-36,36,36,32,115,false,p);
    fill(0xffe6fff7);
    p.setTextAlign(Paint.Align.CENTER);p.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));
    p.setTextSize(21);c.drawText("10:08",0,6,p);
    stroke(1.6f,color);c.drawRoundRect(-10,-24,10,-12,6,6,p);
    c.drawLine(-3.5f,-19,-3.5f,-17,p);c.drawLine(3.5f,-19,3.5f,-17,p);
    fill(color);c.drawOval(0,-29,5,-24,p);
    c.drawRoundRect(-12,15,12,19,3,3,p);
    fill(ink);c.drawRoundRect(3,16,10,18,1,1,p);
  }
  @Override protected void onDraw(Canvas c){
    super.onDraw(c);
    c.translate(getWidth()*.5f,getHeight()*.5f);
    float scale=Math.min(getWidth(),getHeight())/(kind==DEVICE?139f:24f);
    c.scale(scale,scale);
    if(kind==DEVICE){watch(c);return;}
    stroke(1.8f,color);
    switch(kind){
      case MIC:
        c.drawRoundRect(-3.2f,-10,3.2f,2,3.2f,3.2f,p);
        c.drawArc(-6.8f,-7,6.8f,6,0,180,false,p);
        line(c,0,6,0,10);line(c,-3,10,3,10);break;
      case UP:
        line(c,-7,0,0,-7,7,0);line(c,0,-7,0,8);break;
      case MORE:
        fill(color);for(int i=-6;i<=6;i+=6)c.drawCircle(i,0,1.8f,p);break;
      case STOP:
        fill(color);c.drawRoundRect(-6,-6,6,6,2,2,p);break;
      case WATCH:
        c.drawRoundRect(-7,-7,7,7,5,5,p);
        line(c,-4,-7,-3,-10,3,-10,4,-7);line(c,-4,7,-3,10,3,10,4,7);
        line(c,0,-3,0,0,2.4f,1.3f);break;
      case CHAT:
        Path chat=new Path();chat.moveTo(-8,9);chat.lineTo(-7,4);chat.quadTo(-10,1,-9,-3);
        chat.cubicTo(-7,-11,8,-11,9,-2);chat.quadTo(10,8,-3,7);chat.close();
        c.drawPath(chat,p);for(int i=-4;i<=4;i+=4)c.drawPoint(i,-1,p);break;
      case NOTES:
        for(int i=-8;i<=8;i+=4){float a=i==0?8:i==-4?4:i==4?5:2;c.drawLine(i,-a,i,a,p);}break;
      case SETTINGS:
        c.drawCircle(0,0,3,p);c.drawCircle(0,0,7.6f,p);
        for(int i=0;i<8;i++){c.drawLine(0,-8,0,-10,p);c.rotate(45);}break;
      case CALENDAR:
        c.drawRoundRect(-9,-7.5f,9,9,3,3,p);c.drawLine(-9,-2,9,-2,p);
        for(int i=-4;i<=4;i+=8)c.drawLine(i,-10,i,-5,p);
        c.drawPoint(-4,3,p);c.drawPoint(0,3,p);break;
      case MOON:
        Path moon=new Path();moon.moveTo(8.7f,3.5f);moon.cubicTo(4,14,-12,8,-8,-4);
        moon.quadTo(-6,-8,-2,-9);moon.cubicTo(-6,1,2,6,8.7f,3.5f);c.drawPath(moon,p);
        c.drawLine(5,-9,5,-3,p);c.drawLine(2,-6,8,-6,p);break;
      case FACE:
        c.drawCircle(0,0,9,p);line(c,0,-5,0,0,4,2);break;
      case WIFI:
        for(int r=5;r<=15;r+=5)c.drawArc(-r,8-r,r,8+r,230,80,false,p);
        fill(color);c.drawCircle(0,7,1.6f,p);break;
      case HOME:
        line(c,-10,-1,0,-9,10,-1);line(c,-7,-3,-7,8,-2,8,-2,2,2,2,2,8,7,8,7,-3);break;
      case APPS:
        for(int x=-9;x<5;x+=11)for(int y=-9;y<5;y+=11)c.drawRoundRect(x,y,x+7,y+7,2,2,p);break;
      case BELL:
        c.drawArc(-6,-8,6,4,180,180,false,p);line(c,-6,-2,-6,2,-8,5,8,5,6,2,6,-2);
        c.drawArc(-2,6,2,10,20,140,false,p);break;
      case LOCK:
        c.drawRoundRect(-7,-1,7,9,2,2,p);c.drawArc(-4,-9,4,-1,180,180,false,p);
        c.drawLine(-4,-1,-4,-5,p);c.drawLine(4,-1,4,-5,p);c.drawLine(0,3,0,5,p);break;
      case USB:
        c.drawRoundRect(-5,-9,5,-4,2,2,p);c.drawRoundRect(-7,-4,7,4,2,2,p);
        c.drawLine(0,4,0,10,p);c.drawLine(-2,0,2,0,p);break;
      case NEXT:line(c,-2,-5,3,0,-2,5);break;
      case BT:line(c,-6,-6,5,5,0,10,0,-10,5,-5,-6,6);break;
    }
  }
}
