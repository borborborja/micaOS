// Звук для Halo: динамик через кодек ES8311 (I2C 0x18 — на шине тача) и усилитель (GPIO46).
//
// I2S: ESP32 is the bus master (MCLK 16, BCLK 9, LRCK 45, TX 8, RX 10), 16-bit Philips stereo.
// стерео (в оба канала — одно и то же: динамик один). Кодек — ведомый, тактируется от MCLK. Регистры ES8311 — из
// драйвера Espressif (es8311.c, Apache-2.0; он же в lib/AmoledAudio): сброс, тактирование для MCLK = 256·fs
// (одинаковое для 16 000…48 000 Гц), формат 16 бит, питание ЦАП и выхода, громкость — регистр 0x32.
//
// Звук даёт скетч: задача звука (ядро 0) зовёт fill(buf, n) — n отсчётов моно; вернул меньше n — дальше тишина.
// Пока тишина дольше 150 мс — усилитель выключен (динамик не шипит), задача спит, а DMA сам шлёт нули. Буфер DMA —
// 6 × 256 кадров (~70 мс при 22 050 Гц): запись во флеш (настройки) на миг останавливает задачи из флеша, звук
// за это время доигрывает из буфера. Duplex uses a 512·fs MCLK for the ES7210 at 24 kHz.
#include "halo_internal.h"
#include "halo_output.h"

#include <driver/gpio.h>
#include <driver/i2s_std.h>
#include <esp_attr.h>

constexpr int FRAMES=HaloOutput::blockFrames;
static i2s_chan_handle_t tx, rx;
static HaloI2c es;
static HaloAudioFill fill_cb;
static int rate;
static std::atomic<int> volume{60};
static uint32_t rx_overruns;
static uint32_t rx_seen_overruns;

static bool IRAM_ATTR rx_overrun(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  __atomic_fetch_add(&rx_overruns, 1, __ATOMIC_RELAXED);
  return false;
}

static esp_err_t prepare_input(const i2s_std_config_t &config) {
  if (!rx) return ESP_OK;
  i2s_event_callbacks_t callbacks = {};
  callbacks.on_recv_q_ovf = rx_overrun;
  const auto err=i2s_channel_init_std_mode(rx, &config);
  return err==ESP_OK ? i2s_channel_register_event_callback(rx, &callbacks, nullptr) : err;
}

static i2s_std_config_t audio_config(int hz,bool input,bool output) {
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)hz);
  sc.clk_cfg.mclk_multiple = input ? I2S_MCLK_MULTIPLE_512 : I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)HALO_PIN_MCLK, sc.gpio_cfg.bclk = (gpio_num_t)HALO_PIN_BCLK;
  sc.gpio_cfg.ws = (gpio_num_t)HALO_PIN_LRCK;
  sc.gpio_cfg.dout = output ? (gpio_num_t)HALO_PIN_DOUT : I2S_GPIO_UNUSED;
  sc.gpio_cfg.din = input ? (gpio_num_t)HALO_PIN_DIN : I2S_GPIO_UNUSED;
  return sc;
}

// The ES7210 input does not depend on the ES8311, the PA or the DAC task.
// In simplex the RX channel drives MCLK, BCLK and WS itself. Release the
// channel between turns so that music or spoken replies can start later.
void halo_capture_end() {
  if (!tx && rx && i2s_del_channel(rx)==ESP_OK) rx=nullptr;
}
bool halo_capture_begin(int hz) {
  if (tx || rx) return false;
  const auto sc=audio_config(hz,true,false);
  i2s_chan_config_t config=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  config.dma_desc_num=HaloOutput::duplexBlocks;
  config.dma_frame_num=FRAMES;
  for (int attempt=0;attempt<2;++attempt) {
    i2s_chan_handle_t capture=nullptr;
    auto err=i2s_new_channel(&config,nullptr,&capture);
    if (err==ESP_OK) {
      rx=capture;
      err=prepare_input(sc);
    }
    HaloOutput::inputError=err;
    if (err==ESP_OK) return true;
    halo_capture_end();
    if (rx || err!=ESP_ERR_NO_MEM) break;
    // A fragmented internal heap can still provide six 512-byte buffers.
    config.dma_desc_num=6;
    config.dma_frame_num=FRAMES/2;
  }
  return false;
}

static uint8_t vol_reg(int v) {  // 0..100 → регистр 0x32 (как es8311_voice_volume_set: 0 — тишина, 100 — +32 дБ)
  return v <= 0 ? 0 : (uint8_t)(v * 256 / 100 - 1);
}

static bool speaker_begin(bool duplex) {
  if (!halo_i2c_write(es, 0x00, 0x1F) || !halo_i2c_write(es, 0x00, 0x00) ||
      !halo_i2c_write(es, 0x00, 0x80) || !halo_i2c_write(es, 0x01, 0x3F)) return false;
  uint8_t pre, bclk, lrclk, reset;
  if (!halo_i2c_read(es, 0x02, &pre, 1) || !halo_i2c_read(es, 0x06, &bclk, 1) ||
      !halo_i2c_read(es, 0x07, &lrclk, 1) || !halo_i2c_read(es, 0x00, &reset, 1)) return false;
  // ES8311 expects 256·fs internally. The 512·fs duplex clock uses pre-divider 2.
  return halo_i2c_write(es, 0x02, (pre & 0x07) | (duplex ? 0x20 : 0)) &&
         halo_i2c_write(es, 0x03, 0x10) && halo_i2c_write(es, 0x04, 0x10) &&
         halo_i2c_write(es, 0x05, 0x00) && halo_i2c_write(es, 0x06, (bclk & 0xC0) | 0x03) &&
         halo_i2c_write(es, 0x07, lrclk & 0xC0) && halo_i2c_write(es, 0x08, 0xFF) &&
         halo_i2c_write(es, 0x00, reset & 0xBF) &&
         halo_i2c_write(es, 0x09, 0x0C) && halo_i2c_write(es, 0x0A, 0x0C) &&
         halo_i2c_write(es, 0x0D, 0x01) && halo_i2c_write(es, 0x0E, 0x02) &&
         halo_i2c_write(es, 0x12, 0x00) && halo_i2c_write(es, 0x13, 0x10) &&
         halo_i2c_write(es, 0x1C, 0x6A) && halo_i2c_write(es, 0x37, 0x08) &&
         halo_i2c_write(es, 0x32, vol_reg(volume));
}

static void audio_task(void *) {
  static int16_t mono[FRAMES], st[FRAMES * 2];
  bool pa = false;
  int applied = -1;
  int silent = rate;  // consecutive silent samples, saturated after disabling the amplifier
  for (;;) {
    const int filled=fill_cb ? fill_cb(mono,FRAMES) : 0;
    const int n=filled>0 ? filled : 0;
    if (n <= 0) {
      if (pa) {
        silent += FRAMES;
        if (silent > rate * 15 / 100 && gpio_set_level((gpio_num_t)HALO_PIN_PA, 0)==ESP_OK) pa = false;
      }
      if (!pa) {  // тихо: DMA сам шлёт нули (auto_clear), задаче — спать
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
    } else {
      silent = 0;
    }
    // Re-apply and verify the gain on wake, including after a mic session.
    // A transient I2C failure must not leave the DAC muted until reboot.
    const int wanted=volume.load();
    auto fault=HaloOutput::Fault::None;
    if (applied!=wanted || !pa) {
      uint8_t actual=0;
      const auto gain=vol_reg(wanted);
      for (int i=0;i<2;++i) {
        if (halo_i2c_write(es,0x32,gain) && halo_i2c_read(es,0x32,&actual,1) && actual==gain) {
          applied=wanted;
          break;
        }
        applied=-1;
      }
      if (applied!=wanted) fault=HaloOutput::Fault::Codec;
    }
    if (fault==HaloOutput::Fault::None && !pa) {
      pa=gpio_set_level((gpio_num_t)HALO_PIN_PA,1)==ESP_OK;
      if (!pa) fault=HaloOutput::Fault::Amplifier;
    }
    if (fault==HaloOutput::Fault::None)
      fault=HaloOutput::send(st,mono,n,[](const uint8_t *data,size_t bytes,size_t &sent){
        const auto err=i2s_channel_write(tx,data,bytes,&sent,75);
        return err==ESP_OK || err==ESP_ERR_TIMEOUT;
      });
    HaloOutput::complete(n,fault);
    if (fault!=HaloOutput::Fault::None) {
      if (pa && gpio_set_level((gpio_num_t)HALO_PIN_PA,0)==ESP_OK) pa=false;
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}

bool halo_audio_begin(HaloAudioFill fill, int sample_rate, bool duplex) {
  if (tx) return !duplex || (rx && fill == fill_cb && sample_rate == rate);
  if (rx) return false;
  if (!es) es = halo_i2c(0x18);
  if (!es) {
    HaloOutput::lastInit=HaloOutput::Init::CodecMissing;
    LOG("audio: ES8311 NOT FOUND\n");
    return false;
  }
  rate = sample_rate, fill_cb = fill;
  gpio_config_t amplifier={};
  amplifier.pin_bit_mask=1ULL<<HALO_PIN_PA;
  amplifier.mode=GPIO_MODE_OUTPUT;
  if (gpio_config(&amplifier)!=ESP_OK || gpio_set_level((gpio_num_t)HALO_PIN_PA,0)!=ESP_OK) {
    HaloOutput::lastInit=HaloOutput::Init::Gpio;
    return false;
  }
  // I2S: сначала такты (кодеку нужен MCLK, чтобы принять настройки)
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  // Duplex owns two DMA rings. Keep 53 ms per direction at 24 kHz, saving
  // 6 KiB of internal memory for a live BLE voice turn alongside the node.
  cc.dma_desc_num = duplex ? HaloOutput::duplexBlocks : 6, cc.dma_frame_num = FRAMES, cc.auto_clear = true;
  if (i2s_new_channel(&cc, &tx, duplex ? &rx : nullptr) != ESP_OK) {
    HaloOutput::lastInit=HaloOutput::Init::Memory;
    LOG("audio: I2S channel allocation failed\n");
    tx = rx = nullptr;
    return false;
  }
  const auto sc=audio_config(rate,duplex,true);
  // The driver makes the second duplex channel a slave. TX must retain the clocks when RX is stopped.
  const bool tx_running = i2s_channel_init_std_mode(tx, &sc) == ESP_OK && prepare_input(sc)==ESP_OK &&
                          i2s_channel_enable(tx) == ESP_OK;
  const bool codec=tx_running && speaker_begin(duplex);
  if (!codec ||
      xTaskCreatePinnedToCore(audio_task, "halo_audio", 3072, nullptr, 5, nullptr, 0) != pdPASS) {
    HaloOutput::lastInit=!tx_running?HaloOutput::Init::Bus:!codec?HaloOutput::Init::Codec:HaloOutput::Init::Task;
    if (tx_running) i2s_channel_disable(tx);
    if (rx) i2s_del_channel(rx);
    i2s_del_channel(tx);
    tx = rx = nullptr;
    LOG("audio: unable to initialize I2S or ES8311\n");
    return false;
  }
  HaloOutput::lastInit=HaloOutput::Init::Ready;
  LOG("audio: ES8311 ok, %d Hz\n", rate);
  return true;
}

bool halo_audio_input(bool enabled) {
  if (enabled) rx_seen_overruns = __atomic_load_n(&rx_overruns, __ATOMIC_RELAXED);
  const auto err=rx ? (enabled ? i2s_channel_enable(rx) : i2s_channel_disable(rx)) : ESP_ERR_INVALID_STATE;
  HaloOutput::inputError=err;
  return err==ESP_OK;
}

int halo_audio_read(int16_t *stereo, size_t frames, uint32_t timeout_ms) {
  if (!rx) return -1;
  size_t bytes = 0;
  const esp_err_t result = i2s_channel_read(rx, stereo, frames * 2 * sizeof(*stereo), &bytes, timeout_ms);
  if (result != ESP_OK && result != ESP_ERR_TIMEOUT) return -1;
  const uint32_t overruns = __atomic_load_n(&rx_overruns, __ATOMIC_RELAXED);
  if (overruns != rx_seen_overruns) {
    rx_seen_overruns = overruns;
    return HALO_AUDIO_OVERRUN;
  }
  return bytes / (2 * sizeof(*stereo));
}

void halo_audio_volume(int v) {
  volume = constrain(v, 0, 100);
}

int halo_audio_get_volume() {
  return volume;
}
