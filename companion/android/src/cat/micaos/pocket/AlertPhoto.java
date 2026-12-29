package cat.micaos.pocket;

import android.app.Notification;
import android.content.Context;
import android.content.pm.ProviderInfo;
import android.graphics.*;
import android.graphics.drawable.*;
import android.net.Uri;
import android.os.Bundle;
import java.io.*;

/** An attachment is decoded only at the wearer's request. Do not fetch
 * anything from the network, resolve arbitrary URLs or forward the full file. */
final class AlertPhoto {
  private final Bitmap picture;
  private final Icon icon;
  private final Uri attachment;
  private AlertPhoto(Bitmap picture,Icon icon,Uri uri){
    this.picture=picture;this.icon=icon;attachment=uri;
  }
  static AlertPhoto find(Notification n){
    Bundle extras=n.extras;
    Bitmap image=extras.getParcelable(Notification.EXTRA_PICTURE,Bitmap.class);
    if(image!=null&&!image.isRecycled())return new AlertPhoto(image,null,null);
    Icon icon=extras.getParcelable(Notification.EXTRA_PICTURE_ICON,Icon.class);
    if(icon!=null){
      int type=icon.getType();
      if(type==Icon.TYPE_BITMAP||type==Icon.TYPE_ADAPTIVE_BITMAP)return new AlertPhoto(null,icon,null);
      if(type==Icon.TYPE_URI||type==Icon.TYPE_URI_ADAPTIVE_BITMAP)return content(icon.getUri());
    }
    android.os.Parcelable[] lines=extras.getParcelableArray(Notification.EXTRA_MESSAGES);
    if(lines==null||lines.length==0)return null;
    java.util.List<Notification.MessagingStyle.Message> chat=
      Notification.MessagingStyle.Message.getMessagesFromBundleArray(lines);
    if(chat.isEmpty())return null;
    Notification.MessagingStyle.Message last=chat.get(chat.size()-1);
    String type=last.getDataMimeType();
    return type!=null&&type.startsWith("image/")?content(last.getDataUri()):null;
  }
  private static AlertPhoto content(Uri uri){
    return uri!=null&&"content".equals(uri.getScheme())&&uri.getAuthority()!=null&&uri.getUserInfo()==null?
      new AlertPhoto(null,null,uri):null;
  }
  private Bitmap decode(Context c,String owner)throws IOException{
    if(attachment==null)return picture;
    ProviderInfo provider=c.getPackageManager().resolveContentProvider(attachment.getAuthority(),0);
    if(provider==null||!owner.equals(provider.packageName))throw new IOException();
    try(InputStream in=c.getContentResolver().openInputStream(attachment)){
      if(in==null)throw new IOException();
      ByteArrayOutputStream body=new ByteArrayOutputStream();
      byte[] b=new byte[16384];
      for(int n;(n=in.read(b))>=0;){
        if(n==0||body.size()+n>(6<<20))throw new IOException();
        body.write(b,0,n);
      }
      byte[] data=body.toByteArray();
      BitmapFactory.Options opts=new BitmapFactory.Options();
      opts.inJustDecodeBounds=true;BitmapFactory.decodeByteArray(data,0,data.length,opts);
      if(opts.outWidth<1||opts.outHeight<1||opts.outWidth>8192||opts.outHeight>8192)throw new IOException();
      opts.inSampleSize=1;
      while(Math.max(opts.outWidth,opts.outHeight)/opts.inSampleSize>AlertWire.SIDE*2)opts.inSampleSize*=2;
      opts.inJustDecodeBounds=false;
      return BitmapFactory.decodeByteArray(data,0,data.length,opts);
    }
  }
  AlertWire.Photo thumbnail(Context c,String owner,int token)throws IOException{
    Bitmap bitmap=decode(c,owner);
    Drawable d=icon==null?null:icon.loadDrawable(c);
    if(bitmap==null&&d==null)throw new IOException();
    if(bitmap!=null&&bitmap.getConfig()==Bitmap.Config.HARDWARE){
      if(bitmap.getAllocationByteCount()>(8<<20))throw new IOException();
      bitmap=bitmap.copy(Bitmap.Config.ARGB_8888,false);
      if(bitmap==null)throw new IOException();
    }
    int w=bitmap==null?d.getIntrinsicWidth():bitmap.getWidth();
    int h=bitmap==null?d.getIntrinsicHeight():bitmap.getHeight();
    if(w<1||h<1||w>8192||h>8192)throw new IOException();
    float ratio=Math.min(1f,(float)AlertWire.SIDE/Math.max(w,h));
    int width=Math.max(1,Math.round(w*ratio)),height=Math.max(1,Math.round(h*ratio));
    Bitmap small=Bitmap.createBitmap(width,height,Bitmap.Config.ARGB_8888);
    try{
      Canvas canvas=new Canvas(small);
      if(d!=null){d.setBounds(0,0,width,height);d.draw(canvas);}
      else canvas.drawBitmap(bitmap,null,new Rect(0,0,width,height),new Paint(Paint.FILTER_BITMAP_FLAG));
      int[] pixels=new int[width*height];small.getPixels(pixels,0,width,0,0,width,height);
      return new AlertWire.Photo(token,width,height,pixels);
    }finally{
      small.recycle();
      if(bitmap!=null&&bitmap!=picture)bitmap.recycle();
    }
  }
}
