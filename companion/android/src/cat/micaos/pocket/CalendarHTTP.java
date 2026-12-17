package cat.micaos.pocket;

import android.os.SystemClock;
import android.util.Base64;
import org.apache.http.*;
import org.apache.http.entity.StringEntity;
import org.apache.http.impl.DefaultHttpClientConnection;
import org.apache.http.message.BasicHttpEntityEnclosingRequest;
import org.apache.http.params.BasicHttpParams;
import org.json.JSONObject;
import java.io.*;
import java.net.*;
import java.nio.ByteBuffer;
import java.util.Arrays;
import javax.net.ssl.*;
import static java.nio.charset.StandardCharsets.UTF_8;

/** Restricted, single-hop DAV transport. The system HTTPS URLConnection does
 * not support REPORT. Use the Android HTTP parser on a verified TLS socket,
 * without a cookie jar, credential manager, redirects or response cache. */
@SuppressWarnings("deprecation")
final class CalendarHTTP {
  static final int LIMIT=2*1024*1024;
  private static final String NS=" xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"";
  static final String PROPS="<d:propfind"+NS+"><d:prop><d:resourcetype/><d:displayname/><d:current-user-principal/>"+
    "<c:calendar-home-set/></d:prop></d:propfind>";
  static String report(String start,String end)throws IOException{
    if(!start.matches("20[0-9]{6}T[0-9]{6}Z")||!end.matches("20[0-9]{6}T[0-9]{6}Z")||start.compareTo(end)>=0)
      throw new IOException();
    return "<c:calendar-query"+NS+"><d:prop><d:getetag/><c:calendar-data/></d:prop><c:filter>"+
      "<c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\"><c:time-range start=\""+start+
      "\" end=\""+end+"\"/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>";
  }
  static URI address(String raw)throws IOException{
    URI url=URI.create(raw);
    if(!"https".equals(url.getScheme())||url.getHost()==null||url.getRawUserInfo()!=null||
        url.getRawFragment()!=null||raw.length()>2048||!url.toASCIIString().equals(raw)||
        url.getPort()==0||url.getPort()>65535||url.getRawAuthority().contains("%"))throw new IOException();
    return url;
  }
  static JSONObject read(JSONObject data)throws Exception{
    URI url=address(data.getString("url"));
    String op=data.getString("op"),login=data.optString("login"),pass=data.optString("password");
    if(!Arrays.asList("ics","discover","list","report").contains(op)||login.contains(":")||
       login.isEmpty()!=pass.isEmpty()||login.length()>320||pass.length()>512)throw new IOException();
    String method=op.equals("ics")?"GET":op.equals("report")?"REPORT":"PROPFIND";
    String path=url.getRawPath();
    if(path==null||path.isEmpty())path="/";
    if(url.getRawQuery()!=null)path+="?"+url.getRawQuery();
    BasicHttpEntityEnclosingRequest request=new BasicHttpEntityEnclosingRequest(method,path);
    request.setHeader("Host",url.getRawAuthority());
    request.setHeader("Connection","close");
    request.setHeader("Cache-Control","no-store");
    request.setHeader("Accept-Encoding","identity");
    request.setHeader("Accept",op.equals("ics")?"text/calendar, */*":"application/xml, text/xml");
    if(!login.isEmpty())request.setHeader("Authorization","Basic "+
        Base64.encodeToString((login+":"+pass).getBytes(UTF_8),Base64.NO_WRAP));
    if(!op.equals("ics")){
      String xml=op.equals("report")?report(data.getString("start"),data.getString("end")):PROPS;
      StringEntity entity=new StringEntity(xml,"UTF-8");
      request.setHeader("Depth",op.equals("discover")?"0":"1");
      request.setHeader("Content-Type","application/xml; charset=utf-8");
      request.setHeader("Content-Length",Long.toString(entity.getContentLength()));
      request.setEntity(entity);
    }
    int port=url.getPort()<0?443:url.getPort();
    String host=url.getHost();
    if(host.startsWith("[")&&host.endsWith("]"))host=host.substring(1,host.length()-1);
    long until=SystemClock.elapsedRealtime()+20000;
    try(Socket tcp=new Socket()){
      tcp.connect(new InetSocketAddress(host,port),12000);
      SSLSocketFactory factory=SSLContext.getDefault().getSocketFactory();
      try(SSLSocket socket=(SSLSocket)factory.createSocket(tcp,host,port,true)){
        socket.setSoTimeout(12000);
        SSLParameters tls=socket.getSSLParameters();
        tls.setEndpointIdentificationAlgorithm("HTTPS");
        socket.setSSLParameters(tls);
        socket.startHandshake();
        if(!HttpsURLConnection.getDefaultHostnameVerifier().verify(host,socket.getSession()))throw new SSLPeerUnverifiedException("HTTPS");
        DefaultHttpClientConnection link=new DefaultHttpClientConnection();
        BasicHttpParams params=new BasicHttpParams();
        params.setIntParameter("http.socket.timeout",12000);
        params.setIntParameter("http.connection.max-header-count",96);
        params.setIntParameter("http.connection.max-line-length",8192);
        link.bind(socket,params);
        link.sendRequestHeader(request);
        if(request.getEntity()!=null)link.sendRequestEntity(request);
        link.flush();
        HttpResponse response=link.receiveResponseHeader();
        int status=response.getStatusLine().getStatusCode();
        JSONObject out=new JSONObject().put("status",status);
        Header target=response.getFirstHeader("Location");
        if(status>=300&&status<400&&target!=null&&target.getValue().length()<=2048)out.put("location",target.getValue());
        if(status!=200&&status!=207)return out;
        Header encoding=response.getFirstHeader("Content-Encoding");
        if(encoding!=null&&!"identity".equalsIgnoreCase(encoding.getValue()))throw new IOException();
        link.receiveResponseEntity(response);
        HttpEntity entity=response.getEntity();
        if(entity==null||entity.getContentLength()>LIMIT)throw new IOException();
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();
        try(InputStream input=entity.getContent()){
          byte[] block=new byte[16384];
          int n;
          while((n=input.read(block))!=-1){
            if(SystemClock.elapsedRealtime()>until||bytes.size()+n>LIMIT||Thread.interrupted()){
              link.shutdown();throw new IOException();
            }
            bytes.write(block,0,n);
          }
        }
        if(entity.getContentLength()>=0&&bytes.size()!=entity.getContentLength())throw new EOFException();
        return out.put("body",UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes.toByteArray())).toString());
      }
    }
  }
}
