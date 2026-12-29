package cat.micaos.pocket;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.graphics.Color;
import android.hardware.Camera;
import android.os.Bundle;
import android.view.*;
import android.widget.*;
import com.google.zxing.BinaryBitmap;
import com.google.zxing.PlanarYUVLuminanceSource;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;

// One-shot private viewfinder. No image, decoded code or camera session is
// kept on disk. A manually entered setup code never needs this permission.
@SuppressWarnings("deprecation")
public final class ScanNode extends Activity implements SurfaceHolder.Callback {
  private Camera camera;
  private SurfaceHolder surface;
  private TextView hint;
  private boolean visible,busy,done;
  private int width,height;
  private int dp(int n){return Math.round(getResources().getDisplayMetrics().density*n);}
  @Override public void onCreate(Bundle state){
    super.onCreate(state);
    getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
    LinearLayout box=new LinearLayout(this);
    box.setOrientation(LinearLayout.VERTICAL);box.setGravity(Gravity.CENTER_HORIZONTAL);
    box.setBackgroundColor(Color.rgb(10,18,19));box.setPadding(dp(18),dp(40),dp(18),dp(42));
    TextView title=new TextView(this);
    title.setText("Vincula OpenClaw");title.setTextColor(Color.WHITE);title.setTextSize(25);box.addView(title);
    hint=new TextView(this);hint.setTextSize(16);hint.setTextColor(0xff9eead8);hint.setGravity(Gravity.CENTER);
    hint.setText("Centra el QR del VPS a la càmera. Comprovaràs l’adreça abans de continuar.");
    hint.setPadding(0,dp(16),0,dp(20));box.addView(hint);
    SurfaceView preview=new SurfaceView(this);
    preview.getHolder().addCallback(this);
    box.addView(preview,new LinearLayout.LayoutParams(-1,0,1));
    Button back=new Button(this);back.setText("Torna als ajustos");back.setOnClickListener(v->finish());
    box.addView(back,new LinearLayout.LayoutParams(-1,dp(60)));
    setContentView(box);
    if(checkSelfPermission(Manifest.permission.CAMERA)!=PackageManager.PERMISSION_GRANTED)
      requestPermissions(new String[]{Manifest.permission.CAMERA},1);
  }
  @Override public void onRequestPermissionsResult(int code,String[] permissions,int[] granted){
    super.onRequestPermissionsResult(code,permissions,granted);
    if(code==1 && granted.length>0 && granted[0]==PackageManager.PERMISSION_GRANTED)start();
    else hint.setText("Sense permís de càmera. Torna als ajustos i tria «Enganxa el codi».");
  }
  @Override protected void onResume(){super.onResume();visible=true;start();}
  @Override protected void onPause(){visible=false;release();super.onPause();}
  public void surfaceCreated(SurfaceHolder holder){surface=holder;start();}
  public void surfaceDestroyed(SurfaceHolder holder){surface=null;release();}
  public void surfaceChanged(SurfaceHolder holder,int format,int w,int h){}
  private void release(){
    Camera old=camera;camera=null;
    if(old!=null){
      try{old.setPreviewCallback(null);old.stopPreview();}catch(RuntimeException ignored){}
      old.release();
    }
  }
  private void start(){
    if(done || !visible || surface==null || camera!=null ||
       checkSelfPermission(Manifest.permission.CAMERA)!=PackageManager.PERMISSION_GRANTED)return;
    try{
      camera=Camera.open();
      Camera.Parameters p=camera.getParameters();
      Camera.Size best=null;
      for(Camera.Size s:p.getSupportedPreviewSizes()){
        if(best==null || Math.abs(s.width*s.height-921600)<Math.abs(best.width*best.height-921600))best=s;
      }
      width=best.width;height=best.height;p.setPreviewSize(width,height);
      p.setPreviewFormat(ImageFormat.NV21);
      if(p.getSupportedFocusModes().contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE))
        p.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
      camera.setParameters(p);camera.setDisplayOrientation(90);
      camera.setPreviewDisplay(surface);camera.startPreview();
      camera.setPreviewCallback(this::frame);
    }catch(Exception e){
      release();
      hint.setText("No s’ha pogut obrir la càmera. També pots enganxar el codi des dels ajustos.");
    }
  }
  static String decode(byte[] y,int w,int h){
    try{
      PlanarYUVLuminanceSource source=new PlanarYUVLuminanceSource(y,w,h,0,0,w,h,false);
      QRCodeReader reader=new QRCodeReader();
      try{return reader.decode(new BinaryBitmap(new HybridBinarizer(source))).getText();}
      catch(Exception normal){return reader.decode(new BinaryBitmap(new HybridBinarizer(source.invert()))).getText();}
    }catch(Exception ignored){return null;}
  }
  private void frame(byte[] bytes,Camera owner){
    if(owner!=camera || done || busy || bytes==null || bytes.length<width*height)return;
    busy=true;
    int w=width,h=height;
    byte[] y=java.util.Arrays.copyOf(bytes,w*h);
    new Thread(()->{
      String raw=decode(y,w,h);
      java.util.Arrays.fill(y,(byte)0);
      runOnUiThread(()->{
        busy=false;
        if(!visible || owner!=camera || done || raw==null)return;
        try{
          SetupCode.parse(raw,System.currentTimeMillis());
          done=true;release();
          setResult(RESULT_OK,new Intent().putExtra("setup",raw));
          finish();
        }catch(IllegalArgumentException e){hint.setText(e.getMessage());}
      });
    },"mica-qr").start();
  }
}
