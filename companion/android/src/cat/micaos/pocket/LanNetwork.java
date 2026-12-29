package cat.micaos.pocket;

import android.content.Context;
import android.net.*;
import android.os.SystemClock;
import java.io.*;
import java.net.*;

/** Short local discovery on the phone's Wi-Fi interface only. A matching
 * response is an address hint, never a credential or a connection state. */
final class LanNetwork {
  final Network network;
  final int here,prefix;
  LanNetwork(Network net,LinkAddress addr){
    network=net;here=LanTls.address(addr.getAddress().getAddress());prefix=addr.getPrefixLength();
  }
  @SuppressWarnings("deprecation")
  static LanNetwork wifi(Context app){
    ConnectivityManager cm=app.getSystemService(ConnectivityManager.class);
    if(cm==null)return null;
    for(Network n:cm.getAllNetworks()){
      NetworkCapabilities caps=cm.getNetworkCapabilities(n);
      if(caps==null || !caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
         caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN) ||
         caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR))continue;
      LinkProperties properties=cm.getLinkProperties(n);
      if(properties==null)continue;
      for(LinkAddress addr:properties.getLinkAddresses()){
        InetAddress ip=addr.getAddress();
        if(ip instanceof Inet4Address && !ip.isLoopbackAddress() && !ip.isAnyLocalAddress() &&
           addr.getPrefixLength()>0 && addr.getPrefixLength()<=30)return new LanNetwork(n,addr);
      }
    }
    return null;
  }
  int find(Context app,java.util.function.BooleanSupplier stop) throws Exception {
    // Listen only. Never send a query or try a cached address on a new LAN.
    // The lock is short-lived and released even when roaming or cancelling.
    android.net.wifi.WifiManager wifi=app.getSystemService(android.net.wifi.WifiManager.class);
    android.net.wifi.WifiManager.MulticastLock lock=wifi.createMulticastLock("Mica:local");
    javax.crypto.Mac mac=LanKey.discovery();
    try(DatagramSocket udp=new DatagramSocket(null)){
      udp.setReuseAddress(true);
      network.bindSocket(udp);
      udp.bind(new InetSocketAddress(LanTls.PORT));
      lock.acquire();
      long until=SystemClock.elapsedRealtime()+6800;
      byte[] answer=new byte[50];
      udp.setSoTimeout(500);
      while(!stop.getAsBoolean() && SystemClock.elapsedRealtime()<until){
        DatagramPacket packet=new DatagramPacket(answer,answer.length);
        try{udp.receive(packet);}catch(SocketTimeoutException timeout){continue;}
        int peer=LanTls.address(packet.getAddress().getAddress());
        if(LanTls.nearby(here,prefix,peer) && LanTls.match(answer,packet.getLength(),peer,mac))return peer;
      }
    }finally{if(lock.isHeld())lock.release();}
    return 0;
  }
  Socket connect(int ip) throws IOException {
    if(!LanTls.nearby(here,prefix,ip))throw new IOException();
    Socket s=network.getSocketFactory().createSocket();
    try{
      s.setTcpNoDelay(true);
      s.connect(new InetSocketAddress(LanTls.ip(ip),LanTls.PORT),1500);
      return s;
    }catch(IOException|RuntimeException e){s.close();throw e;}
  }
}
