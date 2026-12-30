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
static std::atomic<TaskHandle_t> verifier{nullptr};
static bool attempted;
static void verifyTask(void *) {
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    gate.process();
  }
}
void prepareVerifier() {
  // Only loop() and setup() create the worker. Requests from the frame
  // task might arrive during creation, so publish the handle before the
  // initial wake-up. A failed allocation keeps the single loop consumer.
  if(attempted || !gate.enabled() || gate.damaged())return;
  attempted=true;
  TaskHandle_t task=nullptr;
  if(xTaskCreatePinnedToCore(verifyTask,"mica_lock",5120,nullptr,3,&task,0)==pdPASS){
    verifier=task;
    xTaskNotifyGive(task);
  }
}
void requestVerification() {
  if(auto task=verifier.load())xTaskNotifyGive(task);
}
// Activating a PIN or pattern for the first time should not require a reboot.
void pollVerifier() {
  if(verifier.load())return;
  gate.process();
  if(!attempted && gate.enabled())prepareVerifier();
}
#endif
}
