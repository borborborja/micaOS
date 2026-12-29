// Only copied to build/qemu/sim; this file never goes in the release build.
// Keep the two cores, task scheduling, the renderer and all app code real.
// Replace only peripherals unavailable in Espressif QEMU.
#include "halo_internal.h"
#include "halo_output.h"
#include <esp_rom_sys.h>
#include <atomic>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <freertos/task.h>

namespace {
uint16_t *buffers[2];
int sending = 0;
int volume = 0;
std::atomic<bool> mic{false};
static constexpr uint32_t period = 16667;
}
bool hd_begin(uint32_t, int count, uint8_t) {
  if (count != 2) return false;
  for (auto &p:buffers) {
    p=static_cast<uint16_t *>(heap_caps_aligned_alloc(16,HALO_ROWS*HALO_W*2,MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (!p) return false;
  }
  return true;
}
uint16_t *panelForTesting;
uint16_t *hd_buffer() { return buffers[sending]; }
void hd_send(int x,int y,int w,int h) {
  if (x<0 || y<0 || w<=0 || h<=0 || x+w>HALO_W || y+h>HALO_H || h>HALO_ROWS)
    esp_rom_printf("MICA FAIL display bounds %d %d %d %d\n",x,y,w,h);
  else if(panelForTesting)
    for(int row=0;row<h;++row)
      memcpy(panelForTesting+(y+row)*HALO_W+x,buffers[sending]+row*w,sizeof(uint16_t)*w);
  sending^=1;
}
void hd_wait_idle() {}
uint32_t hd_te_count(){ return esp_timer_get_time()/period; }
uint32_t hd_te_rise(){return hd_te_count()*period;}
uint32_t hd_te_period(){return period;}
uint32_t hd_te_blank(){return 780;}
bool hd_wait_te(uint32_t count,uint32_t timeout) {
  uint32_t start=millis();
  do {
    vTaskDelay(pdMS_TO_TICKS(1));
    if (int32_t(hd_te_count()-count)>=0) return true;
  } while (millis()-start<timeout);
  return false;
}
void hd_te_snapshot(uint32_t *count,uint32_t *rise) { *count=hd_te_count(); *rise=period * (*count); }
void hd_set_brightness(uint8_t) {}
void hd_set_power(bool) {}
int hd_buffers(){return 2;}
void hd_state(int *fly,int *jobs,int *free) { *fly=-1; *jobs=0; *free=2; }
void hd_regs(char *out,int n){ snprintf(out,n,"SIM"); }
void ht_bus_lock(){}
void ht_bus_unlock(){}
void ht_kick(){}
// A failed touch-controller probe is our injected OTA fault.
#include <esp_ota_ops.h>
bool ht_begin(){
  const auto *app=esp_ota_get_running_partition();
  char test[8]={};
  return app && (esp_partition_read(app,app->size-8,test,8)!=ESP_OK || memcmp(test,"OTAtouch",8));
}
HaloInputs halo_inputs(){return {true,true,true,0};}
bool halo_power_off(){return false;}
bool onlineLowBattery=false;
HaloBattery halo_battery(){
  if(onlineLowBattery)return {true,true,false,false,20,3660};
  return {true,true,true,false,77,3950};
}
// Injected by the frame task, read one sample at a time by Halo's real
// finger recognizer. Keeping one sample intentionally yields zero velocity.
static int16_t testX=-1,testY=-1;
void simulatedContact(int x,int y){testX=x;testY=y;}
int halo_touch_samples(HaloTouchSample *out,int capacity){
  if(capacity<=0 || testX<0)return 0;
  out[0]={testX,testY,uint32_t(esp_timer_get_time())};
  return 1;
}
// GPIO0 is active low. Model the pull-up that is absent in the VM.
// The debouncer and gesture state machine run unchanged on the frame task.
int simulatedBootLevel=1;
uint8_t simulatedPwr=0,simulatedWake=0;
uint8_t halo_pwr_event(){const auto e=simulatedPwr;simulatedPwr=0;return e;}
bool halo_i2c_write(HaloI2c,uint8_t,uint8_t){return true;}
bool halo_i2c_read(HaloI2c,uint8_t,uint8_t *v,int n){memset(v,0,n);return true;}
HaloI2c ht_i2c_device(uint8_t addr){return reinterpret_cast<HaloI2c>(uintptr_t(addr));}
HaloI2c halo_i2c(uint8_t addr){return ht_i2c_device(addr);}
bool halo_motion_begin(int){return true;}
bool halo_wake_on_raise(bool){return true;}
bool hp_sampling_motion(){return false;}
uint32_t halo_motion_count(){return 0;}
void halo_sleep(uint32_t){}
void halo_resume(){}
uint8_t halo_woke(){const auto w=simulatedWake;simulatedWake=0;return w;}
bool halo_asleep(){return false;}
void halo_sleep_on_usb(bool){}
void halo_stay_awake(bool){}
void hp_frame_end(){}
static HaloAudioFill audioCallback;
std::atomic<bool> simulatedOutputFailure{false},simulatedOutputSignal{false};
std::atomic<uint32_t> simulatedOutputFrames{0};
bool simulateAudioPressure=false;
std::atomic<bool> simulateNoOutput{false};
std::atomic<bool> simulateNoClock{false};
static void samplesSink(void *) {
  int16_t output[256],stereo[512];
  while (true) {
    auto filled=audioCallback(output,256);
    if (filled<0 || filled>256) esp_rom_printf("MICA FAIL audio bounds\n");
    if (filled>0) {
      auto fault=HaloOutput::send(stereo,output,filled,[&](const uint8_t *,size_t bytes,size_t &written){
        if (simulatedOutputFailure) return false;
        if (HaloOutput::pending) {
          for(int i=0;i<256;++i) {
            if (stereo[2*i]!=stereo[2*i+1] || (i>=filled && stereo[2*i]))
              esp_rom_printf("MICA FAIL stereo output\n");
            if (stereo[2*i]) simulatedOutputSignal=true;
          }
          simulatedOutputFrames+=filled;
        }
        written=bytes;
        return true;
      });
      HaloOutput::complete(filled,fault);
    }
    vTaskDelay(pdMS_TO_TICKS(11));
  }
}
bool halo_audio_begin(HaloAudioFill callback,int hz,bool duplex) {
  if(simulateNoOutput){HaloOutput::lastInit=HaloOutput::Init::CodecMissing;return false;}
  if (!duplex || hz!=24000) return false;
  // Simulate the same duplex rings as the board, plus driver bookkeeping.
  // In the recorder scenario hold back RAM to model BLE + node pressure.
  constexpr auto caps=MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL;
  static void *reserve[160];
  int blocks=0;
  while (simulateAudioPressure && blocks<160 && heap_caps_get_free_size(caps)>25*1024) {
    if(!(reserve[blocks]=heap_caps_malloc(1024,caps)))break;
    ++blocks;
  }
  auto available=heap_caps_get_free_size(caps);
  static void *dma[2*HaloOutput::duplexBlocks],*driver;
  driver=heap_caps_malloc(3072,caps);
  bool ok=driver && callback;
  for(auto &p:dma) {
    p=heap_caps_malloc(4*HaloOutput::blockFrames,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    if(!p)ok=false;
  }
  audioCallback=callback;
  ok=ok && xTaskCreatePinnedToCore(samplesSink,"audio-output",4096,nullptr,5,nullptr,0)==pdPASS;
  if(simulateAudioPressure){
    if(!ok || available>25*1024)esp_rom_printf("MICA FAIL audio pressure\n");
    else esp_rom_printf("MICA SIM audio started under pressure available=%u remaining=%u\n",
                        unsigned(available),unsigned(heap_caps_get_free_size(caps)));
  }
  while(blocks)free(reserve[--blocks]);
  return ok;
}
static void *micDma[HaloOutput::duplexBlocks];
void halo_capture_end(){
  for(auto &p:micDma){free(p);p=nullptr;}
}
bool halo_capture_begin(int hz){
  if(hz!=24000 || mic || micDma[0])return false;
  for(auto &p:micDma){
    p=heap_caps_malloc(4*HaloOutput::blockFrames,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    if(!p){halo_capture_end();return false;}
  }
  return true;
}
bool simulatedMicEnabled(){return mic.load();}
bool halo_audio_input(bool value){mic=value;return true;}
int halo_audio_read(int16_t *stereo,size_t n,uint32_t) {
  if (!mic || !n) return 0;
  if(simulateNoClock){vTaskDelay(pdMS_TO_TICKS(40));return 0;}
  static uint32_t sample=0;
  vTaskDelay(pdMS_TO_TICKS(n*1000/24000));
  for (size_t i=0;i<n;++i) {
    int t=(sample++%60);
    stereo[2*i]=stereo[2*i+1]=(t<30?t:60-t)*500-7500;
  }
  return int(n);
}
void halo_audio_volume(int v){volume=v;}
int halo_audio_get_volume(){return volume;}
