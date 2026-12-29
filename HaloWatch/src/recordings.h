#pragma once

#include <stdint.h>
#include <stddef.h>

enum class RecordingState { Loading, Idle, Starting, Recording, Saving, Playing, Deleting, Exporting, Unavailable, Initializing };
enum class RecordingError { None, Busy, Microphone, Filesystem, Full, Playback, Interrupted, Memory, Speaker, Muted, Silent };

struct VoiceClip {
  uint32_t id, frames, utc;
  uint8_t kind;  // 0 voice, 1 meeting, 2 idea, 3 dream, 4 stereo PCM
  bool compact() const { return kind != 4; }
  uint32_t wavSize() const { return 44 + frames * (compact() ? 2 : 4); }
};

void recordings_begin();
RecordingState recordings_state();
RecordingError recordings_error();
uint32_t recordings_position();
uint32_t recordings_levels();
uint32_t recordings_available(bool compact);
unsigned recordings_count();
VoiceClip recordings_clip(unsigned index);
VoiceClip recordings_find(uint32_t id);
bool recordings_start(uint8_t kind = 0);
// A paused note retains its open file and exclusive audio reservation.
// True only once the microphone is off and the last accepted block is stored.
constexpr uint32_t recordingPauseLimitMs = 15u * 60u * 1000u;
bool recordings_pause(bool paused);
bool recordings_paused();
void recordings_mark();
unsigned recordings_marks();
uint32_t recordings_mark_frame(unsigned ago);
void recordings_seek(uint32_t frame);
bool recordings_play(uint32_t id);
bool recordings_delete(uint32_t id);
bool recordings_initialize();
void recordings_stop();

// The workshop shares the recordings partition. Only the loop task holds
// this reservation, never a renderer, BLE callback or HTTP request.
bool recordings_lock_files();
void recordings_unlock_files(bool dirty);
// Called only by the owner of the file reservation after an atomic import.
void recordings_refresh_files();
uint32_t recordings_free_bytes();

enum class ClipFormat { Wav, Ogg, Marks, Raw };
using ClipWriter = bool (*)(void *, const uint8_t *, size_t);
bool recordings_export(uint32_t id, ClipFormat format, ClipWriter send, void *ctx);
uint32_t recordings_last_id();
// Read a finalized recording without invoking the decoder or reserving the
// microphone. A new recording / playback takes priority over background I/O.
bool recordings_copy(uint32_t id,ClipFormat format,ClipWriter send,void *ctx,bool (*cancelled)());
