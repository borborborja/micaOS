#include "watch_audio.h"
#include <halo_output.h>
#include <esp_heap_caps.h>
#include "diagnosis.h"
#include "recordings.h"

#include <freertos/semphr.h>

namespace {
SemaphoreHandle_t audio_lock;
SemaphoreHandle_t speaker_lock;
HaloAudioFill music_fill;
HaloAudioFill speaker_owner;
bool audio_ready;
HaloI2c microphone;
bool microphone_running;
int32_t dc[2];

void logHeap() {
  const auto flags=MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL;
  MDiag::record(MDiag::AudioHeap,heap_caps_get_free_size(flags));
  MDiag::record(MDiag::AudioLargest,heap_caps_get_largest_free_block(flags));
}

int audio_fill(int16_t *output, int samples) {
  if (xSemaphoreTake(speaker_lock, 0) != pdTRUE) return 0;
  const HaloAudioFill fill = speaker_owner ? speaker_owner : music_fill;
  const int count = fill ? fill(output, samples) : 0;
  xSemaphoreGive(speaker_lock);
  return count;
}

struct CodecRegister { uint8_t address, value; };

bool start_microphone() {
  // Waveshare 1.75C schematic: MIC1/MIC2 on ADC1/ADC2, SDOUT1 to GPIO10.
  // The clock values follow Espressif's ES7210 24 kHz / 12.288 MHz coefficient table.
  static constexpr CodecRegister setup[] = {
    {0x00, 0xff}, {0x00, 0x41}, {0x01, 0x3f}, // Reset, gate ADC clocks while configuring
    {0x09, 0x30}, {0x0a, 0x30},               // Startup settle times
    {0x02, 0x81}, {0x04, 0x02}, {0x05, 0x00}, {0x07, 0x20}, // 512·fs MCLK, 32× oversampling
    {0x08, 0x10}, {0x11, 0x60}, {0x12, 0x00}, // Slave, 16-bit Philips stereo, ADC1/2 on SDOUT1
    {0x16, 0x00},                             // Same fixed gain on both channels
    {0x40, 0x43}, {0x41, 0x70},               // Analog supply and microphone bias
    {0x43, 0x19}, {0x44, 0x19},               // Enable both preamps at 27 dB
    {0x45, 0x00}, {0x46, 0x00},
    {0x47, 0x08}, {0x48, 0x08}, {0x49, 0xff}, {0x4a, 0xff},
    {0x4b, 0x00}, {0x4c, 0xff},               // Power ADC1/2 only
    {0x01, 0x34}, {0x06, 0x00}, {0x00, 0x71}, {0x00, 0x41},
  };
  for (const auto &reg : setup) {
    if (!halo_i2c_write(microphone, reg.address, reg.value)) return false;
  }
  return true;
}

// In simplex the ADC gets BCLK/WS only once RX is running. Count clocked
// frames instead of sleeping with the bus off or overflowing the DMA ring.
// In duplex TX already supplies the clocks while the ADC settles.
bool prime_input(bool duplex) {
  int16_t scratch[2 * 128];
  unsigned remaining=duplex?128:WATCH_AUDIO_RATE*80/1000;
  const uint32_t start=millis();
  while(remaining && millis()-start<225) {
    const unsigned ask=remaining<128?remaining:128;
    const int n=halo_audio_read(scratch,ask,40);
    if(n==HALO_AUDIO_OVERRUN)continue;
    if(n<0 || unsigned(n)>ask)return false;
    if(!n){vTaskDelay(1);continue;}
    remaining-=unsigned(n);
  }
  return remaining==0;
}

void power_down_microphone() {
  if (!microphone) return;
  halo_i2c_write(microphone, 0x47, 0xff);
  halo_i2c_write(microphone, 0x48, 0xff);
  halo_i2c_write(microphone, 0x4b, 0xff);
  halo_i2c_write(microphone, 0x40, 0xc0);
  halo_i2c_write(microphone, 0x01, 0x7f);
  halo_i2c_write(microphone, 0x06, 0x07);
}
}

void watch_audio_setup() {
  static StaticSemaphore_t audioControl, speakerControl;
  audio_lock = xSemaphoreCreateMutexStatic(&audioControl);
  speaker_lock = xSemaphoreCreateMutexStatic(&speakerControl);
}

bool watch_audio_begin() {
  if (!audio_lock || !speaker_lock) {
    MDiag::record(MDiag::AudioInit,int(HaloOutput::Init::Lock));return false;
  }
  xSemaphoreTake(audio_lock, portMAX_DELAY);
  if (!audio_ready && !microphone_running) {
    logHeap();
    audio_ready = halo_audio_begin(audio_fill, WATCH_AUDIO_RATE, true);
    MDiag::record(MDiag::AudioInit,audio_ready?0:int(HaloOutput::lastInit.load()));
  }
  const bool ready = audio_ready;
  xSemaphoreGive(audio_lock);
  return ready;
}

void watch_audio_music(HaloAudioFill fill) {
  if (!speaker_lock) return;
  xSemaphoreTake(speaker_lock, portMAX_DELAY);
  music_fill = fill;
  xSemaphoreGive(speaker_lock);
}

bool watch_audio_claim(HaloAudioFill fill) {
  if (!fill || !watch_audio_begin()) return false;
  xSemaphoreTake(speaker_lock, portMAX_DELAY);
  const bool available = speaker_owner == nullptr;
  if (available) speaker_owner = fill;
  xSemaphoreGive(speaker_lock);
  return available;
}

void watch_audio_release(HaloAudioFill fill) {
  if (!speaker_lock) return;
  xSemaphoreTake(speaker_lock, portMAX_DELAY);
  if (speaker_owner == fill) speaker_owner = nullptr;
  xSemaphoreGive(speaker_lock);
}

static bool acquire_microphone(bool recorder,WatchMicIssue &issue) {
  if (!audio_lock){
    issue=WatchMicIssue::Lock;
    MDiag::record(MDiag::MicProblem,int(issue));return false;
  }
  xSemaphoreTake(audio_lock, portMAX_DELAY);
  // Text-only assistant replies do not claim the speaker. They must still
  // respect a paused recording, whose microphone has been powered down.
  const auto job=recordings_state();
  const bool reserved=job==RecordingState::Starting || job==RecordingState::Recording || job==RecordingState::Saving;
  auto fail=[&](WatchMicIssue reason){
    issue=reason;
    MDiag::record(MDiag::MicProblem,int(reason));
    xSemaphoreGive(audio_lock);
    return false;
  };
  if (microphone_running || reserved!=recorder)
    return fail(microphone_running?WatchMicIssue::Busy:WatchMicIssue::Reserved);
  if (!microphone) microphone = halo_i2c(0x40);
  if (!microphone) return fail(WatchMicIssue::Missing);
  if (!audio_ready) {
    logHeap();
    if (!halo_capture_begin(WATCH_AUDIO_RATE)){
      const auto err=HaloOutput::inputError.load();
      MDiag::record(MDiag::MicDriver,err);
      return fail(err==ESP_ERR_NO_MEM?WatchMicIssue::Memory:WatchMicIssue::Bus);
    }
  }
  MDiag::record(MDiag::MicInput,audio_ready?1:2);
  const bool configured=start_microphone();
  if (configured) {
    // The reference 0x30 startup timers each allow 32 ms at 24 kHz before accepting audio.
    if(audio_ready)vTaskDelay(pdMS_TO_TICKS(80));
    microphone_running=halo_audio_input(true);
    if(!microphone_running)MDiag::record(MDiag::MicDriver,HaloOutput::inputError.load());
    else if(!prime_input(audio_ready)){
      halo_audio_input(false);
      microphone_running=false;
      MDiag::record(MDiag::MicDriver,ESP_ERR_TIMEOUT);
    }
  }
  if (!microphone_running) {
    power_down_microphone();
    if(!audio_ready)halo_capture_end();
    return fail(configured?WatchMicIssue::Start:WatchMicIssue::Registers);
  }
  issue=WatchMicIssue::None;
  dc[0] = dc[1] = 0;
  xSemaphoreGive(audio_lock);
  return true;
}

bool watch_mic_start(WatchMicIssue &issue){return acquire_microphone(false,issue);}
bool watch_mic_start(){WatchMicIssue issue;return watch_mic_start(issue);}
bool watch_note_mic_start(){WatchMicIssue issue;return acquire_microphone(true,issue);}

void watch_mic_stop() {
  if (!audio_lock) return;
  xSemaphoreTake(audio_lock, portMAX_DELAY);
  if (microphone_running) {
    halo_audio_input(false);
    power_down_microphone();
    if(!audio_ready)halo_capture_end();
    microphone_running = false;
  }
  xSemaphoreGive(audio_lock);
}

int watch_mic_read(int16_t *stereo, size_t frames, uint32_t timeout_ms) {
  const int filled = halo_audio_read(stereo, frames, timeout_ms);
  // Remove DC and low-frequency handling rumble with a ~60 Hz high-pass on each channel.
  for (int i = 0; i < filled * 2; ++i) {
    int32_t &average = dc[i & 1];
    average += (int(stereo[i]) * 256 - average) / 64;
    stereo[i] = int16_t(constrain(int(stereo[i]) - average / 256, -32768, 32767));
  }
  return filled;
}
