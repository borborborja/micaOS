// micaOS for Waveshare ESP32-S3-Touch-AMOLED-1.75C. Halo draws each frame
// on two cores. UI state belongs to update(), blocking work to loop/tasks.
#pragma GCC optimize("O3", "fast-math")
#include <Halo.h>
#include <halo_cover.h>
#include <new>
SET_LOOP_TASK_STACK_SIZE(16384);
#include "src/halo_assets.h"
#include "localization.h"
#include "src/device.h"
#include "src/diagnosis.h"
#include "src/conversation.h"
#include "src/studio.h"
#include "src/backup.h"
#include "src/casa_link.h"

#define W 466
#define CX 233.0f
#define DP 2.0f  // 1 dp Wear OS ≈ 2 пикселя этого экрана
static inline bool halo_clock_valid() { return Mica::validTime(time(nullptr)); }

// Цвета — как в AmoledWear
#define TEXT 0xFFF8EE     // тёплый белый
#define DIM 0x9E9E9E      // второстепенное
#define CARD_HI 0x2E3034  // кнопка (surfaceContainerHigh)

static HaloSpringK K_M3_DEFAULT, K_PRESS, K_RELEASE, K_SC_VIS, K_PAGER;
struct Press {  // нажатие кнопки (ниже — press_update)
  HaloSpring s;
  bool going_down;
};

// Текст по середине букв (mid — halo_text_mid) в (x, y): так ставит текст WearKit (text_center). on — на чём лежит
// (сплошная карточка, круг или &halo_black): края букв тогда — готовыми цветами, без смешивания
static void text_mid(HaloItem &it, const HaloFont &f, const char *s, float mid, float x, float y, float sc,
                     uint32_t color, float alpha, const HaloItem *on) {
  it.kind = HI_TEXT, it.font = &f, it.text = s, it.align = 1, it.color = color, it.on_black = false, it.on = on;
  it.x = x, it.y = y + (f.line / 2.0f - mid) * sc, it.scale = sc, it.alpha = alpha;
}
// Текст от левого края x, базовая линия — на y
static void text_base(HaloItem &it, const HaloFont &f, const char *s, float x, float y, float sc, uint32_t color,
                      float alpha, const HaloItem *on) {
  it.kind = HI_TEXT, it.font = &f, it.text = s, it.align = 0, it.color = color, it.on_black = false, it.on = on;
  it.x = x, it.y = y + (f.line / 2.0f - f.ascent) * sc, it.scale = sc, it.alpha = alpha;
}

// ---------- Нажатие (как у кнопок Wear OS: RoundButton.kt) ----------
// 0 — отпущена, 1 — нажата. Нажатие — очень быстрая пружина (fast × 9), отпускание — медленная с отскоком. Даже
// короткий тап доигрывает нажатие хотя бы до 0,75 — и только потом отпускает: нажатие всегда видно
static void press_update(Press &p, bool held, float dt, const HaloSpringK &k_down = K_PRESS) {
  if (held) p.going_down = true;
  else if (p.going_down && p.s.x >= 0.75f) p.going_down = false;
  p.s.target = p.going_down ? 1 : 0;
  halo_spring_run(p.s, p.going_down ? k_down : K_RELEASE, dt);
}

// ---------- Карточки ----------
struct Entry {
  LocalText title, sub;
  const char *icon;
  uint32_t color;
};
enum GalleryEntry { ENTRY_OPENCLAW, ENTRY_RECORDER, ENTRY_TODAY, ENTRY_ALARM, ENTRY_WEATHER,
                    ENTRY_PHONE, ENTRY_WEB, ENTRY_ORBIT, ENTRY_MUSIC, ENTRY_SETTINGS, ENTRY_CALENDAR };
static constexpr LocalText GALLERY_TITLE{"Apps", "Apps", "Apps", "App"};
static constexpr LocalText MORE_TITLE{"Personalise", "Personalizar", "Personalitza", "Personalizza"};
static constexpr LocalText CALENDAR_TITLE{"Calendar","Calendario","Calendari","Calendario"};
static const Entry ENTRIES[] = {
    {{"Assistant", "Asistente", "Assistent", "Assistente"}, {"voice and OpenClaw", "voz y OpenClaw", "veu i OpenClaw", "voce e OpenClaw"}, "\uf130", 0x8BEBCC},
    {{"Recorder", "Grabadora", "Gravadora", "Registratore"}, {"notes and markers", "notas y marcas", "notes i marques", "note e marcatori"}, "\uf001", 0xFFABA0},
    {{"Today", "Hoy", "Avui", "Oggi"}, {"agenda and notifications", "agenda y notificaciones", "agenda i notificacions", "agenda e notifiche"}, "\uf054", 0xCDB2FF},
    {{"Clocks", "Relojes", "Rellotges", "Orologi"}, {"alarm and timer", "alarma y temporizador", "alarma i temporitzador", "sveglia e timer"}, "\uf0f3", 0xFDD663},
    {{"Weather", "Tiempo", "Temps", "Meteo"}, {"hourly forecast", "previsión por horas", "previsió per hores", "previsioni orarie"}, "\uf185", 0xFFB36C},
    {{"Bluetooth", "Bluetooth", "Bluetooth", "Bluetooth"}, {"connect a phone", "conecta el móvil", "connecta el mòbil", "collega il telefono"}, "\uf0c1", 0xA8C7FA},
    {{"Web panel", "Panel web", "Panell web", "Pannello web"}, {"Wi-Fi, notes and updates", "Wi-Fi, notas y versiones", "Wi-Fi, notes i versions", "Wi-Fi, note e novità"}, "\uf0ac", 0x8BEBCC},
    {{"Orbit","Órbita","Òrbita","Orbita"}, {"play with a friend","juega con un amigo","juga amb un amic","gioca con un amico"}, "\uf185", 0xCDB2FF},
    {{"Music", "Música", "Música", "Musica"}, {"piano classics", "clásicos de piano", "clàssics de piano", "classici al piano"}, "\uf028", 0xF6B5EA},
    {UI_SETTINGS, {"display and language", "pantalla e idioma", "pantalla i idioma", "schermo e lingua"}, "\uf013", 0xA8C7FA},
    {CALENDAR_TITLE, {"day, week and month","día, semana y mes","dia, setmana i mes","giorno, settimana e mese"}, "31", 0x8BEBCC},
};
static const Entry STORE_ENTRY={
  {"Catalogue","Catálogo","Catàleg","Catalogo"},
  {"faces, pets and apps","esferas, mascotas y apps","esferes, mascotes i apps","quadranti, mascotte e app"},
  "\uf0ac",0xFDD663
};
#define N_ENTRIES (int)(sizeof(ENTRIES) / sizeof(ENTRIES[0]))

// ---------- Меню: лента карточек ----------
#define M_ITEM_H 104.0f  // кнопка с подписью: 52 dp
#define M_ITEM_W 410.0f
#define M_HEAD_H 64.0f
#define TT_R 219.0f      // радиус середины букв времени сверху (отступ от края 2 dp)
// Кнопка у края в конце ленты (EdgeButton, как пример WearKit «Кнопка у края»): сверху — скруглённые углы, бока — по
// изгибу экрана с отступом 20 px, низ — плавной дугой в 3 dp от края (эллипс: внизу нет острия). Растёт снизу, пока ленту листают к концу: высота — ровно по
// прокрутке, а скачок больше 16 dp без прокрутки — пружиной 400/1 (ScreenScaffold.kt). Ниже 30 dp гаснет фон, ниже
// 38 dp — надпись (EdgeButton.kt). Нажатие «сжимает» верхние углы, как у карточек; открывает заглушку «More»
#define EB_FULL 107.0f         // во весь рост: 140 px (70 dp) выдвигалась слишком далеко — край по пробе пальцем
#define EB_R 227.0f            // низ — по кругу экрана с отступом 3 dp
#define EB_W 300.0f
// Keep slots 11–18 stable on the simulator, USB and button paths.
#define EB_ID (N_ENTRIES+int(Mini::slots))
static HaloList menu;
static constexpr int FIRST_MINI=N_ENTRIES, MAX_ROWS=N_ENTRIES+Mini::slots+1;
// Keep the existing app, customisation, launcher and lamp IDs unchanged.
static constexpr int CATALOGUE_ID=EB_ID+3;
static_assert(MAX_ROWS+1<=HALO_LIST_MAX && N_ENTRIES==11);
static Press m_press[MAX_ROWS];
static int m_armed = -1, open_req = -1, cur;  // cur — открытый пункт
static volatile int cmd_open = -1;
static float tt_k = 1;             // время сверху: 1 — на месте, 0 — уехало (ScrollAway)
static float ui_lock;              // блокировка (display.h): 0..1 — время сверху гаснет за первую половину, потом замок
static int pw_bright = -1;         // Always On (power.h): яркость панели в нём (−1 — своя у display.h)
static bool pw_keep_lit;           // гаснем в Always On или уже в нём: на нуле яркости панель не выключать
static HaloSpring sc_pos;          // индикатор прокрутки: положение (догоняет за 500 мс)
static HaloSpring sc_vis;          // и видимость: виден, пока листают, гаснет через 2 с покоя (пружина k=400)
static uint32_t sc_idle_ms;
static HaloMask tt_mask;           // время сверху, «запечённое» по дуге в маску (раз в минуту)
static float tt_x, tt_y, mid_icon, mid_time;
static char time_str[8] = "--:--";
static int clock_h = -1, clock_m = -1;
static WatchLanguage clock_language = WatchLanguage::Count;
static HaloItem m_head, m_time, m_sc[3];
template<int Count> struct CardArt {
  HaloItem bg[Count], disc[Count], icon[Count], title[Count], sub[Count];
};
struct MenuArt : CardArt<MAX_ROWS> {
  struct Tile {
    uint16_t colors[2]={0,halo_565(0x152124)};
    uint8_t cells[32]{};
    HaloImage image{8,8,colors,nullptr,nullptr,cells,0};
    void set(const Mini::Info &app) {
      for(unsigned j=0;j<8;++j)
        for(unsigned x=0;x<8;x+=2)cells[4*j+x/2]=
          ((app.icon[j]&(128u>>x))?16:0)|((app.icon[j]&(64u>>x))?1:0);
      image.stamp=app.crc;
    }
  } tiles[Mini::slots];
  Studio::Catalog catalog;
  uint8_t ids[MAX_ROWS]{};
  int rows=0;
  uint32_t version=UINT32_MAX;
};
static MenuArt *menuArt;
static HaloSpring eb_h;  // видимая высота кнопки у края, px
static HaloSpringK K_EB;
static Press eb_press;
static bool eb_armed;
static HaloItem m_eb, m_eb_txt;

// Пришли на циферблат (halo_nav_face зовёт enter главного): в следующий раз галерея — с начала, как при запуске
static void menu_refresh() {
  auto &art=*menuArt;
  art.version=Studio::revision();
  Studio::catalog(art.catalog);
  art.rows=0;
  for(unsigned pos=0;pos<N_ENTRIES;++pos) {
    const unsigned i=pos==3?unsigned(ENTRY_CALENDAR):pos>3?pos-1:pos;
    if(!(art.catalog.hidden&(1u<<i)))art.ids[art.rows++]=uint8_t(i);
    if(i==ENTRY_PHONE)art.ids[art.rows++]=CATALOGUE_ID;
    if(i==ENTRY_OPENCLAW) {
      for(unsigned j=0;j<Mini::slots;++j) {
        const auto &app=art.catalog.apps[j];
        if(!app.bytes)continue;
        art.tiles[j].set(app);
        art.ids[art.rows++]=uint8_t(FIRST_MINI+j);
      }
    }
  }
  float heights[MAX_ROWS+1];
  heights[0]=M_HEAD_H;
  for(int i=1;i<=art.rows;++i)heights[i]=M_ITEM_H;
  halo_list_init(menu,heights,art.rows+1,64,333,true);
  m_armed=-1;eb_armed=false;
  halo_damage_all();
}
static void menu_enter() {
  if(menuArt->version!=Studio::revision())menu_refresh();
  halo_list_reset(menu);
  m_armed = -1, tt_k = 1;
  halo_spring_set(sc_pos, 0), halo_spring_set(sc_vis, 0);
  for (auto &p : m_press) halo_spring_set(p.s, 0), p.going_down = false;
  halo_spring_set(eb_h, 0), halo_spring_set(eb_press.s, 0), eb_press.going_down = eb_armed = false;
}

static void menu_update(float dt) {
  HaloFinger &f = halo_finger;
  if(menuArt->version!=Studio::revision() && !f.down)menu_enter();
  halo_list_update(menu, dt);
  // Кнопка у края: во весь рост в конце ленты, ниже — на сколько не долистали (за краем, в «резине», — во весь рост)
  eb_h.target = halo_clamp01(1 - (menu.scroll - halo_list_min(menu)) / EB_FULL) * EB_FULL;
  const bool scrolling = f.owner == &menu || menu.flinging || menu.back_on;
  if (scrolling || fabsf(eb_h.target - eb_h.x) <= 16 * DP) eb_h.x = eb_h.target, eb_h.v = 0;
  halo_spring_run(eb_h, K_EB, dt);
  // Нажатие на карточку (или на кнопку у края — она поверх ленты) — анимация нажатия, отпустил — открыть
  if (f.pressed) {
    const int i = halo_list_hit(menu, f.y0);
    m_armed = i >= 1 ? i - 1 : -1;
    if (m_armed >= 0 && fabsf(f.x0 - CX) > M_ITEM_W / 2 * menu.fx[i].s) m_armed = -1;
    eb_armed = eb_h.x > 60 && f.y0 > CX + EB_R - eb_h.x && fabsf(f.x0 - CX) < EB_W / 2;
    if (eb_armed) m_armed = -1;
  }
  if (f.dragging) m_armed = -1, eb_armed = false;
  if (f.tap && m_armed >= 0 && m_armed<menuArt->rows) open_req=menuArt->ids[m_armed];
  if (f.tap && eb_armed) open_req = EB_ID;
  for (int i = 0; i < menuArt->rows; i++) press_update(m_press[i], i == m_armed && f.down, dt);
  press_update(eb_press, eb_armed && f.down, dt);
  if (!f.down) m_armed = -1, eb_armed = false;
  // Время сверху уезжает и уменьшается за первые 36 dp прокрутки (ScrollAway: сдвиг 24 dp, до 0,5)
  tt_k = 1 - halo_clamp01((menu.top - menu.scroll) / (36 * DP));
  sc_pos.target = halo_list_progress(menu);
  halo_spring_run(sc_pos, K_M3_DEFAULT, dt);
  if (menu.moving || f.owner == &menu) sc_idle_ms = halo_ms();
  sc_vis.target = halo_ms() - sc_idle_ms < 2000;
  halo_spring_run(sc_vis, K_SC_VIS, dt);
}

static void menu_layout(const HaloView &v) {
  const HaloListFx &h = menu.fx[0];
  if (menu.moving && v.a > 0 && v.s >= 0.999f) halo_subpixel = true;  // лента едет — буквы с долей пикселя, иначе дрожат
  const char *heading = tr(GALLERY_TITLE);
  text_mid(m_head, t_title, heading, halo_text_mid(t_title, heading), CX, h.top + M_HEAD_H / 2, 1, TEXT, h.a_bg, &halo_black);
  m_head.on_black = true;
  halo_view_commit(m_head, v);
  for (int k = 0; k < menuArt->rows; k++) {
    const HaloListFx &f = menu.fx[k + 1];
    const auto id=menuArt->ids[k];
    const auto *app=id>=FIRST_MINI && id<FIRST_MINI+Mini::slots ? &menuArt->catalog.apps[id-FIRST_MINI]:nullptr;
    const Entry &d=id==CATALOGUE_ID?STORE_ENTRY:ENTRIES[app?0:id];
    const bool vis = halo_list_item_visible(menu, k + 1);
    const float s = f.s, h = M_ITEM_H * s, w = M_ITEM_W * s, x0 = CX - w / 2, y0 = f.top;
    const float p = halo_clamp01(m_press[k].s.x), ac = vis ? f.a_c : 0, ix = x0 + 56 * s, iy = y0 + h / 2;
    // Фон: нажатая кнопка — меньше скругление (форма «сжимается»: 26 dp → 18 dp)
    HaloItem &bg = menuArt->bg[k];
    bg.kind = HI_RRECT, bg.x = CX, bg.y = y0 + h / 2, bg.w = M_ITEM_W, bg.h = M_ITEM_H, bg.scale = s;
    bg.r = 52 + (36 - 52) * p, bg.color = CARD_HI, bg.alpha = vis ? f.a_bg : 0, bg.on_black = true;
    // Круг значка — непрозрачный поверх карточки, значок и текст — с прозрачностью содержимого
    HaloItem &dc = menuArt->disc[k];
    dc.kind = HI_CIRCLE, dc.x = ix, dc.y = iy, dc.r = 32, dc.scale = s, dc.color = app?Mica::accents[app->tint]:d.color, dc.alpha = ac;
    dc.on_black = true;
    auto &icon=menuArt->icon[k];
    if(app) {
      icon.kind=HI_IMAGE;icon.image=&menuArt->tiles[id-FIRST_MINI].image;
      icon.x=ix;icon.y=iy;icon.alpha=ac;icon.scale=s*4.5f;
      icon.text=nullptr;icon.font=nullptr;icon.on=nullptr;icon.on_black=false;
    } else {
      icon.image=nullptr;
      if(id==ENTRY_CALENDAR){
        static char number[4];
        const time_t stamp=time(nullptr);tm t{};localtime_r(&stamp,&t);
        snprintf(number,sizeof(number),"%u",unsigned(t.tm_mday)%100);
        text_mid(icon,t24,number,halo_text_mid(t24,number),ix,iy,s*1.14f,0x112A25,ac,&dc);
      }else text_mid(icon,ic24,d.icon,mid_icon,ix,iy,s,0x1B1B1F,ac,&dc);
    }
    const auto *name=app ? app->title:tr(d.title);
    const auto *detail=app ? app->subtitle:tr(d.sub);
    const float topScale=app?fminf(1,270.f/max(1,halo_text_width(t24,name))):1;
    const float subScale=app?fminf(1,270.f/max(1,halo_text_width(t20,detail))):1;
    text_base(menuArt->title[k],t24,name,x0+104*s,y0+46*s,s*topScale,TEXT,ac,&bg);
    text_base(menuArt->sub[k],t20,detail,x0+104*s,y0+80*s,s*subScale,DIM,ac,&bg);
    halo_view_commit(bg, v), halo_view_commit(dc, v), halo_view_commit(menuArt->icon[k], v);
    halo_view_commit(menuArt->title[k], v), halo_view_commit(menuArt->sub[k], v);
  }
  // Кнопка у края: фон гаснет ниже 30 dp высоты, надпись — ниже 38 dp; нажатие «сжимает» верхние углы 48 → 32
  const float eh = eb_h.x, ep = halo_clamp01(eb_press.s.x), e_top = CX + EB_R - eh;
  const float e_bg = halo_clamp01((eh - 4 * DP) / (26 * DP)), e_txt = halo_clamp01((eh - 30 * DP) / (8 * DP));
  m_eb.kind = HI_EDGE, m_eb.x = CX, m_eb.y = CX, m_eb.r = EB_R, m_eb.h = eh, m_eb.w = EB_W, m_eb.v = 48 + (32 - 48) * ep;
  m_eb.scale = 1, m_eb.color = CARD_HI, m_eb.alpha = eh > 1 ? e_bg : 0, m_eb.on_black = true;
  const char *more = tr(MORE_TITLE);
  text_mid(m_eb_txt, t24, more, halo_text_mid(t24, more), CX, e_top + fminf(eh, EB_FULL) * 0.4f, 1, TEXT, eh > 1 ? e_txt : 0,
           &m_eb);
  halo_view_commit(m_eb, v), halo_view_commit(m_eb_txt, v);
  // Время по дуге сверху: при прокрутке уезжает вверх на 24 dp, уменьшается и гаснет до 0,5 — и пропадает
  // (маска, запечённая раз в минуту; масштаб — от верхней середины)
  const float k = 0.5f + 0.5f * tt_k, top = tt_y - 24 * DP * (1 - tt_k), left = CX - (CX - tt_x) * k;
  m_time.kind = HI_MASK, m_time.mask = &tt_mask, m_time.color = 0xC6C6C6, m_time.on_black = true, m_time.on = &halo_black;
  m_time.x = left + tt_mask.w * k / 2, m_time.y = top + tt_mask.h * k / 2, m_time.scale = k;
  m_time.alpha = tt_k > 0.02f && tt_mask.bits ? k * (1 - halo_clamp01(ui_lock * 2)) : 0;
  halo_view_commit(m_time, v);
  // Индикатор прокрутки справа (ScrollIndicator): дорожка 50 dp по дуге, ползунок 0,3..0,7 её длины, зазоры 3 dp,
  // толщина 6 dp, круглые концы
  const float r = 233 - 2 * DP - 3 * DP, len = 50 * DP / r, gap = (6 + 3) * DP / r;
  const float a0 = HALO_PI / 2 - len / 2, size = len * constrain(halo_list_visible(menu), 0.3f, 0.7f);
  const float t0 = a0 + (len - size) * halo_clamp01(sc_pos.x), t1 = t0 + size, a = sc_vis.x > 0.01f ? sc_vis.x : 0;
  const float from[3] = {a0, t1 + gap, t0}, to[3] = {t0 - gap, a0 + len, t1};  // дорожка до, дорожка после, ползунок
  for (int i = 0; i < 3; i++) {
    HaloItem &it = m_sc[i];
    it.kind = HI_ARC, it.x = CX, it.y = CX, it.r = r, it.w = 6 * DP, it.scale = 1, it.a0 = from[i], it.a1 = to[i];
    it.color = i == 2 ? 0xC6C6C6 : 0x333333, it.on_black = true, it.alpha = from[i] < to[i] ? a : 0;
    halo_view_commit(it, v);
  }
}

static void menu_draw() {
  halo_item_draw(m_head);
  for (int k = 0; k < menuArt->rows; k++) {
    halo_item_draw(menuArt->bg[k]), halo_item_draw(menuArt->disc[k]), halo_item_draw(menuArt->icon[k]);
    halo_item_draw(menuArt->title[k]), halo_item_draw(menuArt->sub[k]);
  }
  halo_item_draw(m_eb), halo_item_draw(m_eb_txt);
  halo_item_draw(m_time);
  for (auto &it : m_sc) halo_item_draw(it);
}

// Время сверху: сменилась минута — запечь по дуге заново
static void clock_tick() {
  static uint32_t checked;
  if (halo_ms() - checked < 250 || !halo_clock_valid()) return;
  checked = halo_ms();
  const time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  const WatchLanguage language = watch_language();
  if (t.tm_min == clock_m && t.tm_hour == clock_h && language == clock_language) return;
  clock_h = t.tm_hour, clock_m = t.tm_min;
  clock_language = language;
  snprintf(time_str, sizeof(time_str), watch_uses_24h() ? "%02d:%02d" : "%d:%02d", watch_hour(clock_h), clock_m);
  halo_text_arc(tt_mask, t24, time_str, mid_time, TT_R, 0, false, 1, &tt_x, &tt_y);
}

static void menu_build() {
  menu_refresh();
  mid_icon = halo_text_mid(ic24, ENTRIES[ENTRY_ALARM].icon);
  mid_time = halo_text_mid(t24, "0123456789");
  K_EB = halo_spring(halo_stiff(400), 1);
  halo_text_arc(tt_mask, t24, time_str, mid_time, TT_R, 0, false, 1, &tt_x, &tt_y);
}

#include "weather.h"
#include "face.h"
#include "display.h"
#include "battery.h"
#include "music.h"
#include "player.h"
#include "recorder.h"
#include "openclaw.h"
#include "clocks.h"
#include "web_panel.h"
#include "companion.h"
#include "calendar_screen.h"
#include "orbit_ui.h"
#include "privacy.h"
#include "power.h"
#include "system_screen.h"
#include "focus_screen.h"
#include "tasks_screen.h"
#include "home_screen.h"
#include "wifi_screen.h"
#include "backup_screen.h"
#include "history_screen.h"
#include "settings.h"
#include "workshop.h"
#include "catalogue_screen.h"
#include "casa_screen.h"
#include "wake_review.h"
#include "panels.h"
static void HomePages::inbox(){ Panels::open(Panels::Inbox,false,false); }

static const HaloScreen MENU = {menu_enter, menu_update, menu_layout, menu_draw};
static const HaloScreen FACE = {nullptr, face_update, face_layout, face_draw};
static HaloItem recording_indicator;

static const HaloScreen &gallery_screen(int entry) {
  if(entry==CATALOGUE_ID)return CatalogueScreen::screen;
  if(entry==showLamp){Workshop::slot=Mini::slots;return Workshop::MINI;}
  if(entry>=FIRST_MINI && entry<FIRST_MINI+int(Mini::slots)) {
    if(entry-FIRST_MINI==Studio::homeSlot()) {
      House::slot=unsigned(entry-FIRST_MINI);
      return House::SCREEN;
    }
    Workshop::slot=unsigned(entry-FIRST_MINI);
    return Workshop::MINI;
  }
  switch (entry) {
    case ENTRY_ALARM: return CLOCKS;
    case ENTRY_TODAY: return TODAY;
    case ENTRY_CALENDAR: return CalendarScreen::screen;
    case ENTRY_WEB: return WEB_SCREEN;
    case ENTRY_PHONE: return MOBILE;
    case ENTRY_ORBIT: return ORBIT_SCREEN;
    case ENTRY_MUSIC: return PLAYER;
    case ENTRY_WEATHER: return WEATHER;
    case ENTRY_SETTINGS: return SETTINGS;
    case ENTRY_RECORDER: return RECORDER_SCREEN;
    case ENTRY_OPENCLAW: return OPENCLAW;
    default: return OPTIONS_SCREEN;
  }
}

static void launch_from_face(int entry) {
  if (halo_nav_on_face() && !dp_locked)
    halo_nav_face_open(gallery_screen(entry),HALO_FX_FADE,CX,370,240,64,
                       entry==ENTRY_OPENCLAW && halo_finger.owner==&homeMicrophone);
}
static void update(float dt) {
  if(MDiag::log.enabled)DiagnosisScreen::screenState();
  if(FormatScreen::usb){++Mica::frames;FormatScreen::progressFrame(dt);return;}
  wakeOverlay=false;
  NodeScreen::overlay=false;
  Workshop::overlay=false;
  Privacy::overlay=false;
  PowerMenu::overlay=false;
  Privacy::finish();
  ui=Mica::options();
  HomePages::refresh();
  static int volume=-1;
  if (volume!=ui.volume) {
    volume=ui.volume;
    pl_vol=(volume+5)/10;
    pl_vol_lvl=pl_vol_from=pl_vol/10.f;
    halo_audio_volume(pl_codec_volume(pl_vol));
  }
  system_tick();
  if (Mica::closing) { House::stopVideo(); ++Mica::frames; stop_layout(); return; }
  clocks_tick();
  Focus::tick();
  halo_finger_update();  // палец — раз в кадр, в начале
  power_tick(dt);        // Always On и сон, кнопка BOOT — до циферблата: в Always On цифры сменяются без прокрутки
  clock_tick();
  face_tick(dt);  // время, дата и анимации циферблата — в каждом кадре, даже когда он закрыт галереей
  display_tick(dt);     // яркость (плавно) и блокировка — где бы ни были
  ++Mica::frames;
  // PWR is processed inside power_tick. Compare with the last published
  // state so a lock also tears down an active call, panel or local game.
  const bool was_locked=Mica::locked.exchange(dp_locked);
  if(dp_locked || pw_mode!=PW_ACTIVE || ringing || notice.serial)HomePages::clockOnly();
  TaskApp::protect();
  if (!was_locked && dp_locked) {
    if(WifiScreen::page!=WifiScreen::Closed)WifiScreen::leave();
    if(PowerMenu::visible)PowerMenu::close();
    // The automatic lock deadline and the BOOT wake can share a frame.
    if(Privacy::mode!=Privacy::Unlock)Privacy::reset();
    Casa::cancel();
    claw_stop();
    Mica::portalClose();
    Nearby::act(Nearby::Close);
    Mica::clearCards(false);
    open_req=cmd_open=shortcutTarget=-1;
    halo_nav_reset_face();
  }
  if (ringing || pw_mode!=PW_ACTIVE) {
    House::stopVideo();
    Workshop::pauseLight();
  }
  if(PowerMenu::tick(dt)){PowerMenu::overlay=true;return;}
  if (dp_locked && Mica::Screen::gate.enabled() && pw_mode!=PW_AOD && pw_mode!=PW_RECORD &&
      (!ringing || Privacy::mode==Privacy::Unlock)) {
    Privacy::overlay=true;
    if (Privacy::mode==Privacy::Unlock && pw_mode==PW_ACTIVE) Privacy::updatePad(dt);
    Privacy::layout({});
    return;
  }
  if (ringing) {
    const bool later=(Mica::Wake::shared.firing() || (chronoWatch.bell==Mica::Chrono::Timed && !dp_locked)) && tapped(CX,284,156,56);
    if ((later || tapped(CX,357,210,65)) && uptime_ms()-chronoWatch.rang>300) {
      bell_dismiss(later);
      halo_finger.tap=false;
      if (ringing) { bell_layout();return; }
    } else { bell_layout(); return; }
  }
  if (!dp_locked && (Workshop::portableReview() || wake_review() || Workshop::review() || NodeScreen::review()))return;
  player_tick(dt);      // музыка и анимации плеера — играет и при закрытом экране
  recording_indicator.kind = HI_CIRCLE;
  recording_indicator.x = CX + 76;
  recording_indicator.y = 35;
  recording_indicator.r = 6;
  recording_indicator.scale = 1;
  recording_indicator.color = recordings_paused()?REC_PAUSED:REC_RED;
  recording_indicator.alpha = recordings_state() == RecordingState::Recording ? 1 : 0;
  halo_item_commit(recording_indicator);
  if (pw_mode == PW_RECORD) return recording_sleep_layout();
  if (pw_mode == PW_AOD) return power_layout();  // Always On: только тусклые дата и часы
  if (cmd_open >= 0) open_req = cmd_open, cmd_open = -1;
  if (open_req >= 0 && halo_nav_at_home()) {  // открыть: переход Android 16
    cur = open_req;
    halo_nav_open(gallery_screen(cur));
  }
  open_req = -1;
  Panels::pull();
  halo_nav_update(dt);  // свайпы к циферблату и назад, переходы, update и раскладка экранов
  quiet_label();
  display_overlay_layout();  // подсказка блокировки — поверх всего
}

static void draw() {  // оба ядра, каждое — свою часть пачки строк
  if(FormatScreen::usb){FormatScreen::progressDraw();return;}
  if (Mica::closing) { stopLayer.draw(); return; }
  if (PowerMenu::overlay) { PowerMenu::layer.draw();return; }
  if (Privacy::overlay) { Privacy::draw();return; }
  if (ringing || wakeOverlay) { bellLayer.draw(); return; }
  if (Workshop::overlay) { Workshop::confirmation.draw();return; }
  if (NodeScreen::overlay) { NodeScreen::draw();return; }
  if (pw_mode==PW_RECORD) { recordingSleep.draw(); return; }
  if (pw_mode == PW_AOD) {
    power_draw();
  } else {
    halo_nav_draw();
    display_overlay_draw();
    if (quietUntil) quietLayer.draw();
  }
  halo_item_draw(recording_indicator);
}

// Retained layout state is accessed in the render tasks, never in the
// display DMA or touch interrupt. Keep internal memory for radios and audio.
struct WatchArt {
  MenuArt menuCards;
  CardArt<SE_N> settingsCards;
  ClockArt clock;
  BatteryArt battery;
  WaveArt wave;
  QRArt qr;
  Panels::Art panels;
};
static WatchArt *art;
static bool prepareArt() {
  void *memory=ps_malloc(sizeof(WatchArt));
  if (!memory) return false;
  art=new(memory) WatchArt{};
  menuArt=&art->menuCards;
  settingsArt=&art->settingsCards;
  clockArt=&art->clock;
  batteryArt=&art->battery;
  waveArt=&art->wave;
  qrArt=&art->qr;
  Panels::art=&art->panels;
  return true;
}

#include "src/node.h"
#include "src/speech_languages.h"
void setup() {
  if(FormatScreen::startup())return;
  VoiceBackup::initMemory();
  Mica::Speech::begin();
  Mica::Conversation::begin();
  Mica::Node::begin();
  Mica::begin();
  if (!prepareArt()) {
    Mica::storageError=true;
    Mica::booted(false);  // allow a pending update to roll back
    Serial.println("MICA PSRAM unavailable");
    return;
  }
  if(!Studio::begin())Mica::storageError=true;
  K_M3_DEFAULT = halo_spring(HALO_M3_DEFAULT);
  K_PRESS = halo_spring(0.222f / 3, 0.70f);  // нажатие: в 3 раза быстрее expressive fast (жёсткость × 9)
  K_RELEASE = halo_spring(HALO_M3X_SLOW);    // отпускание — медленно, с лёгким отскоком
  K_SC_VIS = halo_spring(halo_stiff(400), 1);
  K_PAGER = halo_spring(HALO_M3_PAGER);
  settings_load();
  Mica::Screen::gate.begin();
  Mica::Screen::prepareVerifier();
  if (Mica::Screen::gate.enabled()) dp_locked=true;
  if (Mica::Screen::gate.damaged()) Mica::storageError=true;
  Mica::locked = dp_locked;
  menu_build();
  ui=Mica::options();
  face_build();
  display_build();
  if(dp_locked && Mica::Screen::gate.enabled())Privacy::prompt();
  battery_load();   // история батареи — из флеша
  battery_build();
  music_begin();    // треки — из раздела флеша (tools/halo_music.py)
  player_build();
  settings_build();
  halo_nav_begin(MENU);  // главный — меню; команда back — назад
  halo_nav_face(FACE);   // под ним — циферблат: с него запуск
  halo_command("open", [](const char *a) { cmd_open = atoi(a)==49 ? CATALOGUE_ID : atoi(a)==48 ? int(ENTRY_CALENDAR) : atoi(a)==10 ? EB_ID : constrain(atoi(a), 0, 9); });

  HaloConfig cfg;
  cfg.name = "micaOS";
  cfg.buffers = 2;
  cfg.brightness = FormatScreen::usb ? 100 : dp_start_level();
  recorder_begin();
  claw_build();
  Mica::booted(halo_begin(update, draw, cfg));
  power_build();         // датчик движения (будит, когда плату берут в руки) и команды aod, idle, sleep
  Serial.println("setup done");
}

void loop() {
  if(FormatScreen::recovery){FormatScreen::poll();return;}
  if (!art) { Mica::poll(); delay(10); return; }
  halo_loop();
  Mica::Screen::pollVerifier();
  Mica::poll();
  if(FormatScreen::usb){FormatScreen::poll();return;}
  Mica::Online::poll();
  WifiScreen::poll();
  Studio::poll();
  Mica::Catalogue::poll();
  Mica::Portable::poll();
  DiagnosisScreen::poll();
  Phone::poll();
  Mica::Node::poll();
  Mica::Conversation::poll();
  if(!Mica::Portable::busy())VoiceBackup::poll();
  Nearby::poll();
  alarm_audio_poll();
  settings_save_poll();  // яркость — во флеш (не из задачи кадров)
  finish_shutdown();
  battery_poll();        // уровень батареи раз в 5 с, история — во флеш
}
