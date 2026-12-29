package cat.micaos.pocket;

import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.security.keystore.KeyProtection;
import java.math.BigInteger;
import java.security.*;
import java.security.cert.X509Certificate;
import java.security.spec.ECGenParameterSpec;
import java.util.Date;
import javax.security.auth.x500.X500Principal;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/** Only the leaf is sent over BLE. The signing key stays in AndroidKeyStore. */
final class LanKey {
  private static final String PROVIDER="AndroidKeyStore",ALIAS="mica.pocket.lan.1",BEACON="mica.pocket.beacon.1";
  static synchronized LanTls.Client get(boolean create) throws Exception {
    KeyStore store=KeyStore.getInstance(PROVIDER);
    store.load(null);
    if(!store.containsAlias(ALIAS)){
      if(!create)throw new KeyStoreException();
      KeyPairGenerator generator=KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_EC,PROVIDER);
      generator.initialize(new KeyGenParameterSpec.Builder(ALIAS,
          KeyProperties.PURPOSE_SIGN|KeyProperties.PURPOSE_VERIFY)
          .setAlgorithmParameterSpec(new ECGenParameterSpec("secp256r1"))
          .setCertificateSubject(new X500Principal("CN=Mica Pocket"))
          .setCertificateSerialNumber(new BigInteger(127,new SecureRandom()).setBit(0))
          .setCertificateNotBefore(new Date(0)).setCertificateNotAfter(new Date(4102444799000L))
          .setDigests(KeyProperties.DIGEST_NONE,KeyProperties.DIGEST_SHA256,
              KeyProperties.DIGEST_SHA384,KeyProperties.DIGEST_SHA512).build());
      generator.generateKeyPair();
    }
    X509Certificate leaf=(X509Certificate)store.getCertificate(ALIAS);
    PrivateKey key=(PrivateKey)store.getKey(ALIAS,null);
    if(leaf==null || key==null)throw new KeyStoreException();
    return new LanTls.Client(key,leaf);
  }
  static synchronized void saveBeacon(byte[] key) throws Exception {
    if(key.length!=32)throw new KeyStoreException();
    KeyStore store=KeyStore.getInstance(PROVIDER);
    store.load(null);
    store.setEntry(BEACON,new KeyStore.SecretKeyEntry(new SecretKeySpec(key,"HmacSHA256")),
        new KeyProtection.Builder(KeyProperties.PURPOSE_SIGN|KeyProperties.PURPOSE_VERIFY)
            .setDigests(KeyProperties.DIGEST_SHA256).build());
  }
  static synchronized Mac discovery() throws Exception {
    KeyStore store=KeyStore.getInstance(PROVIDER);
    store.load(null);
    Mac mac=Mac.getInstance("HmacSHA256");
    mac.init(store.getKey(BEACON,null));
    return mac;
  }
  static synchronized void remove(){
    try{
      KeyStore store=KeyStore.getInstance(PROVIDER);
      store.load(null);
      store.deleteEntry(ALIAS);
      store.deleteEntry(BEACON);
    }catch(Exception ignored){}
  }
}
