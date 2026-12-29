#include "recordings.h"
#include "backup.h"
#include "device.h"
#include "watch_audio.h"
#include "diagnosis.h"
#include <halo_output.h>
#include "note_format.h"

#include <LittleFS.h>
#include <algorithm>
#include <atomic>
#include <fcntl.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <freertos/stream_buffer.h>
#include <unistd.h>

// libopus 1.6.1 (NONTHREADSAFE_PSEUDOSTACK). Only the owner of the
// recording state may run the codec, including during USB or BLE export.
// Allocate before accepting any job. Upstream's lazy allocator assumes
// success even when PSRAM is exhausted.
extern "C" {
extern char *global_stack;
extern char *scratch_ptr;
}

namespace {
namespace NF = NoteFormat;
static_assert(WATCH_AUDIO_RATE == NF::rate);
constexpr char PARTITION[] = "recordings", MOUNT_POINT[] = "/recordings";
constexpr char OLD_PENDING[] = "/.halowatch-pending.pcm", PENDING[] = "/.mica-pending.mca";
constexpr size_t MAX_CLIPS = VoiceBackup::limit, FREE_RESERVE = 96 * 1024;
constexpr size_t block = NF::samples;
constexpr size_t pcmBytes = block * 4;

std::atomic<RecordingState> state{RecordingState::Loading};
std::atomic<RecordingError> error{RecordingError::None};
std::atomic<uint32_t> position_frames, sample_peaks, availableBytes, writableBytes;
std::atomic<bool> stop_requested, marker, copying;
enum class Pause { Live, Pausing, Paused, Resuming };
std::atomic<Pause> pauseState{Pause::Live};
std::atomic<unsigned> marks;
std::atomic<uint32_t> recentMarkers[16],seekTo{UINT32_MAX};
void rememberMarker(uint32_t frame) {
  recentMarkers[marks.load()%16]=frame;
  ++marks;
}
TaskHandle_t worker;
StreamBufferHandle_t playback;
StaticStreamBuffer_t playbackBuffer;
HaloOutput::Receipt output;
unsigned playbackPeak;
uint32_t target_id;
uint8_t target_kind;
portMUX_TYPE catalog_lock = portMUX_INITIALIZER_UNLOCKED;
VoiceClip *clips;
unsigned clip_count;
uint32_t largest_id;

void clip_path(char (&path)[24], uint32_t id, bool compact) {
  snprintf(path, sizeof(path), "/R%03lu.%s", (unsigned long)id, compact ? "mca" : "pcm");
}

uint32_t file_id(const char *path, bool &compact) {
  const char *name = strrchr(path, '/');
  name = name ? name + 1 : path;
  if (name[0] != 'R' || name[1] < '0' || name[1] > '9') return 0;
  char *end;
  const unsigned long id = strtoul(name + 1, &end, 10);
  compact = strcmp(end, ".mca") == 0;
  return id > 0 && id < UINT32_MAX && (compact || strcmp(end, ".pcm") == 0) ? uint32_t(id) : 0;
}

void refresh_free(unsigned count) {
  const size_t total = LittleFS.totalBytes(), used = LittleFS.usedBytes();
  const auto left = total <= used + FREE_RESERVE ? 0u : uint32_t(total - used - FREE_RESERVE);
  writableBytes = left;
  availableBytes = count >= MAX_CLIPS ? 0 : left;
}

void refresh_clips() {
  VoiceClip found[MAX_CLIPS];
  unsigned count = 0;
  uint32_t max_id = 0;
  File directory = LittleFS.open("/");
  for (File file = directory.openNextFile(); file; file = directory.openNextFile()) {
    bool compact = false;
    const uint32_t id = file_id(file.name(), compact);
    if (!id || file.isDirectory()) continue;
    max_id = max(max_id, id);
    if (count >= MAX_CLIPS) continue;
    VoiceClip clip{id, uint32_t(file.size() / 4), 0, 4};
    if (compact) {
      NF::Header header;
      if (file.read(header.bytes, sizeof(header)) != sizeof(header)) continue;
      clip.frames = header.frames(file.size());
      clip.utc = NF::get32(header.bytes + 8);
      clip.kind = header.bytes[5];
    }
    if (clip.frames) found[count++] = clip;
  }
  std::sort(found, found + count, [](const VoiceClip &a, const VoiceClip &b) { return a.id > b.id; });
  refresh_free(count);
  portENTER_CRITICAL(&catalog_lock);
  memcpy(clips, found, count * sizeof(VoiceClip));
  clip_count = count;
  largest_id = max(max_id, largest_id);
  portEXIT_CRITICAL(&catalog_lock);
}

bool recover() {
  if(LittleFS.exists("/.restore"))LittleFS.remove("/.restore");
  refresh_clips();
  for (bool compact : {false, true}) {
    const char *name = compact ? PENDING : OLD_PENDING;
    if (!LittleFS.exists(name)) continue;
    File file = LittleFS.open(name, FILE_READ);
    if (!file) return false;
    const bool audio = file.size() >= (compact ? NF::headerSize + NF::stride : 4);
    file.close();
    if (!audio) {
      if (!LittleFS.remove(name)) return false;
      continue;
    }
    if (largest_id >= UINT32_MAX - 1) return false;
    char path[24];
    clip_path(path, largest_id + 1, compact);
    if (!LittleFS.rename(name, path)) return false;
    refresh_clips();
  }
  return true;
}

bool mount_recordings() {
  if (LittleFS.begin(false, MOUNT_POINT, 4, PARTITION)) return true;
  const auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
  if (!partition) return false;
  // Never format an unrecognised volume without the explicit on-device gesture.
  uint32_t words[512];
  for (size_t offset = 0; offset < partition->size; offset += sizeof(words)) {
    if (esp_partition_read(partition, offset, words, sizeof(words)) != ESP_OK) return false;
    for (uint32_t word : words) if (word != UINT32_MAX) return false;
    if ((offset / sizeof(words)) % 32 == 31) vTaskDelay(1);
  }
  return LittleFS.begin(true, MOUNT_POINT, 4, PARTITION);
}

int hold_speaker(int16_t *, int) { return 0; }

// Keep consuming DMA independently of erase latency and Opus encoding.
struct Capture {
  int16_t *ring = nullptr;
  static constexpr uint32_t slots = 64;
  std::atomic<uint32_t> read{0}, write{0};
  std::atomic<bool> finished{false};
  int16_t *slot(uint32_t pos) { return ring + (pos % slots) * block * 2; }
};

void pump(void *data) {
  Capture &queue = *static_cast<Capture *>(data);
  unsigned warm = 5, missed = 0;
  size_t used = 0;
  while (!stop_requested) {
    if (pauseState == Pause::Pausing) {
      // Only this task reads DMA. Discard a partial block, power the codec
      // down, then let the writer drain all complete blocks before signalling.
      watch_mic_stop();
      used = 0;
      sample_peaks = 0;
      while (!stop_requested && queue.read != queue.write) vTaskDelay(1);
      if (stop_requested) break;
      marker = false;
      const uint32_t pausedAt = millis();
      pauseState = Pause::Paused;
      while (!stop_requested && pauseState == Pause::Paused) {
        if (millis() - pausedAt >= recordingPauseLimitMs) { stop_requested = true; break; }
        vTaskDelay(pdMS_TO_TICKS(20));
      }
      if (stop_requested) break;
      // Power, lock or stop events never count as a resume gesture.
      if (Mica::locked || Mica::closing) { stop_requested = true; break; }
      if (!watch_note_mic_start()) { error = RecordingError::Microphone; break; }
      warm = 5;
      missed = 0;
      pauseState = Pause::Live;
      continue;
    }
    if (queue.write - queue.read == Capture::slots) {
      error = RecordingError::Interrupted;
      break;
    }
    auto *stereo = queue.slot(queue.write);
    const int count = watch_mic_read(stereo + 2 * used, block - used, 60);
    if (stop_requested || pauseState == Pause::Pausing) continue;
    if (count <= 0) {
      if (warm && count == HALO_AUDIO_OVERRUN) { used = 0; continue; }
      if (!count && ++missed < 4) continue;
      error = count == HALO_AUDIO_OVERRUN ? RecordingError::Interrupted : RecordingError::Microphone;
      break;
    }
    missed = 0;
    used += count;
    if (used != block) continue;
    used = 0;
    if (warm) { --warm; continue; }
    unsigned peaks[2] = {};
    for (unsigned i = 0; i < block * 2; ++i)
      peaks[i & 1] = max(peaks[i & 1], unsigned(abs(int(stereo[i]))));
    sample_peaks = peaks[0] | (peaks[1] << 16);
    ++queue.write;
  }
  queue.finished = true;
  vTaskDelete(nullptr);
}

void capture() {
  if ((LittleFS.exists(PENDING) || LittleFS.exists(OLD_PENDING)) && !recover()) {
    error = RecordingError::Filesystem;
    return;
  }
  const bool compact = target_kind < 4;
  const uint32_t bytes = compact ? NF::stride : pcmBytes;
  const uint32_t limit = availableBytes;
  if (clip_count >= MAX_CLIPS || largest_id >= UINT32_MAX - 1 || limit < bytes + NF::headerSize) {
    error = RecordingError::Full;
    return;
  }
  if (!watch_audio_begin()) { error=RecordingError::Microphone; return; }
  if (!watch_audio_claim(hold_speaker)) { error = RecordingError::Busy; return; }
  Capture queue;
  queue.ring = static_cast<int16_t *>(ps_malloc(Capture::slots * pcmBytes));
  auto *encoder = compact ? static_cast<OpusEncoder *>(ps_malloc(opus_encoder_get_size(1))) : nullptr;
  char path[64];
  snprintf(path, sizeof(path), "%s%s", MOUNT_POINT, compact ? PENDING : OLD_PENDING);
  int output = -1;
  bool mic = false;
  if (!queue.ring || (compact && !NF::encoderInit(encoder))) error = RecordingError::Memory;
  else if ((output = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600)) < 0) error = RecordingError::Filesystem;
  else {
    NF::Header header;
    time_t utc = time(nullptr);
    header.set(target_kind, utc > 1704067200 ? utc : 0, esp_random());
    if (compact && write(output, header.bytes, sizeof(header)) != sizeof(header)) error = RecordingError::Filesystem;
    else if (!(mic = watch_note_mic_start())) error = RecordingError::Microphone;
    else if (xTaskCreatePinnedToCore(pump, "mic", 3584, &queue, 6, nullptr, 0) != pdPASS)
      error = RecordingError::Busy;
    else {
      state = RecordingState::Recording;
      uint32_t stored = compact ? sizeof(header) : 0, ticks = 0;
      int16_t mono[block];
      while (!queue.finished || queue.read != queue.write) {
        if (queue.read == queue.write) {
          vTaskDelay(pauseState == Pause::Paused ? pdMS_TO_TICKS(20) : 1);
          continue;
        }
        if (stored + bytes > limit) { error = RecordingError::Full; break; }
        const int16_t *stereo = queue.slot(queue.read);
        NF::Packet packet;
        if (compact) {
          for (unsigned i = 0; i < block; ++i) mono[i] = (int(stereo[2*i]) + stereo[2*i + 1]) / 2;
          const bool mark = marker.exchange(false);
          if (!packet.encode(encoder, mono, mark)) { error = RecordingError::Interrupted; break; }
        }
        const void *buf = compact ? static_cast<void *>(&packet) : static_cast<const void *>(stereo);
        if (write(output, buf, bytes) != ssize_t(bytes) || (++ticks % 100 == 0 && fsync(output))) {
          error = errno == ENOSPC ? RecordingError::Full : RecordingError::Filesystem;
          break;
        }
        if (compact && packet.flag) rememberMarker(position_frames.load());
        ++queue.read;
        stored += bytes;
        availableBytes = limit - stored;
        position_frames += block;
      }
      state = RecordingState::Saving;
      stop_requested = true;
      while (!queue.finished) vTaskDelay(1);
    }
  }
  if (mic) watch_mic_stop();
  watch_audio_release(hold_speaker);
  free(queue.ring);
  free(encoder);
  if (output >= 0 && close(output)) error = RecordingError::Filesystem;
  if (!recover()) error = RecordingError::Filesystem;
  sample_peaks = 0;
}

struct Source {
  File file;
  VoiceClip clip{};
  OpusDecoder *decoder = nullptr;
  ~Source() { free(decoder); }
  bool open(uint32_t id, bool decode) {
    clip = recordings_find(id);
    if (!clip.id) return false;
    char path[24];
    clip_path(path, id, clip.compact());
    file = LittleFS.open(path, FILE_READ);
    if (!file) return false;
    if (!clip.compact()) return true;
    if (!file.seek(NF::headerSize)) return false;
    if (!decode) return true;
    decoder = static_cast<OpusDecoder *>(ps_malloc(opus_decoder_get_size(1)));
    return decoder && opus_decoder_init(decoder, WATCH_AUDIO_RATE, 1) == OPUS_OK;
  }
  bool read(void *out, size_t n) { return file.read(static_cast<uint8_t *>(out), n) == n; }
  bool seekToFrame(uint32_t frame) {
    if (!clip.compact()) return file.seek(frame*4);
    // Preroll at least 80 ms to rebuild the Opus prediction state.
    uint32_t target=frame/block,previous=target>4?target-4:0;
    if (!file.seek(NF::headerSize+previous*NF::stride) || opus_decoder_ctl(decoder,OPUS_RESET_STATE)!=OPUS_OK) return false;
    int16_t scratch[block];
    for (;previous<target;previous++) if (!pcm(scratch,block)) return false;
    return true;
  }
  bool pcm(int16_t *audio, unsigned count) {
    if (!clip.compact()) return read(audio, count * 4);
    NF::Packet packet;
    return count == block && read(&packet, sizeof(packet)) && packet.decode(decoder, audio);
  }
};

int playback_fill(int16_t *samples, int count) {
  if (stop_requested || output.fault!=HaloOutput::Fault::None) return 0;
  const int filled = xStreamBufferReceive(playback, samples, count * sizeof(*samples), 0) / sizeof(*samples);
  if (!filled) return 0;
  HaloOutput::track(output);
  unsigned peak=0;
  for (int i=0;i<filled;i++) peak=max(peak,unsigned(abs(int(samples[i]))));
  playbackPeak=max(playbackPeak,peak);
  sample_peaks=peak | (peak<<16);
  return filled;
}

// The audio task acknowledges each block after handing it to I2S. Waiting for
// an empty queue alone races the last write (and any seek that follows it).
bool drain_output(uint32_t queued) {
  const uint32_t start=millis();
  while (output.frames!=queued && !stop_requested && output.fault==HaloOutput::Fault::None &&
         millis()-start<1000) vTaskDelay(pdMS_TO_TICKS(5));
  return output.frames==queued;
}

void play_clip() {
  auto fail=[](RecordingError reason,int code) {
    error=reason;
    MDiag::record(MDiag::Playback,code);
  };
  MDiag::record(MDiag::Playback,0);
  if (!halo_audio_get_volume()) return fail(RecordingError::Muted,1);
  Source src;
  if (!src.open(target_id,true) || !src.clip.frames) return fail(RecordingError::Playback,2);
  // Reserve the stream payload in PSRAM, keeping the small control block in
  // internal RAM. Bluetooth, Wi-Fi and the I2S DMA all need the latter.
  constexpr size_t bytes=12*1024+1;
  auto *data=static_cast<uint8_t *>(ps_malloc(bytes));
  playback=data ? xStreamBufferCreateStatic(bytes,1,data,&playbackBuffer)
                : xStreamBufferCreate(3*block*sizeof(int16_t),1);
  if (!playback) { free(data); return fail(RecordingError::Memory,3); }
  playbackPeak=0;
  if (!output.inFlight && watch_audio_begin()) {
    output.reset();
    output.position=&position_frames;
    if (watch_audio_claim(playback_fill)) {
      MDiag::record(MDiag::Playback,src.clip.compact()?4:5);
      int16_t audio[block*2];
      uint32_t remaining=src.clip.frames,queued=0;
      while (remaining && !stop_requested && output.fault==HaloOutput::Fault::None) {
        uint32_t requested=seekTo.exchange(UINT32_MAX);
        if (requested!=UINT32_MAX) {
          requested=min(requested,src.clip.frames-1)/block*block;
          if (!drain_output(queued) || stop_requested) break;
          if (!src.seekToFrame(requested)) { fail(RecordingError::Playback,6); break; }
          position_frames=requested;
          remaining=src.clip.frames-requested;
        }
        const auto count=min(uint32_t(block),remaining);
        if (!src.pcm(audio,count)) { fail(RecordingError::Playback,7); break; }
        if (!src.clip.compact())
          for (unsigned i=0;i<count;++i) audio[i]=(int(audio[i*2])+audio[i*2+1])/2;
        if (xStreamBufferSend(playback,audio,count*2,pdMS_TO_TICKS(500))!=count*2) break;
        queued+=count;
        remaining-=count;
      }
      const bool drained=drain_output(queued);
      watch_audio_release(playback_fill);
      // release() excludes new callbacks. An already submitted block may
      // still be in the driver, which only holds the static receipt.
      const uint32_t at=millis();
      while (output.inFlight && millis()-at<350) vTaskDelay(pdMS_TO_TICKS(5));
      MDiag::record(MDiag::PlaybackPeak,playbackPeak);
      MDiag::record(MDiag::OutputFrames,output.frames.load());
      if (output.fault!=HaloOutput::Fault::None || output.inFlight) {
        MDiag::record(MDiag::OutputFault,output.inFlight?5:int(output.fault.load()));
        fail(RecordingError::Speaker,8);
      } else if (stop_requested) MDiag::record(MDiag::Playback,9);
      else if (error==RecordingError::None) {
        if (!drained || remaining) fail(RecordingError::Speaker,10);
        else if (playbackPeak<8) fail(RecordingError::Silent,11);
        else MDiag::record(MDiag::Playback,12);
      }
    } else fail(RecordingError::Busy,13);
  } else fail(RecordingError::Speaker,14);
  sample_peaks=0;
  vStreamBufferDelete(playback);
  playback=nullptr;
  free(data);
}

void restore_recordings() {
  const uint32_t high=VoiceBackup::mount();
  portENTER_CRITICAL(&catalog_lock);
  largest_id=high;
  portEXIT_CRITICAL(&catalog_lock);
  if (!recover()) error = RecordingError::Filesystem;
  state = RecordingState::Idle;
}

void recorder_task(void *) {
  if (!mount_recordings()) {
    error = RecordingError::Filesystem;
    state = RecordingState::Unavailable;
  } else {
    restore_recordings();
  }
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const RecordingState job = state.load();
    if (job == RecordingState::Initializing) {
      const auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
      if (partition && LittleFS.format() && LittleFS.begin(false, MOUNT_POINT, 4, PARTITION)) {
        restore_recordings();
      } else {
        error = RecordingError::Filesystem;
        state = RecordingState::Unavailable;
      }
      continue;
    }
    if (job == RecordingState::Starting) capture();
    if (job == RecordingState::Playing) play_clip();
    if (job == RecordingState::Deleting) {
      const VoiceClip clip = recordings_find(target_id);
      char path[24];
      clip_path(path, clip.id, clip.compact());
      if (!clip.id || !LittleFS.remove(path)) error = RecordingError::Filesystem;
      refresh_clips();
    }
    state = RecordingState::Idle;
  }
}

bool request(RecordingState job, uint32_t id = 0, uint8_t kind = 0) {
  auto idle = RecordingState::Idle;
  if (!state.compare_exchange_strong(idle, job)) return false;
  if (job==RecordingState::Deleting && copying) {state=RecordingState::Idle;return false;}
  error = RecordingError::None;
  target_id = id;
  target_kind = kind;
  marker = stop_requested = false;
  pauseState = Pause::Live;
  marks = position_frames = 0;
  seekTo=UINT32_MAX;
  xTaskNotifyGive(worker);
  return true;
}

bool stream(Source &src, ClipFormat format, ClipWriter send, void *ctx, bool (*cancelled)()=nullptr) {
  const auto clip = src.clip;
  if (format == ClipFormat::Wav) {
    uint8_t header[44] = {
      'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',
      16,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,16,0,'d','a','t','a',0,0,0,0,
    };
    header[22] = clip.compact() ? 1 : 2;
    header[32] = 2 * header[22];
    NF::put32(header + 4, clip.wavSize() - 8);
    NF::put32(header + 24, WATCH_AUDIO_RATE);
    NF::put32(header + 28, WATCH_AUDIO_RATE * header[32]);
    NF::put32(header + 40, clip.wavSize() - sizeof(header));
    if (!send(ctx, header, sizeof(header))) return false;
    int16_t audio[block * 2];
    for (uint32_t pos = 0; pos < clip.frames; pos += block) {
      unsigned n = min(uint32_t(block), clip.frames - pos);
      if (!src.pcm(audio, n) || !send(ctx, reinterpret_cast<uint8_t *>(audio), header[32] * n)) return false;
      if (pos % (block*25) == 0) vTaskDelay(1);
    }
    return true;
  }
  if (!clip.compact()) return false;
  if (format == ClipFormat::Raw) {
    if (!src.file.seek(0)) return false;
    uint8_t buf[1024];
    size_t left = NF::headerSize + clip.frames / block * NF::stride;
    while (left) {
      size_t n = min(left, sizeof(buf));
      if (!src.read(buf, n) || !send(ctx, buf, n)) return false;
      left -= n;
    }
    return true;
  }
  NF::Ogg ogg(clip.id);
  if (format == ClipFormat::Ogg &&
      (!send(ctx, ogg.data, ogg.header()) || !send(ctx, ogg.data, ogg.tags()))) return false;
  const uint32_t total = clip.frames / block;
  for (uint32_t pos = 0; pos < total;) {
    // A long note can have no marks at all. Still yield to the user on
    // every batch, even when there is no data to pass to the callback.
    if(cancelled && cancelled())return false;
    unsigned n = min(uint32_t(NF::Ogg::batch), total - pos);
    for (unsigned i = 0; i < n; ++i) {
      NF::Packet packet;
      if (!src.read(&packet, sizeof(packet))) return false;
      if (cancelled && packet.flag>1)return false;
      if (format == ClipFormat::Marks && packet.flag) {
        char line[24];
        int length = snprintf(line, sizeof(line), "%lu\n", (unsigned long)((pos + i)*20));
        if (!send(ctx, reinterpret_cast<uint8_t *>(line), length)) return false;
      }
      if(format==ClipFormat::Ogg)ogg.add(n, i, packet);
    }
    pos += n;
    if (format == ClipFormat::Ogg && !send(ctx, ogg.data, ogg.wrap(pos == total ? 4 : 0, pos * 960, n, NF::payload)))
      return false;
    if (pos % 500 == 0) vTaskDelay(1);
  }
  return true;
}

void command_wav(const char *args) {
  if (Mica::locked) { Serial.println("WAV ERROR locked"); return; }
  if (!strcmp(args, "list")) {
    if (state != RecordingState::Idle) { Serial.println("WAV ERROR busy"); return; }
    halo_serial_binary(true);
    unsigned count = recordings_count();
    Serial.printf("WAV LIST %u\n", count);
    for (unsigned i = 0; i < count; ++i) {
      VoiceClip clip = recordings_clip(i);
      Serial.printf("%lu %lu\n", (unsigned long)clip.id, (unsigned long)clip.frames);
    }
    Serial.println("WAV END");
    halo_serial_binary(false);
    return;
  }
  char *end;
  uint32_t id = strtoul(args, &end, 10);
  VoiceClip clip = recordings_find(id);
  if (!clip.id || *end) { Serial.println("WAV ERROR recording unavailable"); return; }
  halo_serial_binary(true);
  uint32_t crc = 0;
  auto send = [](void *ctx, const uint8_t *buf, size_t size) {
    auto &sum = *static_cast<uint32_t *>(ctx);
    if (Mica::locked || Serial.write(buf, size) != size) return false;
    sum = esp_rom_crc32_le(sum, buf, size);
    return true;
  };
  auto idle = RecordingState::Idle;
  if (state.compare_exchange_strong(idle, RecordingState::Exporting)) {
    Source src;
    if (src.open(id, true)) {
      Serial.printf("WAV FILE %lu %lu\n", (unsigned long)id, (unsigned long)src.clip.wavSize());
      if (stream(src, ClipFormat::Wav, send, &crc)) Serial.printf("\nWAV END %08lx\n", (unsigned long)crc);
    } else Serial.println("WAV ERROR unreadable");
    state = RecordingState::Idle;
  } else Serial.println("WAV ERROR busy");
  halo_serial_binary(false);
}
}

void recordings_begin() {
  halo_command("wav", command_wav);
  clips = static_cast<VoiceClip *>(ps_calloc(MAX_CLIPS, sizeof(VoiceClip)));
  constexpr size_t opusScratchBytes = 120000; // celt/arch.h GLOBAL_STACK_SIZE
  scratch_ptr = global_stack = static_cast<char *>(ps_malloc(opusScratchBytes));
  if (!clips || !scratch_ptr || xTaskCreatePinnedToCore(recorder_task, "recordings", 14336, nullptr, 3, &worker, 0) != pdPASS) {
    free(clips);
    clips = nullptr;
    free(scratch_ptr);
    scratch_ptr = global_stack = nullptr;
    worker = nullptr;
    error = RecordingError::Memory;
    state = RecordingState::Unavailable;
  }
}

RecordingState recordings_state() { return state.load(); }
RecordingError recordings_error() { return error.load(); }
uint32_t recordings_position() { return position_frames.load(); }
uint32_t recordings_levels() { return sample_peaks.load(); }
uint32_t recordings_available(bool compact) { return availableBytes / (compact ? NF::stride * 50 : WATCH_AUDIO_RATE * 4); }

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

VoiceClip recordings_find(uint32_t id) {
  VoiceClip clip{};
  portENTER_CRITICAL(&catalog_lock);
  for (unsigned i = 0; i < clip_count; ++i) if (clips[i].id == id) { clip = clips[i]; break; }
  portEXIT_CRITICAL(&catalog_lock);
  return clip;
}

bool recordings_lock_files() {
  auto idle=RecordingState::Idle;
  return state.compare_exchange_strong(idle,RecordingState::Exporting);
}
void recordings_unlock_files(bool dirty) {
  if(dirty)refresh_free(recordings_count());
  state=RecordingState::Idle;
}
uint32_t recordings_free_bytes() {return writableBytes.load();}
void recordings_refresh_files(){refresh_clips();}

bool recordings_export(uint32_t id, ClipFormat format, ClipWriter send, void *ctx) {
  auto idle = RecordingState::Idle;
  if (!state.compare_exchange_strong(idle, RecordingState::Exporting)) return false;
  bool ok;
  {
    Source src;
    ok = src.open(id, format == ClipFormat::Wav) && stream(src, format, send, ctx);
  }
  state = RecordingState::Idle;
  return ok;
}

uint32_t recordings_last_id(){
  portENTER_CRITICAL(&catalog_lock);
  const uint32_t result=largest_id;
  portEXIT_CRITICAL(&catalog_lock);
  return result;
}
bool recordings_copy(uint32_t id,ClipFormat format,ClipWriter send,void *ctx,bool (*cancelled)()){
  if(copying.exchange(true))return false;
  bool ok=false;
  {
    Source src;
    if(state==RecordingState::Idle && src.open(id,false) &&
       (format==ClipFormat::Marks || (src.clip.compact()?format==ClipFormat::Ogg:format==ClipFormat::Wav)))
      ok=stream(src,format,send,ctx,cancelled);
  }
  copying=false;
  return ok;
}

bool recordings_start(uint8_t kind) { return kind <= 4 && request(RecordingState::Starting, 0, kind); }
bool recordings_pause(bool paused) {
  if (state != RecordingState::Recording || stop_requested || (!paused && (Mica::locked || Mica::closing))) return false;
  auto expected = paused ? Pause::Live : Pause::Paused;
  return pauseState.compare_exchange_strong(expected, paused ? Pause::Pausing : Pause::Resuming);
}
bool recordings_paused() {
  return state == RecordingState::Recording && pauseState == Pause::Paused;
}
void recordings_mark() {
  if (state == RecordingState::Recording && target_kind < 4 && pauseState == Pause::Live && !stop_requested)
    marker = true;
}
unsigned recordings_marks() { return marks; }
uint32_t recordings_mark_frame(unsigned ago) {
  const unsigned n=marks.load();
  return ago<n && ago<16 ? recentMarkers[(n-1-ago)%16].load() : UINT32_MAX;
}
void recordings_seek(uint32_t frame) {
  if (state==RecordingState::Playing) seekTo=frame;
}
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
