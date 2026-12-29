#pragma once

#include <Halo.h>
#include "../localization.h"

constexpr unsigned WATCH_AUDIO_RATE = 24000;

void watch_audio_setup();
bool watch_audio_begin();
void watch_audio_music(HaloAudioFill fill);
bool watch_audio_claim(HaloAudioFill fill);
void watch_audio_release(HaloAudioFill fill);

// Exclusive stereo capture. Calls to read and stop belong to the owner that started the microphone.
enum class WatchMicIssue : uint8_t {
  None, Bus=8, Busy=9, Reserved=10, Missing=11, Registers=12, Start=13, Memory=14, Lock=15, NoSignal=16
};
inline const char *watch_mic_hint(WatchMicIssue issue){
  switch(issue){
    case WatchMicIssue::NoSignal:
      return tr({"No mic signal · check recorder","Micro sin señal · prueba la grabadora","Micro sense senyal · prova la gravadora","Nessun segnale · prova il registratore"});
    case WatchMicIssue::Busy:case WatchMicIssue::Reserved:
      return tr({"Mic busy · stop recording","Micro ocupado · para la grabación","Micro ocupat · atura la gravació","Microfono occupato · ferma la registrazione"});
    case WatchMicIssue::Memory:
      return tr({"Low memory for mic","Falta memoria para el micro","Falta memòria per al micro","Memoria insufficiente per il microfono"});
    case WatchMicIssue::Missing:case WatchMicIssue::Registers:
      return tr({"Mic not responding · ES7210","Micro sin respuesta · ES7210","El micro no respon · ES7210","Microfono non risponde · ES7210"});
    default:
      return tr({"Mic error · I2S","Fallo del micro · I2S","Error del micro · I2S","Errore microfono · I2S"});
  }
}
// Reject only digital silence. Keep quiet speech, including short greetings.
inline bool watch_mic_signal(const int16_t *stereo,int frames){
  for(int i=0;i<frames;++i)if((int(stereo[2*i])+stereo[2*i+1])/2)return true;
  return false;
}
bool watch_mic_start(WatchMicIssue &issue);
bool watch_mic_start();
bool watch_note_mic_start();
void watch_mic_stop();
int watch_mic_read(int16_t *interleaved_stereo, size_t frames, uint32_t timeout_ms);
