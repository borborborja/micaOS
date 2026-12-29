package cat.micaos.pocket;

import java.io.*;
import java.net.*;
import java.security.*;
import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.Arrays;
import javax.net.ssl.*;
import javax.crypto.Mac;

/** Each socket has a single permitted watch leaf and a single Pocket identity.
 * No system CA, user-installed CA, hostname or unverified UDP response can
 * select a different watch. Do not share sessions between enrollments. */
final class LanTls {
  static final int PORT=41482;
  static byte[] pin(X509Certificate certificate) throws GeneralSecurityException {
    return MessageDigest.getInstance("SHA-256").digest(certificate.getEncoded());
  }
  static final class Client extends X509ExtendedKeyManager {
    final PrivateKey key;
    final X509Certificate leaf;
    Client(PrivateKey key,X509Certificate leaf){this.key=key;this.leaf=leaf;}
    @Override public String chooseClientAlias(String[] types,Principal[] issuers,Socket socket){
      for(String type:types)if("EC".equals(type))return "pocket";
      return null;
    }
    @Override public String chooseServerAlias(String type,Principal[] issuers,Socket socket){return null;}
    @Override public String[] getClientAliases(String type,Principal[] issuers){
      return "EC".equals(type)?new String[]{"pocket"}:null;
    }
    @Override public String[] getServerAliases(String type,Principal[] issuers){return null;}
    @Override public X509Certificate[] getCertificateChain(String alias){
      return "pocket".equals(alias)?new X509Certificate[]{leaf}:null;
    }
    @Override public PrivateKey getPrivateKey(String alias){return "pocket".equals(alias)?key:null;}
  }
  private static final class Watch implements X509TrustManager {
    final byte[] expected;
    Watch(byte[] expected){this.expected=expected.clone();}
    @Override public X509Certificate[] getAcceptedIssuers(){return new X509Certificate[0];}
    @Override public void checkClientTrusted(X509Certificate[] chain,String auth) throws CertificateException {
      throw new CertificateException();
    }
    @Override public void checkServerTrusted(X509Certificate[] chain,String auth) throws CertificateException {
      if(chain==null || chain.length!=1 || expected.length!=32)throw new CertificateException();
      chain[0].checkValidity();
      try{
        if(!MessageDigest.isEqual(expected,pin(chain[0])))throw new CertificateException();
      }catch(GeneralSecurityException error){throw new CertificateException(error);}
    }
  }
  static SSLSocket connect(Socket socket,Client id,byte[] expected) throws IOException,GeneralSecurityException {
    SSLContext ctx=SSLContext.getInstance("TLS");
    ctx.init(new KeyManager[]{id},new TrustManager[]{new Watch(expected)},null);
    SSLSocket tls=(SSLSocket)ctx.getSocketFactory().createSocket(
        socket,socket.getInetAddress().getHostAddress(),socket.getPort(),true);
    tls.setEnabledProtocols(new String[]{"TLSv1.2"});
    tls.setEnabledCipherSuites(new String[]{"TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"});
    tls.setSoTimeout(8500);
    tls.startHandshake();
    return tls;
  }
  // IPv4 addresses are in network byte order. No default gateway, relay,
  // user-supplied host, DNS lookup or cellular fallback.
  static int address(byte[] a){
    if(a==null || a.length!=4)return 0;
    return (a[0]<<24)|((a[1]&255)<<16)|((a[2]&255)<<8)|(a[3]&255);
  }
  static InetAddress ip(int a) throws UnknownHostException {
    return InetAddress.getByAddress(new byte[]{(byte)(a>>>24),(byte)(a>>>16),(byte)(a>>>8),(byte)a});
  }
  static boolean nearby(int here,int prefix,int peer){
    if(prefix<=0 || prefix>30 || peer==here)return false;
    int mask=-1<<(32-prefix),host=peer&~mask,first=peer>>>24;
    return first>0 && first!=127 && first<224 && (peer&mask)==(here&mask) && host!=0 && host!=~mask;
  }
  static boolean match(byte[] reply,int len,int host,Mac mac){
    if(len!=49 || reply.length<len || reply[0]!='M' || reply[1]!='i' || reply[2]!='c' ||
       reply[3]!='a' || reply[4]!='!' || address(Arrays.copyOfRange(reply,5,9))!=host)return false;
    mac.update(reply,0,17);
    return MessageDigest.isEqual(Arrays.copyOfRange(reply,17,49),mac.doFinal());
  }
  static byte[] frame(char kind,byte[] body) throws IOException {
    if(body.length>247)throw new IOException();
    byte[] packet=new byte[body.length+2];
    packet[0]=(byte)kind;packet[1]=(byte)body.length;
    System.arraycopy(body,0,packet,2,body.length);
    return packet;
  }
  static byte[] read(DataInputStream in) throws IOException {
    int kind=in.readUnsignedByte(),n=in.readUnsignedByte();
    if(kind=='N'?n<1 || n>247:n!=1 || (kind!='A' && kind!='R' && kind!='G' && kind!='P'))
      throw new IOException();
    byte[] packet=new byte[n+1];
    packet[0]=(byte)kind;
    in.readFully(packet,1,n);
    return packet;
  }
  static byte[] enrollment(byte[] der,int min,int offset){
    if(min<0||min>100||der.length==0||der.length>512||offset<0||offset>=der.length)
      throw new IllegalArgumentException();
    int n=Math.min(165,der.length-offset);
    byte[] frame=Arrays.copyOf(new byte[]{'&','+',(byte)min,(byte)der.length,(byte)(der.length>>8),
        (byte)offset,(byte)(offset>>8)},n+7);
    System.arraycopy(der,offset,frame,7,n);
    return frame;
  }
}
