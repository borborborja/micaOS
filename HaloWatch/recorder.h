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
static uint8_t rec_kind;
static constexpr LocalText REC_KINDS[] = {
  {"Voice note", "Nota de voz", "Nota de veu", "Nota vocale"}, {"Meeting", "Reunión", "Reunió", "Riunione"},
  {"Idea", "Idea", "Idea", "Idea"}, {"Dream", "Sueño", "Somni", "Sogno"}, {"Stereo", "Estéreo", "Estèreo", "Stereo"}
};
// The Mac AudioWorklet delivers mono samples. The board also has a stereo mode.
#ifdef MICA_WEB
static constexpr unsigned REC_TYPES=4;
#else
static constexpr unsigned REC_TYPES=5;
#endif
static char rec_detail[100];
static HaloItem rec_track, rec_progress;
static Layer recDetails;
static uint32_t rec_delete_id;
static int rec_armed = -1;
static bool rec_pressing,recShown;
static RecordingState rec_armed_state;
static constexpr uint32_t REC_PAUSED = 0xFFD58D;
static Press rec_press[7];
static HaloItem rec_title, rec_status, rec_time, rec_clip, rec_live_dot;
struct WaveArt { HaloItem bars[2][REC_BARS]; };
static WaveArt *waveArt;
static HaloItem rec_buttons[5], rec_icons[5];
static char rec_time_text[12], rec_clip_text[24];

static constexpr float REC_X[] = {108, CX, 358, 119, 347, 99, 367};
static constexpr float REC_Y[] = {316, 316, 316, 387, 387, 148, 148};
static constexpr float REC_RADIUS[] = {42, 53, 35, 30, 30, 36, 36};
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
  if (state==RecordingState::Recording)
    return button==0 || button==1 || (button==2 && rec_kind!=4 && !recordings_paused());
  switch (button) {
    case 0: return (idle && count) || state == RecordingState::Playing;
    case 1: return idle || state == RecordingState::Starting ||
                   (state == RecordingState::Unavailable && recordings_error() != RecordingError::Memory);
    case 2: return idle && count;
    case 3: return state==RecordingState::Playing || (idle && rec_selected > 0);
    case 4: return state==RecordingState::Playing || (idle && rec_selected + 1 < count);
    case 5: case 6: return (idle && count) || state==RecordingState::Playing;
    default: return false;
  }
}

static void rec_leave() { recShown=false; }
static void rec_enter() {
  recShown=true;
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
    const uint32_t peaks = (state == RecordingState::Recording && !recordings_paused()) ||
                           state == RecordingState::Playing ? recordings_levels() : 0;
    for (int channel = 0; channel < 2; ++channel) {
      auto &bars = rec_peaks[channel];
      for (int i = 1; i < REC_BARS; ++i) bars[i - 1] = bars[i];
      bars[REC_BARS - 1] = sqrtf(float((peaks >> (channel * 16)) & 0xFFFF) / 32768);
    }
  }

  HaloFinger &finger = halo_finger;
  if (state == RecordingState::Idle) {
    if (finger.drag_start && finger.horiz && finger.x0 > 62 && !finger.owner)
      halo_finger_claim(&rec_kind);
    if (finger.released && finger.owner == &rec_kind && fabsf(finger.x - finger.x0) > 40)
      rec_kind = (rec_kind + (finger.x > finger.x0 ? REC_TYPES-1 : 1)) % REC_TYPES;
    if (finger.tap && !finger.owner && finger.y < 115) rec_kind = (rec_kind + 1) % REC_TYPES;
  }
  if (state == RecordingState::Recording && !recordings_paused() && finger.tap && !finger.owner && finger.y < 260)
    recordings_mark();
  if (finger.owner) {
    rec_armed = -1;
    rec_pressing = false;
  } else if (finger.pressed) {
    rec_armed = -1;
    rec_pressing = false;
    for (int i = 0; i < 7; ++i) {
      const float dx = finger.x0 - REC_X[i], dy = finger.y0 - REC_Y[i];
      const bool hit=state==RecordingState::Playing && i==0 ? fabsf(finger.x0-CX)<148 && fabsf(dy)<40
                                                          : dx * dx + dy * dy <= REC_RADIUS[i] * REC_RADIUS[i];
      if (rec_enabled(i, state, count) && hit) {
        rec_armed = i;
        rec_armed_state=state;
        rec_pressing = true;
        break;
      }
    }
  }
  if (finger.dragging || (rec_armed>=0 && state!=rec_armed_state)) rec_armed = -1;
  if (finger.tap && rec_pressing && rec_armed>=0 && rec_enabled(rec_armed,state,count)) {
    switch (rec_armed) {
      case 0:
        if (state == RecordingState::Recording) recordings_pause(!recordings_paused());
        else if (state == RecordingState::Playing) recordings_stop();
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
        else if (recordings_start(rec_kind)) rec_selected = 0;
        break;
      case 2:
        if (state==RecordingState::Recording) { recordings_mark(); rec_delete_id=0; break; }
        if (rec_delete_id == clip.id) {
          recordings_delete(clip.id);
          rec_delete_id = 0;
        } else {
          rec_delete_id = clip.id;
          rec_delete_until = now + 2800;
        }
        break;
      case 5: case 6:
        pl_volume_set(pl_vol+(rec_armed==6?1:-1));
        break;
      case 3: case 4: {
        const bool backwards=rec_armed==3;
        if (state==RecordingState::Playing && clip.frames) {
          const uint32_t frame=recordings_position(),step=WATCH_AUDIO_RATE*15;
          recordings_seek(backwards ? (frame>step ? frame-step : 0u) : min(clip.frames-1,frame+step));
        } else if (backwards) --rec_selected;
        else ++rec_selected;
        break;
      }
    }
    if (rec_armed != 2) rec_delete_id = 0;
  }
  for (int i = 0; i < 7; ++i) press_update(rec_press[i], finger.down && rec_armed == i, dt);
  if (!finger.down) rec_armed = -1;
}

static const char *rec_state_text(RecordingState state) {
  switch (state) {
    case RecordingState::Loading: return tr({"Loading recordings", "Cargando grabaciones", "Carregant gravacions", "Carico le note"});
    case RecordingState::Starting:
#ifdef MICA_WEB
      return tr({"Confirm in the browser", "Confirma en el navegador", "Confirma al navegador", "Conferma nel browser"});
#else
      return tr({"Starting microphones", "Activando los micros", "Activant els micròfons", "Avvio microfoni"});
#endif
    case RecordingState::Recording:
      if (recordings_paused()) return tr({"Paused · mic off","Pausa · micro apagado","En pausa · micro apagat","Pausa · microfono spento"});
      if (rec_kind == 4) return tr({"Recording", "Grabando", "Gravant", "Registrazione"});
      snprintf(rec_detail, sizeof(rec_detail), tr({"Tap to mark · %u", "Toca para marcar · %u", "Toca per marcar · %u", "Tocca per segnare · %u"}), recordings_marks());
      return rec_detail;
    case RecordingState::Saving: return tr({"Saving", "Guardando", "Desant", "Salvataggio"});
    case RecordingState::Playing:
      snprintf(rec_detail,sizeof(rec_detail),tr({"Playing · %d %%","Reproduciendo · %d %%","Reproduint · %d %%","Riproduzione · %d %%"}),pl_vol*10);
      return rec_detail;
    case RecordingState::Deleting: return tr({"Deleting", "Borrando", "Suprimint", "Eliminazione"});
    case RecordingState::Exporting: return tr({"Exporting", "Exportando", "Exportant", "Esportazione"});
    case RecordingState::Initializing: return tr({"Initializing storage", "Iniciando el almacén", "Inicialitzant l’espai", "Inizializzo la memoria"});
    case RecordingState::Unavailable:
      if (recordings_error() == RecordingError::Memory)
        return tr({"Restart the watch", "Reinicia el reloj", "Reinicia el rellotge", "Riavvia l’orologio"});
      return rec_initialize_until
        ? tr({"Tap again to erase recordings", "Pulsa otra vez para borrar", "Torna a tocar per esborrar", "Ritocca per eliminare le note"})
        : tr({"Initialize storage", "Inicializar almacenamiento", "Inicialitza l’emmagatzematge", "Inizializza memoria"});
    default: break;
  }
  if (rec_delete_id) return tr({"Tap the bin again to delete", "Pulsa la papelera otra vez", "Toca la paperera un altre cop", "Ritocca il cestino per eliminare"});
  if (!pl_vol && recordings_count()) return tr({"Muted · tap +","Sin sonido · toca +","Sense so · toca +","Muto · tocca +"});
  switch (recordings_error()) {
    case RecordingError::Speaker: return tr({"Speaker error · retry","Error de altavoz · reintenta","Error d’altaveu · torna-hi","Errore audio · riprova"});
    case RecordingError::Silent: return tr({"Very quiet recording","Grabación muy baja","Gravació molt fluixa","Volume nota molto basso"});
    case RecordingError::Memory: return tr({"Low memory", "Falta memoria", "Falta memòria", "Memoria esaurita"});
    case RecordingError::Busy: return tr({"Audio in use", "Audio en uso", "Àudio en ús", "Audio in uso"});
    case RecordingError::Microphone: return tr({"Microphone error", "Error de micrófono", "Error del micròfon", "Errore microfono"});
    case RecordingError::Filesystem: return tr({"Storage error", "Error de almacenamiento", "Error d’emmagatzematge", "Errore memoria"});
    case RecordingError::Full: return tr({"Storage full", "Almacenamiento lleno", "Emmagatzematge ple", "Memoria piena"});
    case RecordingError::Playback: return tr({"Could not play audio", "No se pudo reproducir", "No s’ha pogut reproduir", "Riproduzione fallita"});
    case RecordingError::Interrupted: return tr({"Recording interrupted", "Grabación interrumpida", "Gravació interrompuda", "Registrazione interrotta"});
    default:
      if (recordings_count()) {
        snprintf(rec_detail,sizeof(rec_detail),tr({"Volume · %d %%","Volumen · %d %%","Volum · %d %%","Volume · %d %%"}),pl_vol*10);
        return rec_detail;
      }
      const unsigned seconds = recordings_available(rec_kind != 4);
      snprintf(rec_detail, sizeof(rec_detail), tr({"Free · %u min %02u s", "Libre · %u min %02u s", "Lliure · %u min %02u s", "Spazio · %u min %02u s"}), seconds / 60, seconds % 60);
      return rec_detail;
  }
}

static void rec_label(HaloItem &item, const HaloFont &font, const char *text, float x, float y,
                      uint32_t color, const HaloView &view, const HaloItem *background = &halo_black) {
  text_mid(item, font, text, halo_text_mid(font, text), x, y, 1, color, 1, background);
  halo_view_commit(item, view);
}

static void rec_details(const HaloView &view,const VoiceClip &clip,RecordingState state) {
  auto &l=recDetails;
  if (!l.begin(view)) return;
  if ((state==RecordingState::Idle && clip.id) || state==RecordingState::Playing) {
    for (int i=5;i<=6;++i) {
      const float x=REC_X[i],y=REC_Y[i];
      l.disc(x,y,28-3*halo_clamp01(rec_press[i].s.x),CARD_HI);
      l.pill(x,y,22,4,REC_TEAL);
      if (i==6) l.pill(x,y,4,22,REC_TEAL);
    }
  }
  if (state==RecordingState::Recording) {
    constexpr uint32_t minute=WATCH_AUDIO_RATE*60;
    const auto now=recordings_position();
    const float sweep=float(now%(minute*60))/(minute*60);
    l.arc(CX,CX,214,3,0,HALO_PI*2,0x243330);
    l.arc(CX,CX,214,4,0,HALO_PI*2*sweep,REC_TEAL);
    for (unsigned i=0;i<16;++i) {
      const auto frame=recordings_mark_frame(i);
      if (frame==UINT32_MAX || frame>now || now-frame>=minute) break;
      const float angle=2*HALO_PI*(frame%minute)/minute;
      l.disc(CX+225*sinf(angle),CX-225*cosf(angle),6,REC_TEAL);
    }
    const bool paused=recordings_paused();
    if (paused) {
      l.label(t20,tr({"Saves after 15 min paused","Se guarda tras 15 min en pausa",
                      "Es desa als 15 min de pausa","Si salva dopo 15 min di pausa"}),CX,220,DIM,1,352);
    } else if (rec_kind==3) {
      const uint32_t ink=0xE2CCFF;
      const float t=(halo_ms()%62832)*.001f;
      l.disc(CX,221,31,ink);
      l.disc(CX+12,211,27,0);
      for (int i=0;i<18;i++) {
        const float side=i&1 ? -1 : 1;
        const float x=CX+side*(52+15*(i/2)),y=220+23*sinf(i*2.7f+t*.5f);
        const float level=rec_peaks[i&1][i],r=1.6f+level*4;
        const auto color=i%3==0 ? 0xFFD59C : i&1 ? REC_BLUE:ink;
        if (i%3==0) {l.pill(x,y,3,r*3.1f,color);l.pill(x,y,r*3.1f,3,color);}
        else l.disc(x,y,r,color);
      }
    }
    const float x=REC_X[0],y=REC_Y[0],mx=REC_X[2];
    if (!paused) {
      l.pill(x-6,y,7,26,REC_TEAL);
      l.pill(x+6,y,7,26,REC_TEAL);
    }
    l.label(t20,paused?tr({"Resume","Reanuda","Reprèn","Riprendi"}):
                       tr({"Pause","Pausa","Pausa","Pausa"}),x,y+52,REC_TEAL,1,90);
    if (rec_kind!=4 && !paused) {
      l.pill(mx,y,24,5,REC_BLUE);l.pill(mx,y,5,24,REC_BLUE);
      l.label(t20,tr({"Mark","Marca","Marca","Segno"}),mx,y+52,REC_BLUE,1,90);
    }
  } else if (state==RecordingState::Playing) {
    l.pill(CX,316,294-8*halo_clamp01(rec_press[0].s.x),76,REC_TEAL);
    l.label(t_title,tr({"Stop","Detener","Atura","Ferma"}),CX,316,0x0B2824,1,240);
    l.pill(REC_X[3],REC_Y[3],68,46,CARD_HI);
    l.pill(REC_X[4],REC_Y[4],68,46,CARD_HI);
    l.label(t20,"-15 s",REC_X[3],REC_Y[3],REC_TEAL,.86f,48);
    l.label(t20,"+15 s",REC_X[4],REC_Y[4],REC_TEAL,.86f,48);
  } else if (state==RecordingState::Idle) {
    if (clip.id && clip.kind<5) {
      char stamp[76];
      if (Mica::validTime(clip.utc)) {
        const time_t when=clip.utc;
        tm date{};
        localtime_r(&when,&date);
        snprintf(stamp,sizeof(stamp),"%s · %02d/%02d · %02d:%02d",tr(REC_KINDS[clip.kind]),date.tm_mday,date.tm_mon+1,date.tm_hour,date.tm_min);
      } else snprintf(stamp,sizeof(stamp),"%s",tr(REC_KINDS[clip.kind]));
      l.label(t20,stamp,CX,206,REC_BLUE,1,365);
    }
    if (clip.id) {
      char space[60];
      snprintf(space,sizeof(space),tr({"%u min free","%u min libres","%u min lliures","%u min liberi"}),recordings_available(rec_kind!=4)/60);
      l.label(t20,space,CX,238,DIM,.96f,314);
    } else l.label(t20,tr({"Swipe to change type","Desliza para cambiar el tipo","Llisca per canviar el tipus","Scorri per cambiare tipo"}),CX,238,DIM,.96f,314);
    l.dots(REC_TYPES,rec_kind,433,REC_TEAL);
  }
  l.finish();
}
static void rec_layout(const HaloView &view) {
  const RecordingState state = recordings_state();
  const RecordingError error = recordings_error();
  const unsigned count = recordings_count();
  const VoiceClip clip = recordings_clip(rec_selected);
  const bool capturing = rec_capturing(state), recording = state == RecordingState::Recording;
  const bool paused=recording && recordings_paused();
  const uint32_t signal=paused ? REC_PAUSED : REC_RED;
  const uint32_t seconds = ((capturing || state == RecordingState::Playing) ? recordings_position() : clip.frames) /
                           WATCH_AUDIO_RATE;
  snprintf(rec_time_text, sizeof(rec_time_text), "%02lu:%02lu",
           (unsigned long)seconds / 60, (unsigned long)seconds % 60);
  if (clip.id) snprintf(rec_clip_text, sizeof(rec_clip_text), "R%03lu · %u/%u", (unsigned long)clip.id, rec_selected + 1, count);
  const char *clip_text = clip.id ? rec_clip_text : tr({"No recordings", "Sin grabaciones", "Cap gravació", "Nessuna nota"});
  if (state == RecordingState::Unavailable && error == RecordingError::Memory)
    clip_text = tr({"Low memory", "Falta memoria", "Falta memòria", "Memoria esaurita"});
  else if (state == RecordingState::Unavailable)
    clip_text = rec_initialize_until ? tr({"Deletes all recordings", "Borra todas las grabaciones", "Esborra totes les gravacions", "Cancella tutte le note"})
                                    : tr({"Storage unavailable", "Almacenamiento inaccesible", "Espai no disponible", "Memoria non disponibile"});

  rec_label(rec_title, t_title, tr(REC_KINDS[state == RecordingState::Playing ? clip.kind : rec_kind]), CX, 64, REC_TEAL, view);
  float progress = recording ? (recordings_position() % (WATCH_AUDIO_RATE * 60)) / (WATCH_AUDIO_RATE * 60.0f) :
                   state == RecordingState::Playing && clip.frames ? recordings_position() / float(clip.frames) : 0;
  for (auto *arc : {&rec_track, &rec_progress}) {
    arc->kind = HI_ARC;
    arc->x = arc->y = CX; arc->w = 6; arc->r = 225;
    arc->scale = 1; arc->alpha = recording || state == RecordingState::Playing;
    arc->color = arc == &rec_track ? 0x242629 : recording ? signal : REC_TEAL;
    arc->a0 = 0; arc->a1 = 2 * HALO_PI * (arc == &rec_track ? 1 : progress);
    arc->on_black = true;
    halo_view_commit(*arc, view);
  }
  rec_details(view,clip,state);
  const uint32_t status_color = recording || rec_delete_id || error != RecordingError::None ? signal : DIM;
  rec_label(rec_status, t20, rec_state_text(state), CX, 104, status_color, view);
  rec_label(rec_time, n48, rec_time_text, CX, 153, recording ? signal : TEXT, view);
  if (recording) {
    snprintf(rec_clip_text,sizeof(rec_clip_text),tr({"%u min left","Quedan %u min","Queden %u min","Restano %u min"}),recordings_available(rec_kind!=4)/60);
    clip_text=rec_clip_text;
  }
  rec_label(rec_clip, t20, clip_text, CX, 387, count && !recording ? TEXT : DIM, view);

  rec_live_dot.kind = HI_CIRCLE;
  rec_live_dot.x = 143;
  rec_live_dot.y = 153;
  rec_live_dot.r = 5;
  rec_live_dot.color = REC_RED;
  rec_live_dot.alpha = recording && !paused ? 0.65f + 0.35f * sinf(halo_ms() * 0.007f) : 0;
  rec_live_dot.scale = 1;
  rec_live_dot.on_black = true;
  halo_view_commit(rec_live_dot, view);

  for (int channel = 0; channel < 2; ++channel) {
    for (int bar = 0; bar < REC_BARS; ++bar) {
      HaloItem &item = waveArt->bars[channel][bar];
      const float level = rec_peaks[channel][bar];
      item.kind = HI_RRECT;
      item.x = CX + (bar - (REC_BARS - 1) / 2.0f) * 13.0f;
      item.y = 206 + channel * 39;
      item.w = 7;
      item.h = 4 + 30 * level;
      item.r = 3.5f;
      item.scale = 1;
      item.color = channel == 0 ? REC_BLUE : REC_TEAL;
      item.alpha = (recording && !paused && rec_kind!=3) || state==RecordingState::Playing ? 0.2f + level * 0.8f : 0;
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
    const bool playing=state==RecordingState::Playing, play=i==0 && state==RecordingState::Idle && enabled;
    button.alpha = playing ? 0 : enabled ? 1 : recording ? 0 : 0.32f;
    button.color = play ? REC_TEAL : main || confirm ? REC_RED : CARD_HI;
    button.on_black = true;
    text_mid(rec_icons[i], ic24, icons[i], halo_text_mid(ic24, icons[i]), REC_X[i], REC_Y[i],
             main ? 1.28f : play ? 1.04f : 0.88f, play ? 0x0B2824 : main || confirm ? REC_RED_DARK : TEXT, enabled ? 1 : 0.38f, &button);
    halo_view_commit(button, view);
    if (playing ||
        (recording && !main && !(paused && i==0))) rec_icons[i].alpha=0;
    halo_view_commit(rec_icons[i], view);
  }
}

static void rec_draw() {
  halo_item_draw(rec_track), halo_item_draw(rec_progress);
  halo_item_draw(rec_title);
  halo_item_draw(rec_status);
  halo_item_draw(rec_time);
  halo_item_draw(rec_clip);
  halo_item_draw(rec_live_dot);
  for (auto &row : waveArt->bars) for (auto &bar : row) halo_item_draw(bar);
  for (int i = 0; i < 5; ++i) {
    halo_item_draw(rec_buttons[i]);
    halo_item_draw(rec_icons[i]);
  }
  recDetails.draw();
}

static const HaloScreen RECORDER_SCREEN = {rec_enter, rec_update, rec_layout, rec_draw, false, HALO_HOME_BOTH, rec_leave};
