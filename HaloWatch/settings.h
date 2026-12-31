// settings.h — the "Settings" screen: a list of sections as the gallery's cards ("Display": the screen's brightness,
// display.h; "Battery": the level and its history, battery.h; "Language": the interface language). A tap opens the section right over the settings
// (halo_nav_open from an open screen; back — swipe from the left edge, to the face — down from the top or up from the
// bottom edge).
//
// The brightness, lock and language are kept in the "halowatch" NVS namespace: read in
// setup() before halo_begin (the panel starts at the saved brightness, locked or not), written from loop() (a flash
// write stalls the other core for a moment — not in the middle of a frame); the brightness 0.8 s after the last change
// (not on every step of a drag), the lock at once.
//
// The transition to the Weather screen used to be chosen here (Zoom, Fade, Slide; radio buttons and "Try it") — now it
// is Fade, fixed (docs/halo.md, section 10; the command fx N still switches it until a reboot, to compare).
// Included from HaloWatch.ino after display.h and battery.h.
#include <Preferences.h>
#include "connection_screen.h"
#include "node_screen.h"
#include "diagnosis_screen.h"

static constexpr int SE_LANG_N = (int)WatchLanguage::Count;
static constexpr const char *SE_LANG_NAMES[SE_LANG_N] = {"English", "Castellano", "Català", "Italiano"};
static constexpr uint32_t SE_LANG_ACCENT = 0xA8C7FA;
static constexpr uint32_t SE_LANG_SELECTED = 0x273953;
static constexpr float SE_LANG_W = 312;
static constexpr float SE_LANG_H = 59;
static constexpr float SE_LANG_GAP = 70;
static constexpr float SE_LANG_Y = 136;
static Press se_lang_press[SE_LANG_N];
static HaloItem se_lang_head, se_lang_bg[SE_LANG_N], se_lang_label[SE_LANG_N], se_lang_radio[SE_LANG_N],
    se_lang_mark[SE_LANG_N];
static int se_lang_armed = -1;

static void language_enter() {
  se_lang_armed = -1;
  for (auto &p : se_lang_press) halo_spring_set(p.s, 0), p.going_down = false;
}

static void language_update(float dt) {
  const HaloFinger &f = halo_finger;
  if (f.pressed) {
    se_lang_armed = -1;
    if (!f.owner && fabsf(f.x0 - CX) < SE_LANG_W / 2) {
      for (int i = 0; i < SE_LANG_N; ++i) {
        if (fabsf(f.y0 - (SE_LANG_Y + i * SE_LANG_GAP)) < SE_LANG_H / 2) se_lang_armed = i;
      }
    }
  }
  if (f.dragging || f.owner) se_lang_armed = -1;
  if (f.tap && se_lang_armed >= 0) watch_set_language((WatchLanguage)se_lang_armed);
  for (int i = 0; i < SE_LANG_N; ++i) press_update(se_lang_press[i], i == se_lang_armed && f.down, dt);
  if (!f.down) se_lang_armed = -1;
}

static void language_layout(const HaloView &v) {
  const char *title = tr(UI_LANGUAGE);
  text_mid(se_lang_head, t_title, title, halo_text_mid(t_title, title), CX, 71, 1, TEXT, 1, &halo_black);
  se_lang_head.on_black = true;
  halo_view_commit(se_lang_head, v);
  const float mark_mid = halo_text_mid(ic24, "\uf00c");
  const int selected = (int)watch_language();
  for (int i = 0; i < SE_LANG_N; ++i) {
    const float y = SE_LANG_Y + i * SE_LANG_GAP;
    const bool active = i == selected;
    const float press = halo_clamp01(se_lang_press[i].s.x);
    HaloItem &bg = se_lang_bg[i];
    bg.kind = HI_RRECT, bg.x = CX, bg.y = y, bg.w = SE_LANG_W, bg.h = SE_LANG_H;
    bg.r = SE_LANG_H / 2 - 12 * press, bg.scale = 1, bg.alpha = 1;
    bg.color = active ? SE_LANG_SELECTED : CARD_HI, bg.on_black = true;
    halo_view_commit(bg, v);
    text_base(se_lang_label[i], t24, SE_LANG_NAMES[i], CX - SE_LANG_W / 2 + 32, y + 8, 1, TEXT, 1, &bg);
    halo_view_commit(se_lang_label[i], v);
    HaloItem &radio = se_lang_radio[i];
    radio.kind = active ? HI_CIRCLE : HI_ARC;
    radio.x = CX + SE_LANG_W / 2 - 38, radio.y = y, radio.r = active ? 17 : 13;
    radio.w = 2, radio.a0 = 0, radio.a1 = 2 * HALO_PI, radio.scale = 1, radio.alpha = 1;
    radio.color = active ? SE_LANG_ACCENT : DIM, radio.on_black = false;
    halo_view_commit(radio, v);
    text_mid(se_lang_mark[i], ic24, "\uf00c", mark_mid, CX + SE_LANG_W / 2 - 38, y, 0.7f,
             SE_LANG_SELECTED, active ? 1 : 0, &radio);
    halo_view_commit(se_lang_mark[i], v);
  }
}

static void language_draw() {
  halo_item_draw(se_lang_head);
  for (int i = 0; i < SE_LANG_N; ++i) {
    halo_item_draw(se_lang_bg[i]);
    halo_item_draw(se_lang_label[i]);
    halo_item_draw(se_lang_radio[i]);
    halo_item_draw(se_lang_mark[i]);
  }
}

static const HaloScreen LANGUAGE_SCREEN = {language_enter, language_update, language_layout, language_draw,
                                           false, HALO_HOME_BOTH};

struct SeRow {
  LocalText title, sub;
  const char *icon;
  uint32_t color;
  const HaloScreen *screen;
};
static const SeRow SE_ROWS[] = {
    {MORE_TITLE, {"face, sound, power", "esfera, sonido, energía", "esfera, so, energia", "quadrante, audio, energia"}, "\uf004", 0x8BEBCC, &OPTIONS_SCREEN},
    {HomePages::title, {"faces and widgets","esferas y widgets","esferes i ginys","quadranti e widget"}, "\uf185", 0xFFCA83, &HomePages::screen},
    {ConnectionScreen::title, {"Bluetooth and Wi-Fi","Bluetooth y Wi-Fi","Bluetooth i Wi-Fi","Bluetooth e Wi-Fi"}, "\uf0c1", 0x8BEBCC, &ConnectionScreen::screen},
    {WifiScreen::title, {"networks and status","redes y estado","xarxes i estat","reti e stato"}, "\uf0c1", 0xA8C7FA, &WifiScreen::screen},
    {NodeScreen::title, {"chat and server","chat y servidor","xat i servidor","chat e server"}, "\uf0c1", 0x8BEBCC, &NodeScreen::screen},
    {HistoryScreen::title, {"view and storage","vista y guardado","vista i desament","vista e salvataggio"}, "\uf130", 0xCDB2FF, &HistoryScreen::screen},
    {UI_DISPLAY, {"brightness and sleep","brillo y reposo","brillantor i repòs","luce e riposo"}, "\uf042", 0xFDD663, &DISPLAY_SCREEN},
    {UI_BATTERY, {"level and history", "nivel e historial", "nivell i historial", "livello e cronologia"}, "\uf240", 0x5CF08A, &BATTERY_SCREEN},
    {UI_LANGUAGE, {"", "", "", ""}, "\uf0ac", SE_LANG_ACCENT, &LANGUAGE_SCREEN},
    {DiagnosisScreen::title, {"logs for Pocket","registros para Pocket","registres per a Pocket","registri per Pocket"}, "\uf013", 0xFFCA83, &DiagnosisScreen::screen},
    {BackupScreen::title, {"Android and WebDAV","Android y WebDAV","Android i WebDAV","Android e WebDAV"}, "\uf0c1", 0x8BEBCC, &BackupScreen::screen},
    {{"Screen lock","Bloqueo","Bloqueig","Blocco schermo"}, {"PIN or pattern","PIN o patrón","PIN o patró","PIN o sequenza"}, "\uf013", 0xCDB2FF, &Privacy::SETTINGS},
    {ButtonSettings::title, {"double, triple, hold","doble, triple, largo","doble, triple, llarg","doppio, triplo, lungo"}, "\uf054", 0x8BEBCC, &ButtonSettings::screen},
    {{"System","Sistema","Sistema","Sistema"}, {"info and power","info y apagado","info i apagada","info e spegnimento"}, "\uf013", 0xFFB4AB, &SYSTEM_SCREEN},
    {FormatScreen::title, {"erase watch data","borrar datos del reloj","esborra les dades","cancella i dati"}, "\uf2ed", 0xFFB4AB, &FormatScreen::screen},
};
#define SE_N (int)(sizeof(SE_ROWS) / sizeof(SE_ROWS[0]))
static HaloList se_list;
static Press se_press[SE_N];
static int se_armed = -1;
static float se_mid_icon;
static HaloItem se_head;
static CardArt<SE_N> *settingsArt;
static Preferences se_prefs;
static bool se_prefs_ready;
static int se_saved = -1, se_seen = -1;  // the brightness in flash; the last one seen and when it changed
static uint32_t se_changed_at;

static bool se_lock_saved;
static uint8_t se_minutes_saved;
static uint32_t se_minutes_failed_at;
static uint8_t se_raise_saved=1;
static uint32_t se_raise_failed_at;
static uint8_t se_cover_saved;
static uint32_t se_cover_failed_at;
static uint8_t se_debug_saved;
static uint32_t se_debug_failed_at;
static WatchLanguage se_language_saved;
static uint32_t se_language_failed_at;
static Mica::Connections::Order se_order_saved;
static uint32_t se_order_failed_at;

static void settings_load() {
  se_prefs_ready = se_prefs.begin("halowatch", false);
  if (!se_prefs_ready) return;
  se_debug_saved=se_prefs.getUChar("diagnose",0)==1;
  if(se_debug_saved)MDiag::log.set(true,true);
  dp_value = se_saved = se_seen = constrain((int)se_prefs.getUChar("bright", DP_DEFAULT), 0, DP_STEPS);
  dp_locked = se_lock_saved = se_prefs.getBool("lock", false);
  se_minutes_saved=Mica::Screen::validDelay(se_prefs.getUChar("lockMinutes",0));
  Mica::Screen::lockMinutes=se_minutes_saved;
  se_raise_saved=se_prefs.getUChar("raise",1)==1;
  Mica::Screen::raiseToWake=se_raise_saved;
  se_cover_saved=se_prefs.getUChar("cover",0)==1;
  Mica::Screen::coverToSleep=se_cover_saved;
  const uint8_t language = se_prefs.getUChar("lang", (uint8_t)WatchLanguage::Catalan);
  se_language_saved = language < SE_LANG_N ? (WatchLanguage)language : WatchLanguage::Catalan;
  watch_set_language(se_language_saved);
  se_order_saved=Mica::Connections::decode(se_prefs.getUChar("networkOrder",0));
  Mica::Connections::order=se_order_saved;
}
static void save_screen_option(const char *key,uint8_t value,uint8_t &saved,
                               uint32_t &failedAt,std::atomic<bool> &failed){
  if(value!=saved && (!failedAt || millis()-failedAt>=2000)){
    if(se_prefs_ready && se_prefs.putUChar(key,value)==sizeof(uint8_t))saved=value;
    else failedAt=millis()|1;
  }
  if(value==saved)failedAt=0;
  failed=failedAt!=0;
}
static void settings_save_poll() {  // from loop()
  using namespace Mica::Screen;
  save_screen_option("lockMinutes",lockMinutes,se_minutes_saved,se_minutes_failed_at,delaySaveFailed);
  save_screen_option("raise",raiseToWake,se_raise_saved,se_raise_failed_at,raiseSaveFailed);
  save_screen_option("cover",coverToSleep,se_cover_saved,se_cover_failed_at,coverSaveFailed);
  save_screen_option("diagnose",MDiag::log.enabled,se_debug_saved,se_debug_failed_at,MDiag::log.saveFailed);
  const auto order=Mica::Connections::order.load();
  if(order==se_order_saved){
    se_order_failed_at=0;
    Mica::Connections::saveFailed=false;
  }else if(!se_order_failed_at || millis()-se_order_failed_at>=2000){
    if(se_prefs_ready && se_prefs.putUChar("networkOrder",uint8_t(order))==sizeof(uint8_t)){
      se_order_saved=order;
      se_order_failed_at=0;
      Mica::Connections::saveFailed=false;
    }else{
      se_order_failed_at=millis()|1;
      Mica::Connections::saveFailed=true;
    }
  }
  if (!se_prefs_ready) return;
  if (!Mica::Screen::gate.enabled() && dp_locked != se_lock_saved && se_prefs.putBool("lock",dp_locked))
    se_lock_saved = dp_locked;  // at once
  const WatchLanguage language = watch_language();
  if (language == se_language_saved) se_language_failed_at = 0;
  else if (!se_language_failed_at || millis() - se_language_failed_at >= 2000) {
    if (se_prefs.putUChar("lang", (uint8_t)language) == sizeof(uint8_t)) se_language_saved = language;
    else se_language_failed_at = millis();
  }
  const int v = dp_value;
  if (v != se_seen) se_seen = v, se_changed_at = millis();
  if (v != se_saved && millis() - se_changed_at > 800) {
    if(se_prefs.putUChar("bright", v)==sizeof(uint8_t)) {
      se_saved = v;
      LOG("brightness %d/%d (%d) saved\n", v, DP_STEPS, DP_LEVEL[v]);
    } else se_changed_at = millis();
  }
}

static void settings_build() {
  float h[SE_N + 1];
  h[0] = M_HEAD_H;
  for (int i = 0; i < SE_N; i++) h[i + 1] = M_ITEM_H;
  halo_list_init(se_list, h, SE_N + 1, 64, 330, true);
  se_mid_icon = halo_text_mid(ic24, SE_ROWS[0].icon);
}

static void settings_enter() {  // from the top
  halo_list_reset(se_list);
  se_armed = -1;
  for (auto &p : se_press) halo_spring_set(p.s, 0), p.going_down = false;
}

static void settings_update(float dt) {
  HaloFinger &f = halo_finger;
  halo_list_update(se_list, dt);
  if (f.pressed) {  // which row the finger came down on (rows are the list's items 1..)
    const int i = halo_list_hit(se_list, f.y0) - 1;
    se_armed = i >= 0 && i < SE_N && fabsf(f.x0 - CX) < M_ITEM_W / 2 * se_list.fx[i + 1].s ? i : -1;
  }
  if (f.dragging) se_armed = -1;
  if (f.tap && se_armed >= 0) halo_nav_open(*SE_ROWS[se_armed].screen);
  for (int i = 0; i < SE_N; i++) press_update(se_press[i], i == se_armed && f.down, dt);
  if (!f.down) se_armed = -1;
}

static void settings_layout(const HaloView &v) {
  const HaloListFx &h = se_list.fx[0];
  if (se_list.moving && v.a > 0 && v.s >= 0.999f) halo_subpixel = true;
  const char *title = tr(UI_SETTINGS);
  text_mid(se_head, t_title, title, halo_text_mid(t_title, title), CX, h.top + M_HEAD_H / 2, 1, TEXT, h.a_bg,
           &halo_black);
  se_head.on_black = true;
  halo_view_commit(se_head, v);
  for (int k = 0; k < SE_N; k++) {  // a card as in the gallery: a colored circle with the icon, the title, the subtitle
    const HaloListFx &f = se_list.fx[k + 1];
    const SeRow &d = SE_ROWS[k];
    const bool vis = halo_list_item_visible(se_list, k + 1);
    const float s = f.s, hh = M_ITEM_H * s, w = M_ITEM_W * s, x0 = CX - w / 2, y0 = f.top;
    const float p = halo_clamp01(se_press[k].s.x), ac = vis ? f.a_c : 0, ix = x0 + 56 * s, iy = y0 + hh / 2;
    HaloItem &bg = settingsArt->bg[k];  // pressed — the corners squeeze (26 dp -> 18 dp)
    bg.kind = HI_RRECT, bg.x = CX, bg.y = y0 + hh / 2, bg.w = M_ITEM_W, bg.h = M_ITEM_H, bg.scale = s;
    bg.r = 52 + (36 - 52) * p, bg.color = CARD_HI, bg.alpha = vis ? f.a_bg : 0, bg.on_black = true;
    HaloItem &dc = settingsArt->disc[k];
    dc.kind = HI_CIRCLE, dc.x = ix, dc.y = iy, dc.r = 32, dc.scale = s, dc.color = d.color, dc.alpha = ac;
    dc.on_black = true;
    text_mid(settingsArt->icon[k], ic24, d.icon, se_mid_icon, ix, iy, s, 0x1B1B1F, ac, &dc);
    text_base(settingsArt->title[k], t24, tr(d.title), x0 + 104 * s, y0 + 46 * s, s, TEXT, ac, &bg);
    const char *sub = d.screen == &LANGUAGE_SCREEN ? watch_language_name() : tr(d.sub);
    text_base(settingsArt->sub[k], t20, sub, x0 + 104 * s, y0 + 80 * s, s, DIM, ac, &bg);
    halo_view_commit(bg, v), halo_view_commit(dc, v), halo_view_commit(settingsArt->icon[k], v);
    halo_view_commit(settingsArt->title[k], v), halo_view_commit(settingsArt->sub[k], v);
  }
}

static void settings_draw() {
  halo_item_draw(se_head);
  for (int k = 0; k < SE_N; k++) {
    halo_item_draw(settingsArt->bg[k]), halo_item_draw(settingsArt->disc[k]), halo_item_draw(settingsArt->icon[k]);
    halo_item_draw(settingsArt->title[k]), halo_item_draw(settingsArt->sub[k]);
  }
}

// To the face — both ways, as on the gallery list: down from the top edge or up from the bottom edge (only from the very
// edge: the rest of the screen scrolls the list)
static const HaloScreen SETTINGS = {settings_enter, settings_update, settings_layout, settings_draw, false, HALO_HOME_BOTH};
