package cat.micaos.pocket;

import java.io.*;
import java.net.*;
import java.util.Locale;
import javax.net.ssl.HttpsURLConnection;
import org.json.*;

final class Weather {
  private Weather(){}
  static String encode(JSONObject hourly,int key,long now)throws Exception{
    JSONArray stamps=hourly.getJSONArray("time"),temps=hourly.getJSONArray("temperature_2m"),codes=hourly.getJSONArray("weather_code");
    if(stamps.length()!=4 || temps.length()!=4 || codes.length()!=4)throw new IOException();
    long stamp=stamps.getLong(0);
    if(stamp>now+90||stamp<now-3700)throw new IOException();
    StringBuilder packet=new StringBuilder("W").append(key).append(',').append(stamp);
    for(int i=0;i<4;i++){
      double t=temps.getDouble(i);int code=codes.getInt(i);
      if(stamps.getLong(i)!=stamp+i*3600||!Double.isFinite(t)||t<-100||t>80||code<0||code>99)throw new IOException();
      packet.append(',').append(t>=0?Math.round(t):-Math.round(-t)).append(',').append(code);
    }
    return packet.toString();
  }
  static String fetch(String query)throws Exception{
    String[] fields=query.split(",",-1);
    if(fields.length!=3)throw new IllegalArgumentException();
    int key=Integer.parseInt(fields[0]),lat=Integer.parseInt(fields[1]),lon=Integer.parseInt(fields[2]);
    if(key<=0 || lat< -900000 || lat>900000 || lon< -1800000 || lon>1800000)throw new IllegalArgumentException();
    URL url=new URI(String.format(Locale.ROOT,
      "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&hourly=temperature_2m,weather_code&forecast_hours=4&timeformat=unixtime",
      lat/10000.0,lon/10000.0)).toURL();
    HttpsURLConnection http=(HttpsURLConnection)url.openConnection();
    try{
      http.setUseCaches(false);http.setInstanceFollowRedirects(false);
      http.setConnectTimeout(9000);http.setReadTimeout(10000);
      if(http.getResponseCode()!=200)throw new IOException();
      ByteArrayOutputStream data=new ByteArrayOutputStream();
      try(InputStream in=http.getInputStream()){
        byte[] chunk=new byte[2048];
        for(int n;(n=in.read(chunk))!=-1;){
          if(data.size()+n>8192)throw new IOException();
          data.write(chunk,0,n);
        }
      }
      return encode(new JSONObject(data.toString("UTF-8")).getJSONObject("hourly"),key,System.currentTimeMillis()/1000);
    }finally{http.disconnect();}
  }
}
