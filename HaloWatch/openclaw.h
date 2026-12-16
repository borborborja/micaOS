#pragma once

#include "localization.h"
#include "src/openclaw_link.h"

// A turn-taking voice session on the OpenClaw Gateway. The status text and bars use actual session/audio state.
static HaloItem claw_title, claw_dot, claw_time, claw_backdrop, claw_center, claw_ring, claw_arcs[3], claw_bars[9];
static HaloItem claw_icon, claw_state, claw_caption, claw_lines[2], claw_button, claw_button_text;
static bool claw_armed;
static float claw_phase, claw_level;
static char claw_timer[8], claw_text[2][152], claw_last_text[152];

static void claw_build() {
  WatchClaw::begin();
}

static bool claw_active() {
  return WatchClaw::active();
}

static void claw_stop() {
  WatchClaw::stop();
}

static void claw_enter() {
  WatchClaw::enter();
  claw_armed = false;
  claw_phase = claw_level = 0;
}

static void claw_update(float dt) {
  using namespace WatchClaw;
  const HaloFinger &finger = halo_finger;
  const Snapshot current = snapshot();
  if (finger.pressed) claw_armed = !finger.owner && fabsf(finger.x0 - CX) < 112 && fabsf(finger.y0 - 379) < 36;
  if (finger.dragging || finger.owner) claw_armed = false;
  if (finger.tap && claw_armed) {
    if (claw_active()) claw_stop();
    else if (current.state != Setup) start(watch_language_code());
  }
  if (!finger.down) claw_armed = false;
  if (claw_active()) claw_phase = fmodf(claw_phase + dt * 2.4f, 2 * HALO_PI);
  const float audio = fminf(1, sqrtf(current.level / 9000.0f));
  claw_level += (audio - claw_level) * fminf(1, dt * 15);
}

static constexpr float CLAW_ORB_Y = 145;

static const char *claw_status(WatchClaw::State state) {
  using namespace WatchClaw;
  switch (state) {
    case Setup: return tr({"Set up OpenClaw", "Configura OpenClaw", "Configura OpenClaw"});
    case Idle: return tr({"Ready to talk", "Todo listo", "A punt per parlar"});
    case JoiningWiFi: return tr({"Joining Wi-Fi", "Conectando al Wi-Fi", "Connectant al Wi-Fi"});
    case Securing: return tr({"Verifying connection", "Verificando conexión", "Verificant la connexió"});
    case Linking: return tr({"Opening the call", "Abriendo la llamada", "Obrint la trucada"});
    case Listening: return tr({"Listening", "Escuchando", "Escoltant"});
    case Thinking: return tr({"Thinking", "Pensando", "Pensant"});
    case Speaking: return tr({"OpenClaw is speaking", "OpenClaw está hablando", "OpenClaw està parlant"});
    case Ending: return tr({"Ending the call", "Terminando la llamada", "Acabant la trucada"});
    case WiFiError: return tr({"Wi-Fi unavailable", "Wi-Fi no disponible", "Wi-Fi no disponible"});
    case TLSError: return tr({"Bridge unreachable", "Puente inaccesible", "Pont inaccessible"});
    case Pairing: return tr({"Approve the bridge", "Autoriza el puente", "Autoritza el pont"});
    case BridgeAuth: return tr({"Set up the bridge again", "Vuelve a configurar el puente", "Torna a configurar el pont"});
    case Busy: return tr({"Bridge busy", "Puente ocupado", "Pont ocupat"});
    case GatewayError: return tr({"Connection lost", "Conexión perdida", "Connexió perduda"});
    case TalkError: return tr({"Talk unavailable", "Talk no disponible", "Talk no disponible"});
    case AudioError: return tr({"Audio unavailable", "Audio no disponible", "Àudio no disponible"});
  }
  return "";
}

static const char *claw_hint(WatchClaw::State state) {
  using namespace WatchClaw;
  switch (state) {
    case Setup: return tr({"Connect by USB to configure", "Conecta por USB para configurar", "Connecta per USB per configurar"});
    case Idle: return tr({"Live voice conversation", "Conversación de voz en directo", "Conversa de veu en directe"});
    case Speaking: return tr({"Microphone paused", "Micrófono en pausa", "Micròfon en pausa"});
    case WiFiError: return tr({"Check the 2.4 GHz network", "Comprueba la red de 2,4 GHz", "Comprova la xarxa de 2,4 GHz"});
    case TLSError: return tr({"Check the address and certificate", "Revisa la dirección y el certificado", "Revisa l’adreça i el certificat"});
    case Pairing: return tr({"Accept it in OpenClaw", "Acéptalo en OpenClaw", "Accepta’l a l’OpenClaw"});
    case BridgeAuth: return tr({"Use USB to pair it again", "Conéctalo por USB", "Connecta’l per USB"});
    case Busy: return tr({"Another call is active", "Hay otra llamada activa", "Hi ha una altra trucada activa"});
    case GatewayError: return tr({"Check the gateway and the bridge", "Revisa el gateway y el puente", "Revisa la passarel·la i el pont"});
    case TalkError: return tr({"Check Realtime Talk in OpenClaw", "Revisa Realtime Talk en OpenClaw", "Revisa Realtime Talk a l’OpenClaw"});
    case AudioError: return tr({"Check the recorder and speaker", "Revisa la grabadora y el altavoz", "Revisa la gravadora i l’altaveu"});
    default: return "";
  }
}

static void claw_centered(HaloItem &item, const HaloView &view, const HaloFont &font, const char *text,
                          float y, uint32_t color, float alpha = 1, const HaloItem *background = &halo_black,
                          float scale = 1) {
  text_mid(item, font, text, halo_text_mid(font, text), CX, y, scale, color, alpha, background);
  item.on_black = true;
  halo_view_commit(item, view);
}

static void claw_circle(HaloItem &item, const HaloView &v, float x, float y, float radius, uint32_t color) {
  item.kind = HI_CIRCLE;
  item.x = x, item.y = y, item.r = radius, item.color = color;
  item.scale = 1, item.alpha = 1, item.on_black = true;
  halo_view_commit(item, v);
}

static void claw_pill(HaloItem &item, const HaloView &v, float x, float y, float width, float height,
                      uint32_t color, float alpha = 1) {
  item.kind = HI_RRECT;
  item.x = x, item.y = y, item.w = width, item.h = height, item.r = height / 2, item.color = color;
  item.scale = 1, item.alpha = alpha, item.on_black = true;
  halo_view_commit(item, v);
}

static void claw_arc(HaloItem &item, const HaloView &v, float radius, float width, float begin, float end,
                     uint32_t color, float alpha) {
  item.kind = HI_ARC;
  item.x = CX, item.y = CLAW_ORB_Y, item.r = radius, item.w = width;
  item.a0 = begin, item.a1 = end, item.color = color;
  item.scale = 1, item.alpha = alpha, item.on_black = true;
  halo_view_commit(item, v);
}

static const char *claw_previous(const char *begin, const char *pos) {
  if (pos == begin) return begin;
  do {
    --pos;
  } while (pos > begin && (static_cast<uint8_t>(*pos) & 0xC0) == 0x80);
  return pos;
}

static const char *claw_wrap_tail(const char *text, const char *end, char *line, size_t capacity, int width) {
  const char *start = end;
  const char *word = nullptr;
  while (start > text) {
    const char *next = claw_previous(text, start);
    const size_t size = end - next;
    if (size >= capacity) break;
    memcpy(line, next, size);
    line[size] = 0;
    if (halo_text_width(t20, line) > width) break;
    start = next;
    if (*start == ' ') word = start;
  }
  if (start > text && word) start = word;
  const char *visible = start < end && *start == ' ' ? start + 1 : start;
  const size_t size = end - visible;
  memcpy(line, visible, size);
  line[size] = 0;
  return start;
}

static void claw_layout(const HaloView &v) {
  using namespace WatchClaw;
  const Snapshot s = snapshot();
  const bool active = claw_active();
  const bool ready = s.state == Listening || s.state == Speaking || s.state == Thinking;
  const bool showingTranscript = ready && s.excerpt[0];
  const bool button = s.state != Setup;
  const bool error = s.state >= WiFiError;
  const uint32_t accent = error ? 0xFF957D : s.state == Speaking ? 0xFFC575 : s.state == Thinking ? 0xB4A7FF
                               : s.state == Listening ? 0x64EAC5 : 0x86C8FF;
  claw_centered(claw_title, v, t_title, "OpenClaw", 49, 0xFFF8EE, 1, &halo_black, 0.88f);
  const uint32_t seconds = s.started ? (millis() - s.started) / 1000 : 0;
  snprintf(claw_timer, sizeof(claw_timer), "%02lu:%02lu", (unsigned long)(seconds / 60) % 100,
           (unsigned long)(seconds % 60));
  claw_centered(claw_time, v, t20, claw_timer, 233, 0xA6B6C5, ready, &halo_black, 0.86f);
  const float pulse = active ? (sinf(claw_phase) + 1) * 0.5f : 0;
  claw_circle(claw_dot, v, 193, 233, ready ? 4.5f : 0, accent);
  claw_circle(claw_backdrop, v, CX, CLAW_ORB_Y, 72, 0x101A25);
  claw_circle(claw_center, v, CX, CLAW_ORB_Y, 53, s.state == Speaking ? 0x3B2520 : 0x122F33);
  claw_arc(claw_ring, v, 76, 2, -HALO_PI, HALO_PI, 0x233440, 1);
  const float sweep = 0.58f + pulse * 0.18f + claw_level * 0.4f;
  claw_arc(claw_arcs[0], v, 75, 4, -0.85f - sweep, -0.85f + sweep, accent, 0.84f);
  claw_arc(claw_arcs[1], v, 75, 4, 1.65f - sweep, 1.65f + sweep, accent, 0.58f + pulse * 0.28f);
  claw_arc(claw_arcs[2], v, 82, 2, -2.05f - sweep, -2.05f + sweep, accent, 0.35f + claw_level * 0.6f);
  const bool bars = ready || (active && s.state != Ending);
  claw_centered(claw_icon, v, ic24, "\uf130", CLAW_ORB_Y, accent, !bars, &claw_center, 1.4f);
  for (int i = 0; i < 9; ++i) {
    const float falloff = 1 - abs(i - 4) * 0.18f;
    const float anim = 0.55f + sinf(claw_phase * 2 + i * 0.88f) * 0.4f;
    const float energy = ready ? 5 + claw_level * 63 * falloff * anim : 5 + anim * 22 * falloff;
    claw_pill(claw_bars[i], v, CX + (i - 4) * 9.5f, CLAW_ORB_Y, 5, energy, accent, bars ? 0.74f + falloff * 0.26f : 0);
  }
  claw_centered(claw_state, v, t24, claw_status(s.state), 261, 0xFFF8EE);
  const char *caption = showingTranscript ? (s.assistant ? "OpenClaw" : tr({"You", "Tú", "Tu"})) : "";
  claw_centered(claw_caption, v, t20, caption, 290, accent, showingTranscript, &halo_black, 0.88f);
  if (showingTranscript && strcmp(claw_last_text, s.excerpt)) {
    strlcpy(claw_last_text, s.excerpt, sizeof(claw_last_text));
    const char *end = s.excerpt + strlen(s.excerpt);
    if (halo_text_width(t20, s.excerpt) <= 314) {
      strlcpy(claw_text[0], s.excerpt, sizeof(claw_text[0]));
      claw_text[1][0] = 0;
    } else {
      const char *second = claw_wrap_tail(s.excerpt, end, claw_text[1], sizeof(claw_text[1]), 302);
      claw_wrap_tail(s.excerpt, second, claw_text[0], sizeof(claw_text[0]), 316);
    }
  }
  claw_centered(claw_lines[0], v, t20, showingTranscript ? claw_text[0] : claw_hint(s.state), 314, 0xC5D0DB);
  claw_centered(claw_lines[1], v, t20, showingTranscript ? claw_text[1] : "", 339, 0xC5D0DB);
  const bool hangup = active;
  const uint32_t buttonColor = hangup ? 0x543829 : 0xA5E9FF;
  const char *action = hangup ? tr({"End call", "Colgar", "Penja"})
                       : error ? tr({"Try again", "Reintentar", "Torna-hi"})
                       : tr({"Start call", "Iniciar llamada", "Truca"});
  claw_pill(claw_button, v, CX, 382, 206, claw_armed ? 51 : 56, buttonColor, button);
  claw_centered(claw_button_text, v, t24, action, 382, hangup ? 0xFFDABF : 0x10232A, button, &claw_button);
}

static void claw_draw() {
  for (const HaloItem *item : {&claw_title, &claw_dot, &claw_time, &claw_backdrop, &claw_center, &claw_ring})
    halo_item_draw(*item);
  for (auto &item : claw_arcs) halo_item_draw(item);
  for (auto &item : claw_bars) halo_item_draw(item);
  for (const HaloItem *item : {&claw_icon, &claw_state, &claw_caption, &claw_lines[0], &claw_lines[1],
                               &claw_button, &claw_button_text}) halo_item_draw(*item);
}

static const HaloScreen OPENCLAW = {claw_enter, claw_update, claw_layout, claw_draw, false, HALO_HOME_BOTH, claw_stop};
