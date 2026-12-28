package cat.micaos.pocket;

import android.hardware.usb.*;
import android.os.SystemClock;
import java.io.IOException;

/** CDC-ACM pair on the ESP32-S3 native USB Serial/JTAG interface only. */
final class UsbPort implements EspUsb.Port {
  private final UsbDeviceConnection connection;
  private final UsbManager manager;
  private final UsbDevice device;
  private UsbEndpoint in,out;
  private UsbInterface control,data;
  private boolean ctrlClaimed,dataClaimed;
  static boolean supported(UsbDevice d){return d!=null&&d.getVendorId()==0x303a&&d.getProductId()==0x1001;}
  static UsbDevice find(UsbManager manager)throws IOException{
    UsbDevice found=null;
    if(manager!=null)for(UsbDevice d:manager.getDeviceList().values())if(supported(d)){
      if(found!=null)throw new IOException("Deixa connectada una sola placa.");
      found=d;
    }
    if(found==null)throw new IOException("No es detecta la Mica. Revisa el cable de dades i activa OTG si el mòbil ho demana.");
    return found;
  }
  UsbPort(UsbManager manager,UsbDevice device)throws IOException{
    this.manager=manager;this.device=device;
    if(!supported(device)||!manager.hasPermission(device))throw new IOException("Falta el permís USB.");
    for(int i=0;i<device.getInterfaceCount();i++){
      UsbInterface iface=device.getInterface(i);
      if(iface.getInterfaceClass()==UsbConstants.USB_CLASS_COMM && iface.getInterfaceSubclass()==2)control=iface;
      if(iface.getInterfaceClass()!=UsbConstants.USB_CLASS_CDC_DATA)continue;
      data=iface;
      for(int k=0;k<iface.getEndpointCount();k++){
        UsbEndpoint e=iface.getEndpoint(k);
        if(e.getType()!=UsbConstants.USB_ENDPOINT_XFER_BULK)continue;
        if(e.getDirection()==UsbConstants.USB_DIR_IN)in=e;else out=e;
      }
    }
    if(control==null||data==null||in==null||out==null||data.getId()!=control.getId()+1)
      throw new IOException("No hi ha un port sèrie USB compatible.");
    connection=manager.openDevice(device);
    if(connection==null)throw new IOException("No s’ha pogut obrir el port USB.");
    try{
      ctrlClaimed=connection.claimInterface(control,true);
      dataClaimed=connection.claimInterface(data,true);
      if(!ctrlClaimed||!dataClaimed)throw new IOException("Port ocupat. Tanca les altres aplicacions USB.");
      byte[] baud={0,(byte)0xc2,1,0,0,0,8};
      if(connection.controlTransfer(0x21,0x20,0,control.getId(),baud,baud.length,1500)!=baud.length)
        throw new IOException("El port no admet el mode sèrie.");
    }catch(IOException|RuntimeException e){close();throw e;}
  }
  @Override public void lines(int bits)throws IOException{
    if(connection.controlTransfer(0x21,0x22,bits,control.getId(),null,0,2000)!=0)
      throw new IOException("No es pot iniciar el mode BOOT. Reconnecta el cable.");
  }
  @Override public void pause(int ms){SystemClock.sleep(ms);}
  @Override public int read(byte[] dst,int timeout)throws IOException{
    int n=connection.bulkTransfer(in,dst,Math.min(dst.length,in.getMaxPacketSize()),timeout);
    if(n<0 && !manager.hasPermission(device))throw new IOException("S’ha desconnectat el cable USB.");
    return n;
  }
  @Override public void write(byte[] packet)throws IOException{
    for(int pos=0;pos<packet.length;){
      int n=connection.bulkTransfer(out,packet,pos,packet.length-pos,5000);
      if(n<=0)throw new IOException("S’ha interromput l’enviament USB.");
      pos+=n;
    }
  }
  @Override public void close(){
    try{
      if(dataClaimed)connection.releaseInterface(data);
      if(ctrlClaimed)connection.releaseInterface(control);
    }finally{connection.close();}
  }
}
