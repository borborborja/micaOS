#include <Arduino.h>
#include <Preferences.h>
#include <esp_random.h>
#include "pin_kdf.h"

namespace Mica::Screen {
static Preferences prefs;
Read load(Entry &data) {
  if(!prefs.begin("mica-pin",false))return Damaged;
  if(!prefs.isKey("screen"))return Absent;
  return prefs.getBytesLength("screen")==sizeof(data) &&
         prefs.getBytes("screen",&data,sizeof(data))==sizeof(data)?Loaded:Damaged;
}
bool persist(const Entry *data) {
  if(!data)return prefs.remove("screen");
  return prefs.putBytes("screen",data,sizeof(*data))==sizeof(*data);
}
uint32_t clockMs(){return millis();}
void randomSalt(Salt &salt){esp_fill_random(salt,sizeof(salt));}
bool derive(const Digits &pin,const Salt &salt,Digest &key){return kdf(pin,salt,key);}
}
