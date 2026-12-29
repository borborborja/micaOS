package cat.micaos.pocket;

import java.io.*;
import java.nio.ByteBuffer;
import java.security.*;
import java.util.Arrays;
import javax.crypto.*;
import javax.crypto.spec.*;
import static java.nio.charset.StandardCharsets.US_ASCII;

/** Protected Mica archives use an authenticated header and independent 64 KiB
 * GCM records. Keeping each record bounded also bounds Android's decrypt buffer. */
final class BackupCipher {
  private static final byte[] MAGIC="MICA-BK1".getBytes(US_ASCII);
  private static final int CHUNK=65536,HEAD=40;
  static boolean protectedFile(File file)throws IOException{
    try(FileInputStream in=new FileInputStream(file)){
      byte[] magic=new byte[MAGIC.length];
      return in.read(magic)==magic.length&&Arrays.equals(magic,MAGIC);
    }
  }
  static void transform(File from,File to,char[] password,boolean encrypt,long limit)throws IOException{
    boolean success=false;
    byte[] buffer=new byte[CHUNK+16];
    try{
      checkPassword(password,encrypt);
      byte[] header=new byte[HEAD];
      try(DataInputStream in=new DataInputStream(new BufferedInputStream(new FileInputStream(from)));
          FileOutputStream out=new FileOutputStream(to)){
        if(encrypt){
          new SecureRandom().nextBytes(header);
          ByteBuffer.wrap(header).put(MAGIC).position(32);
          ByteBuffer.wrap(header).putLong(32,from.length());
          out.write(header);
        }else in.readFully(header);
        long length=ByteBuffer.wrap(header).getLong(32);
        if(!Arrays.equals(Arrays.copyOfRange(header,0,8),MAGIC)||length<1||length>limit||
           !encrypt&&from.length()!=HEAD+length+((length+CHUNK-1)/CHUNK)*16)throw BackupWire.invalid();
        PBEKeySpec spec=new PBEKeySpec(password,Arrays.copyOfRange(header,8,24),600000,256);
        SecretKeySpec key;
        try{
          byte[] raw=SecretKeyFactory.getInstance("PBKDF2WithHmacSHA256").generateSecret(spec).getEncoded();
          try{key=new SecretKeySpec(raw,"AES");}finally{Arrays.fill(raw,(byte)0);}
        }finally{spec.clearPassword();}
        byte[] iv=Arrays.copyOfRange(header,24,36);
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        for(int i=0;length>0;i++){
          if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
          ByteBuffer.wrap(iv).putInt(8,i);
          int amount=(int)Math.min(length,CHUNK);
          int use=amount+(encrypt?0:16);
          in.readFully(buffer,0,use);
          cipher.init(encrypt?Cipher.ENCRYPT_MODE:Cipher.DECRYPT_MODE,key,new GCMParameterSpec(128,iv));
          cipher.updateAAD(header);
          byte[] block=cipher.doFinal(buffer,0,use);
          try{out.write(block);}finally{Arrays.fill(block,(byte)0);}
          length-=amount;
        }
        if(in.read()!=-1)throw BackupWire.invalid();
        out.getFD().sync();
      }
      success=true;
    }catch(GeneralSecurityException e){
      throw new BackupWire.Problem(encrypt?"No s’ha pogut xifrar la còpia.":"Contrasenya incorrecta o fitxer malmès.");
    }finally{
      if(password!=null)Arrays.fill(password,'\0');
      Arrays.fill(buffer,(byte)0);
      if(!success)to.delete();
    }
  }
  static void checkPassword(char[] password,boolean encrypt)throws IOException{
    if(password==null||password.length<(encrypt?10:1)||password.length>256)
      throw new BackupWire.Problem("Fes servir una contrasenya d’entre 10 i 256 caràcters.");
  }
}
