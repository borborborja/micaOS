#pragma once

#include "localization.h"
#include "src/recordings.h"
#include "src/watch_audio.h"

static constexpr int REC_BARS = 20;
static constexpr uint32_t REC_RED = 0xFFA8A5, REC_RED_DARK = 0x420D1A;
static constexpr uint32_t REC_BLUE = 0xA8CAFF, REC_TEAL = 0x75E1D2;
static float rec_peaks[2][REC_BARS];
static uint32_t rec_last_wave, rec_delete_until, rec_initialize_until;
static unsigned rec_selected;
static uint32_t rec_delete_id;
static int rec_armed = -1;
static bool rec_pressing;
static Press rec_press[5];
static HaloItem rec_title, rec_status, rec_time, rec_clip, rec_live_dot;
static HaloItem rec_wave[2][REC_BARS];
static HaloItem rec_buttons[5], rec_icons[5];
static char rec_time_text[12], rec_clip_text[24];

static constexpr float REC_X[] = {108, CX, 358, 119, 347};
static constexpr float REC_Y[] = {316, 316, 316, 387, 387};
static constexpr float REC_RADIUS[] = {35, 53, 35, 25, 25};
static constexpr const char *REC_PLAY = "", *REC_STOP = "", *REC_MIC = "", *REC_DELETE = "",
                            *REC_PREV = "", *REC_NEXT = "", *REC_SETUP = "", *REC_CONFIRM = "";

static bool recorder_busy() {
  switch (recordings_state()) {
    case RecordingState::Loading:
    case RecordingState::Starting:
    case RecordingState::Recording:
    case RecordingState::Saving:
    case RecordingState::Playing:
    case RecordingState::Deleting:
    case RecordingState::Exporting:
    case RecordingState::Initializing:
      return true;
    default: return false;
  }
}

static void recorder_begin() {
  watch_audio_setup();
  recordings_begin();
}

static bool rec_capturing(RecordingState state) {
  return state == RecordingState::Starting || state == RecordingState::Recording || state == RecordingState::Saving;
}

static bool rec_enabled(int button, RecordingState state, unsigned count) {
  const bool idle = state == RecordingState::Idle;
  switch (button) {
    case 0: return (idle && count) || state == RecordingState::Playing;
    case 1: return idle || state == RecordingState::Starting || state == RecordingState::Recording ||
                   state == RecordingState::Unavailable;
    case 2: return idle && count;
    case 3: return idle && rec_selected > 0;
    case 4: return idle && rec_selected + 1 < count;
    default: return false;
  }
}

static void rec_enter() {
  rec_armed = -1;
  rec_pressing = false;
  rec_delete_id = 0;
  rec_initialize_until = 0;
  if (!rec_capturing(recordings_state())) memset(rec_peaks, 0, sizeof(rec_peaks));
  for (auto &press : rec_press) {
    halo_spring_set(press.s, 0);
    press.going_down = false;
  }
}

static void rec_update(float dt) {
  const RecordingState state = recordings_state();
  const unsigned count = recordings_count();
  if (rec_selected >= count) rec_selected = count ? count - 1 : 0;
  const VoiceClip clip = recordings_clip(rec_selected);
  const uint32_t now = halo_ms();
  if (rec_delete_id && (rec_delete_id != clip.id || int32_t(now - rec_delete_until) >= 0)) rec_delete_id = 0;
  if (rec_initialize_until && (state != RecordingState::Unavailable || int32_t(now - rec_initialize_until) >= 0))
    rec_initialize_until = 0;

  if (now - rec_last_wave >= 43) {
    rec_last_wave = now;
    const uint32_t peaks = state == RecordingState::Recording ? recordings_levels() : 0;
    for (int channel = 0; channel < 2; ++channel) {
      auto &bars = rec_peaks[channel];
      for (int i = 1; i < REC_BARS; ++i) bars[i - 1] = bars[i];
      bars[REC_BARS - 1] = sqrtf(float((peaks >> (channel * 16)) & 0xFFFF) / 32768);
    }
  }

  HaloFinger &finger = halo_finger;
  if (finger.owner) {
    rec_armed = -1;
    rec_pressing = false;
  } else if (finger.pressed) {
    rec_armed = -1;
    rec_pressing = false;
    for (int i = 0; i < 5; ++i) {
      const float dx = finger.x0 - REC_X[i], dy = finger.y0 - REC_Y[i];
      if (rec_enabled(i, state, count) && dx * dx + dy * dy <= REC_RADIUS[i] * REC_RADIUS[i]) {
        rec_armed = i;
        rec_pressing = true;
        break;
      }
    }
  }
  if (finger.dragging) rec_armed = -1;
  if (finger.tap && rec_pressing) {
    switch (rec_armed) {
      case 0:
        if (state == RecordingState::Playing) recordings_stop();
        else recordings_play(clip.id);
        break;
      case 1:
        if (state == RecordingState::Unavailable) {
          if (rec_initialize_until) {
            recordings_initialize();
            rec_initialize_until = 0;
          } else {
            rec_initialize_until = now + 5000;
          }
        } else if (rec_capturing(state)) recordings_stop();
        else if (recordings_start()) rec_selected = 0;
        break;
      case 2:
        if (rec_delete_id == clip.id) {
          recordings_delete(clip.id);
          rec_delete_id = 0;
        } else {
          rec_delete_id = clip.id;
          rec_delete_until = now + 2800;
        }
        break;
      case 3: --rec_selected; break;
      case 4: ++rec_selected; break;
    }
    if (rec_armed != 2) rec_delete_id = 0;
  }
  for (int i = 0; i < 5; ++i) press_update(rec_press[i], finger.down && rec_armed == i, dt);
  if (!finger.down) rec_armed = -1;
}

static const char *rec_state_text(RecordingState state) {
  switch (state) {
    case RecordingState::Loading: return tr({"Loading recordings", "Cargando grabaciones", "Carregant gravacions"});
    case RecordingState::Starting: return tr({"Starting microphones", "Activando los micros", "Activant els micròfons"});
    case RecordingState::Recording: return tr({"Recording", "Grabando", "Gravant"});
    case RecordingState::Saving: return tr({"Saving", "Guardando", "Desant"});
    case RecordingState::Playing: return tr({"Playing", "Reproduciendo", "Reproduint"});
    case RecordingState::Deleting: return tr({"Deleting", "Borrando", "Suprimint"});
    case RecordingState::Exporting: return tr({"Exporting over USB", "Exportando por USB", "Exportant per USB"});
    case RecordingState::Initializing: return tr({"Initializing storage", "Iniciando el almacén", "Inicialitzant l’espai"});
    case RecordingState::Unavailable:
      return rec_initialize_until
        ? tr({"Tap again to erase recordings", "Pulsa otra vez para borrar", "Torna a tocar per esborrar"})
        : tr({"Initialize storage", "Inicializar almacenamiento", "Inicialitza l’emmagatzematge"});
    default: break;
  }
  if (rec_delete_id) return tr({"Tap the bin again to delete", "Pulsa la papelera otra vez", "Toca la paperera un altre cop"});
  switch (recordings_error()) {
    case RecordingError::Busy: return tr({"Audio in use", "Audio en uso", "Àudio en ús"});
    case RecordingError::Microphone: return tr({"Microphone error", "Error de micrófono", "Error del micròfon"});
    case RecordingError::Filesystem: return tr({"Storage error", "Error de almacenamiento", "Error d’emmagatzematge"});
    case RecordingError::Full: return tr({"Storage full", "Almacenamiento lleno", "Emmagatzematge ple"});
    case RecordingError::Playback: return tr({"Could not play audio", "No se pudo reproducir", "No s’ha pogut reproduir"});
    case RecordingError::Interrupted: return tr({"Recording interrupted", "Grabación interrumpida", "Gravació interrompuda"});
    default: return tr({"Stereo · Dual microphones", "Estéreo · Dos micrófonos", "Estèreo · Dos micròfons"});
  }
}

static void rec_label(HaloItem &item, const HaloFont &font, const char *text, float x, float y,
                      uint32_t color, const HaloView &view, const HaloItem *background = &halo_black) {
  text_mid(item, font, text, halo_text_mid(font, text), x, y, 1, color, 1, background);
  halo_view_commit(item, view);
}

static void rec_layout(const HaloView &view) {
  const RecordingState state = recordings_state();
  const RecordingError error = recordings_error();
  const unsigned count = recordings_count();
  const VoiceClip clip = recordings_clip(rec_selected);
  const bool capturing = rec_capturing(state), recording = state == RecordingState::Recording;
  const uint32_t seconds = ((capturing || state == RecordingState::Playing) ? recordings_position() : clip.frames) /
                           WATCH_AUDIO_RATE;
  snprintf(rec_time_text, sizeof(rec_time_text), "%02lu:%02lu",
           (unsigned long)seconds / 60, (unsigned long)seconds % 60);
  if (clip.id) snprintf(rec_clip_text, sizeof(rec_clip_text), "R%03lu · %u/%u", (unsigned long)clip.id, rec_selected + 1, count);
  const char *clip_text = clip.id ? rec_clip_text : tr({"No recordings", "Sin grabaciones", "Cap gravació"});
  if (state == RecordingState::Unavailable)
    clip_text = rec_initialize_until ? tr({"Deletes all recordings", "Borra todas las grabaciones", "Esborra totes les gravacions"})
                                    : tr({"Storage unavailable", "Almacenamiento inaccesible", "Espai no disponible"});

  rec_label(rec_title, t_title, tr({"Recorder", "Grabadora", "Gravadora"}), CX, 64, TEXT, view);
  const uint32_t status_color = recording || rec_delete_id || error != RecordingError::None ? REC_RED : DIM;
  rec_label(rec_status, t20, rec_state_text(state), CX, 104, status_color, view);
  rec_label(rec_time, n48, rec_time_text, CX, 153, recording ? REC_RED : TEXT, view);
  rec_label(rec_clip, t20, clip_text, CX, 387, count ? TEXT : DIM, view);

  rec_live_dot.kind = HI_CIRCLE;
  rec_live_dot.x = 143;
  rec_live_dot.y = 153;
  rec_live_dot.r = 5;
  rec_live_dot.color = REC_RED;
  rec_live_dot.alpha = recording ? 0.65f + 0.35f * sinf(halo_ms() * 0.007f) : 0;
  rec_live_dot.scale = 1;
  rec_live_dot.on_black = true;
  halo_view_commit(rec_live_dot, view);

  for (int channel = 0; channel < 2; ++channel) {
    for (int bar = 0; bar < REC_BARS; ++bar) {
      HaloItem &item = rec_wave[channel][bar];
      const float level = rec_peaks[channel][bar];
      item.kind = HI_RRECT;
      item.x = CX + (bar - (REC_BARS - 1) / 2.0f) * 13.0f;
      item.y = 206 + channel * 39;
      item.w = 7;
      item.h = 4 + 30 * level;
      item.r = 3.5f;
      item.scale = 1;
      item.color = channel == 0 ? REC_BLUE : REC_TEAL;
      item.alpha = 0.2f + level * 0.8f;
      item.on_black = true;
      halo_view_commit(item, view);
    }
  }
  const char *icons[] = {state == RecordingState::Playing ? REC_STOP : REC_PLAY,
                        state == RecordingState::Unavailable ? (rec_initialize_until ? REC_CONFIRM : REC_SETUP) :
                        capturing ? REC_STOP : REC_MIC, REC_DELETE, REC_PREV, REC_NEXT};
  for (int i = 0; i < 5; ++i) {
    const bool enabled = rec_enabled(i, state, count);
    const bool main = i == 1, confirm = i == 2 && rec_delete_id;
    HaloItem &button = rec_buttons[i];
    button.kind = HI_CIRCLE;
    button.x = REC_X[i];
    button.y = REC_Y[i];
    button.r = REC_RADIUS[i] - (main ? 0 : 7) - 4 * halo_clamp01(rec_press[i].s.x);
    button.scale = 1;
    button.alpha = enabled ? 1 : 0.32f;
    button.color = main || confirm ? REC_RED : CARD_HI;
    button.on_black = true;
    text_mid(rec_icons[i], ic24, icons[i], halo_text_mid(ic24, icons[i]), REC_X[i], REC_Y[i],
             main ? 1.28f : 0.88f, main || confirm ? REC_RED_DARK : TEXT, enabled ? 1 : 0.38f, &button);
    halo_view_commit(button, view);
    halo_view_commit(rec_icons[i], view);
  }
}

static void rec_draw() {
  halo_item_draw(rec_title);
  halo_item_draw(rec_status);
  halo_item_draw(rec_time);
  halo_item_draw(rec_clip);
  halo_item_draw(rec_live_dot);
  for (auto &row : rec_wave) for (auto &bar : row) halo_item_draw(bar);
  for (int i = 0; i < 5; ++i) {
    halo_item_draw(rec_buttons[i]);
    halo_item_draw(rec_icons[i]);
  }
}

static const HaloScreen RECORDER_SCREEN = {rec_enter, rec_update, rec_layout, rec_draw, false, HALO_HOME_BOTH};
