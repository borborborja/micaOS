#pragma once
#include <Arduino.h>
using HaloAudioFill=int(*)(int16_t *,int);
#ifndef HALO_AUDIO_OVERRUN
#define HALO_AUDIO_OVERRUN (-2)
#endif
