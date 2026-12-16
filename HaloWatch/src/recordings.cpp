#include "recordings.h"
#include "watch_audio.h"

#include <LittleFS.h>
#include <algorithm>
#include <atomic>
#include <fcntl.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <freertos/stream_buffer.h>
#include <unistd.h>

namespace {
constexpr char PARTITION[] = "recordings";
constexpr char MOUNT_POINT[] = "/recordings";
constexpr char PENDING[] = "/.halowatch-pending.pcm";
constexpr size_t MAX_CLIPS = 99;
constexpr size_t HEADER_BYTES = 44;
constexpr size_t FRAME_BYTES = 2 * sizeof(int16_t);
constexpr size_t BLOCK_FRAMES = 1024;
constexpr uint32_t MAX_CAPTURE_GAP_MS = 100;
constexpr size_t FREE_RESERVE = 64 * 1024;

std::atomic<RecordingState> state{RecordingState::Loading};
std::atomic<RecordingError> error{RecordingError::None};
std::atomic<uint32_t> position_frames, sample_peaks;
std::atomic<bool> stop_requested;
TaskHandle_t worker;
StreamBufferHandle_t playback;
uint32_t target_id;
portMUX_TYPE catalog_lock = portMUX_INITIALIZER_UNLOCKED;
VoiceClip clips[MAX_CLIPS];
unsigned clip_count;
uint32_t largest_id;

void clip_path(char (&path)[24], uint32_t id) {
  snprintf(path, sizeof(path), "/R%03lu.pcm", (unsigned long)id);
}

void set_u32(uint8_t *p, uint32_t value) {
  for (int i = 0; i < 4; ++i) p[i] = uint8_t(value >> (i * 8));
}

void wav_header(uint8_t (&header)[HEADER_BYTES], uint32_t frames) {
  static constexpr uint8_t template_bytes[HEADER_BYTES] = {
    'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
    16, 0, 0, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0,
    'd', 'a', 't', 'a', 0, 0, 0, 0,
  };
  memcpy(header, template_bytes, sizeof(header));
  set_u32(header + 4, HEADER_BYTES - 8 + frames * FRAME_BYTES);
  set_u32(header + 24, WATCH_AUDIO_RATE);
  set_u32(header + 28, WATCH_AUDIO_RATE * FRAME_BYTES);
  set_u32(header + 40, frames * FRAME_BYTES);
}

uint32_t file_id(const char *path) {
  const char *name = strrchr(path, '/');
  name = name ? name + 1 : path;
  if (name[0] != 'R' || name[1] < '0' || name[1] > '9') return 0;
  char *end;
  const unsigned long id = strtoul(name + 1, &end, 10);
  return id > 0 && id < UINT32_MAX && strcmp(end, ".pcm") == 0 ? uint32_t(id) : 0;
}

void refresh_clips() {
  VoiceClip found[MAX_CLIPS];
  unsigned count = 0;
  uint32_t max_id = 0;
  File directory = LittleFS.open("/");
  for (File file = directory.openNextFile(); file; file = directory.openNextFile()) {
    const uint32_t id = file_id(file.name());
    if (!id) continue;
    max_id = max(max_id, id);
    const uint32_t frames = file.isDirectory() ? 0 : file.size() / FRAME_BYTES;
    if (count < MAX_CLIPS && frames) {
      found[count++] = {id, frames};
    }
  }
  std::sort(found, found + count, [](const VoiceClip &a, const VoiceClip &b) { return a.id > b.id; });
  portENTER_CRITICAL(&catalog_lock);
  memcpy(clips, found, count * sizeof(VoiceClip));
  clip_count = count;
  largest_id = max(max_id, largest_id);
  portEXIT_CRITICAL(&catalog_lock);
}

bool finish_pending() {
  // Appending raw PCM avoids a LittleFS copy-on-write rewrite to backfill a WAV header.
  File file = LittleFS.open(PENDING, FILE_READ);
  if (!file) return false;
  const bool has_audio = file.size() >= FRAME_BYTES;
  file.close();
  if (!has_audio) return LittleFS.remove(PENDING);
  char path[24];
  clip_path(path, largest_id + 1);
  return LittleFS.rename(PENDING, path);
}

bool mount_recordings() {
  if (LittleFS.begin(false, MOUNT_POINT, 4, PARTITION)) return true;
  const auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
  if (!partition) return false;
  // A failed mount never overwrites existing data. Format only a fully erased partition.
  static uint32_t block[1024];
  for (size_t offset = 0; offset < partition->size; offset += sizeof(block)) {
    if (esp_partition_read(partition, offset, block, sizeof(block)) != ESP_OK) return false;
    for (uint32_t word : block) if (word != UINT32_MAX) return false;
    if ((offset / sizeof(block)) % 16 == 15) vTaskDelay(1);
  }
  return LittleFS.begin(true, MOUNT_POINT, 4, PARTITION);
}

int hold_speaker(int16_t *, int) { return 0; }

void update_peaks(const int16_t *samples, int frames) {
  unsigned peaks[2] = {};
  for (int i = 0; i < frames * 2; ++i) {
    const int channel = i & 1;
    peaks[channel] = max(peaks[channel], unsigned(abs(int(samples[i]))));
  }
  sample_peaks = peaks[0] | (peaks[1] << 16);
}

void capture() {
  if (LittleFS.exists(PENDING)) {
    if (!finish_pending()) {
      error = RecordingError::Filesystem;
      return;
    }
    refresh_clips();
  }
  const size_t total = LittleFS.totalBytes(), used = LittleFS.usedBytes();
  if (clip_count >= MAX_CLIPS || largest_id + 1 == UINT32_MAX ||
      total < used + FREE_RESERVE + BLOCK_FRAMES * FRAME_BYTES) {
    error = RecordingError::Full;
    return;
  }
  const uint32_t max_frames = (total - used - FREE_RESERVE) / FRAME_BYTES;

  if (!watch_audio_claim(hold_speaker)) {
    error = RecordingError::Busy;
    return;
  }
  if (!watch_mic_start()) {
    watch_audio_release(hold_speaker);
    error = RecordingError::Microphone;
    return;
  }

  char pending_path[sizeof(MOUNT_POINT) + sizeof(PENDING)];
  snprintf(pending_path, sizeof(pending_path), "%s%s", MOUNT_POINT, PENDING);
  const int output = open(pending_path, O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (output >= 0) {
    static int16_t stereo[BLOCK_FRAMES * 2];
    unsigned warmup = WATCH_AUDIO_RATE / 10;
    uint32_t written = 0, synced = 0, last_read = millis();
    unsigned consecutive_timeouts = 0;
    state = RecordingState::Recording;
    while (!stop_requested && written < max_frames) {
      if (written && millis() - last_read > MAX_CAPTURE_GAP_MS) {
        error = RecordingError::Interrupted;
        break;
      }
      const int count = watch_mic_read(stereo, min(uint32_t(BLOCK_FRAMES), max_frames - written), 70);
      last_read = millis();
      if (count <= 0) {
        if (count == HALO_AUDIO_OVERRUN && warmup) continue;
        if (count == 0 && ++consecutive_timeouts < 4) continue;
        error = count == HALO_AUDIO_OVERRUN ? RecordingError::Interrupted : RecordingError::Microphone;
        break;
      }
      consecutive_timeouts = 0;
      if (warmup > 0) {
        warmup = warmup > unsigned(count) ? warmup - count : 0;
        continue;
      }
      update_peaks(stereo, count);
      const size_t bytes = unsigned(count) * FRAME_BYTES;
      const ssize_t stored = write(output, stereo, bytes);
      if (stored > 0) written += size_t(stored) / FRAME_BYTES;
      position_frames = written;
      if (stored != ssize_t(bytes)) {
        error = stored < 0 && errno != ENOSPC ? RecordingError::Filesystem : RecordingError::Full;
        break;
      }
      if (written - synced >= 2 * WATCH_AUDIO_RATE) {
        if (fsync(output) != 0) {
          error = errno == ENOSPC ? RecordingError::Full : RecordingError::Filesystem;
          break;
        }
        synced = written;
      }
    }
    if (written >= max_frames) error = RecordingError::Full;
    state = RecordingState::Saving;
    if (close(output) != 0 && error == RecordingError::None) error = RecordingError::Filesystem;
  } else {
    error = RecordingError::Filesystem;
  }
  watch_mic_stop();
  watch_audio_release(hold_speaker);
  if (LittleFS.exists(PENDING) && !finish_pending()) error = RecordingError::Filesystem;
  refresh_clips();
  sample_peaks = 0;
}

int playback_fill(int16_t *samples, int count) {
  if (stop_requested) return 0;
  const int filled = xStreamBufferReceive(playback, samples, count * sizeof(*samples), 0) / sizeof(*samples);
  position_frames += filled;
  return filled;
}

void play_clip() {
  char path[24];
  clip_path(path, target_id);
  File file = LittleFS.open(path, FILE_READ);
  uint32_t frames = file ? file.size() / FRAME_BYTES : 0;
  if (!frames) {
    error = RecordingError::Playback;
    return;
  }
  playback = xStreamBufferCreate(12 * 1024, 1);
  if (!playback) {
    error = RecordingError::Playback;
    return;
  }
  if (!watch_audio_claim(playback_fill)) {
    vStreamBufferDelete(playback);
    playback = nullptr;
    error = RecordingError::Busy;
    return;
  }

  static int16_t stereo[BLOCK_FRAMES * 2], mono[BLOCK_FRAMES];
  while (frames && !stop_requested) {
    const unsigned count = min(uint32_t(BLOCK_FRAMES), frames);
    if (file.read(reinterpret_cast<uint8_t *>(stereo), count * FRAME_BYTES) != count * FRAME_BYTES) {
      error = RecordingError::Playback;
      break;
    }
    for (unsigned i = 0; i < count; ++i) mono[i] = (int(stereo[2 * i]) + stereo[2 * i + 1]) / 2;
    const auto *audio = reinterpret_cast<const uint8_t *>(mono);
    const size_t bytes = count * sizeof(*mono);
    size_t sent = 0;
    uint32_t last_progress = millis();
    while (sent < bytes && !stop_requested) {
      const size_t sent_now = xStreamBufferSend(playback, audio + sent, bytes - sent, pdMS_TO_TICKS(40));
      sent += sent_now;
      if (sent_now) last_progress = millis();
      else if (millis() - last_progress > 1200) break;
    }
    if (sent < bytes && !stop_requested) {
      error = RecordingError::Playback;
      break;
    }
    frames -= count;
  }
  const uint32_t draining = millis();
  while (!stop_requested && xStreamBufferBytesAvailable(playback) && millis() - draining < 1000)
    vTaskDelay(pdMS_TO_TICKS(10));
  if (!stop_requested) vTaskDelay(pdMS_TO_TICKS(100));  // finish samples already queued in I2S DMA
  watch_audio_release(playback_fill);
  vStreamBufferDelete(playback);
  playback = nullptr;
}

void recorder_task(void *) {
  if (!mount_recordings()) {
    error = RecordingError::Filesystem;
    state = RecordingState::Unavailable;
  } else {
    refresh_clips();
    if (LittleFS.exists(PENDING)) {
      if (finish_pending()) refresh_clips();
      else error = RecordingError::Filesystem;
    }
    state = RecordingState::Idle;
  }
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const RecordingState job = state.load();
    if (job == RecordingState::Initializing) {
      const auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
      if (partition && LittleFS.format() && LittleFS.begin(false, MOUNT_POINT, 4, PARTITION)) {
        refresh_clips();
        state = RecordingState::Idle;
      } else {
        error = RecordingError::Filesystem;
        state = RecordingState::Unavailable;
      }
      continue;
    }
    if (job == RecordingState::Starting) capture();
    if (job == RecordingState::Playing) play_clip();
    if (job == RecordingState::Deleting) {
      char path[24];
      clip_path(path, target_id);
      if (!LittleFS.remove(path)) error = RecordingError::Filesystem;
      refresh_clips();
    }
    state = RecordingState::Idle;
  }
}

bool request(RecordingState job, uint32_t id = 0) {
  auto idle = RecordingState::Idle;
  if (!state.compare_exchange_strong(idle, job)) return false;
  error = RecordingError::None;
  target_id = id;
  position_frames = 0;
  stop_requested = false;
  xTaskNotifyGive(worker);
  return true;
}

// The serial client consumes an exact byte count and verifies the checksum before saving the WAV.
void command_wav(const char *args) {
  auto idle = RecordingState::Idle;
  if (!state.compare_exchange_strong(idle, RecordingState::Exporting)) {
    Serial.println("WAV ERROR recorder unavailable or busy");
    return;
  }
  halo_serial_binary(true);
  if (strcmp(args, "list") == 0) {
    Serial.printf("WAV LIST %u\n", clip_count);
    for (unsigned i = 0; i < clip_count; ++i) {
      Serial.printf("%lu %lu\n", (unsigned long)clips[i].id, (unsigned long)clips[i].frames);
    }
    Serial.println("WAV END");
  } else {
    char *end;
    const unsigned long id = strtoul(args, &end, 10);
    char path[24];
    clip_path(path, id);
    File file;
    if (id > 0 && id < UINT32_MAX && *end == 0) file = LittleFS.open(path, FILE_READ);
    const uint32_t frames = file ? file.size() / FRAME_BYTES : 0;
    if (!frames) {
      Serial.println("WAV ERROR recording unavailable");
    } else {
      uint32_t remaining = frames * FRAME_BYTES;
      Serial.printf("WAV FILE %lu %lu\n", id, (unsigned long)(HEADER_BYTES + remaining));
      uint8_t header[HEADER_BYTES];
      wav_header(header, frames);
      if (Serial.write(header, sizeof(header)) == sizeof(header)) {
        uint32_t crc = esp_rom_crc32_le(0, header, sizeof(header));
        uint8_t bytes[1024];
        while (remaining) {
          const size_t count = file.read(bytes, min(size_t(remaining), sizeof(bytes)));
          if (!count || Serial.write(bytes, count) != count) break;
          crc = esp_rom_crc32_le(crc, bytes, count);
          remaining -= count;
          yield();
        }
        if (!remaining) Serial.printf("\nWAV END %08lx\n", (unsigned long)crc);
      }
    }
  }
  halo_serial_binary(false);
  state = RecordingState::Idle;
}
}

void recordings_begin() {
  halo_command("wav", command_wav);
  if (xTaskCreatePinnedToCore(recorder_task, "recordings", 6144, nullptr, 3, &worker, 0) != pdPASS) {
    error = RecordingError::Filesystem;
    state = RecordingState::Unavailable;
  }
}

RecordingState recordings_state() { return state.load(); }
RecordingError recordings_error() { return error.load(); }
uint32_t recordings_position() { return position_frames.load(); }
uint32_t recordings_levels() { return sample_peaks.load(); }

unsigned recordings_count() {
  portENTER_CRITICAL(&catalog_lock);
  const unsigned count = clip_count;
  portEXIT_CRITICAL(&catalog_lock);
  return count;
}

VoiceClip recordings_clip(unsigned index) {
  portENTER_CRITICAL(&catalog_lock);
  const VoiceClip clip = index < clip_count ? clips[index] : VoiceClip{};
  portEXIT_CRITICAL(&catalog_lock);
  return clip;
}

bool recordings_start() { return request(RecordingState::Starting); }
bool recordings_play(uint32_t id) { return id && request(RecordingState::Playing, id); }
bool recordings_delete(uint32_t id) { return id && request(RecordingState::Deleting, id); }
bool recordings_initialize() {
  auto unavailable = RecordingState::Unavailable;
  if (!worker || !state.compare_exchange_strong(unavailable, RecordingState::Initializing)) return false;
  error = RecordingError::None;
  xTaskNotifyGive(worker);
  return true;
}
void recordings_stop() { stop_requested = true; }
