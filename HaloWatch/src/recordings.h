#pragma once

#include <stdint.h>

enum class RecordingState { Loading, Idle, Starting, Recording, Saving, Playing, Deleting, Exporting, Unavailable, Initializing };
enum class RecordingError { None, Busy, Microphone, Filesystem, Full, Playback, Interrupted };

struct VoiceClip {
  uint32_t id;
  uint32_t frames;
};

void recordings_begin();
RecordingState recordings_state();
RecordingError recordings_error();
uint32_t recordings_position();
uint32_t recordings_levels();
unsigned recordings_count();
VoiceClip recordings_clip(unsigned index);
bool recordings_start();
bool recordings_play(uint32_t id);
bool recordings_delete(uint32_t id);
bool recordings_initialize();
void recordings_stop();
