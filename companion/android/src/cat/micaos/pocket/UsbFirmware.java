package cat.micaos.pocket;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.*;
import java.security.spec.X509EncodedKeySpec;
import java.util.*;

/** USB recovery and wireless updates share the signed public firmware.
 * The bootloader and partition table are pinned independently. */
final class UsbFirmware {
  static final String FORMAT="MicaFR02";
  // esp_app_desc_t starts after the ESP image and first segment headers.
  static final int ELF_DIGEST=0x20+144;
  static final int CAPACITY=0x480000,HEADER=132;
  static final int RC15=900015,FIRST_RELEASE=10_000_999,CURRENT=FIRST_RELEASE;
  static final String VERSION=name(CURRENT,0);
  static final String BOOT="a672bb2ca37b0e5fe66fd6481e3e26a9bc14f462f773affbe74a9702ed9cbe57";
  static final String TABLE="cdbd686e8a8049f6bd9b0d59eb427f4c01cd1db466bfdb089dd136380a53ca0e";
  final byte[] image,boot,partitions;
  final String label,sha;
  private UsbFirmware(byte[] image,byte[] boot,byte[] partitions,String label)throws IOException{
    checkImage(image);
    this.image=image;this.boot=boot;this.partitions=partitions;
    this.label=label;sha=hash(image);
  }
  static byte[] read(InputStream source,int limit)throws IOException{
    if(source==null)throw new IOException("No es pot obrir el fitxer.");
    try(InputStream input=source;ByteArrayOutputStream data=new ByteArrayOutputStream()){
      byte[] buffer=new byte[16384];
      int n;
      while((n=input.read(buffer))!=-1){
        if(n==0||data.size()+n>limit)throw new IOException("Mida de fitxer no vàlida.");
        data.write(buffer,0,n);
      }
      return data.toByteArray();
    }
  }
  static int le(byte[] b,int at){
    return (b[at]&255)|((b[at+1]&255)<<8)|((b[at+2]&255)<<16)|(b[at+3]<<24);
  }
  static String hex(byte[] data){
    char[] digits="0123456789abcdef".toCharArray(),out=new char[data.length*2];
    for(int i=0;i<data.length;i++){out[i*2]=digits[(data[i]&255)>>4];out[i*2+1]=digits[data[i]&15];}
    return new String(out);
  }
  static MessageDigest digest(String name){
    try{return MessageDigest.getInstance(name);}
    catch(NoSuchAlgorithmException e){throw new IllegalStateException(e);}
  }
  static String hash(byte[] data){return hex(digest("SHA-256").digest(data));}
  private static void checkImage(byte[] b)throws IOException{
    if(b.length<64||b.length>CAPACITY||(b[0]&255)!=0xe9||(b[3]&0xf0)!=0x50||
        b[12]!=9||b[13]!=0||b[23]!=1)throw new IOException("La imatge no correspon a l’ESP32-S3 de 32 MB.");
    MessageDigest sha=digest("SHA-256");sha.update(b,0,b.length-32);
    if(!MessageDigest.isEqual(sha.digest(),Arrays.copyOfRange(b,b.length-32,b.length)))
      throw new IOException("La imatge està malmesa.");
  }
  static UsbFirmware bundled(byte[] image,byte[] boot,byte[] table,Properties metadata)throws IOException{
    String version=metadata.getProperty("version","");
    if(!FORMAT.equals(metadata.getProperty("format")) || image.length<ELF_DIGEST+32 || le(image,32)!=0xabcd5432 ||
        !VERSION.equals(version)||!String.valueOf(CURRENT).equals(metadata.getProperty("revision"))||
        !hash(image).equals(metadata.getProperty("sha256"))||
        !hash(boot).equals(BOOT)||!hash(table).equals(TABLE))
      throw new IOException("El firmware inclòs a Pocket no és vàlid.");
    return new UsbFirmware(image,boot,table,version);
  }
  static String name(int revision,int beta){
    int v=revision/1000;
    return v/10000+"."+v/100%100+"."+v%100+(revision%1000==999?"":"-rc"+revision%1000)
      +(beta>0?" · beta "+beta:"");
  }
  static void verify(byte[] blob,int length,byte[] key)throws IOException{
    final String error="Cal un paquet .mica signat per micaOS per a la Waveshare 1.75C.";
    if(blob.length<HEADER||length<256||length>CAPACITY||le(blob,12)!=length||
       !new String(blob,0,12,StandardCharsets.US_ASCII).equals("MICA-S3-175C")||
       !new String(blob,48,4,StandardCharsets.US_ASCII).equals("SIG2"))
      throw new IOException(error);
    int revision=le(blob,52),n=le(blob,56);
    if(n<8||n>72||revision<FIRST_RELEASE||revision>=1000000000||revision%1000==0)throw new IOException(error);
    for(int i=60+n;i<HEADER;i++)if(blob[i]!=0)throw new IOException(error);
    try{
      Signature signature=Signature.getInstance("SHA256withECDSA");
      PublicKey pub=KeyFactory.getInstance("EC").generatePublic(new X509EncodedKeySpec(key));
      signature.initVerify(pub);signature.update(blob,0,56);
      if(!signature.verify(blob,60,n))throw new IOException(error);
    }catch(GeneralSecurityException e){throw new IOException(error,e);}
  }
  static UsbFirmware release(byte[] blob,byte[] key)throws IOException{
    verify(blob,blob.length-HEADER,key);
    byte[] image=Arrays.copyOfRange(blob,HEADER,blob.length);
    if(!MessageDigest.isEqual(digest("SHA-256").digest(image),Arrays.copyOfRange(blob,16,48)))
      throw new IOException("El firmware no coincideix amb la signatura.");
    return new UsbFirmware(image,null,null,name(le(blob,52),0)+" · Signat");
  }
}
