#pragma once

#include <Halo.h>

constexpr unsigned WATCH_AUDIO_RATE = 24000;

void watch_audio_setup();
bool watch_audio_begin();
void watch_audio_music(HaloAudioFill fill);
bool watch_audio_claim(HaloAudioFill fill);
void watch_audio_release(HaloAudioFill fill);

// Exclusive stereo capture. Calls to read and stop belong to the owner that started the microphone.
bool watch_mic_start();
bool watch_note_mic_start();
void watch_mic_stop();
int watch_mic_read(int16_t *interleaved_stereo, size_t frames, uint32_t timeout_ms);
