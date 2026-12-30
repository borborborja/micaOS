#include "conversation.h"
#ifdef ARDUINO_ARCH_ESP32
#include <Arduino.h>
#include <sodium.h>
#include <LittleFS.h>
#include <Preferences.h>
#include "recordings.h"

namespace Mica::Conversation {
namespace {
constexpr char path[]="/.mica-chat",temp[]="/.mica-chat-new";
constexpr size_t prefix=crypto_secretbox_NONCEBYTES+crypto_secretbox_MACBYTES;
constexpr size_t capacity=prefix+Archive::capacity;
uint8_t key[crypto_secretbox_KEYBYTES];
std::atomic<int> request{-1},displayRequest{-1};
uint32_t retry;
bool loading;

bool remember(bool keep){
  Preferences prefs;
  if(!prefs.begin("mica-chat",false))return false;
  bool ok;
  if(keep){
    randombytes_buf(key,sizeof(key));
    ok=prefs.putBytes("local",key,sizeof(key))==sizeof(key);
    if(!ok)sodium_memzero(key,sizeof(key));
  }else{
    ok=!prefs.isKey("local") || prefs.remove("local");
    if(ok)sodium_memzero(key,sizeof(key));
  }
  prefs.end();
  return ok;
}
bool removeIfPresent(const char *file){return !LittleFS.exists(file)||LittleFS.remove(file);}
bool restore(uint8_t *buffer){
  if(!LittleFS.exists(path))return true;
  auto f=LittleFS.open(path,FILE_READ);
  size_t n=f?f.size():0;
  if(n<=prefix || n>capacity || f.read(buffer,n)!=n)return false;
  f.close();
  // secretbox supports overlapping buffers. The key stays in NVS and is
  // excluded, like this local file, from portable exports and diagnostics.
  return crypto_secretbox_open_easy(buffer+prefix,buffer+crypto_secretbox_NONCEBYTES,
    n-crypto_secretbox_NONCEBYTES,buffer,key)==0 && journal.restore(buffer+prefix,n-prefix);
}
bool save(uint8_t *buffer){
  uint32_t version;
  size_t size=journal.save(buffer+prefix,version);
  if(!size)return false;
  if(size==Archive::empty){
    if(!removeIfPresent(path))return false;
  }else{
    if(recordings_free_bytes()<prefix+size)return false;
    randombytes_buf(buffer,crypto_secretbox_NONCEBYTES);
    if(crypto_secretbox_easy(buffer+crypto_secretbox_NONCEBYTES,buffer+prefix,size,buffer,key))return false;
    auto f=LittleFS.open(temp,FILE_WRITE);
    if(!f)return false;
    const bool written=f.write(buffer,size+prefix)==size+prefix && !f.getWriteError();
    f.close();
    if(!written || !LittleFS.rename(temp,path)){removeIfPresent(temp);return false;}
  }
  journal.saved(version);
  return true;
}
bool work(int next){
  if(next==int(Retention::Temporary)){
    if(!remember(false))return false;
    retention=Retention::Temporary;loading=false;
    const bool removed=removeIfPresent(temp) && removeIfPresent(path);
    return removed;
  }
  if(next==int(Retention::Permanent) && retention!=Retention::Permanent){
    if(!removeIfPresent(temp) || !removeIfPresent(path) || !remember(true))return false;
    retention=Retention::Permanent;loading=false;
  }
  auto *buffer=static_cast<uint8_t *>(ps_malloc(capacity));
  if(!buffer)return false;
  bool ok;
  if(loading){
    removeIfPresent(temp);
    ok=restore(buffer);
    loading=false;
  }else ok=save(buffer);
  sodium_memzero(buffer,capacity);free(buffer);
  return ok;
}
}
void begin(){
  if(!journal.begin(ps_malloc(journal.bytes())) || sodium_init()<0){storageError=true;return;}
  Preferences prefs;
  if(!prefs.begin("mica-chat",true))return;
  lastOnly=prefs.getBool("lastOnly",false);
  if(prefs.isKey("local")){
    if(prefs.getBytesLength("local")==sizeof(key)&&prefs.getBytes("local",key,sizeof(key))==sizeof(key)){
      retention=Retention::Permanent;loading=true;
    }else storageError=true;
  }
  prefs.end();
}
void choose(Retention next){
  if(!journal.available() || saving.exchange(true))return;
  request=int(next);
}
void compact(bool on){
  lastOnly=on;displayRequest=on?1:0;
}
void poll(){
  const int display=displayRequest.exchange(-1);
  if(display>=0){
    Preferences prefs;
    if(prefs.begin("mica-chat",false)){
      viewError=!prefs.putBool("lastOnly",display!=0);
      prefs.end();
    }else viewError=true;
  }
  if(!journal.available())return;
  const auto pending=request.load();
  if(pending<0 && !loading && (retention!=Retention::Permanent || !journal.changed()))return;
  if(pending<0 && retry && int32_t(millis()-retry)<0)return;
  // Do not race recorder playback, file restoration or a Studio install.
  if(!recordings_lock_files())return;
  const bool ok=work(pending);
  recordings_unlock_files(true);
  retry=ok?0:millis()+10000;
  storageError=!ok;
  if(pending>=0){request=-1;saving=false;}
}
}
#endif
