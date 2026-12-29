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
#ifdef ARDUINO_ARCH_ESP32
// Radio and storage work in loop() can stall for seconds. Wake a dedicated
// task on the other core at finger-up. Keep an internal stack for NVS.
static TaskHandle_t verifier;
static void verifyTask(void *) {
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    gate.process();
  }
}
void prepareVerifier() {
  if(gate.enabled() && !gate.damaged() &&
     xTaskCreatePinnedToCore(verifyTask,"mica_lock",5120,nullptr,3,&verifier,0)!=pdPASS)
    verifier=nullptr;
}
void requestVerification() {
  if(verifier)xTaskNotifyGive(verifier);
}
// The first setup before a reboot and low-memory startup retain the
// synchronous worker. There is only ever one consumer of the gate.
void pollVerifier() {
  if(!verifier)gate.process();
}
#endif
}
