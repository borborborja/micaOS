package cat.micaos.pocket;

import java.io.*;
import java.security.*;
import java.util.*;
import static cat.micaos.pocket.BackupWire.*;
import static cat.micaos.pocket.UsbFirmware.*;

/** A signed envelope sent over the bonded link. The phone cannot choose the
 * boot slot or format storage. The wrist requires a fresh vote after hashing. */
final class UpdateWire {
  static final class Version {
    final int base,beta;
    final boolean charged;
    Version(int base,int beta,boolean charged){
      this.base=base;this.beta=beta;this.charged=charged;
    }
    String title(){return name(base,beta);}
    // RC15 used a separate beta counter. Official releases report zero
    // there, even though they include the features from every Pocket beta.
    boolean supports(int firstBeta){
      return base>=FIRST_RELEASE||base==RC15&&beta>=firstBeta;
    }
    boolean pocketAvailable(){return base<CURRENT&&supports(1);}
    boolean pocketOtaAvailable(){return pocketAvailable()&&supports(8);}
  }
  static Version announcement(String payload){
    if(!payload.matches("3[1-9][0-9]{0,8}[.]([1-9][0-9]{0,7}|0)"))return null;
    int dot=payload.indexOf('.');
    int base=Integer.parseInt(payload.substring(1,dot)),beta=Integer.parseInt(payload.substring(dot+1));
    if(base%1000==0)return null;
    // Informational only. The send path always requests live version and power.
    return new Version(base,beta,false);
  }
  static Version installed(BackupWire wire)throws IOException{
    byte[] data=wire.command('V');
    if(data.length!=REPLY+9||get(data,REPLY)<1||get(data,REPLY)>=1000000000||get(data,REPLY)%1000==0||
        get(data,REPLY+4)<0||(data[REPLY+8]&~1)!=0)
      throw new Problem("El rellotge ha enviat una versió desconeguda. Comprova l’enllaç.");
    return new Version(get(data,REPLY),get(data,REPLY+4),data[REPLY+8]==1);
  }
  final byte[] header,image;
  final Version version;
  final String shortHash;
  private UpdateWire(byte[] proof,byte[] image,byte[] key)throws IOException{
    if(proof.length!=UsbFirmware.HEADER)throw new IOException();
    UsbFirmware.verify(proof,image.length,key);
    byte[] sha=digest("SHA-256").digest(image);
    if(!MessageDigest.isEqual(sha,Arrays.copyOfRange(proof,16,48)))throw new IOException();
    this.image=image;header=proof;
    version=new Version(le(proof,52),0,true);
    shortHash=hex(sha).substring(0,8);
  }
  static UpdateWire bundled(UsbFirmware data,byte[] proof,byte[] key)throws IOException{
    if(data.boot==null||proof.length!=UsbFirmware.HEADER||le(proof,52)!=CURRENT)throw new IOException();
    return new UpdateWire(proof,data.image,key);
  }
  static UpdateWire release(byte[] blob,byte[] key)throws IOException{
    UsbFirmware checked=UsbFirmware.release(blob,key);
    return new UpdateWire(Arrays.copyOfRange(blob,0,UsbFirmware.HEADER),checked.image,key);
  }
  boolean newer(Version current){
    return version.base>current.base&&(current.base%1000!=999||version.base%1000==999);
  }
  void send(BackupWire wire,Version previous)throws IOException{
    Version current=installed(wire);
    if(previous==null||current.base!=previous.base||current.beta!=previous.beta||!newer(current))
      throw new Problem("La versió o el rellotge han canviat. Torna a comprovar si hi ha actualitzacions.");
    if(!current.charged)throw new Problem("Carrega la Mica fins al 35 % o connecta-la al carregador.");
    String code=wire.digits()+" · SHA-256 "+shortHash;
    wire.progress.update("Comprova el codi "+code+" a la Mica i toca «Permet».",-1);
    byte[] pending=wire.command('U',header,header.length);
    if(pending[BackupWire.HEADER]!=1)throw new Problem("Cal autoritzar l’actualització a la Mica.");
    wire.consent(pending);
    int part=wire.port.cable()?USB_WRITE:BLE_WRITE;
    byte[] block=new byte[part];
    int last=-1;
    for(int i=0;i<image.length;){
      int n=Math.min(part,image.length-i);
      System.arraycopy(image,i,block,0,n);
      byte[] reply=wire.command('D',block,n);
      if(reply.length!=REPLY||reply[BackupWire.HEADER]!=0)throw new Problem("S’ha interromput l’actualització.");
      i+=n;
      int percent=i*100/image.length;
      if(percent>last){
        wire.progress.update("Enviant micaOS · Mantén Pocket obert",percent);
        last=percent;
      }
    }
    wire.progress.update("La Mica està verificant la signatura i el contingut…",-1);
    byte[] staged=wire.command('F');
    if(staged[BackupWire.HEADER]!=1)throw new Problem("No s’ha pogut verificar l’actualització.");
    wire.progress.update("Comprova "+code+" i toca «Reinicia» al rellotge per acabar.",-1);
    wire.consent(staged);
    wire.committed();
  }
}
