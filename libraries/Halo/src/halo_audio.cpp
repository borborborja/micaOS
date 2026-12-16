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

#include <driver/gpio.h>
#include <driver/i2s_std.h>
#include <esp_attr.h>

#define FRAMES 256
static i2s_chan_handle_t tx, rx;
static HaloI2c es;
static HaloAudioFill fill_cb;
static int rate;
static volatile int volume = 60;
static volatile bool vol_dirty;
static uint32_t rx_overruns;
static uint32_t rx_seen_overruns;

static bool IRAM_ATTR rx_overrun(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  __atomic_fetch_add(&rx_overruns, 1, __ATOMIC_RELAXED);
  return false;
}

static bool prepare_input(const i2s_std_config_t &config) {
  if (!rx) return true;
  i2s_event_callbacks_t callbacks = {};
  callbacks.on_recv_q_ovf = rx_overrun;
  return i2s_channel_init_std_mode(rx, &config) == ESP_OK &&
         i2s_channel_register_event_callback(rx, &callbacks, nullptr) == ESP_OK;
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
  int silent = rate;  // consecutive silent samples, saturated after disabling the amplifier
  for (;;) {
    if (vol_dirty) vol_dirty = false, halo_i2c_write(es, 0x32, vol_reg(volume));
    const int n = fill_cb ? fill_cb(mono, FRAMES) : 0;
    if (n <= 0) {
      if (pa) {
        silent += FRAMES;
        if (silent > rate * 15 / 100) gpio_set_level((gpio_num_t)HALO_PIN_PA, 0), pa = false;
      }
      if (!pa) {  // тихо: DMA сам шлёт нули (auto_clear), задаче — спать
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
    } else {
      silent = 0;
      if (!pa) gpio_set_level((gpio_num_t)HALO_PIN_PA, 1), pa = true;
    }
    for (int i = 0; i < FRAMES; i++) st[2 * i] = st[2 * i + 1] = i < n ? mono[i] : 0;
    size_t w = 0;
    i2s_channel_write(tx, st, sizeof(st), &w, 200);
  }
}

bool halo_audio_begin(HaloAudioFill fill, int sample_rate, bool duplex) {
  if (tx) return !duplex || (rx && fill == fill_cb && sample_rate == rate);
  if (!es) es = halo_i2c(0x18);
  if (!es) {
    LOG("audio: ES8311 NOT FOUND\n");
    return false;
  }
  rate = sample_rate, fill_cb = fill;
  gpio_set_direction((gpio_num_t)HALO_PIN_PA, GPIO_MODE_OUTPUT);
  gpio_set_level((gpio_num_t)HALO_PIN_PA, 0);
  // I2S: сначала такты (кодеку нужен MCLK, чтобы принять настройки)
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = duplex ? 8 : 6, cc.dma_frame_num = FRAMES, cc.auto_clear = true;
  if (i2s_new_channel(&cc, &tx, duplex ? &rx : nullptr) != ESP_OK) {
    LOG("audio: I2S channel allocation failed\n");
    tx = rx = nullptr;
    return false;
  }
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)rate);
  sc.clk_cfg.mclk_multiple = duplex ? I2S_MCLK_MULTIPLE_512 : I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)HALO_PIN_MCLK, sc.gpio_cfg.bclk = (gpio_num_t)HALO_PIN_BCLK;
  sc.gpio_cfg.ws = (gpio_num_t)HALO_PIN_LRCK, sc.gpio_cfg.dout = (gpio_num_t)HALO_PIN_DOUT;
  sc.gpio_cfg.din = duplex ? (gpio_num_t)HALO_PIN_DIN : I2S_GPIO_UNUSED;
  // The driver makes the second duplex channel a slave. TX must retain the clocks when RX is stopped.
  const bool tx_running = i2s_channel_init_std_mode(tx, &sc) == ESP_OK && prepare_input(sc) &&
                          i2s_channel_enable(tx) == ESP_OK;
  if (!tx_running || !speaker_begin(duplex) ||
      xTaskCreatePinnedToCore(audio_task, "halo_audio", 3072, nullptr, 5, nullptr, 0) != pdPASS) {
    if (tx_running) i2s_channel_disable(tx);
    if (rx) i2s_del_channel(rx);
    i2s_del_channel(tx);
    tx = rx = nullptr;
    LOG("audio: unable to initialize I2S or ES8311\n");
    return false;
  }
  LOG("audio: ES8311 ok, %d Hz\n", rate);
  return true;
}

bool halo_audio_input(bool enabled) {
  if (enabled) rx_seen_overruns = __atomic_load_n(&rx_overruns, __ATOMIC_RELAXED);
  return rx && (enabled ? i2s_channel_enable(rx) : i2s_channel_disable(rx)) == ESP_OK;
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
  volume = constrain(v, 0, 100), vol_dirty = true;
}

int halo_audio_get_volume() {
  return volume;
}
