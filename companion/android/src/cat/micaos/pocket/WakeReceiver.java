package cat.micaos.pocket;

import android.content.*;

/** Only our immutable actions or system changes. Never initiates Bluetooth. */
public final class WakeReceiver extends BroadcastReceiver {
  @Override public void onReceive(Context c,Intent i){WakeAlarms.broadcast(c,i);}
}
